#ifndef QUEUE_H
#define QUEUE_H

#include <stdbool.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <errno.h>

#include "packets.c"

#define INCMOD(x, mod) (((x)+1) >= (mod) ? 0 : (x)+1)

// Can change this to whatever you need
typedef struct packet_data in_type;

struct queue {
    in_type *buffer;
    int head, tail, sz;
    pthread_mutex_t lock;
    pthread_cond_t cond;
};

// TODO check for malloc and mutex init
void queue_init(struct queue *fila, int sz){
    fila->buffer = (int*)malloc(++sz*sizeof(in_type));
    fila->tail = 0;
    fila->head = 0;
    fila->sz = sz;
    pthread_mutex_init(&fila->lock, NULL);
    pthread_cond_init(&fila->cond, NULL);
}
void queue_destroy(struct queue *fila){
    free(fila->buffer);
    pthread_mutex_destroy(&fila->lock);
    pthread_cond_destroy(&fila->cond);
}

void enqueue(struct queue *fila, in_type x){
    pthread_mutex_lock(&fila->lock);
    if(INCMOD(fila->head, fila->sz) == fila->tail)
        fila->tail = INCMOD(fila->head, fila->sz);
    fila->buffer[fila->head] = x;
    fila->head = INCMOD(fila->head, fila->sz);
    pthread_cond_signal(&fila->cond);
    pthread_mutex_unlock(&fila->lock);
}

in_type dequeue(struct queue *fila, int timeout_sec, bool* err){
    struct timespec ts;
    // CLOCK_REALTIME
    pthread_mutex_lock(&fila->lock);
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += timeout_sec;
    while(fila->head == fila->tail){
        int rc = pthread_cond_timedwait(
            &fila->cond, 
            &fila->lock,
            &ts
        );
        if(err && rc == ETIMEDOUT){
            *err = true;
            pthread_mutex_unlock(&fila->lock);
            return (in_type){0};
        }
    }
    in_type x = fila->buffer[fila->tail];
    fila->tail = INCMOD(fila->tail, fila->sz);
    pthread_mutex_unlock(&fila->lock);
    if(err) *err = false;
    return x;
}

#endif