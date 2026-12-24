/* window.c - window.h と docs/ENDING.md を参照。番地は元の default.xbe */
#include <malloc.h>
#include <math.h>
#include <string.h>
#include "window.h"
#include "window_data.h"
#include "cabbie_data.h"
#include "ui.h"

#define WHITE 0xffffffffu
#define NTEX 13
#define CARD (W_COUNT)                                            /* 免許証 12 枚と書体。番号は WSPR の続き */
static const w_spr_t *spr_of(int id) { return id < W_COUNT ? &WSPR[id] : &CSPR[id - W_COUNT]; }

/* ================= 素材 (ending.c と同じ読み方) ================= */
static struct { uint32_t tcw, tsp; pvr_ptr_t mem; } tex[WIN_SETS][NTEX];
static uint8_t ready[WIN_SETS];
int  win_loaded(int set) { return set >= 0 && set < WIN_SETS && ready[set]; }
void win_free(int set) {
    if(set < 0 || set >= WIN_SETS) return;
    for(int i = 0; i < NTEX; i++) if(tex[set][i].mem) pvr_mem_free(tex[set][i].mem);
    memset(tex[set], 0, sizeof tex[set]); ready[set] = 0;
}
static int pow2(uint32_t v) { return v >= 8 && v <= 1024 && !(v & (v - 1)); }
static int textures(int set) { int n = 0; for(int i = 0; i < W_COUNT + 13; i++) if(spr_of(i)->set == set && spr_of(i)->tex >= n) n = spr_of(i)->tex + 1; return n; }
int win_load_mem(int set, const void *image, size_t size) {
    const uint8_t *b = image; const uint32_t *h = image;
    if(set < 0 || set >= WIN_SETS || !b || size < 64 || memcmp(b, "CTUI", 4) || h[1] != 1 || (int)h[2] != textures(set) || h[2] > NTEX || h[3] || h[4] != (set == WIN_CABBIE ? CABBIE_DATA_ID : WIN_DATA_ID) || h[6] != size || h[5] > size || (h[5] & 31) || h[5] < 32 + 32 * h[2]) return 0;
    int n = (int)h[2];
    for(int i = 0; i < n; i++) { const uint32_t *e = h + 8 + 8 * i; if(!(e[0] >> 30 & 1) || !pow2(e[1]) || !pow2(e[2]) || (e[3] & 31) || e[3] < h[5] || e[3] > size || e[4] > size - e[3] || e[4] < 2048 + e[1] * e[2] / 4) return 0; }
    win_free(set);
    for(int i = 0; i < n; i++) {
        const uint32_t *e = h + 8 + 8 * i;
        if(!(tex[set][i].mem = pvr_mem_malloc((e[4] + 31) & ~31u))) { win_free(set); return 0; }
        pvr_txr_load(b + e[3], tex[set][i].mem, e[4]);
        tex[set][i].tcw = e[0] | (((uint32_t)(uintptr_t)tex[set][i].mem & 0x7fffff) >> 3); tex[set][i].tsp = (uint32_t)(__builtin_ctz(e[1]) - 3) << 3 | (uint32_t)(__builtin_ctz(e[2]) - 3);
    }
    ready[set] = 1;
    return 1;
}
int win_load_file(int set, const char *fn) {
    if(win_loaded(set)) return 1;
    file_t f = fs_open(fn, O_RDONLY); int ok = 0;
    if(f == FILEHND_INVALID) return 0;
    size_t n = fs_total(f); void *b = n > 64 && n < (1u << 18) ? memalign(32, (n + 31) & ~(size_t)31) : NULL;
    if(b && fs_read(f, b, n) == (ssize_t)n) ok = win_load_mem(set, b, n);
    free(b); fs_close(f);
    return ok;
}

