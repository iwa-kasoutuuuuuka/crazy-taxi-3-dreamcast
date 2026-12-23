/* Trains in a replay (replay_act.c rpt*, the "RPYT" part of replay_ref.c): made-up trains against what comes back from a file.
 * gcc -O1 -g -std=gnu11 -fsanitize=address,undefined -Isrc/reference -o rrt tools/replay_rail_test.c src/reference/replay_ref.c src/reference/replay_act.c -lm
 * ./rrt [OUT.rpy [OUT_WITHOUT_TRAINS.rpy]]      with -DOLD and the older sources: ./old FILE only opens it */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "replay_ref.h"
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); bad++; } } while (0)
static int bad;
#ifdef OLD
int main(int c, char **v) { static uint32_t b[1 << 16]; RpyPlay p; FILE *f = fopen(v[c - 1], "rb"); size_t n = fread(b, 1, sizeof b, f); int ok = rpyOpen(&p, b, n); printf("older reader: open %d, blocks of other cars %u\n", ok, ok ? (unsigned)p.acts : 0); return !ok; }
#else
#define LEN0 609
#define LEN1 682
#define MIN 9
#define TICKS (MIN * 3600)
static RptAt truth[TICKS / 4][RPT_CH];
static float ap(int len, int a, int b) { int d = abs(a - b); return (float)(d > len - d ? len - d : d); }
static void world(void) {           /* 0, 5: always; 1: comes and goes; 2: stands on a turntable for a while; 4: blinks; 8: the table */
    double u0 = 0, u1 = 100, u2 = 50, u5 = 600; int i;
    for (i = 0; i < TICKS / 4; i++) {
        RptAt *o = truth[i]; const int ph = i % 900; const double sp = .25 + .1 * sin(i * .004);
        u0 = fmod(u0 + sp, LEN0); u5 = fmod(u5 + .4, LEN1); o[0].on = 1; o[0].v = (int)(u0 * RPT_ONE); o[5].on = 1; o[5].v = (int)(u5 * RPT_ONE);
        if (ph < 500) { if (!ph) u1 = rand() % 500; u1 += .2; o[1].on = 1; o[1].v = (int)(fmod(u1, LEN0) * RPT_ONE); }
        o[2].on = 1; if (ph >= 300 && ph < 450) { o[2].turn = 1; o[2].v = (ph - 300) * 32768 / 150; o[2].hold = (uint32_t)(u2 * RPT_ONE); } else { u2 = fmod(u2 + .3, LEN0); o[2].v = (int)(u2 * RPT_ONE); }
        o[4].on = i % 2; o[4].v = 5000; o[8].on = o[8].turn = 1; o[8].v = o[2].turn ? o[2].v : 0;
    }
}
static int look(RptPlay *p, uint32_t first, int step, const char *what) {
    float most = 0, turn = 0; int i, ch, n = 0, wrong = 0, a = step > 0 ? (int)(first + 3) / 4 + 2 : TICKS / 4 - 3; RptAt o[RPT_CH];
    for (i = a; i >= (int)(first + 3) / 4 + 2 && i < TICKS / 4 - 2; i += step) {
        rptAt(p, (float)(i * 4), o);
        for (ch = 0; ch < 10; ch++) { const RptAt *t = &truth[i][ch]; if (ch == 4) { CHECK(!o[ch].on); continue; } if (t->on != o[ch].on) { wrong++; continue; } if (!t->on) continue; if (t->turn != o[ch].turn) { wrong++; continue; } n++;
            if (t->turn) { float d = ap(65536, t->v, o[ch].v); if (d > turn) turn = d; if (ch < 8) CHECK(ap(LEN0 * RPT_ONE, (int)t->hold, (int)o[ch].hold) < 400); } else { float d = ap((ch < 4 ? LEN0 : LEN1) * RPT_ONE, t->v, o[ch].v); if (d > most) most = d; } }
    }
    printf("  %s: %d compared, most wrong %.3f points, %.0f angle units, on/off different %d\n", what, n, most / RPT_ONE, turn, wrong); CHECK(n > 0 && most < 110 && turn < 200 && wrong * 100 < n); return n;
}
static void *save(const RpyRec *r, size_t *len, size_t piece) { size_t at = 0, k; uint8_t *f; *len = rpySaveSize(r); f = aligned_alloc(32, (*len + 63) & ~(size_t)31); while (at < *len) { k = rpySaveRead(r, at, f + at, *len - at < piece ? *len - at : piece); if (!k) break; at += k; } CHECK(at == *len); return f; }
int main(int c, char **v) {
    static uint32_t m1[96 * 256], m2[64 * 256], m3[2048]; static RpyRec R; static RpaRec A; static RptRec T; static RpyPlay P; static RptPlay Q; int i, pass; size_t len, small;
    srand(3); world();
    for (pass = 0; pass < 2; pass++) {          /* 1: a ring that is too small */
        void *f, *g; RpyCar car; memset(&car, 0, sizeof car);
        CHECK(rpyRecInit(&R, m1, sizeof m1, RPY_RING)); CHECK(rpaRecInit(&A, m2, sizeof m2)); CHECK(rptRecInit(&T, m3, pass ? 1024 : sizeof m3, LEN0, LEN1)); A.rail = &T; R.acts = &A;
        for (i = 0; i < TICKS; i++) {
            static RpaCar l; car.pos[0] = 100.f * sinf(i * .01f); car.pos[2] = i * .5f; rpyRecTick(&R, &car, i == 0);
            if (i % 4 == 0) { l.pos[2] = car.pos[2]; l.fwd[2] = l.up[1] = 1; rpaRecTick(&A, (uint32_t)i, car.pos, &l, 1); rptRecTick(&T, (uint32_t)i, truth[i / 4]); }
        }
        rpyRecEnd(&R); rpaRecEnd(&A); rptRecEnd(&T); printf("%d minutes: %u points (%.2f a second), %u lost\n", MIN, T.count + T.lost, (T.count + T.lost) / (MIN * 60.), T.lost);
        CHECK(rptOpen(&Q, T.k, T.cap, T.head, T.count, LEN0, LEN1)); { uint32_t from = T.lost ? (T.k[T.head].at >> 8) * 4 + 1000 * 4 : 0; look(&Q, from, 1, "from memory"); if (!pass) look(&Q, from, -7, "backwards"); }
        f = save(&R, &len, 512); g = save(&R, &len, 7); CHECK(!memcmp(f, g, len)); free(g);
        CHECK(rpyOpen(&P, f, len)); CHECK(P.rails); CHECK(P.railLen[0] == LEN0 && P.railLen[1] == LEN1);
        CHECK(rptOpen(&Q, P.rail, P.railCap, P.railHead, P.rails, P.railLen[0], P.railLen[1])); if (!pass) look(&Q, (uint32_t)P.first, 1, "from a file");
        if (c > 1 && !pass) { FILE *o = fopen(v[1], "wb"); fwrite(f, 1, len, o); fclose(o); }
        for (i = 0; i < 400; i++) { uint8_t *b = (uint8_t *)f; size_t at = 32 + (size_t)rand() % (len - 32); b[at] ^= 0x40; CHECK(!rpyOpen(&P, f, len)); b[at] ^= 0x40; }        /* the CRC sees the new part too */
        CHECK(rpyOpen(&P, f, len));
        { RptKey *k = malloc(P.rails * 8u); int opened = 0; RptAt o[RPT_CH]; for (i = 0; i < 3000; i++) { int j; memcpy(k, P.rail, P.rails * 8u); for (j = rand() % 4; j >= 0; j--) ((uint8_t *)k)[(size_t)rand() % (P.rails * 8u)] = (uint8_t)rand(); if (rptOpen(&Q, k, P.rails, 0, P.rails, LEN0, LEN1)) { opened++; for (j = 0; j < 30; j++) { int ch; rptAt(&Q, (float)(rand() % TICKS), o); for (ch = 0; ch < 8; ch++) if (o[ch].on && !o[ch].turn) CHECK(o[ch].v >= 0 && o[ch].v < (ch < 4 ? LEN0 : LEN1) * RPT_ONE); } } } printf("  damaged points: %d of 3000 open, all read safely\n", opened); free(k); }
        free(f);
        for (small = 6000; small < len; small += 5000) { RpyRec S; size_t n; void *h; if (!rpyRecFit(&S, &R, small)) continue; h = save(&S, &n, 512); CHECK(n <= small); CHECK(rpyOpen(&P, h, n)); if (P.rails && !pass) { char w[64]; CHECK(rptOpen(&Q, P.rail, P.railCap, P.railHead, P.rails, LEN0, LEN1)); sprintf(w, "cut to %zu bytes, from tick %d", n, (int)P.first); if (P.first < TICKS - 2000) look(&Q, (uint32_t)P.first, 1, w); } free(h); }
        A.rail = NULL; f = save(&R, &small, 512); CHECK(rpyOpen(&P, f, small) && P.acts && !P.rails); printf("  file %zu bytes, without the trains %zu\n", len, small); if (c > 2 && !pass) { FILE *o = fopen(v[2], "wb"); fwrite(f, 1, small, o); fclose(o); } free(f);
    }
    printf(bad ? "NG\n" : "OK\n"); return bad != 0;
}
#endif
