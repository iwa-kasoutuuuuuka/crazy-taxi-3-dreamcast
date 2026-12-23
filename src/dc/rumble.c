/* rumble.c - see rumble.h, docs/MISC.md chapter A */
#include <string.h>
#include <math.h>
#include "rumble.h"
#ifndef _arch_dreamcast
void (*rumble_out)(uint32_t raw, int level, int sum);
#else
#include <kos/thread.h>
#include <dc/maple.h>
#include <dc/maple/purupuru.h>
#endif

#define FREQ     40                                         /* pack: about 20 Hz. Our choice, the original has plain motors */
#define FULL     33000                                      /* motor value of the hardest landing = strength 7 */
#define GAP      3                                          /* steps between two commands when the strength falls */
#define REFRESH  120                                        /* a pack stops by itself after some seconds */
enum { S_BUMP, S_RUB, S_HOP, S_DASH, SLOTS };
static struct { int from, len, left; } slot[SLOTS];         /* linear from -> 0 */
static struct { int attr, n; } puff[4];
static float vel[3], tyre;
static int on, have_vel, was_hit, was_dash, was_hop, sent, since, sum;
static int wet, dusty, out = 12, dash4;                     /* below the surface; dust of a prop; steps since the car left the water; every 4th step of a dash in it */
static float surface, ahead;                                /* height of the water; where the car will be in 6 steps, as seen one step ago */

static void start(int s, int from, int len) { slot[s].from = from; slot[s].len = slot[s].left = len; }

/* ---------------------------------------------------------------- the pack */
#ifndef _arch_dreamcast
static int put(int level) {
    uint32_t raw = level ? 0x11u | (uint32_t)level << 12 | (uint32_t)FREQ << 16 | 1u << 24 : 0x10u;
    if(rumble_out) rumble_out(raw, level, sum);
    return 1;
}
#else
static int wait_look, stuck;
static void done(maple_state_t *st, maple_frame_t *f) { (void)st; maple_frame_unlock(f); }
static maple_device_t *find(void) {                         /* on the controller that drives, first one with a pack */
    maple_device_t *c = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    if(!c) return NULL;
    for(int u = 1; u < MAPLE_UNIT_COUNT; u++) {
        maple_device_t *d = maple_enum_dev(c->port, u);
        if(d && (d->info.functions & MAPLE_FUNC_PURUPURU)) return d;
    }
    return NULL;
}
/* purupuru_rumble() sleeps until the pack has answered, up to half a second: queue the frame and go on.  0 = not now */
static int put(int level) {
    purupuru_effect_t e = { .raw = 0 };
    maple_device_t *d;
    uint32_t *b;
    if(wait_look > 0) { wait_look--; return 0; }
    d = find();
    if(!d) { wait_look = 60; return 0; }                    /* no pack: look again in a second */
    if(maple_frame_lock(&d->frame) < 0) {
        if(++stuck > 30) { stuck = 0; if(!d->frame.queued) d->frame.state = MAPLE_FRAME_VACANT; }     /* the answer never came */
        return 0;
    }
    stuck = 0;
    e.motor = 1;
    if(level) { e.cont = true; e.fpow = (uint32_t)level & 7; e.freq = FREQ; e.inc = 1; }
    maple_frame_init(&d->frame);
    b = (uint32_t *)d->frame.recv_buf;
    b[0] = MAPLE_FUNC_PURUPURU; b[1] = e.raw;
    d->frame.cmd = MAPLE_COMMAND_SETCOND; d->frame.dst_port = d->port; d->frame.dst_unit = d->unit;
    d->frame.length = 2; d->frame.callback = done; d->frame.send_buf = b;
    maple_queue_frame(&d->frame);
    return 1;
}
#endif

/* ---------------------------------------------------------------- what the original asks for */
static int soft(int a) { return a == 3 || a == 8 || a == 9 || a == 14 || a == 23; }
static int water(int a) { return a == 5 || a == 7; }

