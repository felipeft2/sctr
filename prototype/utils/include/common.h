#ifndef COMMON_H
#define COMMON_H

#include <stdint.h>
#include <stdio.h>

// Single home for constants and types shared by more than one module.

#define MAXWORKERS 128

// Network defaults. Each can be overridden at build time, e.g.
//   make CC="gcc -DBROADCAST_ADDR=\\\"192.168.0.255\\\""
// so the relay can be pointed at the substation VLAN's broadcast address.
#ifndef LISTEN_PORT
#define LISTEN_PORT 5000            // measurements from module 1 (IEDs)
#endif
#ifndef BROADCAST_PORT
#define BROADCAST_PORT 8080         // protection events to modules 3 and 6
#endif
#ifndef BROADCAST_ADDR
#define BROADCAST_ADDR "255.255.255.255"
#endif

// Timestamps are integer milliseconds (see TIMESTAMP_TO_SEC in functions.h).
// 64 bits so an epoch-in-ms value from an IED fits; a JSON number holds any
// integer up to 2^53 exactly, which is the parser's limit.
typedef int64_t timestamp;
typedef double current;

#define LOGW(id, fmt, ...) \
    fprintf(stderr, "[worker %d] " fmt "\n", (id), ##__VA_ARGS__)
#define LOGP(fmt, ...) \
    fprintf(stderr, "[pcap] " fmt "\n", ##__VA_ARGS__)

// Per-packet logs. stderr is unbuffered, so one line per packet is one
// write() per packet on the protection path; at 100 packets/s per IED this
// costs latency. Off by default; build with `make VERBOSE=1` to see them.
#ifdef SCTR_VERBOSE
#define LOGWV(id, fmt, ...) LOGW(id, fmt, ##__VA_ARGS__)
#define LOGPV(fmt, ...)     LOGP(fmt, ##__VA_ARGS__)
#else
#define LOGWV(id, fmt, ...) ((void)(id))
#define LOGPV(fmt, ...)     ((void)0)
#endif

#endif
