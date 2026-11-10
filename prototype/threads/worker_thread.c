#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <pthread.h>
#include <semaphore.h>
#include <math.h>
#include <pcap.h>
#include <arpa/inet.h>
#include <netinet/ip.h>
#include <netinet/ip_icmp.h>
#include <sys/socket.h>
#include <net/ethernet.h>
#include "concurrent_queue.c"

#define DEFAULT_TIMEOUT 20

#define TAM 20
typedef long long ll;

// Change as necessary
struct payload{
    int x;
    int error;
};
struct worker_data{
    int id, timeout; // for now assuming it's a number
    struct queue* fila;
};

void init_worker_data(
    struct worker_data* wd, 
    int id
){
    init_queue(wd->fila);
    wd->id = id;
    wd->timeout = DEFAULT_TIMEOUT;
}

// TODO do i need all this?
void init_worker(pthread_t* thread, struct worker_data* wd){
    int rc = pthread_create(thread, NULL, worker_loop, wd);
    if(rc != 0){
        perror("pthread_create failed");
        exit(1);
    }
}

int create_packet(char* buffer, int data, int n){
    snprintf(buffer, n, "Result: %d", data);

    return 0;
}

void *worker_loop(void* args){
    struct worker_data *wid = (struct worker_data*)args;
    struct queue *stc = wid->fila;
    int timeout = wid->timeout;

    int sd, broadcast = 1;
    struct sockaddr_in sin;
    char buffer[TAM];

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
        //.sin_addr.s_addr = inet_addr("192.168.1.255")
    };

    for(;;){
        // blocks the thread
        int err, data;
        data = dequeue(stc, timeout, &err);
        if(err){
            // TODO fill this in case there is a timeout
            break;
        }

        // TODO handle the function calculation
        float x = 1 / (1 + exp(-data));
        if(fabs(x - 0.5) < 1e-6)
            continue;

        int n = build_packet(buffer, data, sizeof(buffer));
        ssize_t res = sendto(
            sd, buffer, n, 0,
            (struct sockaddr*)&sin, sizeof(sin)
        );
        if(res < 0){
            perror("sendto error");
            exit(1);
        }
        printf("Sent udp packet on worker associated with: %d", wid->id);
    }
    close(sd);
}