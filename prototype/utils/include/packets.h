#ifndef PACKETS_H
#define PACKETS_H 

#include <stdint.h>
#include <stdbool.h>
#include <cJSON.h>

typedef int32_t timestamp;
typedef double current; // cast to float
struct packet_data{
    int32_t mcu_id;
    timestamp ts;
    current x;
};

struct output_packet{
    int mcu_id;
    int ts;
    bool tripped50;
    bool tripped51;
};

int serialize_packet(char* buffer, size_t len, struct output_packet outp);
bool parse_packet_data(const uint8_t *buffer,size_t len,struct packet_data *pkt);

#endif