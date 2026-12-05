#ifndef FUNCTIONS_H
#define FUNCTIONS_H

#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#include "common.h"

#define EPS 1e-6
// Packet timestamps are milliseconds. Module 1 sends at least every 10 ms,
// so whole seconds would make most packets look "not newer" and be dropped.
#define TIMESTAMP_TO_SEC 1e-3
// Largest gap between two samples (in timestamp units, so ms) that the 51
// function integrates over. A longer gap means the IED stopped reporting:
// the 51 accumulator is reset, as it would be if the worker restarted.
#define DT_LIM 2000

typedef double tms;
typedef double accumulator;

typedef struct fparams {
    struct params50 {
        current pickup_current;
        // A tripped 50 clears only once rms < dropout_ratio * pickup.
        // Without this hysteresis a current hovering at the pickup value
        // would raise a start/end event pair on almost every sample.
        double dropout_ratio;
    } params50;
    struct params51{
        tms tmsetting;
        current pickup_current;
        double k, alpha, k_reset;
    } params51;
} function_params;

extern function_params default_params;

typedef struct stfunc {
    function_params params;
    accumulator acc;
    timestamp last_ts;
    bool initialized;
    bool tripped50;
    bool tripped51;
} state_function;

void statefn_init(state_function* st,function_params params);
void evaluate_overcurrent_protection(state_function* st,current rms,timestamp now);
bool process_func50(current rms,function_params pr,bool was_tripped);
bool process_func51(current rms,function_params pr,double dt_sec,accumulator* acc);

#endif
