#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>

#include "pcap_thread.c"
#include "worker_thread.c"

int main(){
    pthread_t thread_pcap;
    // TODO share buffer with worker thread
    pthread_create(&thread_pcap, NULL, pcap_thread, NULL);
    printf("Created pcap thread");
    pthread_join(thread_pcap, NULL);

    return 0;
}