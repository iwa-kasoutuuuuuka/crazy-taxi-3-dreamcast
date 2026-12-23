/* voice.c - see voice.h. Addresses are those of default.xbe */
#include <math.h>
#include <string.h>
#include "voice.h"
#include "carsound.h"

#define LATE_QUEUE 120                  /* frames a line may wait for the disc before it is left out */
#define LATE_STREET 45
enum { F_QUEUE, F_INFO, F_STREET };
static const float SEAT_X[6] = { 0, 2.71f, -2.71f, .1f, 2.294f, -2.294f };     /* 1D24C8: where in the car a voice comes from */

const char *const vo_driver_file[12] = { "drv_angel.vox", "drv_bixbite.vox", "drv_venus.vox", "drv_zax.vox", "drv_slash.vox", "drv_iceman.vox", "drv_cinnamon.vox",
    "drv_hotd.vox", "drv_axel.vox", "drv_bdjoe.vox", "drv_gena.vox", "drv_gus.vox" };

void vo_init(Voice *v, aud_bank *speech, aud_bank *driver) { int i; memset(v, 0, sizeof *v); v->speech = speech; v->driver = driver; for (i = 0; i < 3; i++) v->rot[i][i] = 1; }

static int busy(const Voice *v, int who) { unsigned i; for (i = 0; i < sizeof v->on / sizeof *v->on; i++) if (v->on[i].h && v->on[i].who & who && aud_playing(v->on[i].h)) return 1; return 0; }
static int queued(const Voice *v, int op, int op2) { int i; for (i = 0; i < v->nq; i++) if (v->q[i].op == op || v->q[i].op == op2) return 1; return 0; }
int vo_driver_busy(const Voice *v) { return busy(v, VO_WHO_DRIVER) || queued(v, PG_EV_DRIVER, PG_EV_DRIVER); }
int vo_pass_busy(const Voice *v) { return busy(v, VO_WHO_PASS) || queued(v, PG_EV_PASS, PG_EV_PASS3D); }

void vo_stop(Voice *v, int who) {       /* 82360 */
    unsigned i;
    for (i = 0; i < sizeof v->on / sizeof *v->on; i++) if (v->on[i].h && v->on[i].who & who) { aud_stop(v->on[i].h); v->on[i].h = 0; }
    if (who & (VO_WHO_DRIVER | VO_WHO_PASS)) { v->nq = 0; v->gap = 0; }
    if (who & VO_WHO_INFO) v->info.id = 0;
    if (who & VO_WHO_STREET) v->street.id = 0;
}

static void item(VoItem *q, int op, int seat, uint32_t id, const float *at) { q->op = (uint8_t)op; q->seat = (uint8_t)(seat < 6 ? seat : 0); q->n = 1; q->age = 0; q->id = id; q->at = at; if (at) memcpy(q->pos, at, 12); }
static int mark(int op) { return op == PG_EV_WAIT || op == PG_EV_STOP || op == PG_EV_DRIVER; }
static int together(const PgWorld *w, int i) {        /* customers between two marks: the original starts them with one command (82870) and lowers all of them */
    int n = 0;
    while (i > 0 && !mark(w->ev[i - 1].op)) i--;
    for (; i < w->nev && !mark(w->ev[i].op); i++) n += w->ev[i].op == PG_EV_PASS || w->ev[i].op == PG_EV_PASS3D;
    return n < 1 ? 1 : n > 6 ? 6 : n;
}
void vo_events(Voice *v, const PgWorld *w) {
    int i;
    for (i = 0; i < w->nev; i++) {
        const PgEvent *e = &w->ev[i];
        switch (e->op) {
        case PG_EV_STOP: vo_stop(v, (int)e->id & 7); break;
        case PG_EV_WAIT: case PG_EV_DELAY: case PG_EV_DRIVER: case PG_EV_PASS: case PG_EV_PASS3D:
            if (v->nq >= VO_QUEUE) { v->st_full++; break; }
            if (!v->nq) v->gap = 0;
            item(&v->q[v->nq], e->op, e->seat, e->id, e->at); v->q[v->nq++].n = (uint8_t)together(w, i); break;
        case PG_EV_WORLD: if (!v->street.id) item(&v->street, e->op, 0, e->id, e->at); break;        /* 82480: only if there is room now */
        }
    }
}
int vo_game(Voice *v, uint32_t id) { if (id >> 24 != 1) return 0; item(&v->info, PG_EV_DRIVER, 0, id, NULL); return 1; }     /* 82330: the newest one counts */
void vo_street(Voice *v, uint32_t id, const float pos[3]) { if (v->street.id) return; item(&v->street, PG_EV_WORLD, 0, id, pos); v->street.at = v->street.pos; }     /* 82480 */

