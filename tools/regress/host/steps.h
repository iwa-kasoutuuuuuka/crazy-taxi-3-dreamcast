/* steps.h - only with fps=: input by time, and what every game step did. The calls are taken over with ld --wrap, src/ knows nothing of it. Included by host.c */
#include "padq.h"
#include "drive.h"
#include "drive_replay.h"
#include "crazyx_ref.h"
#include "ui.h"
#include "traffic_ref.h"
#include "audio.h"
#ifdef AGAIN
#include "again.h"
#define SAY_STEP ag_step
#define FIRST_STEP() ag_first()
#else
#define SAY_STEP gsteps
#define FIRST_STEP() ((void)0)
#endif
static struct { int from; cont_state_t s; } in_l[16384]; static int nin; static PadQ in_q; static cont_state_t in_s; static uint32_t in_taps; static double in_asked = -1; static int in_steps;
static void in_read(const char *fn) {
    FILE *f = fopen(fn, "r"); char b[128]; int t, x, l, r;
    if(!f) { fprintf(stdout, "no %s\n", fn); exit(2); }
    for(char q[256]; nin < 16384 && fgets(q, sizeof q, f); ) if(sscanf(q, "%d %127s %d %d %d", &t, b, &x, &l, &r) == 5) { in_l[nin].from = t; in_l[nin++].s = (cont_state_t){ btn(b), l, r, x, 0 }; }
    fclose(f);
}
/* the answers of the controller until now: number in_v = the 1/60 s since the first step. Without a pause that is the number of the step it is meant for */
static void in_poll(void) {
    static int at;
    if(!nin || !in_v) return;
    for(int m = (int)floor((clk - in_t) * 60 + .5); m > 0; m--) {
        cont_state_t s = { 0 }; in_t += 1 / 60.0; in_v++;
        while(at < nin && in_l[at].from <= in_v) at++;
        if(at) s = in_l[at - 1].s;
        in_taps |= s.buttons & ~in_s.buttons; in_s = s; padq_put(&in_q, &s);
    }
}
/* stepinput=: the state for step n (from 1) of the drive, no matter what time it is */
static cont_state_t in_step(int n) { static int at; while(at && in_l[at - 1].from > n) at--; while(at < nin && in_l[at].from <= n) at++; return at ? in_l[at - 1].s : (cont_state_t){ 0 }; }
static cont_state_t *in_now(void) { static cont_state_t s; if(in_steps) { s = in_step(gsteps + 1); return &s; } if(!in_v && !strcmp(start, "---")) { in_v = 1; in_t = clk; } in_poll(); s = in_s; return &s; }
int host_pads_take(cont_state_t *d, int n) {
#ifdef AGAIN
    if(ag_on) { for(int i = 0; i < n; i++) d[i] = ag_at(ag_step + 1 + i); return n; } if(ag_round) return 0;
#endif
    if(in_steps) { for(int i = 0; i < n; i++) d[i] = in_step(gsteps + 1 + i); return n; } in_poll(); return nin && fps_n > 0 ? padq_take(&in_q, d, n) : 0; }
void host_pads_drop(void) { in_poll(); padq_drop(&in_q); }
uint32_t host_pads_taps(void) { uint32_t t = in_taps; in_poll(); t |= in_taps; in_taps = 0; if(clk - in_asked > .25) t = 0; in_asked = clk; return t; }

