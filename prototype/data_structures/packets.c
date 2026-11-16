#include <ctype.h>

struct in_packet{
    int mcu_id;
    int val;
};

typedef int timestamp;
typedef double current;
struct packet_data{
    timestamp ts;
    current   x;
};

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

int parse_int_advance(char** pt){
    int ans = 0;
    char* it = *pt;
    while(it && isdigit(*it)){
        ans = ans*10 + *it-'0';
        ++it;
    }
    *pt = it;
    return ans;
}

// TODO add possibility for payload len
struct in_packet extract_data(char* buffer){
    struct in_packet x;
    char* it = buffer;
    // mcu_id without hearder
    // x without header
    x.mcu_id = parse_int_advance(&it);
    while(it && *it == '\n') ++it;
    x.val    = parse_int_advance(&it);

    return x;
}  