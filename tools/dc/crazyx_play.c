/* PC test of Crazy X group A: drive.c (original car physics on the converted .cl2/.wal) + crazyx_ref.c, and the cars of 1-F.
   usage: crazyx_play DIR [stage]      build: tools/dc/crazyx_test.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "drive.h"
#include "crazyx_ref.h"
int drive_rush(uint32_t seed); int drive_traffic(const void *t, size_t len, uint32_t seed);
#include "traffic_ref.h"
static int nan_, frames; static float walls_hit;
static void *rd(const char *d, const char *n, const char *e, size_t *len, size_t room) {
    char p[300]; snprintf(p, sizeof p, "%s/%s.%s", d, n, e); FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(2); } fseek(f, 0, SEEK_END); *len = (size_t)ftell(f); rewind(f);
    void *b = aligned_alloc(32, (*len + room + 31) & ~(size_t)31); if (fread(b, 1, *len, f) != *len) exit(2); fclose(f); return b;
}
static CxGame G; static GameOut O; static CxOut X; static drive_info_t I;
static int step(int steer, int acc, int brk) {        /* one frame in the order the viewer needs; returns 1 = the car had nothing below it and was put back */
    GameIn in; drive_hold(!O.can_drive); int back = drive_step(O.can_drive ? steer : 128, O.can_drive ? acc : 0, O.can_drive ? brk : 0, 0, 0, 0), i; frames++;
    drive_info(&I); memset(&in, 0, sizeof in); memcpy(in.pos, I.pos, 12); in.speed = I.speed; in.velocity = sqrtf(I.vel[0]*I.vel[0] + I.vel[1]*I.vel[1] + I.vel[2]*I.vel[2]);
    in.yaw = I.rot[1]; in.heading = I.heading; in.roll = I.rot[2]; in.yaw_rate = I.yaw_rate; for (i = 0; i < 4; i++) in.wheels_air += I.attr[i] < 0; in.on_ground = I.grounded != 0;
    if (back) cx_fell(&G);
    cx_step(&G, &in, &O, &X); if (!isfinite(I.pos[0] + I.pos[1] + I.pos[2] + I.speed + O.arrow_scale)) nan_++;
    walls_hit += I.hit != 0; return back;
}
static void begin(int k) { const CxStage *s = cx_stage(k); float a = (float)s->yaw * 9.58738e-5f, f[3] = {sinf(a), 0, cosf(a)}; cx_init(&G, k, NULL); memset(&O, 0, sizeof O); memset(&X, 0, sizeof X); drive_start(0, s->start, f); }
static float ang(float a) { while (a > 3.14159f) a -= 6.28318f; while (a < -3.14159f) a += 6.28318f; return a; }
int main(int c, char **v) {
    if (c < 2) return 2;
    int k, fail = 0;
    for (k = 0; k < CX_STAGES; k++) {
        const CxStage *s = cx_stage(k); size_t n, w; int i, t, r[4] = {0}, held = 0, rest = 0, slow = 0; if (c > 2 && strcmp(v[2], s->file)) continue;
        void *col = rd(v[1], s->file, "cl2", &n, 4 << 20), *wal = rd(v[1], s->file, "wal", &w, 0);
        if (!drive_load(col, n + (4 << 20), n)) { printf("%s: collision rejected\n", s->file); return 1; }
        if (!drive_walls(wal, w)) { printf("%s: walls rejected\n", s->file); return 1; }
        nan_ = frames = 0; walls_hit = 0; printf("%-4s", s->file);
        /* 1. reaches the end when the car is put near each customer and destination: real ground heights, real standstill */
        begin(k); int go = 0, board0 = 0, last = -2, lastc = -1;
        for (t = 0; t < s->time + 400 && X.state < CX_FAIL; t++) {
            step(128, 0, 0); if (O.phase == GP_COUNTDOWN && O.cust >= 0) board0 = 1; if (O.phase == GP_CARRY || O.phase == GP_CRUISE) go = go ? go : t;
            if (O.can_drive && O.dest >= 0 && last != G.cust) { last = G.cust; float p[3] = {O.dest_pos[0], O.dest_pos[1] + 5, O.dest_pos[2]}, f[3] = {0, 0, -1}; drive_start(0, p, f); }
            if (O.can_drive && G.cust < 0 && G.count != lastc) { lastc = G.count; for (i = 0; i < O.near_n; i++) if (O.near_[i].state == 1) { float p[3] = {O.near_[i].pos[0] + 25, O.near_[i].pos[1] + 5, O.near_[i].pos[2]}, f[3] = {0, 0, -1}; drive_start(0, p, f); break; } if (i == O.near_n) { extern const GCust *cx_cust(int, int); int m = 0; while (m < s->ncust - 1 && G.slot[m] > 4) m++; const GCust *q = cx_cust(k, m); float p[3] = {q->pos[0] + 25, q->pos[1] + 5, q->pos[2]}, f[3] = {0, 0, -1}; drive_start(0, p, f); lastc = -1; } }
        }
        printf(" put:%s people %d boarded-in-countdown %d record %d;", X.state == CX_CLEAR ? "clear" : "NOT CLEAR", G.count, board0, X.record); fail += X.state != CX_CLEAR;
        /* 2. nobody touches the pedals: time runs out */
        begin(k); for (t = 0; t < s->time + 400 && X.state < CX_FAIL; t++) step(128, 0, 0);
        printf(" idle:why %d at %d;", X.why, t); fail += X.state != CX_FAIL || X.why != 1;
        /* 3. falls: 300 cars beside the course, 15 above the height of a random point of the line start-destination */
        srand(1);
        if (s->axis == 2) for (i = 0; i < 300; i++) {
            extern int cx_point(int k, float q, float out[3]); float p[3], f[3] = {0, 0, -1}, y; begin(k); while (O.phase == GP_COUNTDOWN || !t) { step(128, 0, 0); t = 1; }
            do { cx_point(k, rand() / (float)RAND_MAX, p); { int m = i < 150 ? 1200 : 8000; p[0] += rand() % m - m / 2; p[2] += rand() % m - m / 2; } p[1] += 15; y = -1e9f; } while (drive_ground(p[0], p[1], p[2], &y) && y > s->limit);
            drive_start(i % 15, p, f); G.time = 3000;
            for (t = 0; t < 900 && X.state < CX_FAIL; t++) if (step(128, 0, 0)) { r[i < 150 ? 1 : 2]++; break; }
            if (X.state == CX_FAIL && X.why == s->why) r[0]++; else if (t >= 900) { rest++; if (rest < 3) printf(" [rest %.0f %.0f %.0f]", I.pos[0], I.pos[1], I.pos[2]); }
            if (t > slow && X.state == CX_FAIL) slow = t;
        } else if (s->axis == 1) for (i = 0; i < 2; i++) { begin(k); for (t = 0; t < 900 && X.state < CX_FAIL; t++) step(i ? 255 : 1, 200, 0); r[0] += X.state == CX_FAIL && X.why == s->why; held++; }
        printf(" fall:failed %d no-surface(near,far) %d,%d resting %d slowest %d;", r[0], r[1], r[2], rest, slow);
        /* 5. the cars of 1-F */
        if (s->stage == 5) {
            const Traffic *T; int q, most = 0, hit = 0, up = 0, lost = 0, bad = 0; float nearest = 1e9f; if (!drive_rush(1)) return 1;
            for (q = 0; q < 3; q++) { begin(k); drive_rush((uint32_t)q + 1); for (t = 0; t < 2500 && X.state < CX_FAIL; t++) { step(128 + (int)((q == 2 ? 0 : 40) * sinf(t * .03f)), 255, 0); T = drive_cars(); hit += (I.hit & 0xffffff) != 0; if (T->count > most) most = T->count;
                for (i = 0; i < T->count; i++) { const TfCar *a = &T->car[T->order[i]]; float x = a->pos.x - I.pos[0], z = a->pos.z - I.pos[2], d = sqrtf(x*x + z*z); if (d < nearest) nearest = d; bad += !isfinite(a->pos.x + a->pos.y + a->pos.z + a->o.fwd.x + a->o.up.y); up += (a->flags & TF_TUMBLE) != 0; lost += a->pos.y < -50; } } printf(" rush%d:%s z %.0f at %d,", q, X.state == CX_CLEAR ? "clear" : X.why == 4 ? "out" : "time", I.pos[2], t); }
            printf(" cars %d nearest %.0f hit-steps %d tumbling %d below %d bad %d;", most, nearest, hit, up, lost, bad); fail += bad != 0 || most != 59; drive_traffic(NULL, 0, 0);
        }
        /* 4. a simple driver that follows the arrow */
        begin(k); float far_ = 0;
        for (t = 0; t < s->time + 400 && X.state < CX_FAIL; t++) {
            float q[3], e, d; const GDest *none = 0; (void)none; int st = 128, a = 255, b = 0;
            if (O.dest >= 0) { extern const GDest *cx_dest(int, int); const GDest *D = cx_dest(k, O.dest); cx_arrow_target(&G, I.pos, D, q); if (O.inside) memcpy(q, O.dest_pos, 12); d = O.inside ? 0 : O.dest_dist; }
            else if (O.near_n) { memcpy(q, O.near_[0].pos, 12); d = O.near_[0].dist; for (i = 1; i < O.near_n; i++) if (O.near_[i].dist < d) { d = O.near_[i].dist; memcpy(q, O.near_[i].pos, 12); } if (d < 60) d = 0; } else { q[0] = 0; q[1] = 0; q[2] = 0; d = 1000; }
            e = ang(atan2f(q[0] - I.pos[0], q[2] - I.pos[2]) - (float)I.heading * 9.58738e-5f); st = 128 + (int)(e * 160); st = st < 0 ? 0 : st > 255 ? 255 : st; if (d < 1) a = 0, b = I.speed > .1f ? 255 : 0; else if (fabsf(e) > .5f && I.speed > 4) a = 0, b = 100; else if (d < 700 && I.speed > sqrtf(d) * .25f + 1) a = 0, b = 255;
            step(st, a, b); if (I.speed > far_) far_ = I.speed;
        }
        printf(" driver:%s people %d at %d (%.0f %.0f %.0f);", X.state == CX_CLEAR ? "clear" : X.why == 1 ? "time" : "fell", G.count, t, I.pos[0], I.pos[1], I.pos[2]);
        printf(" hits %.0f frames %d not-finite %d\n", walls_hit, frames, nan_); fail += nan_ != 0; free(col); free(wal);
    }
    return fail != 0;
}
/* the tables are static in crazyx_ref.c, this file has its own copy */
#include "crazyx_tab.h"
int cx_point(int k, float q, float o[3]) {
    const CxStage *s = &xstage[k]; int i; const float *a = s->start, *b = xdest[s->dest0 + rand() % s->ndest].c;
    if (s->nway) { i = (int)(q * (float)(s->nway - 1)); memcpy(o, xway[s->way0 + i], 12); } else for (i = 0; i < 3; i++) o[i] = a[i] + (b[i] - a[i]) * q;
    return xvert[0][0] != 0 && xcust[0].id == 0;
}
const GCust *cx_cust(int k, int i) { return &xcust[xstage[k].cust0 + i]; }
const GDest *cx_dest(int k, int i) { return &xdest[xstage[k].dest0 + i]; }
