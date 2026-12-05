#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "dynamic_array.h"
#include "microui.h"
#include "system_context.h"
#include "functions.h"
#include "ui.h"

#define WINDOW_FLAGS (MU_OPT_NOCLOSE)

static const mu_Color COLOR_OK   = {  40, 140,  60, 255 };
static const mu_Color COLOR_WARN = { 200, 150,  30, 255 };
static const mu_Color COLOR_TRIP = { 200,  40,  40, 255 };
static const mu_Color COLOR_IDLE = {  70,  70,  70, 255 };

typedef struct {
    int id;
    workerMetrics m;
} metrics_row;

static int selected_id = -1;

// Copy the slots out under the lock, so drawing never holds it.
static int snapshot(systemContext* ctx, metrics_row* out, int max){
    pthread_mutex_lock(&ctx->slots_lock);
    int n = (int)hmlen(ctx->slots);
    if(n > max) n = max;
    for(int i = 0; i < n; ++i){
        out[i].id = ctx->slots[i].key;
        out[i].m = ctx->slots[i].value;
    }
    pthread_mutex_unlock(&ctx->slots_lock);
    return n;
}

static int cmp_row(const void* a, const void* b){
    const metrics_row *x = a, *y = b;
    return (x->id > y->id) - (x->id < y->id);
}

// A coloured cell with centred text.
static void lamp(mu_Context* ui, const char* label, mu_Color color){
    mu_Rect r = mu_layout_next(ui);
    mu_draw_rect(ui, r, color);
    mu_draw_control_text(ui, label, r, MU_COLOR_TEXT, MU_OPT_ALIGNCENTER);
}

// microui has no progress bar; draw one from two rects and a label.
static void progress(mu_Context* ui, double frac){
    if(frac < 0.0) frac = 0.0;
    if(frac > 1.0) frac = 1.0;
    mu_Rect r = mu_layout_next(ui);
    mu_draw_rect(ui, r, ui->style->colors[MU_COLOR_BASE]);
    mu_Rect fill = r;
    fill.w = (int)(r.w * frac);
    mu_draw_rect(ui, fill, frac >= 1.0 - EPS ? COLOR_TRIP : COLOR_WARN);
    char buf[16];
    snprintf(buf, sizeof(buf), "%3.0f%%", frac * 100.0);
    mu_draw_control_text(ui, buf, r, MU_COLOR_TEXT, MU_OPT_ALIGNCENTER);
}

// A "key: value" row in a two-column layout.
__attribute__((format(printf, 3, 4)))
static void kv(mu_Context* ui, const char* key, const char* fmt, ...){
    char buf[64];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    mu_label(ui, key);
    mu_label(ui, buf);
}

static unsigned long long ld(atomic_uint_fast64_t* v){
    return (unsigned long long)atomic_load(v);
}

static void system_window(mu_Context* ui, systemContext* ctx){
    if(!mu_begin_window_ex(ui, "System", mu_rect(10, 10, 270, 290), WINDOW_FLAGS))
        return;
    long up = (long)(time(NULL) - ctx->start_time);
    mu_layout_row(ui, 2, (int[]){ 130, -1 }, 0);
    kv(ui, "Uptime", "%02ld:%02ld:%02ld", up / 3600, (up / 60) % 60, up % 60);
    kv(ui, "Listen / bcast", "%d / %d", LISTEN_PORT, BROADCAST_PORT);
    kv(ui, "Workers", "%d / %d", atomic_load(&ctx->active_workers), MAXWORKERS);
    kv(ui, "Packets rx", "%llu", ld(&ctx->pkts_rx));
    kv(ui, "Parse errors", "%llu", ld(&ctx->parse_err));
    kv(ui, "Old (dropped)", "%llu", ld(&ctx->pkts_old));
    kv(ui, "Rejected", "%llu", ld(&ctx->pkts_rejected));
    kv(ui, "Queue overwrites", "%llu", ld(&ctx->queue_drops));
    kv(ui, "50 trips", "%llu", ld(&ctx->trips50));
    kv(ui, "51 trips", "%llu", ld(&ctx->trips51));
    mu_end_window(ui);
}

