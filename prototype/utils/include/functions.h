#ifndef PARAMS_H
#define PARAMS_H

#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#define EPS 1e-6
#define TIMESTAMP_TO_SEC 1.0
#define DT_LIM 120

typedef int32_t timestamp;
typedef double current;
typedef double tms;
typedef double accumulator;

typedef struct fparams {
    struct params50 {
        current pickup_current;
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
bool process_func50(current rms,function_params pr);
bool process_func51(current rms,function_params pr,double dt_sec,accumulator* acc);

#endif