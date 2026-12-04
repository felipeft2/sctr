#ifndef PACKETS_H
#define PACKETS_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#include "common.h"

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

// Returns the number of bytes written, or -1 if the output did not fit.
int serialize_packet(char* buffer, size_t len, struct output_packet outp);
// Returns false unless "id", "ts" and "current" are all present and valid.
bool parse_packet_data(const char *buffer,size_t len,struct packet_data *pkt);

#endif