/* ================= 四角形。半透明リストだけ ================= */
static pvr_dr_state_t *drp;
static int sent;
static float zq;
static uint32_t last[2];
static void begin(pvr_dr_state_t *dr, float z) { drp = dr; sent = 0; zq = z; last[0] = last[1] = 0; }
/* c0 = 上、c1 = 下の色 (どれも不透明)。mode 1 半透明 (4444 乗算済み)、2 背景に掛ける (元は MIN 合成 0x8007。白は背景のまま) */
static void box(int id, float x, float y, float w, float h, float sx, float sy, float sw, float sh, uint32_t c0, uint32_t c1) {
    const w_spr_t *s = spr_of(id); uint32_t tcw = tex[s->set][s->tex].tcw, tsp = tex[s->set][s->tex].tsp, w2 = 2u << 22 | 1u << 13 | 3u << 15 | tsp | 3u << 6 | (s->mode == 2 ? 2u << 29 : 1u << 29 | 5u << 26 | 1u << 20);
    zq += 0.5f;
    if(!sent || last[0] != w2 || last[1] != tcw) {
        uint32_t *q = (uint32_t *)pvr_dr_target(*drp);
        q[0] = 0x808C0000u | 2u << 24 | 8 | 2; q[1] = 6u << 29 | 1u << 25 | 1u << 23; q[2] = last[0] = w2; q[3] = last[1] = tcw; q[4] = q[5] = q[6] = q[7] = 0;
        pvr_dr_commit(q); sent += 32;
    }
    float iu = 1.0f / (float)(8u << (tsp >> 3 & 7)), iv = 1.0f / (float)(8u << (tsp & 7));
    for(int i = 0; i < 4; i++) {
        pvr_vertex_t *o = pvr_dr_target(*drp);
        o->flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX; o->x = i & 1 ? x + w : x; o->y = i & 2 ? y + h : y; o->z = zq; o->u = ((float)s->x + sx + (i & 1 ? sw : 0)) * iu; o->v = ((float)s->y + sy + (i & 2 ? sh : 0)) * iv; o->argb = i & 2 ? c1 : c0; o->oargb = 0;
        pvr_dr_commit(o); sent += 32;
    }
}
static void spr(int id, float x, float y) { const w_spr_t *s = spr_of(id); box(id, x, y, s->w, s->h, 0, 0, s->w, s->h, WHITE, WHITE); }
static void text(int font, float x, float y, int center, float sp, uint32_t c0, uint32_t c1, const char *s) {       /* 0x4DDF0。字の場所は元と同じく整数へ切り捨てる */
    const w_font_t *f = font == WF_COUNT ? &CFNT : &WFNT[font];
    if(center) { float w = 0; for(const char *q = s; *q; q++) w += (float)(*q > 32 && *q < 127 ? f->g[*q - 33].adv : f->space) + sp; x -= w * .5f; }
    for(; *s; s++) {
        if(*s <= 32 || *s >= 127) { x += (float)f->space + sp; continue; }
        const w_glyph_t *g = &f->g[*s - 33];
        if(g->w) box(f->spr, floorf(x), floorf(y), g->w, f->h, g->x, g->y, g->w, f->h, c0, c1);
        x += (float)g->adv + sp;
    }
}
/* 0x79DA0: 角と辺の絵で作る枠。x, y は左上の角、絵 1 枚 = w x h、横に n 枚と右の角 */
static void frame(int end, int x, int y, int w, int h, int n) {
    const float fw = (float)w, fh = (float)h;
    for(int k = 0; k < 2; k++) {                                  /* 上の段、下の段 (上下逆) */
        float yy = (float)(y + k * h), v = k ? fh : 0, vh = k ? -fh : fh;
        box(end, (float)x, yy, fw, fh, 0, v, fw, vh, WHITE, WHITE);
        box(end + 1, (float)(x + w), yy, fw * (float)(n - 1), fh, 4, v, 4, vh, WHITE, WHITE);      /* 横には一様なので 1 枚に引き伸ばす */
        box(end, (float)(x + n * w), yy, fw, fh, fw, v, -fw, vh, WHITE, WHITE);
    }
}

