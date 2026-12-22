/* Physics runs for tools/dc/col2_test.py; built twice, with the original (.col) and with the compact (-DCOMPACT, .cl2) data.
 * drive.c is included as it is, so car placement and respawn are the viewer's.
 * run CITY.col|.cl2 CITY.cam OUT.bin query | drive FRAMES CAR [DY] | save FRAMES STATE.bin | replay STATE.bin [DY] | stress RUNS [DY]
 * environment SLOTS = decoded cells kept (compact build) */
#include "drive.c"
#include <stdio.h>
#include <stdlib.h>
#ifdef COMPACT
static Col2 c2;
#endif
static float (*path)[3]; static int npath; static FILE *fo;
static void *slurp(const char *fn, size_t *len, size_t extra) {
    FILE *f = fopen(fn, "rb"); if (!f) { perror(fn); exit(1); }
    fseek(f, 0, SEEK_END); *len = (size_t)ftell(f); rewind(f); void *b = malloc(*len + extra); if (fread(b, 1, *len, f) != *len) exit(1); fclose(f); return b;
}
static uint32_t rs = 1; static float rnd(void) { rs = rs * 1664525u + 1013904223u; return (float)(rs >> 8) * (1.f / 16777216.f); }
static void put(const float *v, int n) { fwrite(v, 4, (size_t)n, fo); }
static void start(int id, int seg) { float a[3] = { path[seg+1][0] - path[seg][0], 0, path[seg+1][2] - path[seg][2] }; drive_start(id, path[seg], a); }
static int seg, stuck, resets, falls, onseg, lastseg, circling;
/* the autopilot of viewer.c; added here: a car that circles one route point for 10 s goes on 3 points later */
static void pilot(int id, int *st, int *ac, int *br, float *off) {
    float p[3], r[3][3], tx, tz, d2, k, s, c, lim, v; drive_pose(p, r);
    for (;;) {
        tx = path[seg][0] - p[0]; tz = path[seg][2] - p[2]; d2 = tx * tx + tz * tz;
        if (d2 > 70.f * 70.f) break;
        if (++seg >= npath - 1) { seg = 0; start(id, 0); break; }
    }
    k = 1.f / sqrtf(d2 + 1.f); s = (tx * r[2][2] - tz * r[2][0]) * k; c = (tx * r[2][0] + tz * r[2][2]) * k; lim = 110.f - 90.f * fabsf(s); v = drive_kmh();
    if (c < 0) s = s < 0 ? -1.f : 1.f;
    *st = 128 - (int)(s * 300.f); *st = *st < 0 ? 0 : *st > 255 ? 255 : *st; *ac = v < lim ? 255 : 0; *br = v > lim + 15.f ? 200 : 0; *off = sqrtf(d2);
    stuck = v < 4.f ? stuck + 1 : 0;
    onseg = seg == lastseg ? onseg + 1 : 0; lastseg = seg;
    if (onseg > 600) { circling++; onseg = 0; seg = seg + 3 < npath - 1 ? seg + 3 : 0; start(id, seg); }
    if (stuck > 180) { stuck = 0; resets++; seg = seg + 3 < npath - 1 ? seg + 3 : 0; start(id, seg); }
}
typedef struct { Car c; Tune t; uint8_t pad[60][4]; float pos[3]; int32_t falls; } State;
int main(int n, char **a) {
    size_t len; int i, j, k, st, ac, br; float off; void *b = slurp(a[1], &len, 8 << 20);
#ifdef COMPACT
    size_t cb = col2_cache_size(b, getenv("SLOTS") ? atoi(getenv("SLOTS")) : COL2_SLOTS); if (!col2_file_size(b) || !col2_open(&c2, b, len, malloc(cb), cb)) { puts("open failed"); return 1; }
    W.x0 = c2.x0; W.z0 = c2.z0; W.nx = c2.nx; W.count = c2.count; W.size = c2.size; W.bounce = c2.bounce; W.c2 = &c2;
#else
    if (!drive_load(b, len + (8 << 20), len)) { puts("load failed"); return 1; }
#endif
    path = slurp(a[2], &len, 0); npath = (int)(len / 12); if (!(fo = fopen(a[3], "wb"))) return 1;
    if (!strcmp(a[4], "query")) {                           /* ground height and rays at points scattered around the route */
        for (i = 0; i < 400000; i++) {
            const float *q = path[(int)(rnd() * (float)npath) % npath]; float w = i & 1 ? 600.f : 60.f, r[8] = {0}, y = 0, t = 1.f;
            Vec3 p = V(q[0] + (rnd() - .5f) * w, q[1] + rnd() * 40.f, q[2] + (rnd() - .5f) * w), d = V((rnd() - .5f) * 60.f, (rnd() - .7f) * 30.f, (rnd() - .5f) * 60.f), p2 = p, d2 = d;
            r[0] = (float)groundAt(&W, p, i & 2 ? 20.f : 0, &y); r[1] = y; r[2] = (float)cast(&W, p, d, i & 4 ? 3.f : 0, &t); r[3] = t;
            sweep(&W, &p2, &d2, 3.f); r[4] = p2.x; r[5] = p2.y; r[6] = p2.z; r[7] = sqrtf(dot(d, d)); put(r, 8);
        }
    } else if (!strcmp(a[4], "drive") || !strcmp(a[4], "save")) {
        int save = a[4][0] == 's', id = save ? 0 : atoi(a[6]); FILE *s = save ? fopen(a[6], "wb") : NULL; State S;
        unsigned peak = 0, was = 0; (void)was;
        start(id, 0); if (!save && n > 7) { C.pos.y += (float)atof(a[7]); C.prevPos = C.pos; }
        for (i = 0; i < atoi(a[5]); i++) {
            float r[6]; pilot(id, &st, &ac, &br, &off);
            if (save) { k = i % 60; if (!k) { S.c = C; S.t = T; S.falls = resets + falls + circling; } S.pad[k][0] = (uint8_t)st; S.pad[k][1] = (uint8_t)ac; S.pad[k][2] = (uint8_t)br; S.pad[k][3] = 0; }
            falls += drive_step(st, ac, br, 0, 0, 0);
            if (save && k == 59 && S.falls == resets + falls + circling) { S.pos[0] = C.pos.x; S.pos[1] = C.pos.y; S.pos[2] = C.pos.z; fwrite(&S, sizeof S, 1, s); }
#ifdef COMPACT
            if (c2.decodedFaces - was > peak) peak = c2.decodedFaces - was;
            was = c2.decodedFaces;
#endif
            r[0] = C.pos.x; r[1] = C.pos.y; r[2] = C.pos.z; r[3] = C.speed; r[4] = off; r[5] = (float)seg; put(r, 6);
        }
        if (s) fclose(s);
        printf("falls %d stuck %d circling %d, at route point %d of %d", falls, resets, circling, seg, npath);
        if (peak) printf(", most faces decoded in one frame %u", peak);
    } else if (!strcmp(a[4], "replay")) {                   /* 60 frames from states saved on the original data, with the same input */
        State *s = slurp(a[5], &len, 0);
        for (i = 0; i < (int)(len / sizeof *s); i++) {
            float r[8]; memset(&old, 0, sizeof old); C = s[i].c; T = s[i].t; safe = C.pos;
            if (n > 6) { C.pos.y += (float)atof(a[6]); C.prevPos.y += (float)atof(a[6]); }
            for (j = k = 0; j < 60; j++) { k += drive_step(s[i].pad[j][0], s[i].pad[j][1], s[i].pad[j][2], 0, 0, 0); if (!j) { r[4] = C.pos.x; r[5] = C.pos.y; r[6] = C.pos.z; } }
            r[0] = C.pos.x; r[1] = C.pos.y; r[2] = C.pos.z; r[3] = (float)k; r[7] = C.speed; put(r, 8);
        }
    } else {                                                /* stress: random starts, held random input, hops, dashes: hits walls, kerbs and jumps */
        for (i = 0; i < atoi(a[5]); i++) {
            int id = i % 15, s = 128, th = 255, d = 0, h = 0; float r[4]; j = (int)(rnd() * (float)(npath - 1)); start(id, j); C.rot[1] = C.prevRot[1] = C.heading = (int)(rnd() * 65535.f);
            if (n > 6) { C.pos.y += (float)atof(a[6]); C.prevPos = C.pos; }
            for (j = k = 0; j < 360; j++) {
                if (j % 45 == 0) { s = (int)(rnd() * 255.f); th = rnd() < .85f ? 255 : 0; d = rnd() < .3f; h = rnd() < .3f; }
                if (d && j % 45 < 4) st = 0; else st = th;
                k += drive_step(s, st, 0, d && j % 45 < 12, 0, h && j % 45 < 14);
            }
            r[0] = C.pos.x; r[1] = C.pos.y; r[2] = C.pos.z; r[3] = (float)k; put(r, 4); falls += k;
        }
        printf("falls %d in %s runs", falls, a[5]);
    }
#ifdef COMPACT
    if (c2.hits) printf("  [requests %u, cells decoded %u (%.2f%%), faces decoded %u]", c2.hits, c2.decodes, 100. * c2.decodes / c2.hits, c2.decodedFaces);
#endif
    puts(""); fclose(fo); return 0;
}
