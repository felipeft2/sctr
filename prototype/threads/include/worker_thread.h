#ifndef WORKER_THREAD
#define WORKER_THREAD

#include "system_context.h"
#include "concurrent_queue.h"
#include "functions.h"

#define LOG(id, fmt, ...) \
    fprintf(stderr, "[worker %d] " fmt "\n", (id), ##__VA_ARGS__)

#define DEFAULT_TIMEOUT 3

#define QUEUE_TAM 1024
#define TAM 1024
typedef long long ll;

enum isAlive{
    DEAD = 0,
    ALIVE = 1
};
struct worker_data{
    int id;
    int timeout;
    enum isAlive status;
    double avg_cur;
    double std_cur;
    struct queue fila;
    systemContext *ctx;
    function_params params;
};
struct worker{
    struct worker_data worker_data;
    pthread_t thread;
};

void *worker_loop(void* args);
struct worker * init_worker(int id,int timeout,function_params params,systemContext* ctx);
void kill_worker(struct worker* worker);

#endif