/* リプレイの追加機能のPC試験(docs/REPLAY2.md)。本物の drive.c を動かして記録し、再生と比べる。
 * replay2_test acts xx.cl2 xx.wal 種 xx.trf xx.prp [分]     ほかの車の記録: 大きさ、誤差、小物の当たり方、壊れたファイル
 * replay2_test coarse xx.cl2 xx.wal 種            間隔を替えた小さいファイル、後ろだけの保存 */
#include <stdlib.h>
#include "../src/dc/viewer/drive.c"
#include "../src/dc/ctpack.h"
static void *rd(const char *fn, size_t *n, size_t room) { FILE *f = fopen(fn, "rb"); if (!f) { printf("%s?\n", fn); exit(2); } fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); rewind(f); void *p = aligned_alloc(32, (*n + room + 31) & ~(size_t)31); if (fread(p, 1, *n, f) != *n) exit(2); fclose(f); return p; }
static RpyPlay P; static RpyRec R; static int bad;
#define CHECK(x) do { if (!(x)) { bad++; if (bad < 20) printf("  NG line %d: %s\n", __LINE__, #x); } } while (0)
static float ad(int a, int b) { return fabsf((float)(int16_t)(a - b)) * (360.f / 65536.f); }
static int cmpf(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
static void loadCity(char **v) { size_t n, w; void *col = rd(v[2], &n, 4 << 20), *wal = rd(v[3], &w, 0); if (!drive_load(col, n + (4 << 20), n) || !drive_walls(wal, w)) exit(2); }
static void startAt(int car) { if (!nSpot) { float o[3] = { 0 }, b[3] = { 0, 0, -1 }; drive_start(car, o, b); return; } const int16_t *s = spot + 3 * (rand() % nSpot); float p[3] = { s[0], s[1], s[2] }, a[3] = { 1, 0, 0 }; drive_start(car, p, a); }
/* 道の点を追いながら、時々ドリフト、ダッシュ、後退 */
static int pilot(int i) {
    static int stuck, steer = 128, mode; float best = 1e18f; int j, to = -1, back;
    if (i % 20 == 0) {
        if (!nSpot) steer = rand() % 256;       /* 専用マップ: でたらめに走る */
        for (j = 0; j < nSpot; j++) { float dx = spot[j*3] - C.pos.x, dz = spot[j*3+2] - C.pos.z, d = dx*dx + dz*dz, f = dx*sinf(angf(C.rot[1])) + dz*cosf(angf(C.rot[1])); if (f > 0 && d > 150.f*150.f && fabsf(spot[j*3+1] - C.pos.y) < 150.f && d < best) { best = d; to = j; } }
        if (to >= 0) { int want = atanAng(spot[to*3] - C.pos.x, spot[to*3+2] - C.pos.z), e = s16(want - C.rot[1]); steer = 128 + e / 60; steer = steer < 0 ? 0 : steer > 255 ? 255 : steer; }
        mode = rand() % 10;
        if (havePeople) {       /* 小物をねらう */
            const Prop *t = NULL; best = 600.f * 600.f; for (j = 0; j < PROP_SLOTS; j++) { const Prop *q = &props.prop[j]; float dx = q->hit.pos.x - C.pos.x, dz = q->hit.pos.z - C.pos.z, d = dx*dx + dz*dz, f = dx*sinf(angf(C.rot[1])) + dz*cosf(angf(C.rot[1])); if (q->state >= 0 && f > 0 && f*f > d*.6f && d < best) { best = d; t = q; } }
            if (t) { int want = atanAng(t->hit.pos.x - C.pos.x, t->hit.pos.z - C.pos.z), e = s16(want - C.rot[1]); steer = 128 + e / 40; steer = steer < 0 ? 0 : steer > 255 ? 255 : steer; }
        }
    }
    stuck = fabsf(C.speed) < .5f ? stuck + 1 : stuck > 100 ? stuck - 1 : 0; if (stuck > 180) stuck = 0;
    back = stuck > 60; return drive_step(back ? 255 - steer : steer, 255, mode == 9 ? 200 : 0, !back, back || mode == 8, mode == 7);
}
static void *save(const RpyRec *r, size_t *len) { size_t n = rpySaveSize(r), at = 0, k; uint8_t *b = aligned_alloc(32, (n + 31) & ~(size_t)31); while ((k = rpySaveRead(r, at, b + at, 512))) at += k; CHECK(at == n); *len = n; return b; }

enum { N = 36000 };
static RpyCar logc[N];
static int coarseTest(char **v) {
    static uint32_t mem[256 * 256], mem2[256 * 256]; static float ep[N], er[N]; static RpyRec S, T1; int i, k, s, cut = 1; loadCity(v); srand((unsigned)atoi(v[4])); startAt(rand() % 12);
    CHECK(rpyRecInit(&R, mem, sizeof mem, RPY_RING) == 256);
    for (i = 0; i < N; i++) { cut |= pilot(i); drive_replay_get(&logc[i]); logc[i].aux[0] = i / 500; logc[i].aux[1] = N - i; rpyRecTick(&R, &logc[i], cut); cut = 0; }
    rpyRecEnd(&R); size_t full = rpySaveSize(&R);
    for (s = 4; s <= 8; s++) {
        size_t n; void *f; RpyCar q; double sum = 0; int m = 0;
        CHECK(rpyOpenRec(&P, &R)); CHECK(rpyRecInit(&S, mem2, sizeof mem2, RPY_RING)); S.step = s; S.tick = P.first; i = 0; while (!rpyRecCopy(&S, &P, 500)) i++;
        CHECK(S.tick == P.end + 1); f = save(&S, &n); k = rpyOpen(&P, f, n); if (s == 4 || s == 8) CHECK(k); else { CHECK(!k); rpyOpenRec(&P, &S); }
        CHECK(P.first == 0 && P.end == N - 1);
        for (i = (int)P.first; i <= (int)P.end; i++, m++) { rpySeek(&P, (float)i, &q); float d[3] = { q.pos[0] - logc[i].pos[0], q.pos[1] - logc[i].pos[1], q.pos[2] - logc[i].pos[2] }; ep[m] = sqrtf(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]); sum += ep[m]; er[m] = 0; for (k = 0; k < 3; k++) { float e = ad(q.rot[k], logc[i].rot[k]); if (e > er[m]) er[m] = e; } }
        qsort(ep, (size_t)m, 4, cmpf); qsort(er, (size_t)m, 4, cmpf);
        printf("%s 間隔%d: %zu B (元の%.0f%%, %.0f B/秒) 位置 平均%.2f 99%%=%.2f 最大%.1f 角度 99%%=%.1f 最大%.0f\n", v[2] + strlen(v[2]) - 6, s, n, 100. * n / full, n / 600., sum / m, ep[m*99/100], ep[m-1], er[m*99/100], er[m-1]); free(f);
    }
    for (k = 1; k < 200; k += 7) { size_t n, lim = (size_t)k * 1000; void *f; RpyCar q; i = rpyRecFit(&T1, &R, lim); CHECK((i == 0) == (lim < 1088)); if (!i) continue; f = save(&T1, &n); CHECK(n <= lim && (n + 1024 > lim || i == (int)R.count)); CHECK(rpyOpen(&P, f, n)); CHECK(P.end == N - 1 && P.end - P.first == rpyRecTicks(&T1)); rpySeek(&P, (float)P.first, &q); CHECK(fabsf(q.pos[0] - logc[P.first].pos[0]) < 1); free(f); }
    return bad != 0;
}

