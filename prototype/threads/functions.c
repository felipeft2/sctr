#include <stdint.h>

typedef int32_t timestamp;
typedef double current;
struct function50params{
    current pickup_current;
};

typedef double tms;
typedef double accumulator;
struct function51params{
    tms tmsetting;
    current pickup_current;
    float k, alpha;
};
void process_func51(
    current rms,
    struct function51params pr,
    timestamp dt,
    accumulator* acc,
    char* should_send
){
    float m = rms / pr.pickup_current;

    // TODO implementar rampa de decaimento
    if(m - 1.0f < 1e6){
        *acc = 0.0;
        *should_send = 0;
        return;
    }
    double t = (pr.k * pr.tmsetting) / (powf(m, pr.alpha) - 1.0f);
    *acc += dt / t;
    if(*acc - 1.0f >= 1e6){
        *should_send = 1;
        *acc = 1.0;
        return;
    }
    *should_send = 0;
}