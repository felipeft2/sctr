#include <stdio.h>
#include <stdlib.h>
#include <pcap.h>
#include <string.h>
#include <arpa/inet.h>
#include <netinet/ip.h>
#include <netinet/ip_icmp.h>
#include <net/ethernet.h>
#include <sys/socket.h>

#define TAM 65535
#define u_short unsigned short

struct args_callback{
    char* buffer;
    int sd;
};

u_short chksum(u_short *b, int sz){
    int acc = 0;
    b = (uint16_t*)b;
    u_short ans = 0;
    for(int i = 0; i<sz/2; ++i)
        acc += b[i];
    if(sz&1)
        acc += ((uint8_t*)b)[sz-1];
    acc = (acc >> 16) + (acc&0xffff);
    acc += (acc >> 16);
    return ~acc;
}

void spoof_from_ip(
        char* buffer, struct ip* sniff_ip,
        struct sockaddr_in *sin, int* ipsz){
    struct ip *ip;
    struct icmp *icmp;

    ip = (struct ip*) buffer;
    icmp = (struct icmp*)(buffer + sizeof(struct ip));

    int ip_header_len = sniff_ip->ip_hl * 4;
    int icmp_payload_len = ntohs(sniff_ip->ip_len) - ip_header_len - 8;
    struct icmp *sniff_icmp = (struct icmp *)((u_char *)sniff_ip + ip_header_len);

    ip->ip_v = 4;
    ip->ip_hl = 5;
    ip->ip_tos = 0;
    ip->ip_len = *ipsz = htons(sizeof(struct ip) + 8 + icmp_payload_len);
    ip->ip_id = htons(12345);
    ip->ip_off = 0;
    ip->ip_ttl = 64;
    ip->ip_p = IPPROTO_ICMP;
    ip->ip_src.s_addr = sniff_ip->ip_dst.s_addr;
    ip->ip_dst.s_addr = sniff_ip->ip_src.s_addr;

    icmp->icmp_type = ICMP_ECHOREPLY; // Type 0
    icmp->icmp_code = 0;
    icmp->icmp_hun.ih_idseq.icd_id = sniff_icmp->icmp_hun.ih_idseq.icd_id;
    icmp->icmp_hun.ih_idseq.icd_seq = sniff_icmp->icmp_hun.ih_idseq.icd_seq;

    u_char *sniffed_data = (u_char *)sniff_icmp + 8;
    u_char *spoofed_data = (u_char *)icmp + 8;
    if (icmp_payload_len > 0)
        memcpy(spoofed_data, sniffed_data, icmp_payload_len);

    icmp->icmp_cksum = 0;
    icmp->icmp_cksum = chksum(
        (u_short*)icmp, 
        8+icmp_payload_len
    );

    sin->sin_family = AF_INET;
    sin->sin_addr.s_addr = ip->ip_dst.s_addr;
}

void got_packet(u_char *args, const struct pcap_pkthdr * header,
                const u_char *packet)
{
    int ipsz;
    struct args_callback *cb_args = (struct args_callback*)args;
    char* buffer = cb_args->buffer;
    int sd = cb_args->sd;
    struct sockaddr_in sin;

    struct ether_header *eth = (struct ether_header*)packet;
    struct ip *ip = (struct ip *)(packet + sizeof(struct ether_header));
    int ip_header_len = ip->ip_hl * 4;
    struct icmp *icmp = (struct icmp *)((u_char *)ip + ip_header_len);
    if(!(ntohs(eth->ether_type) == ETHERTYPE_IP)
        || !(ip->ip_p == IPPROTO_ICMP)
        || !(icmp->icmp_type == ICMP_ECHO))
        return;

    char src_ip[INET_ADDRSTRLEN];
    char dst_ip[INET_ADDRSTRLEN];
    strcpy(src_ip, inet_ntoa(ip->ip_src));
    strcpy(dst_ip, inet_ntoa(ip->ip_dst));
    printf("\nCaptured ICMP Echo Request from %s to %s\n", src_ip, dst_ip);
    
    memset(buffer, 0, TAM*sizeof(char)); // is this necessary?
    spoof_from_ip(buffer, ip, &sin, &ipsz);
    ssize_t res = sendto(
        sd, buffer, ntohs(ipsz), 0,
        (struct sockaddr*)&sin, sizeof(sin)
    );
    if(res < 0){
        perror("sendto() error");
        exit(-1);
    }
    printf("Spoofed ICMP Echo Request sent: %s -> %s\n", src_ip, dst_ip);
}

int main(){
    pcap_t *handle;
    char errbuf[PCAP_ERRBUF_SIZE];
    struct bpf_program fp;
    char filter_exp[] = "icmp[icmptype] == icmp-echo";
    bpf_u_int32 net;
    bpf_u_int32 mask;
    char iface[] = "br-73bb4b94e6ea"; // "br-73bb4b94e6ea""enp0s3";
    char promiscuity = 1;

    int sd = socket(AF_INET, SOCK_RAW, IPPROTO_RAW);
    if (sd < 0) {
        perror("Socket creation failed");
        exit(-1);
    }

    char buffer[TAM];
    struct args_callback cb_args = {
        .buffer = buffer,
        .sd = sd
    };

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
    // close(sd); fails for some reason, so it's fine to comment cuz os handles
    
    return 0;
}