static void say(const char *f, ...) { va_list a; if(fps_n <= 0 || !gsteps) return; va_start(a, f); fprintf(f_ev, "%d ", SAY_STEP); vfprintf(f_ev, f, a); fputc('\n', f_ev); va_end(a); }
uint64_t host_rnd(void) { return (uint64_t)rnd_us * 1000; }
void host_snd(const char *w, unsigned id) { say("SOUND %s %x", w, id); }
void host_music(int n) { static int was = -99; if(n != was) say("MUSIC %d", was = n); }
void host_voices(struct aud_bank **p, struct aud_bank **d) { static int b[2]; *p = fps_n > 0 ? (void *)&b[0] : NULL; *d = fps_n > 0 ? (void *)&b[1] : NULL; }
/* every line lasts 1.5 s */
#ifdef AGAIN
#define LINE_S (1.5 - .5 / 60)                          /* between two steps: rounding must not decide */
#else
#define LINE_S 1.5
#endif
static double until[64]; static int nplay;
int aud_vox_load(aud_bank *b, uint32_t id) { (void)b; (void)id; if(fps_n > 0) rest(.05); return 0; }
int aud_vox_kept(const aud_bank *b, uint32_t id) { (void)b; return fps_n > 0 && id >= 0x1010000 && id <= 0x103ffff; }
int aud_play(aud_bank *b, uint32_t id, int v, int p, int q, int f) { (void)b; (void)v; (void)p; (void)q; (void)f; if(fps_n <= 0) return 0; say("VOICE %x", id); nplay++; until[nplay & 63] = clk + LINE_S; return nplay; }
int aud_playing(int h) { return h > 0 && h > nplay - 64 && until[h & 63] > clk; }
void aud_stop(int h) { if(h > 0 && h > nplay - 64) until[h & 63] = 0; }

int __real_drive_step(int, int, int, int, int, int); void __real_hud_step(const hud_state_t *); void __real_drive_replay_step(const RpyCar *, int); int __real_menu_step(menu_t *, uint32_t);
static uint32_t traffic_sum(void) { const Traffic *t = drive_cars(); uint32_t h = 2166136261u; if(t) for(int k = 0; k < t->count; k++) { const uint8_t *q = (const uint8_t *)&t->car[t->order[k]].pos; for(int i = 0; i < 12; i++) h = (h ^ q[i]) * 16777619u; } return h; }
static void one(void) {
    static double t0; float p[3], r[3][3];
    if(!f_step) { char b[600]; snprintf(b, sizeof b, "%s/steps.txt", out); f_step = fopen(b, "w"); snprintf(b, sizeof b, "%s/events.txt", out); f_ev = fopen(b, "w"); t0 = clk; }
    if(!gsteps++) { in_v = 1; in_t = clk; }
#ifdef AGAIN
    ag_step++;
#endif
    drive_pose(p, r); (void)t0;
    fprintf(f_step, "%d %.4f %.4f %.4f %.3f %d %d %08x", SAY_STEP, p[0], p[1], p[2], drive_kmh(), drive_state(), drive_gear(), traffic_sum());
}
static int bot_jump(void), bot_set(const char *);
static void bot_city(Game *, const GameIn *, const GameOut *), bot_stage(CxGame *, const GameIn *, const GameOut *, const CxOut *);
int __wrap_drive_step(int s, int a, int b, int d, int r, int h) { n_moved++; FIRST_STEP(); int j = bot_jump(), e = j | __real_drive_step(s, a, b, d, r, h); if(fps_n > 0) { one(); fprintf(f_step, " %d %d %d %d%d%d\n", s, a, b, !!d, !!r, !!h); } return e; }
void __wrap_drive_replay_step(const RpyCar *q, int cut) { n_moved++; FIRST_STEP(); __real_drive_replay_step(q, cut); if(fps_n > 0) { one(); fprintf(f_step, " %d\n", cut); } }
void __wrap_hud_step(const hud_state_t *s) {
    static char was[400]; char b[400];
    __real_hud_step(s);
#ifdef AGAIN
    static int r; if(r != ag_round) { r = ag_round; *was = 0; }
#endif
    snprintf(b, sizeof b, "HUD time %d fare %d tip %d x%d rate %d msg %d warn %d gear %d key %d dest %d:%d chosen %d arrow %d cust %d near %d class %d", s->time / 60, s->fare_on, s->tip, s->combo, s->rating, s->msg, s->warn, s->gear, s->dest_key, s->ndest, s->dest[0], s->chosen, s->arrow_on, s->cust_on, s->cust_near, s->cls);
    if(s->cust_near && fps_n > 0) say("CUST %.1f %.1f", s->cust_x, s->cust_y);
    if(strcmp(b, was)) say("%s", strcpy(was, b));
}
static menu_t *menu_now; static int step_n; int host_see;
int __wrap_menu_step(menu_t *m, uint32_t p) {
    int e = __real_menu_step(m, p); if(p && fps_n > 0) fprintf(stdout, "MENUKEY %x\n", p); menu_now = m;
    if(host_see) { static int was[7]; int now[7] = { m->screen, m->cursor, m->driver, m->ride, m->minutes, m->another_day, m->wait }; if(memcmp(was, now, sizeof now)) { memcpy(was, now, sizeof now); printf("AT screen %d row %d driver %d ride %d minutes %d day %d wait %d at %d\n", m->screen, m->cursor, m->driver, m->ride, m->minutes, m->another_day, m->wait, step_n); } step_n++; }
    return e; }
