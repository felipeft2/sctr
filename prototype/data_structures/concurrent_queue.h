#ifndef QUEUE_H
#define QUEUE_H

#include <stdbool.h>
#include <pthread.h>

#include "packets.h"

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
void queue_init(struct queue *fila, int sz);
void queue_destroy(struct queue *fila);
void enqueue(struct queue *fila, in_type x);
in_type dequeue(struct queue *fila, int timeout_sec, bool* err);

#endif