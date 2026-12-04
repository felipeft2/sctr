#include <pthread.h>
#include <string.h>
#include <time.h>

#include "dynamic_array.h"
#include "system_context.h"
#include "functions.h"

void system_context_init(systemContext* ctx){
    memset(ctx, 0, sizeof(*ctx));
    pthread_mutex_init(&ctx->params_lock, NULL);
    pthread_mutex_init(&ctx->slots_lock, NULL);
    // memset(..., EMPTY_SLOT_ID, ...) used to fill every *byte* with 0xFF,
    // which turned the doubles in params into NaN. Set the ids explicitly.
    for(int i = 0; i < MAXWORKERS; ++i){
        ctx->predefined_worker_params[i].id = EMPTY_SLOT_ID;
        ctx->predefined_worker_params[i].params = default_params;
    }
    ctx->slots = NULL;
    ctx->start_time = time(NULL);
    atomic_init(&ctx->running, true);
}

void system_context_destroy(systemContext* ctx){
    pthread_mutex_lock(&ctx->slots_lock);
    hmfree(ctx->slots);
    pthread_mutex_unlock(&ctx->slots_lock);
    pthread_mutex_destroy(&ctx->params_lock);
    pthread_mutex_destroy(&ctx->slots_lock);
}

function_params get_params(systemContext* ctx, int wid){
    function_params result = default_params;
    pthread_mutex_lock(&ctx->params_lock);
    for(int i = 0; i<MAXWORKERS; ++i){
        if(ctx->predefined_worker_params[i].id == wid){
            result = ctx->predefined_worker_params[i].params;
            break;
        }
    }
    pthread_mutex_unlock(&ctx->params_lock);
    return result;
}