static void heard(const char *s) { if(!strncmp(s, "GAME", 4) || !strncmp(s, "STAGE", 5)) say("%.*s", (int)strcspn(s, "\n"), s); }
#include "driver_ref.h"
void __real_drStep(DrMan *, PgWorld *, int, int, const float[3]);
void __wrap_drStep(DrMan *d, PgWorld *w, int s, int g, const float e[3]) { static uint32_t was = 1; __real_drStep(d, w, s, g, e);
#ifdef AGAIN
    if(ag_step <= 1) was = 1;
#endif
    if(d->p_motion != was) say("DRIVER %x", was = d->p_motion); }
#include "window.h"
void __real_pause_init(pause_t *, int, int, int);
void __wrap_pause_init(pause_t *p, int a, int b, int c) { __real_pause_init(p, a, b, c); say("PAUSE"); }

/* ---- the way to the end without driving there (clear=, earn=), and what the menus let one reach */
#include "progress.h"
int host_clear = -1, host_earn = -1, host_timeup = -1;
void __real_cx_step2(CxGame *, const GameIn *, const CxCar *, GameOut *, CxOut *); void __real_game_step(Game *, const GameIn *, GameOut *);
void __wrap_cx_step2(CxGame *g, const GameIn *in, const CxCar *c, GameOut *o, CxOut *x) {
#ifdef AGAIN
    if(host_cxtime >= 0 && g->state == CX_RUN) { g->time = host_cxtime; host_cxtime = -1; }
#endif
    if(host_clear >= 0 && g->state == CX_RUN) { g->state = CX_CLEAR; g->frames = 0; g->drive = 0; if(g->s->kind == CXK_TIME) g->elapsed = host_clear; else { g->value = host_clear; if(g->ob) g->ob->value = host_clear; } host_clear = -1; }
    __real_cx_step2(g, in, c, o, x); bot_stage(g, in, o, x);
}
void __wrap_game_step(Game *g, const GameIn *in, GameOut *o) {
    extern int host_left; if(host_left >= 0) { g->time = host_left * 60; host_left = -1; }
    if(host_timeup >= 0 && g->phase == 1) { g->total = host_timeup; host_timeup = -1; g->time = 1; g->time_add = 0; g->clock_mode = 1; }
    __real_game_step(g, in, o); bot_city(g, in, o);
    if(host_earn >= 0 && g->phase == 1) { g->total = host_earn; host_earn = -1; g->result = 1; o->total = g->total; o->rank = game_rank(g->total); o->phase = GP_RESULT; }
}
#include "mapgo.h"
#ifdef AGAIN
static int row_go(int to, uint32_t *b) { if(!menu_now) return 0; if(menu_now->cursor == to) return 1; *b = menu_now->cursor < to ? CONT_DPAD_DOWN : CONT_DPAD_UP; return 0; }
#endif
static void say_state(const char *s) {
    printf("STATE %s: level %d cleared %x open %x reach %x day %d drivers %d rides %d map %d state %d dirty %d\n", s, prog_level(), prog_cleared_stages(), prog_open_stages(),
        menu_now && menu_now->screen == MENU_STAGES ? map_reach(menu_now->cursor, menu_now->open) & 0x1ffffff : 0, prog_unlock_day(), prog_unlock_drivers(), prog_free_rides(), prog_dest_map(), prog_state(), prog_dirty());
}

#include "botgo.h"
