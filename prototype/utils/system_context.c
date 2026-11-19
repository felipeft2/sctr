#ifndef SYSTEM_CONTEXT_H
#define SYSTEM_CONTEXT_H

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include "functions.h"

// TODO leave this in another place that is shared(main is the best candidate)
#define MAXWORKERS 128
#define EMPTY_SLOT_ID -1

typedef struct wmetrics{
    uint32_t last_ts;
    double avg_cur;
    double std_cur;
    double acc_51;
    bool tripped50;
    uint32_t ts_trip50;
    bool tripped51;
    uint32_t ts_trip50;
} workerMetrics;

typedef struct wslot {
    int key;
    workerMetrics value;
} workerSlot;

typedef struct sctx{
    workerSlot* slots;
    struct params_aray{
        int id;
        function_params params;
    } predefined_worker_params[MAXWORKERS];
    pthread_mutex_t params_lock;
    pthread_mutex_t slots_lock;
} systemContext;

void system_context_init(systemContext* ctx){
    pthread_mutex_init(&ctx->params_lock, NULL);
    pthread_mutex_init(&ctx->slots_lock, NULL);
    memset(
        ctx->predefined_worker_params, 
        EMPTY_SLOT_ID, 
        sizeof(ctx->predefined_worker_params)
    );
    ctx->slots = NULL;
}

function_params get_params(systemContext* ctx, int wid){
    for(int i = 0; i<MAXWORKERS; ++i){
        int id = ctx->predefined_worker_params[i].id;
        if(id == -1)
            continue;
        if(id == wid)
            return ctx->predefined_worker_params[i];
    }
    return default_params;
}

#endif