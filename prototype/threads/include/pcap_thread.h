#ifndef PCAP_THREAD
#define PCAP_THREAD

#include "functions.h"
#include "system_context.h"
#include "packets.h"

#define LOG(id, fmt, ...) \
    fprintf(stderr, "[worker %d] " fmt "\n", (id), ##__VA_ARGS__)
#define scp(x) scp_impl((x), __LINE__, __FILE__)

#define BUF_SIZE 2048
#define MAXWORKERS 128
#define LISTEN_PORT 5000
typedef unsigned char u_char;

int scp_impl(int x, int line, const char* file);

extern function_params default_params;

typedef struct warray {
    int key;
    struct worker** value;
} workers_array;
typedef struct parray{
    int key;
    function_params value;
} params_array;
typedef struct cb_args{
    workers_array* warray;
    params_array* parray;
} callback_args;

struct worker* find_id(workers_array *workers, uint32_t target_id);

bool manage_id(workers_array *workers, uint32_t target_id,uint32_t timeout,systemContext* ctx);
bool push_to_worker_queue(workers_array* workers, struct packet_data pkt);
bool remove_worker(workers_array* workers, systemContext* ctx,int target_id);
void *pcap_thread(void *args);

#endif