/* 1 = playing, 0 = not in sound RAM */
static int start(Voice *v, aud_bank *b, const VoItem *q, int who) {
    unsigned i; int vol = 255, pan = 128, base = 255, h; VoPlay *p = NULL;
    for (i = 0; i < sizeof v->on / sizeof *v->on && !p; i++) if (!v->on[i].h || !aud_playing(v->on[i].h)) p = &v->on[i];
    if (!p) return 0;
    /* levels of the original for the voice setting 8 of 8; aud_voices scales them. 827B0 driver, 82AB9 customers, 824DA street, announcer: a sound without a position */
    if (who == VO_WHO_PASS) base = (275 - 20 * q->n) * 5 / 4;
    else if (who == VO_WHO_STREET) base = (v->aboard ? 150 : 255) * 7 / 8;
    else if (who == VO_WHO_INFO) base = CARSOUND_2D;
    else if (who == VO_WHO_NOISE) base = v->level;
    if (q->at) carsound_3d(q->pos, v->car, v->rot, &vol, &pan);
    else if (q->op == PG_EV_PASS) { float x = SEAT_X[q->seat & 7], r = fabsf(x) > 1 ? fabsf(x) : 1; pan = 128 - (int)(40 * x / r); }
    if ((h = aud_play(b, q->id, vol * base / 255, pan, 256, 0)) <= 0) return 0;
    p->h = h; p->who = (uint8_t)who; p->seat = q->seat & 7; p->at = q->at == q->pos ? p->pos : q->at; memcpy(p->pos, q->pos, 12); p->vol = base; v->st_played++; return 1;
}
static void ask(Voice *v, aud_bank *b, uint32_t id, int who) { if (v->job || !b) return; v->job_bank = b; v->job_id = id; v->job_for = who; __sync_synchronize(); v->job = 1; }
int  vo_wants(const Voice *v) { return v->job == 1; }
void vo_io(Voice *v) { int r; if (v->job != 1) return; __sync_synchronize(); r = aud_vox_load(v->job_bank, v->job_id); __sync_synchronize(); v->job = r ? 3 : 2; }
static void pop(Voice *v) { v->nq--; memmove(v->q, v->q + 1, (size_t)v->nq * sizeof *v->q); }

static int speaking(const Voice *v) { unsigned i; int n = 0; for (i = 0; i < sizeof v->on / sizeof *v->on; i++) n += v->on[i].h && !(v->on[i].who & VO_WHO_NOISE) && aud_playing(v->on[i].h); return n; }
/* the original has 8 channels for these (0x825E0). Here they share the three places of the lines and always come last */
void vo_noise(Voice *v, uint32_t id, const float *pos, int level) {
    VoItem q; aud_bank *b = v->speech;
    if (!b || v->nq || v->info.id || v->street.id || v->job || speaking(v) > 1 || !aud_vox_kept(b, id)) return;
    if (busy(v, VO_WHO_NOISE)) { if (id >= 0x1020005) return; vo_stop(v, VO_WHO_NOISE); }      /* a car going by is nearer than a horn */
    item(&q, PG_EV_WORLD, 0, id, pos); v->level = level; if (!aud_vox_load(b, id)) start(v, b, &q, VO_WHO_NOISE);
}