/* 47900, 49215: returns this step's request to the tyre slot */
static int tyres(const drive_info_t *d) {
    int diff = (d->heading - d->rot[1]) & 0xffff, roll = d->rot[2] & 0xffff, hard = 0, light = 0;
    float v2 = d->vel[0]*d->vel[0] + d->vel[1]*d->vel[1] + d->vel[2]*d->vel[2];
    if(diff > 0x8000) diff = 0x10000 - diff;
    if(roll > 0x8000) roll = 0x10000 - roll;
    int drift = roll < 0x800 && diff > 0x1000 && v2 > 1.0f;
    for(int i = 0; i < 4; i++) {
        int a = d->attr[i];
        if(a < 0 || (a != puff[i].attr && soft(a))) puff[i].n = 100;
        puff[i].attr = a;
        if(a < 0) continue;
        if(water(a)) { light |= fabsf(d->speed) > .2f; continue; }
        if(drift || d->slip[i >> 1] > (i < 2 ? .6f : .4f) || (soft(a) && v2 > 1.0f)) {
            if(++puff[i].n > 5) { puff[i].n = 0; if(soft(a)) light = 1; else if(drift) hard = 1; }        /* 477ea: a wheel that only spins smokes, but does not shake */
        }
    }
    return hard ? 20000 : light ? 10000 : 0;
}

void rumble_extra(int water, float water_y, int dust) { wet = water; surface = water_y; dusty = dust; }
/* 49560, 49950, 80CA6: one step of the light request */
static int waters(const drive_info_t *d) {
    int light = dusty;
    float y = d->pos[1] + 6.0f * d->vel[1];
    if(wet && y > surface && ahead <= surface && d->vel[1] > 1.5f) out = 0;       /* leaves the water: 12 steps */
    ahead = wet ? y : 1e30f;
    if(out < 12) { out++; light = 1; }
    if(wet && d->dash == 2 && d->dash_left > 10) for(int i = 2, k = dash4++ & 3; i < 4; i++) light |= !k && d->contact[i][1] < surface;
    wet = dusty = 0;
    return light ? 10000 : 0;
}

void rumble_step(const drive_info_t *d, unsigned touch, int placed) {
    int level, t, rub;
    if(!on) return;
    if(placed) { have_vel = 0; was_hit = 0; out = 12; ahead = 1e30f; }
    /* 1D440: change of speed within one step.  A hit sets the speed anew and does not count (22A10) */
    if(have_vel && !was_hit) {
        float x = d->vel[0] - vel[0], y = d->vel[1] - vel[1], z = d->vel[2] - vel[2], q = x*x + y*y + z*z;
        if(q > .25f) { int n = q < 1.0f ? 3 : q < 2.25f ? 5 : 7; start(S_BUMP, (n + 4) * 3000, 3*n + 4); }
    }
    memcpy(vel, d->vel, sizeof(vel)); have_vel = 1; was_hit = (d->hit & 0xccfffffeu) != 0;
    if(d->hop == 4 && was_hop != 4) start(S_HOP, 20000, 10);                                /* 1ED26 */
    t = tyres(d);
    int w = waters(d);
    if(w > t) t = w;
    if(d->dash == 2 && was_dash != 2) { start(S_DASH, 20000, 30); t = 0; tyre = 0; }        /* 1EF26, 1EEAA */
    was_hop = d->hop; was_dash = d->dash;
    /* 43390, 28CD7, 29438, 75F2D: as long as something rubs, 40 steps from 10000 to 0 and again */
    rub = (d->knock & 0x80000000u) || (touch & RUMBLE_SCRAPE) || (touch & 0x3c57u && fabsf(d->speed) > .1f);
    if(!rub) slot[S_RUB].left = 0; else if(slot[S_RUB].left <= 0) start(S_RUB, 10000, 40);

    tyre += ((float)t - tyre) * (1.0f / 6.0f);              /* single steps, one of six: a motor only feels the mean */
    sum = (int)tyre;
    for(int i = 0; i < SLOTS; i++) if(slot[i].left > 0) { sum += slot[i].from * slot[i].left / slot[i].len; slot[i].left--; }
    if(sum > 65535) sum = 65535;
    level = (sum * 7 + FULL / 2) / FULL;
    if(level > 7) level = 7;
    if(!level && sum > 1000) level = 1;
    since++;
    if(level > sent || (level < sent && since >= GAP) || (level && since >= REFRESH)) if(put(level)) { sent = level; since = 0; }
}

void rumble_stop(void) {
    memset(slot, 0, sizeof(slot));
    for(int i = 0; i < 4; i++) { puff[i].attr = -1; puff[i].n = 0; }
    tyre = 0; sum = 0; have_vel = was_hit = was_dash = was_hop = wet = dusty = 0; out = 12; ahead = 1e30f;
    if(sent) {
#ifndef _arch_dreamcast
        put(0);
#else
        for(int i = 0; i < 3 && !put(0); i++) thd_sleep(20);        /* the last command may still be on its way */
#endif
        sent = 0;
    }
}
void rumble_on(int v) { if(on && !v) rumble_stop(); on = v != 0; }
int rumble_level(void) { return sent; }
