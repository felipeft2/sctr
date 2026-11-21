// #include <SDL2/SDL.h>
// #include <SDL2/SDL_main.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pcap_thread.h"
#include "worker_thread.h"
// #include "microui.h"
// #include "renderer.h"
#include "system_context.h"

/*
int screen_width = 800; 
int screen_height = 600; 

int window_flags = MU_OPT_NOTITLE | MU_OPT_NORESIZE | MU_OPT_NOCLOSE;

static const char button_map[256] = {
  [ SDL_BUTTON_LEFT   & 0xff ] =  MU_MOUSE_LEFT,
  [ SDL_BUTTON_RIGHT  & 0xff ] =  MU_MOUSE_RIGHT,
  [ SDL_BUTTON_MIDDLE & 0xff ] =  MU_MOUSE_MIDDLE,
};

static const char key_map[256] = {
  [ SDLK_LSHIFT       & 0xff ] = MU_KEY_SHIFT,
  [ SDLK_RSHIFT       & 0xff ] = MU_KEY_SHIFT,
  [ SDLK_LCTRL        & 0xff ] = MU_KEY_CTRL,
  [ SDLK_RCTRL        & 0xff ] = MU_KEY_CTRL,
  [ SDLK_LALT         & 0xff ] = MU_KEY_ALT,
  [ SDLK_RALT         & 0xff ] = MU_KEY_ALT,
  [ SDLK_RETURN       & 0xff ] = MU_KEY_RETURN,
  [ SDLK_BACKSPACE    & 0xff ] = MU_KEY_BACKSPACE,
};

static int text_width(mu_Font font, const char *text, int len) {
  if (len == -1) { len = strlen(text); }
  return r_get_text_width(text, len);
}

static int text_height(mu_Font font) {
  return r_get_text_height();
}

static void process_frame(mu_Context* ctx, systemContext* sctx){
    mu_begin(ctx);
    sctr_ui(ctx, sctx);
    mu_end(ctx);
}

mu_Context* initialize(){
    SDL_Init(SDL_INIT_EVERYTHING);
    r_init();

    mu_Context* ctx = malloc(sizeof(mu_Context));
    mu_init(ctx);
    ctx->text_width = text_width;
    ctx->text_height = text_height;

    return ctx;
}
*/

int main(int argc, char* argv[]){
    pthread_t thread_pcap;
    systemContext ctx;

    system_context_init(&ctx);
    
    pthread_create(&thread_pcap, NULL, pcap_thread, (void*)&ctx);
    printf("Created pcap thread");
    pthread_join(thread_pcap, NULL);

    return 0;
}