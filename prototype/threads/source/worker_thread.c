#include <arpa/inet.h>
#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <string.h>
#include <time.h>

#include "dynamic_array.h"
#include "system_context.h"
#include "concurrent_queue.h"
#include "functions.h"
#include "worker_thread.h"

// Weight of the *new* sample in the running average.
#define EMA_ALPHA 0.1

struct worker * init_worker(
        int id,
        int timeout,
        function_params params,
        systemContext* ctx
    ){
    struct worker *worker = malloc(sizeof(struct worker));
    if(worker == NULL){
        LOGW(id, "malloc failed");
        return NULL;
    }
    *worker = (struct worker){
        .worker_data = (struct worker_data){
            .id = id,
            .timeout = timeout > 0 ? timeout : WORKER_IDLE_TIMEOUT_SEC,
            .ctx = ctx,
            .params = params
        },
        .thread = 0
    };
    atomic_init(&worker->worker_data.status, ALIVE);
    if(queue_init(&worker->worker_data.fila, QUEUE_TAM) != 0){
        LOGW(id, "queue_init failed");
        free(worker);
        return NULL;
    }
    // Joinable on purpose: destroy_worker joins before freeing, so the thread
    // can never touch worker_data after it is freed.
    int rc = pthread_create(
        &worker->thread, NULL,
        worker_loop, (void*)&worker->worker_data
    );
    if(rc != 0){
        LOGW(id, "pthread_create failed: %s", strerror(rc));
        queue_destroy(&worker->worker_data.fila);
        free(worker);
        return NULL;
    }
    atomic_fetch_add(&ctx->active_workers, 1);
    return worker;
}

bool worker_is_dead(struct worker* worker){
    return atomic_load_explicit(&worker->worker_data.status, memory_order_acquire) == DEAD;
}

void destroy_worker(struct worker* worker){
    queue_close(&worker->worker_data.fila);
    pthread_join(worker->thread, NULL);
    queue_destroy(&worker->worker_data.fila);
    atomic_fetch_sub(&worker->worker_data.ctx->active_workers, 1);
    free(worker);
}

static void publish_metrics(
    systemContext* ctx, int id, const state_function* st,
    double avg, double mad, timestamp ts
){
    pthread_mutex_lock(&ctx->slots_lock);
    workerSlot* slot = hmgetp_null(ctx->slots, id);
    if(slot){
        workerMetrics* m = &slot->value;
        m->alive = true;
        m->packets++;
        m->last_ts = ts;
        m->last_seen = time(NULL);
        m->avg_cur = avg;
        m->mad_cur = mad;
        m->acc_51 = st->acc;
        if(st->tripped50 && !m->tripped50) m->ts_trip50 = ts;
        if(st->tripped51 && !m->tripped51) m->ts_trip51 = ts;
        m->tripped50 = st->tripped50;
        m->tripped51 = st->tripped51;
    }
    pthread_mutex_unlock(&ctx->slots_lock);
}

static int open_broadcast_socket(struct sockaddr_in* sin){
    int sd = socket(AF_INET, SOCK_DGRAM, 0);
    if(sd < 0)
        return -1;
    int broadcast = 1;
    setsockopt(sd, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast));
    *sin = (struct sockaddr_in){
        .sin_family = AF_INET,
        .sin_port = htons(BROADCAST_PORT),
    };
    if(inet_pton(AF_INET, BROADCAST_ADDR, &sin->sin_addr) != 1){
        fprintf(stderr, "Bad BROADCAST_ADDR \"%s\"\n", BROADCAST_ADDR);
        close(sd);
        return -1;
    }
    return sd;
}

// One packet per edge: "start" when a function trips, "end" when it clears
// (module 2 requirements c and d). Errors are logged; the worker carries on.
static void send_event(
    int sd, const struct sockaddr_in* sin, int id,
    const state_function* st, enum prot_function function,
    struct packet_data data, uint32_t* seq
){
    bool now = function == FUNC_50 ? st->tripped50 : st->tripped51;
    struct output_packet outp = {
        .mcu_id = data.mcu_id,
        .ts = data.ts,
        .function = function,
        .event = now ? EVENT_START : EVENT_END,
        .tripped50 = st->tripped50,
        .tripped51 = st->tripped51,
        .x = data.x,
        .seq = (*seq)++
    };
    char buffer[TAM];
    int n = serialize_packet(buffer, sizeof(buffer), outp);
    if(n < 0){
        LOGW(id, "Output packet too large, not sent");
        return;
    }
    if(sendto(sd, buffer, (size_t)n, 0, (const struct sockaddr*)sin, sizeof(*sin)) < 0){
        LOGW(id, "sendto: %s", strerror(errno));
        return;
    }
    LOGW(id, "Sent %s", buffer);
}

void *worker_loop(void* args){
    struct worker_data *wdata = (struct worker_data*)args;
    struct queue *fila = &wdata->fila;
    systemContext* ctx = wdata->ctx;
    state_function st;
    double avg_cur = 0.0, mad_cur = 0.0;
    bool first = true;
    uint32_t seq = 0;
    struct sockaddr_in sin;

    statefn_init(&st, wdata->params);
    LOGW(wdata->id, "Started worker");

    int sd = open_broadcast_socket(&sin);
    if(sd < 0){
        // Don't take the whole relay down: this worker exits and the pcap
        // thread reaps it and tries again on the next packet.
        perror("worker socket");
        queue_close(fila);
        goto out;
    }

    for(;;){
        bool err;
        struct packet_data data = dequeue(fila, wdata->timeout, &err);
        if(err){
            LOGW(wdata->id, "Idle for %ds or closed, exiting", wdata->timeout);
            break;
        }
        LOGWV(wdata->id, "Got mcu=%d, ts=%" PRId64 ", x=%lf", data.mcu_id, data.ts, data.x);
        // TODO handle out-of-order data (e.g. a small reorder buffer)
        if(st.initialized && data.ts <= st.last_ts){
            LOGWV(wdata->id, "Data is older, dropping packet");
            atomic_fetch_add(&ctx->pkts_old, 1);
            continue;
        }

        if(first){
            avg_cur = data.x;
            first = false;
        }
        avg_cur += EMA_ALPHA * (data.x - avg_cur);
        mad_cur += EMA_ALPHA * (fabs(data.x - avg_cur) - mad_cur);

        bool was50 = st.tripped50, was51 = st.tripped51;
        evaluate_overcurrent_protection(&st, data.x, data.ts);
        if(st.tripped50 && !was50) atomic_fetch_add(&ctx->trips50, 1);
        if(st.tripped51 && !was51) atomic_fetch_add(&ctx->trips51, 1);

        // Send before publishing metrics: the event is the time-critical
        // output (module 6 has a 10 ms budget), the UI can wait.
        if(st.tripped50 != was50)
            send_event(sd, &sin, wdata->id, &st, FUNC_50, data, &seq);
        if(st.tripped51 != was51)
            send_event(sd, &sin, wdata->id, &st, FUNC_51, data, &seq);

        publish_metrics(ctx, wdata->id, &st, avg_cur, mad_cur, data.ts);
    }
    close(sd);

out:
    pthread_mutex_lock(&ctx->slots_lock);
    workerSlot* slot = hmgetp_null(ctx->slots, wdata->id);
    if(slot) slot->value.alive = false;
    pthread_mutex_unlock(&ctx->slots_lock);

    // Last access to wdata. The pcap thread joins before freeing it.
    atomic_store_explicit(&wdata->status, DEAD, memory_order_release);
    return NULL;
}
