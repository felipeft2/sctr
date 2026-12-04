#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#include "functions.h"

function_params default_params = {
    .params50 = {.pickup_current = 50},
    .params51 = {
        .pickup_current=10,
        .alpha=0.02,
        .k=0.14,
        .k_reset=13.5,
        .tmsetting=0.5
    }
};

bool process_func50(
    current rms,
    function_params pr
) {
    return rms >= pr.params50.pickup_current;
}

bool process_func51(
    current rms,
    function_params pr,
    double dt_sec,
    accumulator* acc
) {
    current pickup_current = pr.params51.pickup_current;
    tms tmsetting = pr.params51.tmsetting;
    double k_reset = pr.params51.k_reset;
    double k = pr.params51.k;
    double alpha = pr.params51.alpha;

    if (pickup_current <= 0.0) {
        *acc = 0.0;
        return false;
    }

    double m = rms / pickup_current;

    if (m - 1.0 <= EPS) {
        if (k_reset > 0.0 && *acc > 0.0) {
            double denom = 1.0 - (m * m);
            if (denom < EPS) denom = EPS;
            double t_reset = (k_reset * tmsetting) / denom;

            *acc -= dt_sec / t_reset;
            if (*acc < 0.0) *acc = 0.0;
        } else {
            *acc = 0.0;
        }
        return false;
    }

    double t = (k * tmsetting) / (pow(m, alpha) - 1.0);
    *acc += dt_sec / t;

    if (*acc >= 1.0 - EPS) {
        *acc = 1.0;
        return true;
    }
    return false;
}

void statefn_init(
    state_function* st,
    function_params params
) {
    *st = (state_function){
        .last_ts = 0,
        .initialized = false,
        .tripped50 = false,
        .tripped51 = false,
        .acc = 0.0,
        .params = params
    };
}

void evaluate_overcurrent_protection(
    state_function* st,
    current rms,
    timestamp now
) {
    st->tripped50 = process_func50(rms, st->params);

    if (!st->initialized) {
        st->last_ts = now;
        st->initialized = true;
        return;
    }

    uint32_t dt = (uint32_t)now - (uint32_t)st->last_ts;
    st->last_ts = now;
    if (dt == 0 || dt > DT_LIM) {
        // No 51 decision for this sample: don't keep reporting the previous one.
        st->tripped51 = false;
        return;
    }
    double dt_sec = (double)dt * TIMESTAMP_TO_SEC;
    
    st->tripped51 = process_func51(rms, st->params, dt_sec, &st->acc);
}