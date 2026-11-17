#ifndef WORKER_THREAD
#define WORKER_THREAD

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <signal.h>
#include <semaphore.h>
#include <math.h>
#include <pcap.h>
#include <arpa/inet.h>
#include <netinet/ip.h>
#include <netinet/ip_icmp.h>
#include <sys/socket.h>
#include <net/ethernet.h>
#include <unistd.h>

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
struct payload{
    int x;
    int error;
};
struct worker_metrics{
    enum isAlive status;
    double avg_cur;
    double std_cur;
};
struct worker_data{
    int id, timeout;
    struct queue fila;
};
struct worker{
    struct worker_data worker_data;
    struct worker_metrics worker_metrics;
    struct function50params params50;
    struct function51params params51;
    pthread_t thread;
};

void *worker_loop(void* args);

// TODO make the timeout logic more robust
void init_worker(
        struct worker *worker,
        int id,
        int timeout
    ){
    worker = (struct worker*)malloc(sizeof(struct worker));
    bzero(worker, sizeof(struct worker));
    worker->worker_data = (struct worker_data){
        .id = id,
        .timeout = timeout < 0 ? DEFAULT_TIMEOUT : timeout
    };
    queue_init(&worker->worker_data.fila, QUEUE_TAM);
    int rc = pthread_create(
        &worker->thread, NULL, 
        worker_loop, (void*)&worker->worker_data
    );
    if(rc != 0){
        perror("pthread_create failed");
        exit(1);
    }
}
void kill_worker(struct worker* worker){
    queue_destroy(&worker->worker_data.fila);
    pthread_kill(worker->thread, SIGTERM);
    free(worker);
}

int create_packet(char* buffer, int data, int n){
    snprintf(buffer, n, "Result: %d", data);

    return strlen(buffer);
}

void *worker_loop(void* args){
    struct worker_data *wid = (struct worker_data*)args;
    struct queue *fila = &wid->fila;
    int timeout = wid->timeout;

    int sd, broadcast = 1;
    struct sockaddr_in sin;
    char buffer[TAM];

    LOG(wid->id, "Started worker");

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
    // LOG(wid->id, "All ok here!");

    for(;;){
        // blocks the thread
        int err, data;
        LOG(wid->id, "Waiting on queue %p", (void *)fila);
        data = dequeue(fila, timeout, &err);
        if(err){
            // TODO fill this in case there is a timeout
            LOG(wid->id, "Found some error, killing thread");
            break;
        }

        LOG(wid->id, "Got %d", data);
        // TODO handle the function calculation
        float x = 1 / (1 + exp(-data));
        if(fabs(x - 0.5) < 1e-6)
            continue;

        int n = create_packet(buffer, data, sizeof(buffer));
        ssize_t res = sendto(
            sd, buffer, n, 0,
            (struct sockaddr*)&sin, sizeof(sin)
        );
        LOG(wid->id, "Echoed %s", buffer);
        if(res < 0){
            perror("sendto error");
            exit(1);
        }
        LOG(wid->id, "dequeued val=%d, sent %zd bytes", data, res);
    }
    close(sd);
}

#undef TAM

#endif