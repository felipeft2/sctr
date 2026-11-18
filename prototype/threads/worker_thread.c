#ifndef WORKER_THREAD
#define WORKER_THREAD

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#include <socket.h>

#include "concurrent_queue.c"
#include "functions.c"

#define LOG(id, fmt, ...) \
    fprintf(stderr, "[worker %d] " fmt "\n", (id), ##__VA_ARGS__)

#define DEFAULT_TIMEOUT 3

#define QUEUE_TAM 1024
#define TAM 1024
typedef long long ll;

enum isAlive{
    DEAD = 0,
    ALIVE = 1
};
struct worker_data{
    int id;
    int timeout;
    enum isAlive status;
    double avg_cur;
    double std_cur;
    struct queue fila;
};
struct worker{
    struct worker_data worker_data;
    function_params params;
    pthread_t thread;
};
typedef (struct worker**) workers_array;

void *worker_loop(void* args);

struct worker * init_worker(
        int id,
        int timeout,
        function_params params
    ){
    struct worker *worker = (struct worker*)malloc(sizeof(struct worker));
    bzero(worker, sizeof(struct worker));
    *worker = (struct worker){
        .worker_data = (struct worker_data){
            .id = id,
            .timeout = timeout < 0 ? DEFAULT_TIMEOUT : timeout,
            .status = ALIVE,
            .avg_cur = 0.0,
            .std_cur = 0.0
        },
        .params = params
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
    pthread_kill(worker->thread, SIGTERM);
    queue_destroy(&worker->worker_data.fila);
    free(worker);
}

// TODO make the timeout logic more robust
void *worker_loop(void* args){
    struct worker_data *wdata = &args->worker_data;
    function_params params = args->params;
    struct queue *fila = &wdata->fila;
    int timeout = wdata->timeout;
    state_function st;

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
        char err;
        struct packet_data data;
        
        LOG(wdata->id, "Waiting on queue %p", (void *)fila);

        packet_data = dequeue(fila, timeout, &err);
        if(err){
            LOG(wdata->id, "Found some error, killing thread");
            break;
        }
        LOG(wdata->id, "Got %d", data);
        // TODO handle older data, maybe create a pq, but need to consider time
        if(data.ts <= st->last_ts){
            LOG(wdata->id, "Data is older, dropping packet");
            continue;
        }
        
        // TODO update worker metrics
        evaluate_overcurrent_protection(&st, data.x, data.ts);
        if(!(st->tripped50 || st->tripped51))
            continue;
        struct output_packet outp = {
            .mcu_id = data.mcu_id,
            .ts = data.ts,
            .tripped50 = st->tripped50,
            .tripped51 = st->tripped51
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
    wdata->status = DEAD;
    queue_destroy(&wdata->fila);
    close(sd);
}

#undef TAM

#endif