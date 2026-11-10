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

// TODO create separate file for the queue/stack functionalities
#include "worker_thread.c"

// TODO do a ifndef, since i use TAM very often
#define TAM 65535
typedef unsigned char u_char;

// TODO do i really need this?
struct args_callback{
    int id_set;
    struct worker_data *worker_array;
};

// Returns 1 if allocation was sucesuful.
// Returns 1 even if the resource was already allocated
char manage_id(
    struct worker_data *worker_array,
    uint32_t* id_set, 
    uint32_t target_id
){
    if(target_id >= 32 || target_id <= 0)
        return 0;
    if(!( ( (*id_set)>>target_id )&1 )){
        struct worker_data t;
        init_worker_data(&t, target_id);
        arrput(worker_array, t);
        *id_set |= 1<<target_id;
    }
    return 1; 
}

void got_packet(
    u_char *args, 
    const struct pcap_pkthdr *header, 
    const u_char *packet
){
    int ipsz;
    int id_set = ((struct args_callback*)args)->id_set;
    struct worker_data *worker_array = ((struct args_callback*)args)->worker_array;
    struct args_callback *cb_args = (struct args_callback*)args;
    struct sockaddr_in sin;

    struct ether_header *eth = (struct ether_header*)packet;
    
    struct ip *ip = packet + sizeof(struct ether_header);
    int ip_header_len = ip->ip_hl * 4;
    
    struct udphdr *udp = (u_char *)ip + ip_header_len;
    int udp_header_len = sizeof(struct udphdr);
    
    u_char *payload = (u_char*)udp + udp_header_len;
    int payload_len = ntohs(udp->uh_ulen) - udp_header_len;

    if(!(ntohs(eth->ether_type) == ETHERTYPE_IP)
        || !(ip->ip_p == IPPROTO_ICMP))
        // || !(icmp->icmp_type == ICMP_ECHO))
        return;
    
    struct in_packet pkt;
    pkt = extract_data((char*)payload);
    int target_id = pkt.mcu_id;
    int x = pkt.val;
    manage_id(worker_array, id_set, target_id);
    enqueue(worker_array[target_id].fila, x);


    // TODO configure so that if a timeout happens, the
    // set_id loses the bit corresponding to the id
}

void *pcap_thread(void *args){
    pcap_t *handle;
    char errbuf[PCAP_ERRBUF_SIZE];
    struct bpf_program fp;
    // TODO change this
    char filter_exp[] = "icmp[icmptype] == icmp-echo";
    bpf_u_int32 net, mask;
    char iface[] = "enp0s3";
    char promiscuity = 1;
    
    struct args_callback cb_args;
    cb_args.worker_array = NULL;
    cb_args.id_set = 0;

    if (pcap_lookupnet(iface, &net, &mask, errbuf) == -1) {
        fprintf(stderr, "Can't get netmask for device %s\n", iface);
        net = 0;
        mask = 0;
    }

    handle = pcap_open_live(iface, BUFSIZ, promiscuity, 1000, errbuf);
    if (handle == NULL) {
        fprintf(stderr, "Couldn't open device %s: %s\n", iface, errbuf);
        return(2);
    }

    pcap_compile(handle, &fp, filter_exp, 0, net);
    if(pcap_setfilter(handle, &fp) != 0){
        pcap_perror(handle, "Error:");
        exit(EXIT_FAILURE);
    }

    pcap_loop(handle, -1, got_packet, (u_char*)&cb_args);
    pcap_close(handle);
    arrfree(cb_args.worker_array);
    close(sd);
}