/* ================= 一時停止 ================= */
void pause_init(pause_t *p, int replay, int can_save, int vibration) { memset(p, 0, sizeof *p); p->replay = replay; p->can_save = !!can_save; p->vibration = !!vibration; p->cursor = replay == 2 && !can_save; }
int pause_step(pause_t *p, uint32_t b, int frames) {
    static const uint8_t yes[5] = { 0, PAUSE_MENU, PAUSE_RETRY, PAUSE_SAVE, PAUSE_AGAIN };
    const int n = p->replay == 2 ? 3 : 4, dead = p->replay == 2 ? 0 : 2; int d = b & UI_BTN_DOWN ? 1 : b & UI_BTN_UP ? n - 1 : 0, ok = (b & (UI_BTN_A | UI_BTN_START)) != 0;
    p->sound = 0; p->blink = (p->blink + (frames > 0 ? frames : 0)) % 61;
    if(d) {
        p->blink = 0; p->sound = 0x3001C;
        if(p->ask) p->no ^= 1;
        else { p->cursor = (p->cursor + d) % n; if(p->replay && !p->can_save && p->cursor == dead) p->cursor = (p->cursor + d) % n; }
        return PAUSE_STAY;
    }
    if(p->ask) {                                                  /* 0x73080 */
        if(b & UI_BTN_B || (ok && p->no)) { p->ask = 0; p->blink = 0; p->sound = 0x30019; return PAUSE_STAY; }
        if(!ok) return PAUSE_STAY;
        int k = p->ask; p->ask = 0; p->blink = 0; p->sound = 0x30019;
        return yes[k];
    }
    if(!p->replay && p->cursor == 3) {                            /* 0x72FAB、0x72FC4: 左で ON、右で OFF (設定の画面とは逆。元のまま) */
        int v = b & UI_BTN_LEFT ? 1 : b & UI_BTN_RIGHT ? 0 : p->vibration;
        if(v != p->vibration) { p->vibration = v; p->sound = 0x3001D; return PAUSE_VIBRATION; }
        return PAUSE_STAY;
    }
    if(!ok) return PAUSE_STAY;
    p->sound = 0x30019; p->blink = 0;                             /* 0x735C0 */
    if(p->replay == 2 && p->cursor < 2) return p->cursor ? PAUSE_AGAIN : PAUSE_SAVE;      /* 聞き返さない */
    if(p->cursor == 0) return PAUSE_EXIT;
    p->ask = p->replay == 2 ? 1 : p->replay ? (p->cursor == 1 ? 4 : p->cursor == 2 ? 3 : 1) : p->cursor == 1 ? 2 : 1;
    p->no = p->ask != 3;                                          /* はじめは NO。保存だけ YES */
    return PAUSE_STAY;
}
int pause_draw(const pause_t *p, pvr_dr_state_t *dr) {
    static const char *const L[2] = { "YES", "NO" };
    const uint32_t on = 0xff00f0ff; int lit = p->blink < 30;
    if(!ready[WIN_PAUSE]) return 0;
    begin(dr, 2200);
    frame(W_P_END, 145, 115, 31, 63, 10);
    if(p->ask) {                                                  /* 0x73080 */
        text(WF_9, 325, 124, 1, 0, TITLE_TOP, TITLE_BOTTOM, P_ASK[(p->ask - 1) & 3]);
        for(int i = 0; i < 2; i++) if(i != p->no || lit) text(WF_9, 325, 160 + 26.0f * (float)i, 1, 0, i == p->no ? on : WHITE, i == p->no ? on : WHITE, L[i]);
        return sent;
    }
    text(WF_9, 320, 124, 1, -1, TITLE_TOP, TITLE_BOTTOM, p->replay == 2 ? P_END[0] : "PAUSE");
    if(p->replay == 2) {                                          /* 0x72C90 */
        for(int i = 0; i < 3; i++) if(i != p->cursor || lit) { uint32_t c = i == p->cursor ? on : !i && !p->can_save ? 0xff888888 : WHITE; text(WF_9, 320, 145 + 23.0f * (float)i, 1, -1, c, c, P_END[1 + i]); }
        return sent;
    }
    for(int i = 0; i < 4; i++) {                                  /* 0x72C90 */
        uint32_t c = i == p->cursor ? on : p->replay && i == 2 && !p->can_save ? 0xff888888 : WHITE;
        if(i != p->cursor || lit) text(WF_9, 320, 145 + 23.0f * (float)i, 1, -1, c, c, P_ROW[p->replay][i]);
        if(i == 3 && !p->replay && (i != p->cursor || lit)) text(WF_9, 388, 213, 0, -1, c, c, p->vibration ? "ON" : "OFF");
    }
    return sent;
}

int loading_draw(pvr_dr_state_t *dr) { if(!ready[WIN_PAUSE]) return 0; begin(dr, 2200); spr(W_LOADING, LOAD_X, LOAD_Y); return sent; }

int press_steps;
int press_draw(int step, pvr_dr_state_t *dr) {                    /* 0x11380: 題名とデモ。半秒ごと */
    if(!ready[WIN_PAUSE] || step % 60 >= 30) return 0;
    begin(dr, 2200); spr(W_PRESS, 260, 381); spr(W_START, 315, 381);
    return sent;
}

int replay_draw(pvr_dr_state_t *dr) {
    const w_font_t *f = &WFNT[WF_9]; const char *s = "REPLAY"; float x = 600;
    if(!ready[WIN_PAUSE]) return 0;
    begin(dr, 2200);
    for(const char *q = s; *q; q++) x -= (float)f->g[*q - 33].adv * 1.5f;
    for(; *s; s++) { const w_glyph_t *g = &f->g[*s - 33]; box(f->spr, x, 40, g->w * 1.5f, f->h * 1.5f, g->x, g->y, g->w, f->h, 0xffffff00, 0xffa0a000); x += (float)g->adv * 1.5f; }
    return sent;
}

