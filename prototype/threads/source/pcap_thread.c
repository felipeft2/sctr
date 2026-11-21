#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdbool.h>
#include <sys/socket.h>
#include <string.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

#include "pcap_thread.h"
#include "concurrent_queue.h"
#include "worker_thread.h"
#include "dynamic_array.h"
#include "functions.h"
#include "system_context.h"

int scp_impl(int x, int line, const char* file){
    if(x < 0){
        fprintf(stderr, "Error at %s: %d\n", file, line);
        exit(EXIT_FAILURE);
    }
    return x;
}

struct worker* find_id(workers_array *workers, uint32_t target_id){
    struct worker* ptr = hmget(*workers, target_id);
    return ptr;
}

// TODO add error message if full (I think this is fine, but revise it)
// TODO check if status, else bring it back to life (i kinda fixed it but i don't trust it)
bool manage_id(
    workers_array *workers, 
    uint32_t target_id,
    uint32_t timeout,
    systemContext* ctx
) {
    if(hmlen(*workers) >= MAXWORKERS)
        return false;
   
    struct worker* worker = find_id(workers, target_id);
    if(worker == NULL || worker->worker_data.status == DEAD){
        if(worker != NULL)
            free(worker);
        
        function_params params = get_params(ctx, target_id);
        struct worker* temp = init_worker(target_id, timeout, params, ctx);
        hmput(*workers, target_id, temp);

        // TODO idk about this lock, feels wrong
        // TODO should the interface even be this exposed? Maybe i need a ctx create and kill functions
        pthread_mutex_lock(&ctx->slots_lock);
        hmput(ctx->slots, target_id, (workerMetrics){0});
        pthread_mutex_unlock(&ctx->slots_lock);
    }
    return true;
}
bool push_to_worker_queue(workers_array* workers, struct packet_data pkt) {
    int wid = pkt.mcu_id;
    struct worker* worker = find_id(workers, wid);
    if(worker == NULL || worker->worker_data.status == DEAD)
        return false;
    enqueue(&worker->worker_data.fila, pkt);
    return true;
}
bool remove_worker(
    workers_array* workers, 
    systemContext* ctx,
    int target_id
){
    struct worker* worker = find_id(workers, target_id);
    if(worker == NULL || worker->worker_data.status == DEAD)
        return false;

    kill_worker(worker);
    hmdel(*workers, target_id);
    
    // TODO idk about this lock, feels wrong
    pthread_mutex_lock(&ctx->slots_lock);
    hmdel(ctx->slots, target_id);
    pthread_mutex_unlock(&ctx->slots_lock);
    
    return 1;
}

void *pcap_thread(void *args){
    systemContext* ctx = (systemContext*)args;
    workers_array vec = NULL; 
    int sd = scp(socket(AF_INET, SOCK_DGRAM, 0));
    
    int opt = 1;
    setsockopt(sd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in server_addr = (struct sockaddr_in){
        .sin_family = AF_INET,
        .sin_port = htons(LISTEN_PORT),
        .sin_addr.s_addr = INADDR_ANY
    };

    int rc = scp(bind(sd, 
        (struct sockaddr*)&server_addr, 
        sizeof(server_addr))
    );

    char buffer[BUF_SIZE];
    struct sockaddr_in client_addr;
    socklen_t addr_len = sizeof(client_addr);

    for(;;){
        ssize_t n = scp(recvfrom(
            sd, buffer, sizeof(buffer)-1, 0,
            (struct sockaddr*)&client_addr, &addr_len
        ));
        buffer[n] = '\0';
        LOG(-1, "Got packet");
    
        struct packet_data pkt;
        bzero(&pkt, sizeof(struct packet_data));
        if(!parse_packet_data(buffer, n, &pkt))
            continue;
        LOG(-1, "Managed to parse, got %d, %d, %lf", pkt.mcu_id, pkt.ts, pkt.x);
        // TODO change from default params
        if(manage_id(&vec, pkt.mcu_id, -1, ctx) 
            && push_to_worker_queue(&vec, pkt))
            LOG(-1, "Pushed %lf to worker %d", pkt.x, pkt.mcu_id);
        else{ // TODO idk what to put here
        }
    }
    close(sd);
    return NULL;
}