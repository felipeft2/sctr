#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <string.h>

#include "system_context.h"
#include "concurrent_queue.h"
#include "functions.h"
#include "worker_thread.h"

struct worker * init_worker(
        int id,
        int timeout,
        function_params params,
        systemContext* ctx
    ){
    struct worker *worker = (struct worker*)malloc(sizeof(struct worker));
    bzero(worker, sizeof(struct worker));
    *worker = (struct worker){
        .worker_data = (struct worker_data){
            .id = id,
            .timeout = timeout < 0 ? DEFAULT_TIMEOUT : timeout,
            .status = ALIVE,
            .avg_cur = 0.0,
            .std_cur = 0.0,
            .ctx = ctx,
            .params = params
        },
        .thread = 0
    };
    queue_init(&worker->worker_data.fila, QUEUE_TAM);
    int rc = pthread_create(
        &worker->thread, NULL, 
        worker_loop, (void*)&worker->worker_data
    );
    // TODO check this VERY carrefully
    pthread_detach(worker->thread);
    if(rc != 0){
        perror("pthread_create failed");
        exit(1);
    }
    return worker;
}

void kill_worker(struct worker* worker){
    worker->worker_data.status = DEAD;
}

// TODO make the timeout logic more robust
void *worker_loop(void* args){
    struct worker_data *wdata = (struct worker_data*)args;
    function_params params = wdata->params;
    struct queue *fila = &wdata->fila;
    int timeout = wdata->timeout;
    systemContext* ctx = wdata->ctx;
    state_function st;
    double alpha = 0.1;

    statefn_init(&st, params);

    int sd, broadcast = 1;
    struct sockaddr_in sin;
    char buffer[TAM];

    LOG(wdata->id, "Started worker");

    sd = socket(AF_INET, SOCK_DGRAM, 0);
    if(sd < 0){
        perror("Socket error");
        exit(1);
    }
    bzero(buffer, sizeof(buffer));
    bzero(&sin, sizeof(sin));
    setsockopt(
        sd, SOL_SOCKET, SO_BROADCAST,
        &broadcast, sizeof(broadcast)
    );
    sin = (struct sockaddr_in){
        .sin_family = AF_INET,
        .sin_port = htons(8080),
        .sin_addr.s_addr = INADDR_BROADCAST// inet_addr("192.168.1.255")
    };

    for(;;){
        if(wdata->status == DEAD)
            break;
        bool err;
        struct packet_data data;

        LOG(wdata->id, "Waiting on queue %p", (void *)fila);

        data = dequeue(fila, timeout, &err);
        if(err){
            LOG(wdata->id, "Found some error, killing thread");
            break;
        }
        LOG(wdata->id, "Got mcu=%d, ts=%d, x=%lf", data.mcu_id, data.ts, data.x);
        // TODO handle older data, maybe create a pq, but need to consider time
        if(data.ts <= st.last_ts){
            LOG(wdata->id, "Data is older, dropping packet");
            continue;
        }

        double* avg_cur = &wdata->avg_cur;
        double* std_cur = &wdata->std_cur;
        *avg_cur = *avg_cur*alpha + (1-alpha)*data.x;
        *std_cur = *std_cur*alpha + (1-alpha)*fabs(data.x - *avg_cur);
        // TODO update metrics for the global context
        evaluate_overcurrent_protection(&st, data.x, data.ts);
        if(!(st.tripped50 || st.tripped51))
            continue;
        struct output_packet outp = {
            .mcu_id = data.mcu_id,
            .ts = data.ts,
            .tripped50 = st.tripped50,
            .tripped51 = st.tripped51
        };

        int n = serialize_packet(buffer, sizeof(buffer), outp);
        ssize_t res = sendto(
            sd, buffer, n, 0,
            (struct sockaddr*)&sin, sizeof(sin)
        );
        if(res < 0){
            perror("sendto error");
            exit(1);
        }
        LOG(wdata->id, "Echoed %s", buffer);
        // LOG(wid->id, "dequeued val=%d, sent %zd bytes", data, res);
    }
    // TODO make it so this loop frees the worker itself
    // TODO should also free it's own entry in ctx, maybe do it so pcap scans every x seconds and clear those
    queue_destroy(&wdata->fila);
    close(sd);
    // TODO in a very special case pcap could free this before this thread
    // returns
    wdata->status = DEAD;

    return NULL;
}