/* ================= クレイジーXの地図 ================= */
static int node_of(int stage) { for(int i = 0; i < 25; i++) if(NODES[i].stage == stage) return i; return 0; }
int map_move(int stage, uint32_t b, uint32_t open) {              /* 0x5EF30, 0x6D134 */
    int l = !!(b & UI_BTN_LEFT), r = !!(b & UI_BTN_RIGHT), u = !!(b & UI_BTN_UP), d = !!(b & UI_BTN_DOWN), way = l ? (u ? 4 : d ? 6 : 0) : r ? (u ? 5 : d ? 7 : 1) : u ? 2 : d ? 3 : -1, at;
    if(way < 0 || stage < 0 || stage >= MAP_PLACES) return stage;
    const int rides = open >> 31, up = way == 2 || way == 4 || way == 5, down = way == 3 || way >= 6;
    if(stage >= MAP_EXIT && !up && !down) return stage;
    if(stage == MAP_EXIT) return up ? NODES[19].stage : MAP_CABBIE;      /* 0x6CFD8..0x6D038: 上は 1-G、下は初めの行へ回る */
    if(stage == MAP_CABBIE) return up ? MAP_EXIT : rides ? MAP_CAB : NODES[0].stage;
    if(stage == MAP_CAB) return up ? MAP_CABBIE : NODES[0].stage;
    at = node_of(stage);
    for(int k = 0; k < 3; k++) {
        int n = NEXT[k][at][way];
        if(n > 25) return n == 27 ? MAP_EXIT : rides ? MAP_CAB : MAP_CABBIE;      /* 0x6D20B、0x6D229 */
        if(n < 25 && (open >> NODES[n].stage & 1)) return NODES[n].stage;
    }
    return stage;
}
int map_draw(int stage, uint32_t open, uint32_t cleared, int brief, float *z, pvr_dr_state_t *dr) {
    if(!ready[WIN_MAP]) return 0;
    begin(dr, *z);
    spr(W_MAP0, 206, 90); spr(W_MAP1, 462, 90);                   /* 0x5F240。線と点線の丸 */
    if(brief) frame(W_M_END, 155, 295, 30, 56, 12);               /* 0x60350 */
    for(int i = 0; i < 25; i++) {                                 /* 0x60390。開いていない所は点線の丸のまま */
        const w_node_t *n = &NODES[i]; const w_font_t *f = &WFNT[WF_10]; const char *s = STAGE_LABEL[n->stage]; float x = 206 + 42.0f * (float)n->col, y = 90 + 42.0f * (float)n->row;
        if(!(open >> n->stage & 1)) continue;
        spr(n->stage == stage ? W_NODE_ON : W_NODE, x, y);
        for(int k = 0; k < 3; k++) { const w_glyph_t *g = &f->g[s[k] - 33]; box(f->spr, n->x[k], y + 11, n->w[k], 17, g->x, g->y, g->w, f->h, 0xff000000, 0xff000000); }
        if(cleared >> n->stage & 1) spr(W_CLEARED, x - 6, y);
    }
    if(stage >= 0 && stage < 25) {                                /* 0x5FFA0 */
        frame(W_M_END, 378, 42, 29, 21, 5);
        text(WF_5, 388, 43, 0, 0, WHITE, WHITE, STAGE_LABEL[stage]); text(WF_5, 388, 62, 0, 0, WHITE, WHITE, STAGE_NAME[stage]);
    }
    *z = zq;
    return sent;
}
int cabbie_draw(int cab, int steps, float *z, pvr_dr_state_t *dr) {      /* 毎ステップ 50 画素、219 で止まる。経歴は描く前に、免許証は描いた後に動く */
    if(!ready[WIN_CABBIE] || cab < 0 || cab > 11) return 0;
    if(steps > 100) steps = 100;
    begin(dr, *z);
    spr(CARD + cab, steps < 10 ? 720 - 50.0f * (float)steps : steps == 10 ? 220 : 219, 130);
    for(int i = 0; i < 7; i++) {
        float x = 970 + 100.0f * (float)i - 50.0f * (float)steps, y = 263 + 17.0f * (float)i;
        if(x < 219) x = 219;
        if(x > 640) continue;
        text(WF_COUNT, x, y, 0, 0, 0xff000000, 0xff000000, CARD_LABEL[i]); text(WF_COUNT, x + 160, y, 0, 0, 0xff000000, 0xff000000, CARD_VALUE[cab][i]);
    }
    *z = zq;
    return sent;
}
