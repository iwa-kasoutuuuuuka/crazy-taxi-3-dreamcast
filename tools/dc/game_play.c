/* game_ref.c の試験。PCで通しプレイを行う(車は瞬間移動か、直線で動かす)。関数 t_* は game_test.py が状態を1フレームずつ比べる時に使う。
   gcc -O2 -o game_play.exe tools/dc/game_play.c -lm ; game_play.exe build/data/ac.gam ...
   gcc -O2 -shared -o game.dll tools/dc/game_play.c -lm */
#include <stdio.h>
#include <stdlib.h>
#include "../../src/reference/game_ref.c"
static Game T; static GameOut TO; static GamHeader TH;
void t_reset(int state) { memset(&T, 0, sizeof T); T.mstate = state; T.mqueue = 4; T.mwait = 20; T.d.h = &TH; T.cust = 0; T.cstate = 2; T.left = 1; T.air_cnt = 40; T.air_lv = T.drift_lv = 1; T.drift_cnt = 20; T.phase = 1; T.clock_mode = 1; }
void t_money(int start, int end, int tips, int fare, int bonus, int lost, int *r) {      /* 0x51590 / 0x515e0 / 0x51610 と 0x556a0 */
    TO.nsound = 0; T.pend_fare += fare; T.pend_tip += tips;
    if (start) { if (T.mstate == 4) { T.mstate = 5; T.mtimer = 1; } else T.mqueue = 5; }
    if (end) { T.bonus = bonus; T.mstate = 9; T.mtimer = 1; }
    if (lost) fare_lost(&T);
    money(&T, &TO); r[0] = T.mstate; r[1] = T.shown; r[2] = T.total; r[3] = T.pend_fare; r[4] = T.pend_tip; r[5] = T.mcount;
}
void t_stunt(int air, int yaw, int head, int roll, float speed, int contact, int *r) {   /* 0x47900 */
    GameIn in; memset(&in, 0, sizeof in); in.wheels_air = air; in.yaw = yaw; in.heading = head; in.roll = roll; in.velocity = speed; in.air_contact = contact;
    memset(&TO, 0, sizeof TO); T.combo = 0; memset(T.fly, 0, sizeof T.fly); stunts(&T, &in, &TO); r[0] = TO.tip_now / 25; r[1] = T.air_cnt; r[2] = T.air_lv; r[3] = T.drift_cnt; r[4] = T.drift_lv; r[5] = T.air_bad;
}
void t_clock(int set, int time, int add, int ride, int run, float dist, int mode, int *r) { /* 0x57550 */
    if (set) { T.time = time; T.time_add = add; T.ride = ride; T.ride_run = run; T.carrying = 1; T.dist_acc = dist; T.clock_mode = mode; }
    TO.nsound = 0; clocks(&T, &TO); r[0] = T.phase; r[1] = T.time; r[2] = T.ride; r[3] = T.n; r[4] = T.elapsed; r[5] = T.clock_mode;
}
int t_part(void *d, int slow, int fast, int start, int left, float D, float acc, const float *a, const float *b) {  /* 0x57bc0 */
    GCust c; memset(&c, 0, sizeof c); c.D[0] = D; T.d = *(GameData *)d; T.slow = slow; T.fast = fast; T.seg_ride = start; T.ride = left; T.seg_acc = acc; cp3(T.seg, a); T.tslot = 0; return fare_part(&T, &c, b);
}

