#include <ctype.h>

struct in_packet{
    int mcu_id;
    int val;
};

int parse_int_advance(char** pt){
    int ans = 0;
    char* it = *pt;
    while(it && isdigit(*it)){
        ans = ans*10 + *it-'0';
        ++it;
    }
    return ans;
}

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