#ifndef COMMON_H
#define COMMON_H

#include <stdint.h>
#include <stdio.h>

// Single home for constants and types shared by more than one module.

#define MAXWORKERS 128
#define LISTEN_PORT 5000
#define BROADCAST_PORT 8080

typedef int32_t timestamp;
typedef double current;

#define LOGW(id, fmt, ...) \
    fprintf(stderr, "[worker %d] " fmt "\n", (id), ##__VA_ARGS__)
#define LOGP(fmt, ...) \
    fprintf(stderr, "[pcap] " fmt "\n", ##__VA_ARGS__)

#endif
