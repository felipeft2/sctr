#include <stdbool.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <errno.h>

#include "concurrent_queue.h"
#include "packets.h"

int queue_init(struct queue *fila, int sz){
    // One slot stays empty to tell "full" from "empty".
    fila->sz = sz + 1;
    fila->head = fila->tail = 0;
    fila->closed = false;
    fila->buffer = malloc((size_t)fila->sz * sizeof(in_type));
    if(fila->buffer == NULL)
        return -1;

    pthread_condattr_t attr;
    // CLOCK_MONOTONIC so a wall-clock change can't stretch or cut the timeout.
    if(pthread_condattr_init(&attr) != 0)
        goto fail_buffer;
    pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
    int rc = pthread_cond_init(&fila->cond, &attr);
    pthread_condattr_destroy(&attr);
    if(rc != 0)
        goto fail_buffer;
    if(pthread_mutex_init(&fila->lock, NULL) != 0)
        goto fail_cond;
    return 0;

fail_cond:
    pthread_cond_destroy(&fila->cond);
fail_buffer:
    free(fila->buffer);
    fila->buffer = NULL;
    return -1;
}

void queue_destroy(struct queue *fila){
    free(fila->buffer);
    fila->buffer = NULL;
    pthread_mutex_destroy(&fila->lock);
    pthread_cond_destroy(&fila->cond);
}

bool enqueue(struct queue *fila, in_type x, bool *overwrote){
    bool dropped = false;
    pthread_mutex_lock(&fila->lock);
    if(fila->closed){
        pthread_mutex_unlock(&fila->lock);
        return false;
    }
    if(INCMOD(fila->head, fila->sz) == fila->tail){
        fila->tail = INCMOD(fila->tail, fila->sz);
        dropped = true;
    }
    fila->buffer[fila->head] = x;
    fila->head = INCMOD(fila->head, fila->sz);
    pthread_cond_signal(&fila->cond);
    pthread_mutex_unlock(&fila->lock);
    if(overwrote) *overwrote = dropped;
    return true;
}

void queue_close(struct queue *fila){
    pthread_mutex_lock(&fila->lock);
    fila->closed = true;
    pthread_cond_broadcast(&fila->cond);
    pthread_mutex_unlock(&fila->lock);
}

in_type dequeue(struct queue *fila, int timeout_sec, bool* err){
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    ts.tv_sec += timeout_sec;

    pthread_mutex_lock(&fila->lock);
    while(fila->head == fila->tail){
        if(fila->closed)
            goto empty;
        int rc = pthread_cond_timedwait(&fila->cond, &fila->lock, &ts);
        if(rc == ETIMEDOUT && fila->head == fila->tail){
            // Close under the lock: from now on enqueue refuses, so no packet
            // can be accepted by a worker that is about to exit.
            fila->closed = true;
            goto empty;
        }
    }
    in_type x = fila->buffer[fila->tail];
    fila->tail = INCMOD(fila->tail, fila->sz);
    pthread_mutex_unlock(&fila->lock);
    if(err) *err = false;
    return x;

empty:
    pthread_mutex_unlock(&fila->lock);
    if(err) *err = true;
    return (in_type){0};
}