/* ---- 通しプレイ ---- */
static Game g; static GameIn in; static GameOut o; static long steps; static int maxnear, fail;
static const char *PH[] = {"countdown","cruise","boarding","carry","alight","flee","over","result"};
static void check(int c, const char *m) { if (!c) { printf("  FAIL %s (step %ld)\n", m, steps); fail++; } }
static void step(void) {
    int t = o.total, tm = o.time; game_step(&g, &in, &o); steps++; if (o.near_n > maxnear) maxnear = o.near_n;
    check(o.total >= t, "total decreased"); check(o.time >= 0, "time<0"); check(steps == 1 || o.time <= tm + 9000, "time jump"); check(o.nsound < G_MAXSND, "sound overflow");
}
static void at(const float *p) { cp3(in.pos, p); cp3(g.prev, p); }               /* 瞬間移動 (走行距離に数えない) */
static void spot(int id, float *p);
static void to(int id) { float p[3]; spot(id, p); at(p); }
static void go(const float *p, float v) {                                       /* 高さも含めて直線で動く */
    while (o.phase != GP_RESULT && g.phase == 1) { float d = sqrtf(d2(p, in.pos)), k; int i; if (d <= v) { cp3(in.pos, p); in.speed = 0; step(); return; } k = v / d; for (i = 0; i < 3; i++) in.pos[i] += (p[i] - in.pos[i]) * k; in.speed = v; step(); if (o.phase == GP_FLEE) { in.speed = 0; return; } }
}
static void begin(const GameCfg *c, const void *gam) { memset(&in, 0, sizeof in); memset(&o, 0, sizeof o); steps = 0; in.on_ground = 1; if (game_init(&g, gam, c, in.pos)) { puts("bad gam"); exit(1); } do step(); while (g.phase == 0); check(steps == 321, "countdown frames"); }
static void spot(int id, float *p) {                                            /* 停車範囲の内側の点。中心が範囲の外になる形(凹形)がある */
    const GDest *t = g.d.dest + id; float a, r; cp3(p, t->c);
    for (r = 0; r < t->r; r += t->r / 40) for (a = 0; a < 6.28f; a += 0.1f) { p[0] = t->c[0] + r * cosf(a); p[2] = t->c[2] + r * sinf(a); if (game_inside(p, g.d.vert + t->vfirst, t->nv)) return; }
}
static int pick(int group) { const GCust *C = g.d.cust[g.cfg.variant]; int i, b = -1; float bd = 1e30f; int s = g.slot_frame / 600 % 3;
    for (i = 0; i < g.d.h->ncust[g.cfg.variant]; i++) { float d = hd2(C[i].pos, in.pos); if ((g.slot[i] & 7) == 0 && C[i].nd[s] && (C[i].nd[s] > 1) == group && d < bd) bd = d, b = i; } return b; }
