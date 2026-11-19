#include <pthread.h>
#include <strings.h>

#include "system_context.h"
#include "functions.h"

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
            return ctx->predefined_worker_params[i].params;
    }
    return default_params;
}