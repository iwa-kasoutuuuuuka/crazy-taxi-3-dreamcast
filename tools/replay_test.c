/* replay_ref.c のPC試験。tools/setup/replay_build.sh がビルドする。本物の drive.c を動かして記録し、元と比べる。
 * replay_test road  xx.cl2 xx.wal 名前.rpy [絵.ppm]   付属リプレイが道の上にあるか、全視点のカメラが有限か
 * replay_test drive xx.cl2 xx.wal 種                  自動運転10分の記録: 大きさ、誤差、溢れ、保存と読み込み
 * replay_test traffic xx.cl2 xx.wal xx.trf             一般車を保存せず計算し直した時のずれ
 * replay_test bad   名前.rpy                          壊れたファイル、NaN */
#include <stdlib.h>
#include "../src/dc/viewer/drive.c"
#include "../src/reference/replay_glue.h"
static void *rd(const char *fn, size_t *n, size_t room) { FILE *f = fopen(fn, "rb"); if (!f) { printf("%s?\n", fn); exit(2); } fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); rewind(f); void *p = aligned_alloc(32, (*n + room + 31) & ~(size_t)31); if (fread(p, 1, *n, f) != *n) exit(2); fclose(f); return p; }
static RpyPlay P; static RpyRec R; static int bad;
#define CHECK(x) do { if (!(x)) { bad++; printf("  NG line %d: %s\n", __LINE__, #x); } } while (0)
static int fin(const float *f, int n) { uint32_t u; while (n--) { memcpy(&u, f + n, 4); if ((u & 0x7f800000u) == 0x7f800000u) return 0; } return 1; }
static int carOk(const RpyCar *c) { return fin(c->pos, 3) && fin(c->sus, 4) && fin(c->axle, 2) && fin(&c->rpm, 1) && fin(c->slip, 2) && fin(c->vel, 3) && fin(&c->speed, 1) && fin(c->spin, 2) && c->car >= 0 && c->car < 15; }
static float ad(int a, int b) { return fabsf((float)(int16_t)(a - b)) * (360.f / 65536.f); }
static int cmpf(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
static void loadCity(char **v) { size_t n, w; void *col = rd(v[2], &n, 4 << 20), *wal = rd(v[3], &w, 0); if (!drive_load(col, n + (4 << 20), n) || !drive_walls(wal, w)) exit(2); }

static int road(int c, char **v) {
    size_t n; void *f = rd(v[4], &n, 0); RpyCar q; int tick, none = 0, total = 0, air = 0, far = 0, wall = 0, scene = 0, r, cams = 0, i; static float h[20000]; int nh = 0; float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
    CHECK(rpyOpen(&P, f, n)); if (bad) return 1;
    for (tick = (int)P.first; tick <= (int)P.end; tick++) {
        float y; r = rpySeek(&P, (float)tick, &q); CHECK(carOk(&q)); scene += r & RPY_CUT; total++;
        for (i = 0; i < 2; i++) { float x = q.pos[i*2]; if (x < lo[i]) lo[i] = x; if (x > hi[i]) hi[i] = x; }
        if (!q.grounded) { air++; continue; }
        r = groundAt(&W, V(q.pos[0], q.pos[1], q.pos[2]), 5.f, &y); if (r == -1) { none++; continue; }
        if (BAD(r)) wall++;
        y = q.pos[1] - y; if (nh < 20000) h[nh++] = y; if (y < -1.f || y > 8.f) { far++; if (getenv("SHOW")) printf("  %d y=%.1f 高さ %.1f 場面 %d vy=%.1f\n", tick, q.pos[1], y, (int)q.aux[3], q.vel[1]); }
    }
    qsort(h, (size_t)nh, 4, cmpf);
    printf("%-26s 場面%3d %5dティック 空中%5d 地面なし%3d 壁の上%3d 高さの外れ%3d  地面からの高さ 1%%=%.2f 中央=%.2f 99%%=%.2f 最大=%.2f\n", strrchr(v[4], '/') + 1, scene, total, air, none, wall, far, h[nh/100], h[nh/2], h[nh*99/100], h[nh-1]);
    for (int view = 0; view < RPC_COUNT; view++) {                      /* 全部の視点 */
        RpyCam k; float e[3], t[3], roll, fov, d, mx = 0, mn = 1e9f; int under = 0; rpyCamInit(&k, 1); CHECK(rpyOpen(&P, f, n));
        for (tick = (int)P.first, i = 0; tick <= (int)P.end; tick += 1, i++) {
            r = rpyAdvance(&P, i ? 1.f : 0, &q); if (r & RPY_CUT) { rpyCamScene(&k, &P); if (view != RPC_FIXED && view != RPC_PATH) rpyCamView(&k, view, 0); }
            if (view == RPC_SIDE && i % 100 == 99) rpyCamKey(&k, 1u << (i / 100 % 4)); 
            if ((view == RPC_ORBIT || view == RPC_ROAD) && i % 200 == 199) rpyCamKey(&k, i / 200 % 3 ? RPK_UP : RPK_LEFT);
            drive_replay_set(&q, (r & RPY_CUT) != 0); drive_replay_camera(&k, &q, &P, e, t, &roll, &fov);
            CHECK(fin(e, 3) && fin(t, 3) && fin(&roll, 1) && fov >= 4.9f && fov <= 65.1f); if (bad > 20) return 1;
            d = sqrtf((e[0]-q.pos[0])*(e[0]-q.pos[0]) + (e[1]-q.pos[1])*(e[1]-q.pos[1]) + (e[2]-q.pos[2])*(e[2]-q.pos[2])); if (d > mx) mx = d; if (d < mn) mn = d; { float y; under += groundAt(&W, V(e[0], e[1], e[2]), 0, &y) == -1 || y > e[1]; } cams++;
        }
        if (c > 6) printf("   視点%d 車からの距離 %.0f〜%.0f 地面の下 %d\n", view, mn, mx, under);
    }
    if (c > 5) {                                                        /* 上から見た絵 */
        int w = 1400, hh, x, y; float s, m = 300; lo[0] -= m; lo[1] -= m; hi[0] += m; hi[1] += m; s = (hi[0] - lo[0]) / (float)w; if ((hi[1] - lo[1]) / 1400.f > s) s = (hi[1] - lo[1]) / 1400.f;
        w = (int)((hi[0] - lo[0]) / s); hh = (int)((hi[1] - lo[1]) / s); uint8_t *im = calloc((size_t)w * hh, 3); FILE *o;
        for (y = 0; y < hh; y++) for (x = 0; x < w; x++) { float g; int a = groundAt(&W, V(lo[0] + x*s, 1e5f, lo[1] + y*s), 0, &g); uint8_t *p = im + (y*w + x)*3; if (a < 0) continue; if (a == 0 || a == 12 || a == 16 || a == 18) p[0] = p[1] = p[2] = 110; else if (BAD(a)) { p[0] = 70; p[1] = p[2] = 40; } else { p[0] = (uint8_t)(60 + a*2); p[1] = 80; p[2] = (uint8_t)(110 - a*3); } }
        CHECK(rpyOpen(&P, f, n));
        for (tick = (int)P.first; tick <= (int)P.end; tick++) { int dx, dy; r = rpySeek(&P, (float)tick, &q); x = (int)((q.pos[0] - lo[0]) / s); y = (int)((q.pos[2] - lo[1]) / s); int big = r & RPY_CUT ? 5 : 1;
            for (dy = -big; dy <= big; dy++) for (dx = -big; dx <= big; dx++) if (x+dx >= 0 && x+dx < w && y+dy >= 0 && y+dy < hh) { uint8_t *p = im + ((y+dy)*w + x+dx)*3; if (big == 5) { p[0] = 40; p[1] = 255; p[2] = 60; } else { p[0] = 255; p[1] = q.grounded ? 220 : 60; p[2] = q.grounded ? 0 : 255; } } }
        o = fopen(v[5], "wb"); fprintf(o, "P6 %d %d 255\n", w, hh); fwrite(im, 3, (size_t)w * hh, o); fclose(o); free(im);
    }
    free(f); return bad != 0;
}
static size_t save(void **o) { size_t n = rpySaveSize(&R), at = 0, k; uint8_t *b = aligned_alloc(32, (n + 31) & ~(size_t)31); while ((k = rpySaveRead(&R, at, b + at, 777))) at += k; CHECK(at == n); *o = b; return n; }
static int driveTest(char **v) {
    enum { N = 36000 }; static RpyCar log[N]; static uint32_t mem[200 * 256], small[24 * 256]; static RpyRec S, Q; static uint8_t cutAt[N + 8]; int i, k, steer = 128, falls = 0, cut = 1, mode = 0; void *file; size_t n; static float ep[N], er[N];
    loadCity(v); srand((unsigned)atoi(v[4])); const int16_t *s = spot + 3 * (rand() % nSpot); float p[3] = { s[0], s[1], s[2] }, a[3] = { 1, 0, 0 }; drive_start(rand() % 15, p, a);
    CHECK(rpyRecInit(&R, mem, sizeof mem, RPY_RING) == 200); CHECK(rpyRecInit(&S, small, sizeof small, RPY_RING) == 24); CHECK(rpyRecInit(&Q, small, 1024, RPY_STOP) == 0);
    static uint32_t m3[24 * 256]; CHECK(rpyRecInit(&Q, m3, sizeof m3, RPY_STOP) == 24);
    for (i = 0; i < N; i++) {                                           /* 道の点を追いながら、時々ドリフト、ダッシュ、後退 */
        static int stuck; float best = 1e18f; int j, to = -1; if (i % 20 == 0) { for (j = 0; j < nSpot; j++) { float dx = spot[j*3] - C.pos.x, dz = spot[j*3+2] - C.pos.z, d = dx*dx + dz*dz, f = dx*sinf(angf(C.rot[1])) + dz*cosf(angf(C.rot[1])); if (f > 0 && d > 150.f*150.f && fabsf(spot[j*3+1] - C.pos.y) < 150.f && d < best) { best = d; to = j; } }
            if (to >= 0) { int want = atanAng(spot[to*3] - C.pos.x, spot[to*3+2] - C.pos.z), e = s16(want - C.rot[1]); steer = 128 + e / 60; steer = steer < 0 ? 0 : steer > 255 ? 255 : steer; } mode = rand() % 10; }
        stuck = fabsf(C.speed) < .5f ? stuck + 1 : stuck > 100 ? stuck - 1 : 0; if (stuck > 180) stuck = 0;
        int back = stuck > 60; cut |= drive_step(back ? 255 - steer : steer, 255, mode == 9 ? 200 : 0, !back, back || mode == 8, mode == 7);
        drive_replay_get(&log[i]); log[i].aux[0] = i / 500; log[i].aux[1] = i / 60; cutAt[i] = (uint8_t)cut; falls += cut;
        rpyRecTick(&R, &log[i], cut); rpyRecTick(&S, &log[i], cut); rpyRecTick(&Q, &log[i], cut); cut = 0;
        if (i == N / 2) { CHECK(rpyOpenRec(&P, &R)); }                  /* 途中で見てもよい */
    }
    rpyRecEnd(&R); rpyRecEnd(&S); rpyRecEnd(&Q); n = save(&file); CHECK(rpyOpen(&P, file, n)); CHECK(P.first == 0 && P.end == N - 1);
    double sum = 0; int hitA = 0, hitB = 0, state = 0; RpyCar q;
    for (i = 0; i < N; i++) {
        rpySeek(&P, (float)i, &q); CHECK(carOk(&q)); float d[3] = { q.pos[0] - log[i].pos[0], q.pos[1] - log[i].pos[1], q.pos[2] - log[i].pos[2] }; ep[i] = sqrtf(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]); sum += ep[i];
        er[i] = 0; for (k = 0; k < 3; k++) { float e = ad(q.rot[k], log[i].rot[k]); if (e > er[i]) er[i] = e; }
        state += q.gear != log[i].gear || q.dash != log[i].dash || q.grounded != log[i].grounded; CHECK(q.aux[0] == log[i / 4 * 4].aux[0] || cutAt[i]); if (bad > 20) return 1; if (ep[i] > 5 && getenv("SHOW")) printf("  %d ずれ %.1f 当たり %x %x 直前の動き %.1f %.1f %.1f\n", i, ep[i], log[i].hit, log[i ? i-1 : 0].hit, log[i].pos[0]-log[i-1].pos[0], log[i].pos[1]-log[i-1].pos[1], log[i].pos[2]-log[i-1].pos[2]);
    }
    { float dt[] = {1, 3.5f, 8}; for (k = 0; k < 3; k++) { hitA = hitB = 0; for (i = 0; i < N; i++) hitA += log[i].hit != 0 && (i == 0 || !log[i-1].hit); CHECK(rpyOpen(&P, file, n)); int r = 0; for (i = 0; !(r & RPY_ATEND); i++) { r = rpyAdvance(&P, dt[k], &q); hitB += q.hit != 0; } CHECK(hitA == 0 || hitB > 0); while (!(r & RPY_ATSTART)) { r = rpyAdvance(&P, -dt[k], &q); CHECK(carOk(&q)); } CHECK(P.tick == 0); if (k == 0) printf("  当たり %d 回 → 再生で当たりのあるティック %d\n", hitA, hitB); } }
    qsort(ep, N, 4, cmpf); qsort(er, N, 4, cmpf);
    printf("%s 種%s: 10分 復帰%d %zuバイト(%.0fB/秒, 200KBで%.1f分, 90KBで%.1f分) 位置の誤差 平均%.3f 99%%=%.3f 最大%.2f  角度 99%%=%.2f 最大%.1f度  状態の違うティック%.1f%%\n", v[2], v[4], falls, n, n / 600., 200*1024 / (n / 600.) / 60, 90*1024 / (n / 600.) / 60, sum / N, ep[N*99/100], ep[N-1], er[N*99/100], er[N-1], 100. * state / N);
    CHECK(rpyOpenRec(&P, &S)); CHECK(P.end == N - 1 && P.first > 0 && S.count == 24); for (i = (int)P.first, k = 0; i < N; i++) { rpySeek(&P, (float)i, &q); float d = fabsf(q.pos[0] - log[i].pos[0]) + fabsf(q.pos[2] - log[i].pos[2]); if (d > 3.f) k++; } CHECK(k < 20); printf("  輪(24KB): 残ったのは %.1f 分, ずれ3以上 %d\n", (N - P.first) / 3600., k);
    CHECK(rpyOpenRec(&P, &Q)); CHECK(Q.full && P.first == 0); printf("  止める(24KB): %.1f 分で停止\n", P.end / 3600.);
    { void *f2; RpyRec keep = R; R = S; size_t n2 = save(&f2); R = keep; CHECK(rpyOpen(&P, f2, n2)); free(f2); } free(file); return bad != 0;
}
/* 一般車を保存せず、同じ種と再生した車で計算し直した時のずれ */
static int trafTest(char **v) {
    enum { N = 7200 }; static uint32_t mem[200 * 256]; static struct { float p[TF_MAX][3]; int32_t serial[TF_MAX]; uint8_t on[TF_MAX]; } log[N]; size_t n; int i, k; RpyCar q; loadCity(v); void *trf = rd(v[4], &n, 0);
    CHECK(drive_traffic(trf, n, 7)); srand(5); const int16_t *s = spot + 3 * (rand() % nSpot); float p[3] = { s[0], s[1], s[2] }, a[3] = { 1, 0, 0 }; drive_start(3, p, a); rpyRecInit(&R, mem, sizeof mem, RPY_RING); int steer = 128;
    for (i = 0; i < N; i++) {
        if (i % 20 == 0) { float best = 1e18f; int j, to = -1; for (j = 0; j < nSpot; j++) { float dx = spot[j*3] - C.pos.x, dz = spot[j*3+2] - C.pos.z, d = dx*dx + dz*dz, f = dx*sinf(angf(C.rot[1])) + dz*cosf(angf(C.rot[1])); if (f > 0 && d > 150.f*150.f && d < best) { best = d; to = j; } }
            if (to >= 0) { int e = s16(atanAng(spot[to*3] - C.pos.x, spot[to*3+2] - C.pos.z) - C.rot[1]); steer = 128 + e / 60; steer = steer < 0 ? 0 : steer > 255 ? 255 : steer; } }
        int cut = drive_step(steer, 255, 0, 1, 0, 0); drive_replay_get(&q); rpyRecTick(&R, &q, cut || i == 0);
        for (k = 0; k < TF_MAX; k++) log[i].on[k] = 0;
        for (k = 0; k < traf.count; k++) { int c = traf.order[k]; log[i].on[c] = 1; log[i].serial[c] = traf.car[c].serial; memcpy(log[i].p[c], &traf.car[c].pos, 12); }
    }
    rpyRecEnd(&R); CHECK(rpyOpenRec(&P, &R)); CHECK(drive_traffic(trf, n, 7)); int near = 0, same = 0, sec = -1;
    for (i = 0; i < N; i++) {
        HitObj *list[TF_MAX + 1], o; Orient r; int m = 1; k = rpyAdvance(&P, i ? 1.f : 0, &q); drive_replay_set(&q, k & RPY_CUT); { float v3[3]; memcpy(v3, &C.vel, 12); tfSpawn(&traf, q.pos, v3, C.rot[1]); }
        list[0] = &o; hitFromCar(&C, &o, &r); for (k = 0; k < traf.count; k++) list[m++] = (HitObj *)&traf.car[traf.order[k]].hit; hitFrame(&walls, list, m); tfMove(&traf);
        for (k = 0; k < TF_MAX; k++) if (log[i].on[k]) { float d = 0, g = 1e9f; int j, b; for (b = 0; b < 3; b++) d += (log[i].p[k][b] - q.pos[b]) * (log[i].p[k][b] - q.pos[b]); if (d > 600.f*600.f) continue; near++;
            for (j = 0; j < traf.count; j++) { const TfCar *t = &traf.car[traf.order[j]]; float e = (t->pos.x-log[i].p[k][0])*(t->pos.x-log[i].p[k][0]) + (t->pos.z-log[i].p[k][2])*(t->pos.z-log[i].p[k][2]); if (e < g) g = e; } if (g < 100.f) same++; else if (sec < 0) sec = i / 60; }
        if (i % 600 == 599) { printf("%s%.0f%%", i == 599 ? "  60m 以内の一般車のうち、計算し直して 1m 以内に居た割合(10秒ごと): " : " ", near ? 100.f * same / near : 100.f); near = same = 0; }
    }
    printf("  最初のずれ %d 秒 当たり %d\n", sec, hits); free(trf); return bad != 0;
}
static int badTest(char **v) {
    size_t n; uint8_t *f = rd(v[2], &n, 0), *g = malloc(n + 64); RpyCar q; RpyCam k; int i, j, opened = 0; unsigned seed = 1; uint32_t crc; static uint32_t mem[8 * 256]; float x[3];
    CHECK(rpyOpen(&P, f, n)); for (i = 0; i < 400; i++) { uint8_t *e = aligned_alloc(4, (n + 3) & ~3u); size_t m = (size_t)(rand_r(&seed) % n); memcpy(e, f, m); CHECK(!rpyOpen(&P, e, m)); free(e); }
    CHECK(!rpyOpen(&P, NULL, 0)); CHECK(!rpyOpen(&P, f + 1, n - 1));
    for (i = 0; i < 3000; i++) {                                        /* 中身を壊し、CRC は正しくする */
        memcpy(g, f, n); int c = 1 + rand_r(&seed) % 40; for (j = 0; j < c; j++) { size_t at = rand_r(&seed) % 3 ? 12 + rand_r(&seed) % 120 : rand_r(&seed) % n; if (rand_r(&seed) % 4 == 0) at = 64 + rand_r(&seed) % (n / 1024) * 1024 + rand_r(&seed) % 28; if (at >= n) continue; g[at] = (uint8_t)(rand_r(&seed) % 3 ? rand_r(&seed) : 255); }
        memcpy(g, f, 12); memset(g + 8, 0, 4); crc = 0xffffffffu; for (size_t b = 0; b < n; b++) { crc ^= g[b]; for (j = 0; j < 8; j++) crc = crc >> 1 ^ (0xedb88320u & (0u - (crc & 1))); } crc = ~crc; memcpy(g + 8, &crc, 4);
        uint8_t *e = aligned_alloc(4, (n + 3) & ~3u); memcpy(e, g, n);
        if (rpyOpen(&P, e, n)) { opened++; rpyCamInit(&k, 1); for (j = 0; j < 60; j++) { int r = j % 7 ? rpyAdvance(&P, (float)(rand_r(&seed) % 64) - 20.f, &q) : rpySeek(&P, (float)(rand_r(&seed) % 9000), &q); if (r & RPY_CUT) rpyCamScene(&k, &P); if (j % 9 == 0) rpyCamView(&k, rand_r(&seed) % 12 - 1, rand_r(&seed) % 9 - 2); rpyCamKey(&k, rand_r(&seed) & 15); rpyCamStep(&k, &q, &P, NULL); CHECK(carOk(&q)); CHECK(fin(k.eye, 3) && fin(k.target, 3) && fin(&k.fov, 1)); if (bad > 20) return 1; } }
        free(e);
    }
    printf("壊れた中身 3000: 開けた %d(残りは断った)\n", opened);
    CHECK(rpyOpen(&P, f, n)); { union { uint32_t u; float f; } w[] = {{0x7fc00000}, {0x7f800000}, {0xff800000}, {0x7f7fffff}}; for (i = 0; i < 4; i++) { rpySeek(&P, w[i].f, &q); CHECK(carOk(&q)); rpyAdvance(&P, w[i].f, &q); CHECK(carOk(&q)); }
        rpyRecInit(&R, mem, sizeof mem, RPY_RING); for (i = 0; i < 3000; i++) { memset(&q, 0, sizeof q); q.pos[0] = i * 5.f; q.sus[1] = 2; if (i % 50 == 3) q.pos[i % 3] = w[i / 50 % 4].f; if (i % 70 == 5) q.rpm = w[i / 70 % 4].f; if (i % 90 == 7) { q.slip[0] = w[i / 90 % 4].f; q.gear = -5; q.car = 99; q.attr[1] = 1 << 30; q.steer = 1 << 30; } rpyRecTick(&R, &q, 0); }
        rpyRecEnd(&R); CHECK(R.bad > 0); CHECK(rpyOpenRec(&P, &R)); for (i = (int)P.first; i <= (int)P.end; i++) { rpySeek(&P, (float)i, &q); CHECK(carOk(&q)); if (bad > 20) return 1; } }
    memset(&P, 0, sizeof P); CHECK(rpyAdvance(&P, 1, &q) == (RPY_ATEND | RPY_ATSTART)); (void)x; free(f); free(g); return bad != 0;
}
int main(int c, char **v) {
    int r = 1; if (c > 4 && !strcmp(v[1], "road")) { loadCity(v); r = road(c, v); } else if (c > 4 && !strcmp(v[1], "drive")) r = driveTest(v); else if (c > 4 && !strcmp(v[1], "traffic")) r = trafTest(v); else if (c > 2 && !strcmp(v[1], "bad")) r = badTest(v);
    if (r) printf("NG %s\n", v[1]); return r;
}
