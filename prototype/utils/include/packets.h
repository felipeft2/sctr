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

enum prot_function { FUNC_50 = 50, FUNC_51 = 51 };
enum prot_event { EVENT_END = 0, EVENT_START = 1 };

// One protection event: function `function` of IED `mcu_id` started or
// ended at sample `ts`. Sent once per edge (module 2 requirements c and d).
struct output_packet{
    int mcu_id;
    timestamp ts;
    enum prot_function function;
    enum prot_event event;
    bool tripped50;             // state of both functions after this event
    bool tripped51;
    current x;                  // the measurement that caused the event
    uint32_t seq;               // per-IED event counter, to spot lost events
};

// Returns the number of bytes written, or -1 if the output did not fit.
int serialize_packet(char* buffer, size_t len, struct output_packet outp);
// Returns false unless "id", "ts" and "current" are all present and valid.
bool parse_packet_data(const char *buffer,size_t len,struct packet_data *pkt);

#endif
