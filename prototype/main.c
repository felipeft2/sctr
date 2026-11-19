#include <SDL2/SDL.h>
#include <SDL2/SDL_main.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#include "pcap_thread.c"
#include "worker_thread.c"
#include "microui.h"
#include "renderer.h"
#include "system_context.c"

void idk_window(mu_Context *ctx){
    int screen_width = 800; 
    int screen_height = 600; 

    int flags = MU_OPT_NOTITLE | MU_OPT_NORESIZE | MU_OPT_NOCLOSE;

    if (mu_begin_window_ex(ctx, "MainWindow", mu_rect(0, 0, screen_width, screen_height), flags)) {
        mu_layout_row(ctx, 2, (int[]) { 100, -1 }, 0);
        
        mu_label(ctx, "Nome:");
        static char nome_buf[64];
        mu_textbox(ctx, nome_buf, sizeof(nome_buf));
        
        mu_label(ctx, "E-mail:");
        static char email_buf[64];
        mu_textbox(ctx, email_buf, sizeof(email_buf));

        mu_layout_row(ctx, 1, (int[]) { -1 }, 0);
        if (mu_button(ctx, "Salvar Cadastro")) {

        }

        mu_end_window(ctx);
    }
}

systemContext ctx;

int main(){
    pthread_t thread_pcap;

    system_context_init(&ctx);
    pthread_create(&thread_pcap, NULL, pcap_thread, (void*)&ctx);
    printf("Created pcap thread");
    pthread_detach(thread_pcap);

    return 0;
}