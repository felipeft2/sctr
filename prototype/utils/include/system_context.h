#ifndef SYSTEM_CONTEXT_H
#define SYSTEM_CONTEXT_H

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "common.h"
#include "functions.h"

#define EMPTY_SLOT_ID -1

// Per-worker values published by the worker for the UI.
// Read and written only under systemContext.slots_lock.
typedef struct wmetrics{
    bool alive;
    uint64_t packets;
    timestamp last_ts;
    time_t last_seen;       // wall clock, for "seconds since last packet"
    double avg_cur;
    double mad_cur;         // mean absolute deviation around avg_cur
    double acc_51;
    bool tripped50;
    timestamp ts_trip50;
    bool tripped51;
    timestamp ts_trip51;
} workerMetrics;

typedef struct wslot {
    int key;
    workerMetrics value;
} workerSlot;

typedef struct sctx{
    atomic_bool running;
    time_t start_time;

    // Global counters, updated lock-free.
    atomic_uint_fast64_t pkts_rx;
    atomic_uint_fast64_t parse_err;
    atomic_uint_fast64_t pkts_old;      // dropped by a worker: ts not newer
    atomic_uint_fast64_t pkts_rejected; // no worker could take it
    atomic_uint_fast64_t queue_drops;   // overwritten in a full queue
    atomic_uint_fast64_t trips50;       // rising edges
    atomic_uint_fast64_t trips51;
    atomic_int active_workers;

    workerSlot* slots;                  // stb_ds hashmap, keyed by MCU id
    struct params_aray{
        int id;
        function_params params;
    } predefined_worker_params[MAXWORKERS];
    pthread_mutex_t params_lock;
    pthread_mutex_t slots_lock;
} systemContext;

void system_context_init(systemContext* ctx);
void system_context_destroy(systemContext* ctx);
function_params get_params(systemContext* ctx, int wid);

#endif