/* 0 = wait, 1 = begun, -1 = left out */
static int serve(Voice *v, VoItem *q, int who, int f, int late, int steps) {
    aud_bank *b = q->id >> 24 == 2 ? v->driver : v->speech;
    if (!b) return -1;
    if (start(v, b, q, who)) return 1;
    if (aud_vox_kept(b, q->id)) {       /* in main RAM: neither waits for the disc nor keeps it busy */
        if (!aud_vox_load(b, q->id) && start(v, b, q, who)) return 1;
        if ((q->age = (uint16_t)(q->age + steps)) > late) { v->st_late++; return -1; }
        return 0;
    }
    if (v->job == 3 && v->job_for == f && v->job_id == q->id) { v->job = 0; v->st_missing++; if (f != F_QUEUE) return -1; q->age = (uint16_t)(q->age + 20); }     /* no free place or not in the file: a few more tries */
    if ((q->age = (uint16_t)(q->age + steps)) > late) { v->st_late++; return -1; }
    ask(v, b, q->id, f); return 0;
}
void vo_frame(Voice *v, int steps, const float car[3], const float rot[3][3], int aboard) {
    unsigned i; int k, r;
    memcpy(v->car, car, 12); memcpy(v->rot, rot, 36); v->aboard = aboard;
    if (v->job == 2) v->job = 0;
    for (i = 0; i < sizeof v->on / sizeof *v->on; i++) {
        VoPlay *p = &v->on[i]; if (!p->h) continue; if (!aud_playing(p->h)) { p->h = 0; continue; }
        if (p->at) {
            float d = 0; int vol, pan; for (k = 0; k < 3; k++) d += (p->at[k] - p->pos[k]) * (p->at[k] - p->pos[k]);
            if (d < 900.f) memcpy(p->pos, p->at, 12); else p->at = p->pos;      /* the place now belongs to somebody else */
            carsound_3d(p->pos, v->car, v->rot, &vol, &pan); aud_volume(p->h, vol * p->vol / 255); aud_pan(p->h, pan);
        }
    }
    if ((v->nq || v->info.id || v->street.id) && speaking(v) > 1) vo_stop(v, VO_WHO_NOISE);
    if (v->info.id && serve(v, &v->info, VO_WHO_INFO, F_INFO, 180, steps)) v->info.id = 0;        /* before the queue, which would keep the disc busy: 0x1010066 (time is running out) came too late */
    v->gap += steps;
    while (v->nq) {                     /* 82870, 8AB30: one list, in order */
        VoItem *q = &v->q[0]; int who = q->op == PG_EV_DRIVER ? VO_WHO_DRIVER : VO_WHO_PASS;
        if (q->op == PG_EV_WAIT) { if (busy(v, VO_WHO_DRIVER | VO_WHO_PASS)) break; v->gap = 0; pop(v); continue; }
        if (q->op == PG_EV_DELAY) { if (v->gap < (int)q->id) break; v->gap -= (int)q->id; pop(v); continue; }
        if (!(r = serve(v, q, who, F_QUEUE, LATE_QUEUE, steps))) break;
        if (r > 0) v->gap = 0;
        pop(v);
    }
    if (v->nq && v->q[0].op <= PG_EV_DELAY) for (k = 1; k < v->nq; k++) if (v->q[k].op > PG_EV_DELAY) { if (v->q[k].seat < 128) { ask(v, v->q[k].id >> 24 == 2 ? v->driver : v->speech, v->q[k].id, F_QUEUE); v->q[k].seat |= 128; } break; }
    if (v->street.id && serve(v, &v->street, VO_WHO_STREET, F_STREET, LATE_STREET, steps)) v->street.id = 0;
    if (v->job == 3) v->job = 0;
}
