/* The parts RPYO (events), RPYP (pins), RPYS (knocks) and RPYK (state of aircraft and boats) of replay files: saved by the game, saved again, trimmed, damaged, opened by an older reader. docs/REPLAY2.md
 * R=src/reference; gcc -O1 -g -std=gnu11 -fsanitize=address,undefined -I$R -o ret tools/replay_events_test.c $R/{replay_ref,replay_act,crazyx_play,crazyx_obj,sky_play,fly_ref,boat_ref}.c -lm
 * ./ret FILE.rpy ...   KEEP=1 writes new*.rpy;   with -DOLD and the older replay_ref.h/.c (and replay_act.c): ./old FILE.rpy ... only opens them */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "replay_ref.h"
static uint32_t file[1 << 17]; static size_t len;
static int get(const char *n) { FILE *f = fopen(n, "rb"); if (!f) return 0; len = fread(file, 1, sizeof file, f); fclose(f); return 1; }
#ifdef OLD
int main(int c, char **v) { static RpyPlay p; RpyCar q; int bad = 0; for (int i = 1; i < c; i++) { int ok = get(v[i]) && rpyOpen(&p, file, len); if (ok) rpySeek(&p, (float)p.end, &q); printf("older reader: %s %s, %u blocks, cars %u, trains %u\n", v[i], ok ? "opens" : "REFUSED", p.count, p.acts, p.rails); bad |= !ok; } return bad; }
#else
#include "crazyx_play.h"
#include "sky_play.h"
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); bad++; } } while (0)
static int bad;
static int ground(void *u, const float p[3], float tol, float *y, float n[3]) { (void)u; (void)tol; if (p[1] < 0) return 0; *y = 0; n[0] = n[2] = 0; n[1] = 1; return 1; }
static unsigned sweep(void *u, float p[3], float d[3], float r) { (void)u; (void)p; (void)d; (void)r; return 0; }
static const CxWorld W = { NULL, ground, sweep };
static void *save(const RpyRec *r, size_t *n, size_t piece) { size_t at = 0, k; uint8_t *f; *n = rpySaveSize(r); f = aligned_alloc(32, (*n + 63) & ~(size_t)31); while (at < *n) { k = rpySaveRead(r, at, f + at, piece); if (!k) break; at += k; } CHECK(at == *n); return f; }
static uint32_t crc(const uint8_t *b, size_t n) { uint32_t c = ~0u, x; memcpy(&x, b + 8, 4); (void)x; for (size_t i = 0; i < n; i++) { c ^= i - 8 < 4 ? 0 : b[i]; for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); } return ~c; }
/* everything the viewer does with the three parts */
static void use(const RpyPlay *P, int steps) {
    static CxPlay cp; static CxObjs ob; static SkyPlay sp; static PinPlay pp; static uint32_t mem[48 * 1024]; static const float a[3] = { 0, 0, 1 }; PinPose o; Fly f; Boats b; float at[3] = { 0, 5, 0 };
    static const int stage[7] = { 2, 4, 6, 7, 10, 12, 1 }; const int n = (int)P->evs;
    if (P->pins && pinOpen(&pp, P->pin, P->pins)) for (int i = 0; i < steps; i++) pinAt(&pp, rand() % PIN_MAX, (float)(rand() % 4000), &o);
    if (P->knocks) for (int i = 0; i < steps; i++) { const RpyKnock *k[8]; uint32_t t = (uint32_t)rand() % 4000; CHECK(rpsFind(P->knock, (int)P->knocks, t, t + (uint32_t)rand() % 4, k, 8) <= 8); }
    for (int s = 0; s < 7; s++) { cxo_init(&ob, stage[s], &W, P->evSeed); if (cxpOpen(&cp, &ob, stage[s], &W, P->evSeed, P->first, n ? P->ev : NULL, n, mem, sizeof mem)) for (int i = 0; i < steps; i++) cxpGo(&cp, &ob, P->first + (uint32_t)(rand() % 3000), at, a); }
    for (int c = 0; c < 3; c++) if (skyOpen(&sp, c, P->evSeed, P->first, n ? P->ev : NULL, n, P->keeps && P->keepSize == sizeof(SkyKey) && (uint32_t)((const SkyKey *)P->keep)->step <= P->first + 1 && skyKeyOk(P->keep, c) ? P->keep : NULL, mem, sizeof mem, NULL)) { memset(&b, 0, sizeof b); for (int i = 0; i < steps; i++) skyGo(&sp, P->first + (uint32_t)(rand() % 3000), at, a, 0, at, &f, &b); }
}
int main(int c, char **v) {
    static uint32_t mem[96 * 256]; static RpyRec R, S, Q; static RpyPlay P, T; static uint32_t work[1 << 17];
    static RpyKnock km[RPS_MAX]; static SkyKey sk[96]; static uint32_t ev[3]; static uint16_t pin[7 * 7];
    srand(5);
    for (int a = 1; a < c; a++) {
        RpyCar q; size_t n, m; uint8_t *f, *g; int refused = 0, opened = 0, fits = 0, less = 0;
        if (!get(v[a]) || !rpyOpen(&P, file, len)) { printf("%s cannot be opened\n", v[a]); bad++; continue; }
        CHECK(!P.evs || cxeOk(P.ev, (int)P.evs)); use(&P, 30);
        CHECK(rpyRecInit(&R, mem, sizeof mem, RPY_RING));                       /* the same drive recorded again, with made up knocks: RPYS */
        RpsRec K = { km, RPS_MAX, 0, 0 }; float at[3] = { 0, 0, 0 };
        for (uint32_t t = 0; t < P.end; t++) if (t / 40 % 3 == 0) { if (t % 40 == 0) for (int i = 0; i < 3; i++) at[i] = (float)(rand() % 60 - 30); rpsRecAdd(&K, t, at, 7, 1); if (t % 7 == 0) { float o[3] = { (float)(rand() % 300 - 150), 5, -20 }; rpsRecAdd(&K, t, o, 100, 0); } }
        for (int i = 1; i < K.n; i++) CHECK(km[i - 1].t >> 8 <= km[i].t >> 8);
        if (K.n < 900) for (uint32_t t = 0; t < P.end; t += 40) if (t / 40 % 3 == 0) { const RpyKnock *k[8]; int c = rpsFind(km, K.n, t + 20, t + 20, k, 8), ok = 0; while (c--) ok |= k[c]->n == (7 | RPS_LOUD) && (k[c]->t & 255) >= 20; CHECK(ok || t + 20 >= P.end); }
        for (int t = 0; t <= (int)P.end; t++) { rpySeek(&P, (float)t, &q); rpyRecTick(&R, &q, t == 0); }
        rpyRecEnd(&R); R.city = P.city; R.ev = P.ev; R.evs = P.evs; R.evSeed = P.evSeed; R.pin = P.pin; R.pins = P.pins; R.knock = km; R.knocks = (uint32_t)K.n;
        if (!P.evs && a % 2) { ev[0] = 5u << 8 | CXE_END; ev[1] = ev[0]; ev[2] = ev[0]; P.ev = R.ev = ev; P.evs = R.evs = 3; }          /* the parts in every combination, also with files that have none */
        if (!P.pins && a % 4 > 1) { P.pin = R.pin = pin; P.pins = R.pins = (uint32_t)(3 + a % 3); }
        SkyKept kept = { sk, 1 + a * 7 % 96, 0, 0 }; const int city = R.city >= 0 && R.city < 3 ? R.city : 0; { Fly fl; Boats bo; flyInit(&fl, city, 77); boatInit(&bo, city); for (uint32_t t = 0; t < P.end; t++) { if (t % 90 == 0) skyKeep(&kept, t, &fl, &bo); flyStep(&fl, at, (const float[3]){ 0, 0, 1 }, 0, at); boatStep(&bo, at); } }
        R.keep = sk; R.keepSize = sizeof(SkyKey); R.keepCap = (uint32_t)kept.cap; R.keepHead = (uint32_t)kept.head; R.keeps = (uint32_t)kept.n; int states = 0, bent = 0;
        f = save(&R, &n, 512); CHECK(rpyOpen(&T, f, n) && !T.keeps); g = save(&R, &m, 7); CHECK(n == m && !memcmp(f, g, n)); free(g);
        CHECK(rpyOpen(&T, f, n) && T.evs == P.evs && T.evSeed == P.evSeed && T.pins == P.pins && (!P.evs || !memcmp(T.ev, P.ev, P.evs * 4)) && (!P.pins || !memcmp(T.pin, P.pin, P.pins * 14)));
        CHECK(T.knocks == (uint32_t)K.n && !memcmp(T.knock, km, T.knocks * sizeof *km)); if (getenv("KEEP")) { char nm[32]; snprintf(nm, sizeof nm, "new%d.rpy", a); FILE *o = fopen(nm, "wb"); fwrite(f, 1, n, o); fclose(o); }
        CHECK(rpyOpenRec(&T, &R) && T.evs == P.evs && T.pins == P.pins && T.knocks == (uint32_t)K.n);
        { static uint32_t mem2[96 * 256]; CHECK(rpyRecInit(&Q, mem2, sizeof mem2, RPY_RING)); while (!rpyRecCopy(&Q, &T, 500)) ; CHECK(Q.evs == P.evs && Q.pins == P.pins); g = save(&Q, &m, 512); CHECK(rpyOpen(&T, g, m) && T.evs == P.evs && T.pins == P.pins); free(g); }
        for (size_t room = 1500; room < n + 512; room += 700) if (rpyRecFit(&S, &R, room)) { fits++; g = save(&S, &m, 512); CHECK(m <= room); CHECK(rpyOpen(&T, g, m)); CHECK(T.evs == P.evs); CHECK(T.knocks == (K.n < (int)(room / 128) ? (uint32_t)K.n : (uint32_t)(room / 128)) && (!T.knocks || !memcmp(T.knock + T.knocks - 1, km + K.n - 1, sizeof *km))); less += T.pins != P.pins; if (fits % 4 == 1) use(&T, 6);
            const SkyKey *want = T.first ? skyFrom(&kept, T.first) : NULL; CHECK(T.keeps == (want != NULL)); if (T.keeps) { states++; CHECK(T.keepSize == sizeof(SkyKey) && !memcmp(T.keep, want, sizeof(SkyKey)) && skyKeyOk(T.keep, city) && !skyKeyOk(T.keep, (city + 1) % 3));
                for (int i = 0; i < 12; i++) { uint32_t s; memcpy(work, g, m); for (int j = rand() % 3; j >= 0; j--) ((uint8_t *)work)[m - 1 - (size_t)rand() % (i & 1 ? 528 : 40)] = (uint8_t)(rand() | (i % 3 ? 0 : 0x7f)); s = crc((uint8_t *)work, m); work[2] = s; if (rpyOpen(&T, work, m) && T.keeps) { int ok = skyKeyOk(T.keep, city); bent += !ok; if (ok && i < 3) use(&T, 2); } } }
            free(g); }
        for (int i = 0; i < 300; i++) { size_t at = 16 + (size_t)rand() % (n - 16); f[at] ^= 0x10; if (!rpyOpen(&T, f, n)) refused++; f[at] ^= 0x10; }
        CHECK(refused == 300); for (int i = 0; i < 60; i++) CHECK(!rpyOpen(&T, f, (size_t)rand() % n));
        size_t tail = (P.evs ? 16 + P.evs * 4 : 0) + (P.pins ? 16 + ((P.pins * 14 + 3) & ~3u) : 0) + (K.n ? 16 + (size_t)K.n * sizeof *km : 0);
        for (int i = 0; i < 250 && tail; i++) {                              /* damaged, but with the right CRC */
            uint32_t s; memcpy(work, f, n); for (int j = rand() % 4; j >= 0; j--) ((uint8_t *)work)[n - 1 - (size_t)rand() % tail] = (uint8_t)rand();
            s = crc((uint8_t *)work, n); work[2] = s; if (rpyOpen(&T, work, n)) { opened++; if (i % 5 == 0) use(&T, 2); }
        }
        CHECK(!tail || opened); printf("states of aircraft and boats: %d files, %d damaged ones refused\n", states, bent); printf("%s: %zu bytes, events %u words, pins %u; knocks %d; again %zu; trimmed %d times (%d without the pins); damaged: %d of 300 refused, %d of 250 with a right CRC opened and used\n", v[a], len, P.evs, P.pins, K.n, n, fits, less, refused, opened); free(f);
    }
    printf(bad ? "NG\n" : "OK\n"); return bad != 0;
}
#endif
