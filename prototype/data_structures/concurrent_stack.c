#include <semaphore.h>

#define TAM 20

struct stack{
    int *buffer;
    int idx;

    sem_t empty, full, lock;
};

void inti_stack(struct stack* stc){
    sem_init(&stc->empty, 0, TAM);
    sem_init(&stc->full, 0, 0);
    sem_init(&stc->lock, 0, 1);

    stc->idx = 0;
}

int worker_read(struct stack* stc, int timeout){
    int* i = &stc->idx;
    sem_wait(&stc->full);
    sem_wait(&stc->lock);
    *i = *i-1;
    int x = stc->buffer[*i];
    sem_post(&stc->lock);
    sem_post(&stc->empty);
    return x;
}

void worker_push(struct stack* stc, int x){
    int* i = &stc->idx;
    sem_wait(&stc->empty);
    sem_wait(&stc->lock);
    stc->buffer[*i] = x;
    *i = *i+1;
    sem_post(&stc->lock);
    sem_post(&stc->full);
}