static int board(int i) { const GCust *c = g.d.cust[g.cfg.variant] + i; int k; at(c->pos); in.speed = 0; for (k = 0; k < 400 && o.phase != GP_CARRY && g.phase == 1; k++) step(); return o.phase == GP_CARRY && o.cust == i; }
int main(int argc, char **argv) {
    int a; for (a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb"); static uint32_t buf[65536]; size_t n; GameCfg c; int k, v, i; if (!f) return 1; n = fread(buf, 1, sizeof buf, f); fclose(f);
        printf("== %s %u bytes\n", argv[a], (unsigned)n);
        for (v = 0; v < 2; v++) {                                                   /* 1. 最後まで遊ぶ: 直線で 5/フレーム(約30m/s)。団体は4回に1回 */
            int cnt[3] = {0,0,0}, lost = 0, tips = 0, seen = 0, groups = 0; float s = 5; game_cfg_default(&c); c.variant = v; begin(&c, buf); at(g.d.cust[v][3].pos);
            while (g.phase == 1 && steps < 400000) {
                i = pick(seen % 4 == 3); if (i < 0) i = pick(0); if (i < 0) break; go(g.d.cust[v][i].pos, s); if (g.phase != 1) break;
                for (k = 0; k < 400 && o.phase != GP_CARRY && g.phase == 1; k++) step();
                if (g.phase != 1) break;
                if (g.cust < 0) { check(0, "not boarded"); break; }
                seen++; groups += g.party > 1;
                while (g.cust >= 0 && g.phase == 1) {
                    float p[3]; int z = 0;
                    if (g.cstate != 2) { step(); if (o.rating == -2) lost++; continue; }
                    spot(g.cdest[g.cur], p);
                    if (g.left == 1 && seen < 4) { in.near_miss = 2.5f; step(); in.near_miss = 0; tips += o.tip_now; }
                    while (g.cstate == 2 && g.phase == 1 && z < 9000) { go(p, s); if (o.rating >= 0) cnt[o.rating]++; if (o.rating == -2) lost++; spot(g.cdest[g.cur], p); z++; if (z > 50 && g.cstate == 2) { check(0, "stuck at destination"); goto end; } }
                }
            }
        end: while (o.phase != GP_RESULT && steps < 500000) step();
            printf("  full game _%d: %ld frames (%.0f s) boarded %d (groups %d) ratings slow/normal/speedy %d/%d/%d lost %d fares %d served %d total $%d.%02d class %d drive-stage %d tips-each %d\n", v, steps, steps / 60.0, seen, groups, cnt[0], cnt[1], cnt[2], lost, o.fares, o.served, o.total / 100, o.total % 100, o.rank, g.n, tips);
            check(o.phase == GP_RESULT, "no result"); check(o.fares > 0 && o.total > 0, "no money");
        }
        game_cfg_default(&c);
        /* 2. 金額の内訳: 1件を瞬間移動で運ぶ */
        begin(&c, buf); at(g.d.cust[0][0].pos); i = pick(0); check(board(i), "board"); { int fare = game_fare_cents(g.d.cust[0][i].D[g.tslot]), left, t0 = g.time, add; float q[3]; spot(g.cdest[0], q); at(q); left = g.ride - 1; step(); add = g.time_add;
            check(o.phase == GP_ALIGHT && !o.can_drive, "alight"); for (k = 0; k < 400; k++) step(); check(o.total == fare + left * 10, "total = fare + left*10"); printf("  single: fare %d + left %d frames*10 = total %d, bonus time %d, time before %d\n", fare, left, o.total, add, t0); check(o.phase == GP_CRUISE && (g.slot[i] & 7) == 7, "customer used up"); }
        /* 3. 乗車中に走り去ろうとする: can_drive=0。無視して動かしても乗車は続く */
        begin(&c, buf); at(g.d.cust[0][0].pos); i = pick(0); at(g.d.cust[0][i].pos); for (k = 0; k < 20 && o.phase != GP_BOARDING; k++) step(); check(o.phase == GP_BOARDING && !o.can_drive, "boarding freezes the car"); in.speed = 10; for (k = 0; k < 120; k++) { in.pos[0] += 10; step(); } check(o.phase == GP_CARRY && o.can_drive, "boarded anyway"); printf("  leave while boarding: phase %s\n", PH[o.phase]);
        /* 4. 乗る前に通り過ぎる(速い) */
        begin(&c, buf); at(g.d.cust[0][0].pos); i = pick(0); at(g.d.cust[0][i].pos); in.speed = 3; for (k = 0; k < 60; k++) step(); check(o.phase == GP_CRUISE && o.near_n > 0, "no boarding at speed"); printf("  passing a customer at speed: phase %s, near %d\n", PH[o.phase], o.near_n);
        { float p[3]; cp3(p, g.d.cust[0][i].pos); p[0] += 1e5f; at(p); step(); check(o.near_n == 0 && (g.slot[i] & 7) == 0, "despawn"); }
        /* 5. 目的地を速く通過 → 降りない。止まれば降りる */
        begin(&c, buf); at(g.d.cust[0][0].pos); i = pick(0); board(i); to(g.cdest[0]); in.speed = 5; for (k = 0; k < 30; k++) step(); check(o.phase == GP_CARRY && o.inside && o.arrow_mode != GA_ARROW, "fast pass keeps riding"); in.speed = 0; in.yaw_rate = 0x40; step(); check(o.phase == GP_CARRY, "spinning"); in.yaw_rate = 0; step(); check(o.phase == GP_ALIGHT, "stop"); printf("  passing the destination fast: kept, then stopped: %s rating %d\n", PH[o.phase], o.rating);
        /* 6. 乗車時間切れ → 逃げる。範囲の内側なら逃げない */
        begin(&c, buf); at(g.d.cust[0][0].pos); i = pick(0); board(i); g.time = o.time = 100000; for (k = 0; k < 20000 && o.phase == GP_CARRY; k++) step(); check(o.phase == GP_FLEE && o.rating == -2 && o.ride == 0, "flee"); printf("  ride time out: %s after %d frames", PH[o.phase], k); for (k = 0; k < 200; k++) step(); check(o.phase == GP_CRUISE && o.total == 0 && o.fare == 0 && (g.slot[i] & 7) == 7, "after flee"); printf(" -> %s total %d\n", PH[o.phase], o.total);
        begin(&c, buf); at(g.d.cust[0][0].pos); i = pick(0); board(i); g.time = o.time = 100000; to(g.cdest[0]); in.speed = 5; for (k = 0; k < 9000; k++) step(); check(o.phase == GP_CARRY && o.ride == 0, "no flee inside"); in.speed = 0; step(); check(o.phase == GP_ALIGHT && o.rating == 0, "late but paid"); printf("  time out inside the zone: %s rating %d\n", PH[o.phase], o.rating);
        /* 7. 運んでいる間に試合終了 → 降ろせない、料金なし */
        begin(&c, buf); at(g.d.cust[0][0].pos); i = pick(0); board(i); g.time = 2; g.time_add = 0; step(); step(); step(); check(o.phase == GP_OVER && !o.can_drive, "over"); to(g.cdest[0]); for (k = 0; k < 200; k++) step(); check(o.phase == GP_RESULT && o.total == 0 && o.rank == 10, "result"); printf("  game over while carrying: %s total %d class %d\n", PH[o.phase], o.total, o.rank);
        /* 8. 団体: 途中の客は時間もお金も増えない、乗車時計は止まる */
        begin(&c, buf); at(g.d.cust[0][0].pos); i = pick(1); if (i >= 0) { int m; check(board(i), "group board"); g.time = o.time = 100000; m = g.party; for (k = 0; k < m; k++) { int z, t; for (z = 0; z < 400 && o.phase != GP_CARRY; z++) step(); step(); to(g.cdest[g.cur]); step(); if (o.phase != GP_ALIGHT) { to(g.cdest[g.cur]); step(); } check(o.phase == GP_ALIGHT && o.aboard == m - k - 1, "group drop"); t = o.ride; if (k < m - 1) { step(); check(o.ride == t && g.time_add == 0, "ride clock stopped"); } } printf("  group of %d: all dropped, last rating %d, fares %d\n", m, g.last_rating, o.fares); check(o.fares == 1 && o.served == m, "group count"); }
        /* 9. アニメーション側から終了を知らせる */
        c.ext_anim = 1; begin(&c, buf); at(g.d.cust[0][0].pos); i = pick(0); at(g.d.cust[0][i].pos); for (k = 0; k < 300; k++) step(); check(o.phase == GP_BOARDING, "waits for board_done"); in.board_done = 1; step(); in.board_done = 0; check(o.phase == GP_CARRY, "board_done"); to(g.cdest[0]); for (k = 0; k < 300; k++) step(); check(o.phase == GP_ALIGHT, "waits"); in.alight_done = 1; step(); in.alight_done = 0; step(); check(o.phase == GP_CRUISE, "alight_done"); printf("  external animation flags ok\n");
    }
    printf("max customers near %d of %d, sizeof(Game) %u, FAIL %d\n", maxnear, G_MAXNEAR, (unsigned)sizeof(Game), fail); return fail != 0;
}
