#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#include "functions.h"

function_params default_params = {
    .params50 = {.pickup_current = 50, .dropout_ratio = 0.95},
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
    function_params pr,
    bool was_tripped
) {
    current pickup = pr.params50.pickup_current;
    if (rms >= pickup)
        return true;
    double ratio = pr.params50.dropout_ratio;
    if (!(ratio > 0.0 && ratio <= 1.0))
        ratio = 1.0;                    // unset or bad config: no hysteresis
    return was_tripped && rms >= ratio * pickup;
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
    st->tripped50 = process_func50(rms, st->params, st->tripped50);

    if (!st->initialized) {
        st->last_ts = now;
        st->initialized = true;
        return;
    }

    // The worker drops packets that are not newer, so dt > 0 here; check
    // anyway so this function is safe on its own.
    timestamp dt = now - st->last_ts;
    st->last_ts = now;
    if (dt <= 0)
        return;                         // no new information: keep the state
    if (dt > DT_LIM) {
        // The IED was silent for too long to integrate across the gap.
        // Restart 51 from zero, the same as a respawned worker would.
        st->acc = 0.0;
        st->tripped51 = false;
        return;
    }
    double dt_sec = (double)dt * TIMESTAMP_TO_SEC;
    
    st->tripped51 = process_func51(rms, st->params, dt_sec, &st->acc);
}