/* ---- ほかの車 */
typedef struct { int id, type, flags, slot; float pos[3], yaw; } Truth;
static Truth *truth; static int *tn; static PropEvent *evLog; static int *evTick; enum { EVMAX = 20000 };
typedef struct { int tick, item; float pos[3]; } PropHitLog; static PropHitLog ph[2][EVMAX]; static int nph[2];
static float home(const Prop *q) { const PrpItem *it = (const PrpItem *)(const void *)((const char *)props.h + props.h->oItem) + q->item; float x = q->hit.pos.x - it->x, z = q->hit.pos.z - it->z; return x*x + z*z; }
static void watchProps(int run, int tick) {       /* 置き場所から 0.3m 以上動いた小物を書き留める */
    static uint8_t was[PROP_SLOTS]; static uint32_t it[PROP_SLOTS]; int i; if (!havePeople) return; if (tick == 0) memset(was, 0, sizeof was);
    for (i = 0; i < PROP_SLOTS; i++) { const Prop *q = &props.prop[i]; int m; if (q->state < 0) { was[i] = 0; continue; } m = home(q) > 9.f; if (it[i] != q->item) { it[i] = q->item; was[i] = 0; }
        if (m && !was[i] && nph[run] < EVMAX) { PropHitLog *l = &ph[run][nph[run]++]; l->tick = tick; l->item = (int)q->item; memcpy(l->pos, &q->hit.pos, 12); } was[i] = (uint8_t)m; }
}
static int actsTest(int argc, char **v) {
    static uint32_t mem[256 * 256], amem[256 * 256]; static RpaRec A; static RpaPlay AP; static RpaCar l[RPA_MAX]; static float e[3][400000]; static double near_[3]; int ne[3] = { 0 }, i, k, j, cut = 1, n, most = 0, minutes = argc > 7 ? atoi(v[7]) : 10, ticks = minutes * 3600; double sum = 0; long cars = 0, wrong = 0, missing = 0, extra = 0; size_t len; void *f;
    if (ticks > N) ticks = N;
    loadCity(v); srand((unsigned)atoi(v[4])); if (!strcmp(v[5], "rush")) { if (!drive_rush(7)) return 1; } else { size_t tl; void *t = rd(v[5], &tl, 0); if (!drive_traffic(t, tl, 7)) return 1; }
    if (strcmp(v[6], "-")) { size_t pl; uint8_t *p = rd(v[6], &pl, 0); const ctpk_header_t *h = (const void *)p; if (!drive_people(p + h->reserved[0], h->reserved[1], NULL)) { printf("prp?\n"); return 1; } }
    truth = calloc((size_t)N / 4 * RPA_MAX, sizeof *truth); tn = calloc(N, 4); (void)evLog; (void)evTick;
    startAt(8); CHECK(rpyRecInit(&R, mem, sizeof mem, RPY_RING)); CHECK(rpaRecInit(&A, amem, sizeof amem) == 256);
    for (i = 0; i < ticks; i++) {
        if (havePeople && getenv("PROPS") && i % 600 == 599) { const PrpGroup *g = (const PrpGroup *)(const void *)((const char *)props.h + props.h->oGroup) + rand() % (int)props.h->groups; float an = (float)(rand() % 628) * .01f, y, p3[3] = { g->x - 300.f*sinf(an), g->y + 20.f, g->z - 300.f*cosf(an) }, a3[3] = { sinf(an), 0, cosf(an) }; if (groundAt(&W, V(p3[0], p3[1], p3[2]), 60.f, &y) != -1) { p3[1] = y; drive_start(8, p3, a3); cut = 1; } }
        cut |= pilot(i); drive_replay_get(&logc[i]); rpyRecTick(&R, &logc[i], cut); cut = 0; watchProps(0, i);
        if (i % 4 == 0) { n = drive_acts_get(l, RPA_MAX); if (n > most) most = n; rpaRecTick(&A, (uint32_t)i, logc[i].pos, l, n); cars += n; tn[i / 4] = n; for (k = 0; k < n; k++) { Truth *t = &truth[i / 4 * RPA_MAX + k]; t->id = l[k].id; t->type = l[k].type; t->flags = l[k].flags; memcpy(t->pos, l[k].pos, 12); t->yaw = atan2f(l[k].fwd[0], l[k].fwd[2]) * 57.2958f; } }
    }
    { int hp = 0; for (i = 0; i < ticks; i++) hp += (logc[i].hit & RPY_HIT_PROP) != 0; printf("小物 %d 個、当たったティック %d\n", (int)props.alive, hp); }
    rpyRecEnd(&R); size_t one = rpySaveSize(&R); rpaRecEnd(&A); R.acts = &A; size_t both = rpySaveSize(&R); f = save(&R, &len); CHECK(rpyOpen(&P, f, len)); if (getenv("DUMP")) { FILE *o = fopen(getenv("DUMP"), "wb"); fwrite(f, 1, len, o); fclose(o); } CHECK(P.acts); CHECK(rpaOpen(&AP, P.act, P.actCap, P.actHead, P.acts));
    printf("%s %d分: 自車 %zu B (%.0f B/秒) + ほかの車 %zu B (%.0f B/秒)。平均 %.1f 台、最大 %d 台、点 %u、現れた %u、記録できず %u\n", v[2] + strlen(v[2]) - 6, minutes, one, one * 60. / ticks, both - one, (both - one) * 60. / ticks, cars * 4. / ticks, most, A.keys, A.news, A.lost);
    for (i = 0; i < ticks - 4; i += 4) {           /* 種類と近さで対応させる */
        int m = rpaAt(&AP, (float)i, l, RPA_MAX), used[RPA_MAX] = { 0 };
        for (k = 0; k < tn[i / 4]; k++) {
            const Truth *t = &truth[i / 4 * RPA_MAX + k]; int b = -1; float bd = 60.f * 60.f, dp = 0;
            for (j = 0; j < m; j++) if (!used[j] && l[j].type == t->type) { float d = 0; for (int q = 0; q < 3; q++) d += (l[j].pos[q] - t->pos[q]) * (l[j].pos[q] - t->pos[q]); if (d < bd) { bd = d; b = j; } }
            if (b < 0) { missing++; if (getenv("SHOW")) printf("   時刻 %d 番号 %d 種類 %d なし 距離 %.0f 旗 %x\n", i, t->id, t->type, sqrtf((t->pos[0]-logc[i].pos[0])*(t->pos[0]-logc[i].pos[0])+(t->pos[2]-logc[i].pos[2])*(t->pos[2]-logc[i].pos[2])), t->flags); continue; } used[b] = 1;
            for (int q = 0; q < 3; q++) dp += (t->pos[q] - logc[i].pos[q]) * (t->pos[q] - logc[i].pos[q]);
            dp = sqrtf(dp); int z = dp < 200.f ? 0 : dp < 600.f ? 1 : 2; bd = sqrtf(bd); if (bd > 15.f && getenv("SHOW")) printf("   時刻 %d 種類 %d ずれ %.1f 距離 %.0f 旗 %x\n", i, t->type, bd, dp, t->flags); if (ne[z] < 400000) e[z][ne[z]++] = bd; near_[z] += bd; sum += bd; if (((l[b].flags ^ t->flags) & 15)) wrong++;
        }
        for (j = 0; j < m; j++) extra += !used[j];
    }
    for (k = 0; k < 3; k++) { qsort(e[k], (size_t)ne[k], 4, cmpf); if (ne[k]) printf("  %s: %d 件、位置の誤差 平均 %.2f 99%%=%.2f 最大 %.1f\n", k == 0 ? "20m 以内" : k == 1 ? "20〜60m" : "60m より遠い", ne[k], near_[k] / ne[k], e[k][ne[k] * 99 / 100], e[k][ne[k] - 1]); }
    printf("  見えない %ld、余分 %ld (のべ %ld 台中)、ランプの違い %ld\n", missing, extra, cars, wrong);
    CHECK(missing * 200 < cars); CHECK(extra * 200 < cars);
    if (havePeople) for (int mode = 0; mode < 2; mode++) {    /* 小物: 記録した自車で走り直す。mode 0 = ほかの車は記録から、1 = いつもの一般車 */
        RpyCar q; int same = 0, close = 0; static char hit2[EVMAX]; double dt = 0; memset(hit2, 0, sizeof hit2); nph[1] = 0; if (havePeople) propsReset(&props); if (!strcmp(v[5], "rush")) drive_rush(99); else { size_t tl; void *t = rd(v[5], &tl, 0); drive_traffic(t, tl, 99); } drive_start(8, logc[0].pos, (float[3]){ 1, 0, 0 });
        rpySeek(&P, (float)P.first, &q);
        for (i = 0; i < ticks - 1; i++) { int r = rpyAdvance(&P, i ? 1.f : 0, &q); if (mode == 0) drive_replay_acts(&AP, P.tick); drive_replay_step(&q, (r & RPY_CUT) != 0); watchProps(1, i); }
        for (k = 0; k < nph[0]; k++) for (j = 0; j < nph[1]; j++) if (!hit2[j] && ph[0][k].item == ph[1][j].item && abs(ph[0][k].tick - ph[1][j].tick) < 120) { hit2[j] = 1; same++; dt += abs(ph[0][k].tick - ph[1][j].tick); close += abs(ph[0][k].tick - ph[1][j].tick) <= 2; break; }
        printf("  小物(%s): 記録中に動いた %d、再生で動いた %d、同じ物 %d (うち 2 ティック以内 %d、平均 %.1f)\n", mode ? "いつもの一般車" : "車は記録から", nph[0], nph[1], same, close, same ? dt / same : 0);
    }
    { uint8_t *g = aligned_alloc(32, (len + 31) & ~(size_t)31); int ok = 0, rounds = getenv("FUZZ") ? atoi(getenv("FUZZ")) : 300;      /* 壊れた区画。CRC は合わせたことにして、直接 rpaOpen へ */
      const size_t at = one + 16, na = len - at; for (i = 0; i < rounds; i++) { memcpy(g, (uint8_t *)f + at, na); for (k = 1 + rand() % 40; k > 0; k--) g[(size_t)rand() % na] = (uint8_t)rand(); if (i % 2) for (k = 0; k < 50; k++) g[(size_t)(rand() % (int)(na / 1024)) * 1024 + 20 + (size_t)rand() % 60] = (uint8_t)rand();
        if (!rpaOpen(&AP, g, (uint32_t)(na / 1024), 0, (uint32_t)(na / 1024))) continue; ok++; for (k = 0; k < (int)(na / 1024) * 3; k++) { float t = (float)(rand() % ticks); n = rpaAt(&AP, t, l, RPA_MAX); CHECK(n <= RPA_MAX); if (k % 8 == 0) { drive_replay_acts(&AP, t); drive_replay_step(&logc[(int)t], 0); } } }
      printf("  壊れたファイル %d 本中 %d 本が開き、どれも最後まで読めた\n", rounds, ok); free(g); }
    for (k = 3; k < 300; k += 17) { RpyRec S; size_t m; void *g; i = rpyRecFit(&S, &R, (size_t)k * 1000); if (!i) continue; g = save(&S, &m); CHECK(m <= (size_t)k * 1000); CHECK(rpyOpen(&P, g, m)); if (P.acts) { CHECK(rpaOpen(&AP, P.act, P.actCap, P.actHead, P.acts)); n = rpaAt(&AP, (float)P.first, l, RPA_MAX); CHECK(n > 0 || tn[P.first / 4] == 0); n = rpaAt(&AP, (float)P.end - 1, l, RPA_MAX); CHECK(n > 0 || tn[P.end / 4] == 0); } free(g); }
    return bad != 0;
}
int main(int c, char **v) {
    int r = 1; if (c > 4 && !strcmp(v[1], "coarse")) r = coarseTest(v);
    if (c > 6 && !strcmp(v[1], "acts")) r = actsTest(c, v);
    if (r) printf("NG %s\n", v[1]); return r;
}
