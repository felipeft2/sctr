#ifndef QUEUE_H
#define QUEUE_H

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <errno.h>

#define INCMOD(x, mod) (((x)+1) >= (mod) ? (x)+1-(mod) : (x)+1)

struct queue {
    int *buffer;
    int head, tail, sz;
    pthread_mutex_t lock;
    pthread_cond_t cond;
};

// TODO check for malloc and mutex init
void queue_init(struct queue *fila, int sz){
    fila->buffer = (int*)malloc(++sz*sizeof(int));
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

void enqueue(struct queue *fila, int x){
    pthread_mutex_lock(&fila->lock);
    if(INCMOD(fila->head, fila->sz) == fila->tail)
        fila->tail = INCMOD(fila->head, fila->sz);
    fila->buffer[fila->head] = x;
    fila->head = INCMOD(fila->head, fila->sz);
    pthread_cond_signal(&fila->cond);
    pthread_mutex_unlock(&fila->lock);
}

int dequeue(struct queue *fila, int timeout_sec, int* err){
    struct timespec ts;
    // CLOCK_REALTIME
    pthread_mutex_lock(&fila->lock);
    clock_gettime(CLOCK_MONOTONIC, &ts);
    ts.tv_sec += timeout_sec;
    while(fila->head == fila->tail){
        int rc = pthread_cond_timedwait(
            &fila->cond, 
            &fila->lock,
            &ts
        );
        if(err && rc == ETIMEDOUT){
            *err = 1;
            pthread_mutex_unlock(&fila->lock);
            return 0;
        }
    }
    int x = fila->buffer[fila->tail];
    fila->tail = INCMOD(fila->tail, fila->sz);
    pthread_mutex_unlock(&fila->lock);
    if(err) *err = 0;
    return x;
}

#endif