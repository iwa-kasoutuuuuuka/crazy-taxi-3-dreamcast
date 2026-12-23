#include <kos.h>
#include "ui.h"
extern size_t tn, vram_limit; extern int bad, live; void dump(const char *);
static pvr_dr_state_t dr; static hud_state_t s; static menu_t m; static result_t r; static int maxta;
static void base(void) { memset(&s, 0, sizeof(s)); s.time = 2700; s.total = 678900; s.rating = HUD_RATE_NONE; s.gear = 1; s.speed = -1; hud_reset(); }
static int hd(void) { tn = 0; ui_begin(&dr, UI_TR); hud_draw(&s); int n = ui_end(); if(n != (int)tn) { printf("size mismatch\n"); bad++; } if(n > maxta) maxta = n; return n; }
static void run(int n) { for(int i = 0; i < n; i++) { hud_step(&s); s.tip = 0; s.rating = HUD_RATE_NONE; hd(); } }
static void out(const char *n) { char b[64]; snprintf(b, 64, "out/%s.ta", n); hd(); dump(b); printf("%s %d bytes\n", n, (int)tn); }
static void scr(const char *n, int res) { tn = 0; int k = 0; for(int l = 0; l < 3; l++) { ui_begin(&dr, l); if(res) result_draw(&r); else menu_draw(&m); k += ui_end(); } if(n) { char b[64]; snprintf(b, 64, "out/%s.ta", n); dump(b); printf("%s %d bytes\n", n, k); } }
static void press(uint32_t b, int n) { menu_step(&m, b); while(n--) menu_step(&m, 0); }
static uint32_t rq = 1; static int rnd_(void) { rq = rq * 1664525u + 1013904223u; return (int)(rq >> 8); }
static uint8_t land[245760] __attribute__((aligned(32)));
int main(void) { setvbuf(stdout, NULL, _IOLBF, 0);
    const char *P[6] = { "hud", "over", "menu", "title", "select", "result" }; char b[128]; hud_reset();
    base(); run(3); printf("missing without data: %d, TA %d\n", ui_missing, (int)tn); ui_missing = 0;
    for(int i = 0; i < 6; i++) { snprintf(b, 128, "data/%s.pak", P[i]); if(!ui_load_file(i, b)) { printf("load %s failed\n", b); return 1; } }
    int fd = fs_open("data/land_ac.bin", 0); fs_read(fd, land, sizeof(land)); fs_close(fd); int D[4] = { 4, 20, 29, 15 }; for(int i = 0; i < 4; i++) hud_landmark(i, D[i], land + D[i] * UI_LAND_SIZE);
    base(); run(130); out("rank");
    s.fare_on = 1; s.money = 9; s.money_t = 0; s.fare = 555555; s.ranking = 1; run(40); out("drop"); s.money = 10; s.money_count = 40; s.ranking = 12; s.fare = 9999999; s.total = 99999999; run(60); out("dropmax");
    base(); s.gear = 0; s.total = 1234567; run(100); s.rating = HUD_RATE_SPEEDY; run(1); run(9); out("rate2_10"); run(23); out("rate2_33"); run(27); out("rate2_60");
    s.rating = HUD_RATE_NORMAL; run(60); out("rate1"); s.rating = HUD_RATE_SLOW; run(60); out("rate0"); s.rating = HUD_RATE_BAD; run(60); out("rateb");
    base(); run(100); s.tip = 150; s.combo = 3; s.tip_kind = 1; run(25); out("tip"); s.tip = 2475; s.combo = 99; s.tip_kind = 0; run(20); out("tip99");
    base(); run(100); s.city = 0; s.ndest = 1; s.dest[0] = 4; s.dist[0] = 12345; s.arrow_on = 1; s.arrow_yaw = 0x2000; s.arrow_scale = 4.79f; s.cust_on = 1; s.cust_time = 1500; s.cust_fast = 900; s.cust_slow = 600; run(40); out("land1");
    s.reached = 4; s.chosen = 1; run(60); s.cust_time = 7000; out("landb"); s.chosen = 0; s.cust_time = 500; s.arrow_scale = 0; s.arrow_yaw = 0x8000; s.dist[0] = 400; run(100); out("late");
    base(); run(100); s.ndest = s.party = 4; for(int i = 0; i < 4; i++) { s.dest[i] = D[i]; s.dist[i] = 300.0f * i + .8f; } run(40); out("land4");
    base(); s.time = 540; run(5); out("low5"); run(100); out("low"); s.time = 60 * 123; run(1); out("t123"); s.clock_mode = 1; s.time = 45 * 60 + 13; run(1); out("mode1");
    const char *w[5] = { "", "w1", "w2", "w3", "w4" }; for(int i = 1; i < 5; i++) { base(); run(100); s.warn = i; run(2); out(w[i]); }
    base(); s.msg = HUD_MSG_GO; run(10); out("go10"); run(20); out("go30"); base(); s.time = 0; run(100); s.msg = HUD_MSG_TIMEUP; run(20); out("up20"); run(60); out("timeup"); s.msg = HUD_MSG_GAMEOVER; run(60); out("gameover"); s.msg = HUD_MSG_CLASS; s.cls = 1; run(8); out("cls8"); run(30); out("cls"); 
    /* 限界 */
    int lim[] = { -2147483647 - 1, -1, 0, 1, 9, 10, 59, 60, 99, 100, 599, 600, 5999, 6000, 59999, 60000, 99999, 9999999, 10000000, 99999999, 100000000, 2147483647 }; int L = sizeof(lim) / 4;
    float fl[] = { 0, -1, 1e30f, -1e30f, 0.0f / 1.0f, NAN, INFINITY, -INFINITY, 199, 200, 1800, 9999.9f, 10000 };
    for(int i = 0; i < 40000; i++) {
        if(i % 700 == 0) hud_reset();
        s.time = lim[rnd_() % L]; s.clock_mode = rnd_() & 1; s.total = lim[rnd_() % L]; s.fare = lim[rnd_() % L]; s.fare_on = rnd_() % 9 > 1; s.money = rnd_() % 14 - 1; s.money_count = lim[rnd_() % L]; s.money_t = fl[rnd_() % 13]; s.clock_run = rnd_() & 1; s.board = rnd_() % 20 == 0; s.party = rnd_() % 7 - 1; s.reached = rnd_() % 45 - 2; s.ranking = rnd_() % 5 ? lim[rnd_() % L] : rnd_() % 130; s.tip = rnd_() % 20 ? 0 : lim[rnd_() % L]; s.combo = lim[rnd_() % L]; s.tip_kind = rnd_() % 7 - 2; s.rating = rnd_() % 60 ? -1 : lim[rnd_() % L]; if(rnd_() % 100 == 0) s.rating = rnd_() % 5 - 2;
        s.cust_on = rnd_() & 1; s.cust_time = lim[rnd_() % L]; s.cust_x = fl[rnd_() % 13]; s.cust_y = fl[rnd_() % 13]; s.arrow_on = 1; s.arrow_yaw = lim[rnd_() % L]; s.arrow_scale = fl[rnd_() % 13]; for(int k = 0; k < 3; k++) s.arrow_rgb[k] = rnd_() % 3 / 2.0f;
        s.city = rnd_() % 30 ? s.city : rnd_() % 5 - 1; if(rnd_() % 30 == 0) { s.ndest = rnd_() % 7 - 1; for(int k = 0; k < 4; k++) s.dest[k] = rnd_() % 45 - 2; } for(int k = 0; k < 4; k++) s.dist[k] = fl[rnd_() % 13]; s.chosen = rnd_() % 40 ? s.chosen : rnd_() & 1;
        s.gear = rnd_() % 3 - 1; s.speed = lim[rnd_() % L]; if(rnd_() % 50 == 0) { s.warn = rnd_() % 7 - 1; s.msg = rnd_() % 7 - 1; s.cls = lim[rnd_() % L]; }
        hud_step(&s); hd();
    }
    printf("HUD random 40000: bad %d, max TA %d bytes\n", bad, maxta);
    /* メニュー */
    menu_init(&m, 0, 0); press(0, 10); scr("m_title10", 0); press(0, 55); scr("m_title", 0); press(UI_BTN_START, 8); scr("m_mode8", 0); press(0, 40); scr("m_mode", 0); press(UI_BTN_DOWN, 1); press(UI_BTN_A, 60); scr("m_rules1", 0);
    press(UI_BTN_DOWN, 1); press(UI_BTN_A, 15); scr("m_drv15", 0); press(0, 60); scr("m_drv", 0); press(UI_BTN_RIGHT, 0); press(UI_BTN_RIGHT, 90); scr("m_drv2", 0); int ev = menu_step(&m, UI_BTN_A); printf("event %d city %d mode %d minutes %d driver %d\n", ev, m.city, m.mode, m.minutes, m.driver); press(0, 10); scr("m_load", 0);
    menu_init(&m, 1, 1); press(0, 30); press(UI_BTN_A, 50); press(UI_BTN_A, 50); scr("m_rules0u", 0); press(UI_BTN_A, 50); press(UI_BTN_DOWN, 0); press(UI_BTN_RIGHT, 80); scr("m_drv12", 0);
    for(int c = 0; c < 3; c++) for(int k = 0; k < 4; k++) { menu_init(&m, 0, 0); press(0, 30); press(UI_BTN_A, 1); for(int i = 0; i < c; i++) press(UI_BTN_DOWN, 1); press(UI_BTN_A, 1); press(UI_BTN_A, 1); for(int i = 0; i < k; i++) press(UI_BTN_RIGHT, 1); press(0, 80); snprintf(b, 128, "d%d%d", c, k); scr(b, 0); }
    int cnt[6] = { 0 }; for(int i = 0; i < 300000; i++) { if(i % 5000 == 0) menu_init(&m, i / 5000 & 1, i / 10000 & 1); if(m.screen == MENU_LOADING) menu_init(&m, 0, 0); ev = menu_step(&m, rnd_() % 3 ? 0 : 1u << rnd_() % 7 | (rnd_() % 9 ? 0 : rnd_() & 127)); cnt[ev]++; if(m.city < 0 || m.city > 2 || m.driver < 0 || m.driver > 11 || m.cursor < 0 || m.cursor > 11) { bad++; } if(ev == MENU_EV_START && (m.mode != (m.minutes != 0) || (m.city == 0 && !m.all_drivers && m.driver > 3))) bad++; if(i % 10 == 0) scr(NULL, 0); }
    printf("menu random: events %d %d %d %d %d %d bad %d\n", cnt[0], cnt[1], cnt[2], cnt[3], cnt[4], cnt[5], bad);
    r = (result_t){ 1234567, 25, 3, 7, 0, 200 }; scr("r_0", 1); r = (result_t){ 250000, 8, 6, 12, 8, 200 }; scr("r_1", 1); r = (result_t){ 99999999, 999, 10, 0, 11, 200 }; scr("r_2", 1); r = (result_t){ 5, 0, 0, 21, 4, 200 }; scr("r_3", 1); r.frame = 50; scr("r_50", 1);
    for(int i = 0; i < 20000; i++) { r = (result_t){ lim[rnd_() % L], lim[rnd_() % L], lim[rnd_() % L], lim[rnd_() % L], lim[rnd_() % L], rnd_() % 200 }; scr(NULL, 1); }
    printf("missing %d\n", ui_missing);
    /* 読み込みの失敗と解放 */
    for(int i = 0; i < 6; i++) ui_free(i);
    printf("live after free %d\n", live); int f = fs_open("data/hud.pak", 0); size_t n = fs_total(f); uint8_t *p = aligned_alloc(32, (n + 31) & ~31), *c = aligned_alloc(32, (n + 31) & ~31); fs_read(f, p, n); int acc = 0;
    for(int i = 0; i < 4000; i++) { memcpy(c, p, n < 6000 ? n : 6000); uint32_t o = (uint32_t)(rnd_() & 0xffffff) % 1600; c[o] ^= (uint8_t)(1 + rnd_() % 255); memcpy(c + 6000, p + 6000, i ? 0 : n - 6000); if(ui_load_mem(0, c, n)) { acc++; ui_free(0); } if(live) { printf("leak\n"); bad++; break; } }
    printf("corrupt headers accepted %d/4000, short %d, ", acc, ui_load_mem(0, p, n - 32)); vram_limit = 150000; printf("low VRAM %d live %d\n", ui_load_mem(0, p, n), live); printf("BAD TOTAL %d\n", bad); free(p); free(c); return bad != 0;
}
