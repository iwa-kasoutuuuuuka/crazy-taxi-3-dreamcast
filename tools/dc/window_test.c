/* window.c を PC で動かす (window_test.sh)。1: 描画列を書き出す (window_test.py が元の記録と比べる)。
 * 2: 地図の上下左右で、開いているステージ全部へ行けるか、閉じた所へ行かないか。3: 開放の条件を、本物のセーブの書式で書いて読み直して確かめる */
#include "kos.h"
#include <assert.h>
#include "ui.h"
#include "window.h"
#include "save_ref.h"
void dump(const char *fn); extern size_t tn; extern int bad, live;
static pvr_dr_state_t dr;
static void out(const char *n) { char f[64]; snprintf(f, sizeof f, "out/%s.ta", n); dump(f); tn = 0; }
static void P(const char *n, int replay, int cur, int ask, int no, int blink, int save, int vib) {
    pause_t p; pause_init(&p, replay, save, vib); p.cursor = cur; p.ask = ask; p.no = no; p.blink = blink; tn = 0; int k = pause_draw(&p, &dr); assert((size_t)k == tn); out(n);
}
static void M(const char *n, int stage, uint32_t cleared, uint32_t open) { float z = 1000; tn = 0; int k = map_draw(stage, open, cleared, 1, &z, &dr); assert((size_t)k == tn); printf("%s %d bytes\n", n, k); out(n); }
static uint32_t rnd(void) { static uint32_t s = 7; s = s * 1103515245 + 12345; return s >> 12; }
static void masks(const SaveData *d, uint32_t *open, uint32_t *clr) { *open = *clr = 0; for(int i = 0; i < 25; i++) { *open |= (uint32_t)save_open(d, i) << i; *clr |= (uint32_t)save_cleared(d, i) << i; } }
static void mark(SaveData *d, uint32_t set) { save_default(d); for(int i = 0; i < 25; i++) if(set >> i & 1) { SaveRec r = { 1000, 20030101, (uint8_t)(i % 12), (uint8_t)(i % 4) }; save_insert(d->crazy[i], SAVE_RANKS, &r, save_lower_better(i)); } }
static int reach(uint32_t open, int ways) {
    uint32_t seen = 1, exit_ = 0; int q[32], n = 1; q[0] = 0;
    static const uint32_t dir[8] = { UI_BTN_LEFT, UI_BTN_RIGHT, UI_BTN_UP, UI_BTN_DOWN, UI_BTN_LEFT | UI_BTN_UP, UI_BTN_RIGHT | UI_BTN_UP, UI_BTN_LEFT | UI_BTN_DOWN, UI_BTN_RIGHT | UI_BTN_DOWN };
    for(int i = 0; i < n; i++) for(int k = 0; k < ways; k++) {
        int s = map_move(q[i], dir[k], open);
        if(s == MAP_EXIT) exit_ = 1;
        assert(s >= 0 && s < MAP_PLACES && (s >= MAP_EXIT || (open >> s & 1)));
        if(!(seen >> s & 1)) { seen |= 1u << s; q[n++] = s; }
    }
    for(int i = 0; i <= 25; i++) for(int k = 0; k < 8; k++) { int s = map_move(i, dir[k], open); assert(s >= MAP_EXIT || s == i || (open >> s & 1)); }
    const uint32_t r = open | MAP_RIDES, u = UI_BTN_UP, d = UI_BTN_DOWN;      /* 行の順: CABBIE、CAB (開いた時だけ)、地図、EXIT */
    assert(map_move(MAP_EXIT, u, open) == 6 && map_move(MAP_EXIT, d, open) == MAP_CABBIE && map_move(MAP_CABBIE, u, open) == MAP_EXIT && map_move(MAP_CABBIE, d, open) == 0 && map_move(0, u, open) == MAP_CABBIE);
    assert(map_move(MAP_CABBIE, d, r) == MAP_CAB && map_move(MAP_CAB, d, r) == 0 && map_move(MAP_CAB, u, r) == MAP_CABBIE && map_move(0, u, r) == MAP_CAB && map_move(MAP_CAB, UI_BTN_LEFT, r) == MAP_CAB);
    return exit_ && (seen & 0x1ffffff) == open;
}
int main(void) {
    assert(!pause_draw(&(pause_t){ 0 }, &dr) && !map_draw(0, 1, 0, 1, &(float){ 1 }, &dr));
    assert(win_load_file(WIN_PAUSE, "data/pause.pak") && win_load_file(WIN_MAP, "data/map.pak") && !win_load_file(2, "data/map.pak"));
    { static uint8_t b[40000] __attribute__((aligned(32))); FILE *f = fopen("data/map.pak", "rb"); size_t n = fread(b, 1, sizeof b, f); fclose(f); assert(!win_load_mem(WIN_PAUSE, b, n)); for(size_t k = 0; k < n; k += 97) assert(!win_load_mem(WIN_MAP, b, k)); for(int i = 0; i < 3000; i++) { size_t at = rnd() % 96; uint8_t o = b[at]; b[at] ^= 1 << rnd() % 8; win_load_mem(WIN_MAP, b, n); b[at] = o; } assert(win_load_mem(WIN_MAP, b, n)); }
    for(int c = 0; c < 4; c++) { char n[16]; snprintf(n, sizeof n, "p%d", c); P(n, 0, c, 0, 0, 0, 1, 1); snprintf(n, sizeof n, "r%d", c); P(n, 1, c, 0, 0, 0, 1, 1); }
    P("p3off", 0, 3, 0, 0, 0, 1, 0); P("ptry", 0, 1, 2, 0, 0, 1, 1); P("pmenu", 0, 2, 1, 1, 0, 1, 1); P("pblink", 0, 0, 0, 0, 40, 1, 1); P("rnosave", 1, 1, 0, 0, 0, 0, 1); P("ragain", 1, 1, 4, 0, 0, 1, 1); P("rsave", 1, 2, 3, 0, 0, 1, 1);
    SaveData d, e; uint32_t o, c; static uint8_t buf[SAVE_MAX];
    mark(&d, 0); masks(&d, &o, &c); M("m_first", 0, c, o); assert(o == 0xfff && !c);
    mark(&d, 0x1ffffff); masks(&d, &o, &c); M("m_all", 24, c, o); assert(o == 0x1ffffff && c == o);
    mark(&d, 1 | 2 | 4 | 8 | 64 | 128); masks(&d, &o, &c); M("m_some", 12, c, o); assert(o == (0xfffu | 7u << 12 | 1u << 17));
    int bad_reach = 0, cases = 0; uint32_t hard = 0;
    for(int i = 0; i < 20000; i++) {
        /* 順番どおりにクリアした時にあり得る組だけ: 開いている物から無作為に足していく */
        uint32_t set = 0; int k = (int)(rnd() % 26);
        for(int j = 0; j < k; j++) { mark(&d, set); masks(&d, &o, &c); uint32_t left = o & ~set; if(!left) break; int s; do s = (int)(rnd() % 25); while(!(left >> s & 1)); set |= 1u << s; }
        mark(&d, set); assert(save_encode(&d, buf, sizeof buf)); assert(save_decode(&e, buf, sizeof buf) == SAVE_OK);
        masks(&e, &o, &c); assert(c == set); cases++;
        assert(reach(o, 8)); if(!reach(o, 4)) { bad_reach++; hard = o; }
        int lv = save_level(&e), want = (set & 0xfff) != 0xfff ? 0 : (set >> 12 & 0x3ff) != 0x3ff ? 1 : (set >> 22 & 3) != 3 ? 2 : !(set >> 24 & 1) ? 3 : 4;
        assert(lv == want);
    }
    printf("saves %d, some open stage cannot be reached without diagonals in %d (%x)\n", cases, bad_reach, hard);
    /* 操作 */
    pause_t p; pause_init(&p, 0, 0, 1); assert(pause_step(&p, UI_BTN_START, 1) == PAUSE_EXIT); assert(pause_step(&p, UI_BTN_B, 1) == PAUSE_STAY && !p.ask);
    pause_step(&p, UI_BTN_DOWN, 1); assert(pause_step(&p, UI_BTN_A, 1) == PAUSE_STAY && p.ask == 2 && p.no); assert(pause_step(&p, UI_BTN_A, 1) == PAUSE_STAY && !p.ask);
    pause_step(&p, UI_BTN_A, 1); pause_step(&p, UI_BTN_UP, 1); assert(pause_step(&p, UI_BTN_A, 1) == PAUSE_RETRY);
    pause_step(&p, UI_BTN_DOWN, 1); pause_step(&p, UI_BTN_A, 1); assert(p.ask == 1); assert(pause_step(&p, UI_BTN_B, 1) == PAUSE_STAY && !p.ask); pause_step(&p, UI_BTN_A, 1); pause_step(&p, UI_BTN_DOWN, 1); assert(pause_step(&p, UI_BTN_START, 1) == PAUSE_MENU);
    pause_step(&p, UI_BTN_DOWN, 1); assert(p.cursor == 3 && pause_step(&p, UI_BTN_A, 1) == PAUSE_STAY && !p.ask); assert(pause_step(&p, UI_BTN_RIGHT, 1) == PAUSE_VIBRATION && !p.vibration); assert(pause_step(&p, UI_BTN_RIGHT, 1) == PAUSE_STAY); assert(pause_step(&p, UI_BTN_LEFT, 1) == PAUSE_VIBRATION && p.vibration);
    pause_init(&p, 1, 0, 1); pause_step(&p, UI_BTN_DOWN, 1); pause_step(&p, UI_BTN_DOWN, 1); assert(p.cursor == 3); pause_step(&p, UI_BTN_UP, 1); assert(p.cursor == 1); pause_step(&p, UI_BTN_A, 1); pause_step(&p, UI_BTN_UP, 1); assert(pause_step(&p, UI_BTN_A, 1) == PAUSE_AGAIN);
    pause_init(&p, 1, 1, 1); pause_step(&p, UI_BTN_DOWN, 1); pause_step(&p, UI_BTN_DOWN, 1); pause_step(&p, UI_BTN_A, 1); assert(p.ask == 3 && !p.no); assert(pause_step(&p, UI_BTN_A, 1) == PAUSE_SAVE);
    for(int i = 0; i < 200000; i++) { pause_step(&p, rnd() & 255, (int)(rnd() % 5)); assert(p.cursor >= 0 && p.cursor < 4 && p.ask >= 0 && p.ask < 5); if(i % 1000 == 0) { tn = 0; pause_draw(&p, &dr); pause_init(&p, i & 1, i >> 1 & 1, 0); } }
    win_free(WIN_PAUSE); win_free(WIN_MAP); printf("bad %d, textures left %d\n", bad, live); return bad || live;
}
