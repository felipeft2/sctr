#ifndef PCAP_THREAD
#define PCAP_THREAD

#include <stdio.h>
#include <stdlib.h>
#include <pcap.h>
#include <string.h>
#include <arpa/inet.h>
#include <netinet/ip.h>
#include <netinet/ip_icmp.h>
#include <net/ethernet.h>
#include <netinet/udp.h>
#include <sys/socket.h>
#include <pthread.h>
#include <semaphore.h>
#include "packets.c"

#include "concurrent_queue.c"
#include "worker_thread.c"
#include "dynamic_array.h"

#define LOG(id, fmt, ...) \
    fprintf(stderr, "[worker %d] " fmt "\n", (id), ##__VA_ARGS__)

// TODO do a ifndef, since i use TAM very often
#define TAM 65535
#define MAXWORKERS 128
typedef unsigned char u_char;

void start_callback(struct worker *workers, int count){
    memset(workers, -1, count * sizeof(struct worker));
}
void destroy_callback(struct workers* cb){
    return;
}

// Returns 1 if allocation was sucesuful.
// Returns 1 even if the resource was already allocated
// char manage_id(
//     struct worker_data *worker_array,
//     uint32_t* id_set, 
//     uint32_t target_id
// ){
//     if(target_id >= 32 || target_id <= 0)
//         return 0;
//     if(!( ( (*id_set)>>target_id )&1 )){
//         struct worker_data t;
//         init_worker_data(&t, target_id);
//         arrput(worker_array, t);
//         *id_set |= 1<<target_id;
//     }
//     return 1; 
// }

struct worker* find_id(struct worker *workers, uint32_t target_id){
    int empty = MAXWORKERS;
    for(int i = 0; i<MAXWORKERS; ++i){
        int wid = workers[i].worker_data.id;
        if(wid == target_id){
            return &workers[i];
        }
        if(wid == -1)
            empty = empty < i ? empty : i;
    }
    return empty == MAXWORKERS ? NULL : &workers[empty];
}

// TODO add error message if full
void manage_id(struct worker *workers, uint32_t target_id) {
    struct worker* worker = find_id(workers, target_id);
    if(worker == NULL)
        return;
    init_worker(worker, target_id, -1);
    return;
}
char push_to_worker_queue(struct worker *workers, int wid, int x) {
    struct worker* worker = find_id(workers, wid);
    if(worker == NULL || worker->worker_data.id == -1)
        return;
    enqueue(&worker->worker_data.fila, x);
}
char remove_worker(
    struct worker *workers, 
    int target_id
){
    struct worker* worker = find_id(workers, target_id);
    if(worker == NULL || worker->worker_data.id == -1)
        return;
    kill_worker(&worker);
    memset(worker, -1, sizeof(struct worker));
    return 1;
}

void got_packet(
    u_char *args, 
    const struct pcap_pkthdr *header, 
    const u_char *packet
){
    struct worker *cb_args = args;

    struct ether_header *eth = (struct ether_header*)packet;
    
    struct ip *ip = packet + sizeof(struct ether_header);
    int ip_header_len = ip->ip_hl * 4;
    
    struct udphdr *udp = (u_char *)ip + ip_header_len;
    int udp_header_len = sizeof(struct udphdr);
    // TODO remove this after testing
    if (ntohs(udp->uh_dport) != 5005)
        return;
    
    u_char *payload = (u_char*)udp + udp_header_len;
    int payload_len = ntohs(udp->uh_ulen) - udp_header_len;

    if(!(ntohs(eth->ether_type) == ETHERTYPE_IP)
        || !(ip->ip_p == IPPROTO_UDP)
        || !(ntohs(udp->uh_dport) == 5005))
        // || !(icmp->icmp_type == ICMP_ECHO))
        return;
    
    struct in_packet pkt;
    pkt = extract_data((char*)payload);
    int target_id = pkt.mcu_id;
    int x = pkt.val;
    
    LOG(-1, "Got %d from %d", x, target_id);

    manage_id(cb_args, target_id);
    push_to_worker_queue(cb_args, target_id, x);
    LOG(-1, "Pushed %d to worker %d", x, target_id);

    // TODO configure so that if a timeout happens, the
    // set_id loses the bit corresponding to the id
}

void *pcap_thread(void *args){
    pcap_t *handle;
    char errbuf[PCAP_ERRBUF_SIZE];
    struct bpf_program fp;
    // TODO change this
    char filter_exp[] = "";
    bpf_u_int32 net, mask;
    char iface[] = "lo";
    char promiscuity = 1;
    
    struct worker cb_args[MAXWORKERS];
    start_callback(&cb_args, MAXWORKERS);

    if (pcap_lookupnet(iface, &net, &mask, errbuf) == -1) {
        fprintf(stderr, "Can't get netmask for device %s\n", iface);
        net = 0;
        mask = 0;
    }

    handle = pcap_open_live(iface, BUFSIZ, promiscuity, 1000, errbuf);
    if (handle == NULL) {
        fprintf(stderr, "Couldn't open device %s: %s\n", iface, errbuf);
        exit(EXIT_FAILURE);
    }

    pcap_compile(handle, &fp, filter_exp, 0, net);
    if(pcap_setfilter(handle, &fp) != 0){
        pcap_perror(handle, "Error:");
        exit(EXIT_FAILURE);
    }

    pcap_loop(handle, -1, got_packet, (u_char*)&cb_args);
    pcap_close(handle);

    destroy_callback(&cb_args);
}

#endif