static void workers_window(mu_Context* ui, const metrics_row* rows, int n){
    if(!mu_begin_window_ex(ui, "Workers", mu_rect(290, 10, 500, 380), WINDOW_FLAGS))
        return;
    static const int widths[] = { 50, 60, 55, 110, 40, 40, -1 };
    mu_layout_row(ui, 7, widths, 0);
    const char* headers[] = { "ID", "Avg I", "MAD", "51 acc", "50", "51", "Last ts" };
    for(int i = 0; i < 7; ++i)
        mu_label(ui, headers[i]);

    if(n == 0){
        mu_layout_row(ui, 1, (int[]){ -1 }, 0);
        mu_label(ui, "No MCU has sent data yet.");
    }
    time_t now = time(NULL);
    for(int i = 0; i < n; ++i){
        const metrics_row* r = &rows[i];
        char buf[32];
        mu_push_id(ui, &r->id, sizeof(r->id));
        snprintf(buf, sizeof(buf), "%d", r->id);
        if(mu_button(ui, buf))
            selected_id = r->id;
        snprintf(buf, sizeof(buf), "%.1f", r->m.avg_cur);
        mu_label(ui, buf);
        snprintf(buf, sizeof(buf), "%.2f", r->m.mad_cur);
        mu_label(ui, buf);
        progress(ui, r->m.acc_51);
        lamp(ui, r->m.tripped50 ? "TRIP" : "ok", r->m.tripped50 ? COLOR_TRIP : COLOR_OK);
        lamp(ui, r->m.tripped51 ? "TRIP" : "ok", r->m.tripped51 ? COLOR_TRIP : COLOR_OK);
        if(r->m.alive)
            snprintf(buf, sizeof(buf), "%" PRId64 " (%lds)", r->m.last_ts, (long)(now - r->m.last_seen));
        else
            snprintf(buf, sizeof(buf), "%" PRId64 " idle", r->m.last_ts);
        if(r->m.alive)
            mu_label(ui, buf);
        else
            lamp(ui, buf, COLOR_IDLE);
        mu_pop_id(ui);
    }
    mu_end_window(ui);
}

static void details_window(mu_Context* ui, systemContext* ctx, const metrics_row* rows, int n){
    if(!mu_begin_window_ex(ui, "Details", mu_rect(10, 310, 270, 280), WINDOW_FLAGS))
        return;
    const metrics_row* r = NULL;
    for(int i = 0; i < n; ++i)
        if(rows[i].id == selected_id) r = &rows[i];

    mu_layout_row(ui, 2, (int[]){ 130, -1 }, 0);
    if(r == NULL){
        mu_label(ui, "Select a worker ID");
        mu_label(ui, "");
        mu_end_window(ui);
        return;
    }
    function_params p = get_params(ctx, r->id);
    kv(ui, "MCU", "%d (%s)", r->id, r->m.alive ? "running" : "idle");
    kv(ui, "Packets", "%llu", (unsigned long long)r->m.packets);
    kv(ui, "50 pickup", "%.2f A", p.params50.pickup_current);
    kv(ui, "51 pickup", "%.2f A", p.params51.pickup_current);
    kv(ui, "51 TMS", "%.3f", p.params51.tmsetting);
    kv(ui, "51 k / alpha", "%.3f / %.3f", p.params51.k, p.params51.alpha);
    kv(ui, "51 k_reset", "%.2f", p.params51.k_reset);
    if(r->m.ts_trip50) kv(ui, "Last 50 trip ts", "%" PRId64, r->m.ts_trip50);
    else               kv(ui, "Last 50 trip ts", "-");
    if(r->m.ts_trip51) kv(ui, "Last 51 trip ts", "%" PRId64, r->m.ts_trip51);
    else               kv(ui, "Last 51 trip ts", "-");
    mu_end_window(ui);
}

void sctr_ui(mu_Context* ui, systemContext* ctx){
    static metrics_row rows[MAXWORKERS];
    int n = snapshot(ctx, rows, MAXWORKERS);
    qsort(rows, (size_t)n, sizeof(rows[0]), cmp_row);

    system_window(ui, ctx);
    workers_window(ui, rows, n);
    details_window(ui, ctx, rows, n);
}
