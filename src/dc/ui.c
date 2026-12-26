/* ui.c - 画面表示。ui.h と docs/UI.md を参照。番地は元の default.xbe */
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "ui_data.h"
#include "msg_data.h"
#include "window.h"
#include "ja.h"
#include "dest.h"
#include "figure.h"
#include "tape.h"

#define PAL_BASE 0x1000                     /* PVR の色表 (1024 x 32ビット) */
#define PAL_CFG  0x0108
#define PAL_ARGB8888 3u
#define TURN 9.58737992e-5f                 /* 2 pi / 65536 */
#define FOCAL 554.2563f                     /* 320 / tan 30度: 横の画角60度 (0xa9e60)。w = 1 - z */
#define WHITE 0xffffffffu
#define BLACK 0xff000000u
_Static_assert(S_FACE11 == S_FACE0 + 44 && S_FSG0 == S_FACE0 + 3 && S_CAR0_5 == S_CAR0_0 + 5 && S_RIDE2_5 == S_RIDE0_0 + 17, "sprite order");
#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define MAXTEX 32
#define MAXPAL 24

/* ================= 素材 ================= */
typedef struct { uint32_t tcw, tsp; pvr_ptr_t mem; } tex_t;
static struct { int n; tex_t t[MAXTEX]; int npal; struct { uint16_t first, count; uint32_t *v; } pal[MAXPAL]; } set_[UI_SETS];
static struct { pvr_ptr_t mem; int dest; } land[4];
int ui_missing;

static void pal_write(int set) {
    PVR_SET(PAL_CFG, PAL_ARGB8888);
    for(int i = 0; i < set_[set].npal; i++) for(int k = 0; k < set_[set].pal[i].count; k++) PVR_SET(PAL_BASE + 4 * (set_[set].pal[i].first + k), set_[set].pal[i].v[k]);
}
void ui_palette(void) { for(int s = 0; s < UI_SETS; s++) pal_write(s); }
int ui_loaded(int set) { return set >= 0 && set < UI_SETS && set_[set].n > 0; }

void ui_free(int set) {
    if(set < 0 || set >= UI_SETS) return;
    if(set == UI_SET_MENU) ja_free(JA_MENU); else if(set == UI_SET_HUD) ja_free(JA_HUD);        /* 日本語の絵は menu.pak と hud.pak に付いて回る */
    for(int i = 0; i < set_[set].n; i++) if(set_[set].t[i].mem) pvr_mem_free(set_[set].t[i].mem);
    if(set_[set].npal) free(set_[set].pal[0].v);
    memset(&set_[set], 0, sizeof(set_[set]));
    if(set == UI_SET_HUD) for(int i = 0; i < 4; i++) { if(land[i].mem) pvr_mem_free(land[i].mem); land[i].mem = NULL; }
}

static int pow2(uint32_t v) { return v >= 8 && v <= 1024 && !(v & (v - 1)); }
static uint32_t size_bits(uint32_t w, uint32_t h) { return (uint32_t)(__builtin_ctz(w) - 3) << 3 | (uint32_t)(__builtin_ctz(h) - 3); }
static uint32_t tex_bytes(uint32_t tcw, uint32_t w, uint32_t h) { uint32_t f = tcw >> 27 & 7; return tcw >> 30 & 1 ? 2048 + w * h / 4 : f == 5 ? w * h / 2 : f == 6 ? w * h : w * h * 2; }

int ui_load_mem(int set, const void *image, size_t size) {
    const uint8_t *b = image; const uint32_t *h = image;
    if(set < 0 || set >= UI_SETS || !b || size < 64 || memcmp(b, "CTUI", 4) || h[1] != 1 || !h[2] || h[2] > MAXTEX || h[3] > MAXPAL || h[4] != UI_DATA_ID || h[6] != size || h[5] > size || (h[5] & 31)) return 0;
    const uint32_t nt = h[2], np = h[3], end = h[5] / 4; const uint32_t *p = h + 8 + 8 * nt, *q = p; uint32_t total = 0;
    if(32 + 32 * nt > h[5]) return 0;
    for(uint32_t i = 0; i < nt; i++) {
        const uint32_t *e = h + 8 + 8 * i;
        if(!pow2(e[1]) || !pow2(e[2]) || (e[3] & 31) || e[3] < h[5] || e[3] > size || e[4] > size - e[3] || e[4] < tex_bytes(e[0], e[1], e[2])) return 0;
    }
    for(uint32_t i = 0; i < np; i++) {
        if((uint32_t)(q - h) + 2 > end || q[1] > 256 || q[0] + q[1] > 1024 || (uint32_t)(q - h) + 2 + q[1] > end) return 0;
        total += q[1]; q += 2 + q[1];
    }
    ui_free(set);
    for(uint32_t i = 0; i < nt; i++) {
        const uint32_t *e = h + 8 + 8 * i; tex_t *t = &set_[set].t[i];
        t->mem = pvr_mem_malloc(e[4]); set_[set].n = (int)i + 1;
        if(!t->mem) { ui_free(set); return 0; }
        pvr_txr_load(b + e[3], t->mem, e[4]);
        t->tcw = e[0] | (((uint32_t)(uintptr_t)t->mem & 0x7fffff) >> 3); t->tsp = size_bits(e[1], e[2]);
    }
    if(np) {
        uint32_t *v = malloc(total * 4 + 4);
        if(!v) { ui_free(set); return 0; }
        for(uint32_t i = 0; i < np; i++) { set_[set].pal[i].first = (uint16_t)p[0]; set_[set].pal[i].count = (uint16_t)p[1]; set_[set].pal[i].v = v; memcpy(v, p + 2, p[1] * 4); v += p[1]; p += 2 + p[1]; }
        set_[set].npal = (int)np;
    }
    pal_write(set);
    return 1;
}

void *(*ui_room)(size_t n); void (*ui_room_free)(void *p);
int ui_load_file(int set, const char *fn) {
    file_t f = fs_open(fn, O_RDONLY); int ok = 0;
    if(f == FILEHND_INVALID) return 0;
    size_t n = fs_total(f); void *b = n > 64 && n < (4u << 20) ? ui_room ? ui_room(n) : memalign(32, (n + 31) & ~(size_t)31) : NULL;
    for(int k = 0; b && k < 3; k++) if(fs_seek(f, 0, SEEK_SET) == 0 && fs_read(f, b, n) == (ssize_t)n) { ok = ui_load_mem(set, b, n); break; }      /* a read error is often gone the next time */
    if(b && ui_room) ui_room_free(b); else free(b);
    fs_close(f);
    if(ok && set == UI_SET_MENU) ja_load(JA_MENU); else if(ok && set == UI_SET_HUD) ja_load(JA_HUD);
    return ok;
}

int hud_landmark(int slot, int dest, const void *data) {
    if(slot < 0 || slot > 3 || !data) return 0;
    if(!land[slot].mem) land[slot].mem = pvr_mem_malloc(UI_LAND_SIZE);
    if(!land[slot].mem) return 0;
    pvr_txr_load(data, land[slot].mem, UI_LAND_SIZE); land[slot].dest = dest;
    return 1;
}

/* ================= 四角形を送る ================= */
static pvr_dr_state_t *drp;
static int cur_list, only_tr, sent;
static float zq;                            /* 1/w。後に描くものほど手前 */
static float mz;                            /* 立体の文字とコイン: 同じ組の中は本当の奥行きで前後が決まるように、この 1 つの値に足す */
static uint32_t last[3];
static uint32_t mix;                        /* 半透明の混ぜ方の代わり (TSP の上位 6 ビット、0 = ふつう)。頂点の色はそのまま送る */
#define MIX_WORD (3u << 29 | 5u << 26)     /* 1-DESTCOLOR, 1-SRCALPHA (0x53de9) */
static const uint8_t listno[3] = { 0, 4, 2 };

void ui_begin(pvr_dr_state_t *dr, int list) { drp = dr; cur_list = list; only_tr = 0; sent = 0; zq = 1000.0f; last[0] = last[1] = last[2] = 0; }
int ui_end(void) { drp = NULL; return sent; }

static uint32_t premul(uint32_t c) {
    uint32_t a = c >> 24;
    if(a == 255) return c;
    return a << 24 | ((c >> 16 & 255) * a / 255) << 16 | ((c >> 8 & 255) * a / 255) << 8 | (c & 255) * a / 255;
}
static uint32_t fade(uint32_t c, float a) { a = a < 0 ? 0 : a > 1 ? 1 : a; return (c & 0xffffff) | (uint32_t)((float)(c >> 24) * a) << 24; }

/* v: 左上、右上、左下、右下。kind 0 乗算済み画像、1 1555 (抜き)、2 565 (不透明)、3 色だけ、4 不透明の色だけ */
typedef struct { float x, y, u, v; uint32_t c; } vt_t;
static int begin_poly(uint32_t tcw, uint32_t tsp, int kind, int translucent) {
    int list = only_tr || translucent || kind == 0 || kind == 3 ? UI_TR : kind == 1 ? UI_PT : UI_OP;
    zq += 0.5f;
    if(list != cur_list || !drp) return 0;
    uint32_t w1 = 6u << 29 | (kind < 3 ? 1u << 25 : 0) | 1u << 23;      /* 手前なら描く、裏表なし */
    uint32_t w2 = 2u << 22 | (kind < 3 ? 1u << 13 | 3u << 15 | tsp : 0) | 3u << 6;
    if(list == UI_TR) w2 |= (mix ? mix : (kind == 0 ? 1u << 29 : 4u << 29) | 5u << 26) | 1u << 20;     /* 乗算済み: ONE, 1-SRCALPHA */
    else if(list == UI_PT) w2 |= 4u << 29 | 5u << 26 | 1u << 20;
    else w2 |= 1u << 29;
    if(kind >= 3) tcw = 0;
    if(last[0] != w1 || last[1] != w2 || last[2] != tcw || !sent) {
        uint32_t *h = (uint32_t *)pvr_dr_target(*drp);
        h[0] = 0x808C0000u | (uint32_t)listno[list] << 24 | (kind < 3 ? 8 : 0) | 2;
        h[1] = last[0] = w1; h[2] = last[1] = w2; h[3] = last[2] = tcw; h[4] = h[5] = h[6] = h[7] = 0;
        pvr_dr_commit(h); sent += 32;
    }
    return 1;
}
static float view_k = 1;                     /* 画面の中心を軸にした拡大。結果画面の揺れだけが使う */
static void vert(float x, float y, float z, float u, float v, uint32_t c, int eol) {
    if(view_k != 1) { x = 320 + (x - 320) * view_k; y = 240 + (y - 240) * view_k; }
    pvr_vertex_t *o = pvr_dr_target(*drp);
    o->flags = eol ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX; o->x = x; o->y = y; o->z = z; o->u = u; o->v = v; o->argb = c; o->oargb = 0;
    pvr_dr_commit(o); sent += 32;
}
static void poly4(uint32_t tcw, uint32_t tsp, int kind, const vt_t v[4]) {
    int tr = (v[0].c & v[1].c & v[2].c & v[3].c) >> 24 != 255;
    if(!begin_poly(tcw, tsp, kind, tr)) return;
    for(int i = 0; i < 4; i++) vert(v[i].x, v[i].y, zq, v[i].u, v[i].v, kind == 0 && !mix ? premul(v[i].c) : v[i].c, i == 3);
}
static int spr_tex(int id, int bank, uint32_t *tcw, uint32_t *tsp, int *kind) {
    const ui_spr_t *s = &SPR[id];
    if(set_[s->set].n <= s->tex) { ui_missing++; return 0; }
    const tex_t *t = &set_[s->set].t[s->tex]; uint32_t f = t->tcw >> 27 & 7;
    *tcw = t->tcw; *tsp = t->tsp; *kind = f == 0 ? 1 : f == 1 ? 2 : 0;
    if(f == 5) *tcw |= (uint32_t)(s->bank + bank) << 21;
    if(f == 6) *tcw |= (uint32_t)s->bank << 25;
    return 1;
}
static float tw(uint32_t tsp) { return (float)(8u << (tsp >> 3 & 7)); }
static float th(uint32_t tsp) { return (float)(8u << (tsp & 7)); }

/* 絵の横 a..b (0..1) の部分。中心 (cx,cy)、大きさ w x h、回転 ang */
static void spr_piece(int id, int bank, float a, float b, float cx, float cy, float w, float h, float ang, uint32_t c) {
    const ui_spr_t *s = &SPR[id]; uint32_t tcw, tsp; int kind;
    if(!(c >> 24) || !spr_tex(id, bank, &tcw, &tsp, &kind)) return;
    float iu = 1.0f / tw(tsp), iv = 1.0f / th(tsp), u0 = (s->x + s->w * a) * iu, v0 = s->y * iv, u1 = (s->x + s->w * b) * iu, v1 = (s->y + s->h) * iv, co = 1, si = 0;
    if(ang != 0) { co = fcos(ang); si = fsin(ang); }
    float ax = w * .5f * co, ay = w * .5f * si, bx = -h * .5f * si, by = h * .5f * co;
    vt_t v[4] = { { cx - ax - bx, cy - ay - by, u0, v0, c }, { cx + ax - bx, cy + ay - by, u1, v0, c }, { cx - ax + bx, cy - ay + by, u0, v1, c }, { cx + ax + bx, cy + ay + by, u1, v1, c } };
    poly4(tcw, tsp, kind, v);
}
static void spr_rot(int id, int bank, float cx, float cy, float w, float h, float ang, uint32_t c) { spr_piece(id, bank, 0, 1, cx, cy, w, h, ang, c); }
static void spr_to(int id, int bank, float x, float y, float w, float h, uint32_t c) { spr_rot(id, bank, x + w * .5f, y + h * .5f, w, h, 0, c); }
static void spr(int id, float x, float y, uint32_t c) { spr_to(id, 0, x, y, SPR[id].w, SPR[id].h, c); }

void ui_put(uint32_t tcw, uint32_t tsp, float x, float y, float w, float h, float sx, float sy, float sw, float sh, uint32_t c) {
    float iu = 1.0f / tw(tsp), iv = 1.0f / th(tsp), u0 = sx * iu, v0 = sy * iv, u1 = (sx + sw) * iu, v1 = (sy + sh) * iv;
    vt_t v[4] = { { x, y, u0, v0, c }, { x + w, y, u1, v0, c }, { x, y + h, u0, v1, c }, { x + w, y + h, u1, v1, c } };
    poly4(tcw, tsp, 0, v);
}

void ui_line(float x0, float y0, float x1, float y1, float w, uint32_t c) {
    float dx = x1 - x0, dy = y1 - y0, l = fsqrt(dx * dx + dy * dy), k = l > 0 ? .5f * w / l : 0, nx = -dy * k, ny = dx * k;
    vt_t v[4] = { { x0 + nx, y0 + ny, 0, 0, c }, { x1 + nx, y1 + ny, 0, 0, c }, { x0 - nx, y0 - ny, 0, 0, c }, { x1 - nx, y1 - ny, 0, 0, c } };
    poly4(0, 0, 3, v);
}

/* ---- 文字 */
static int font_index(int f) { static const uint8_t no[F_COUNT] = { [F_1] = 1, [F_4] = 4, [F_5] = 5, [F_9] = 9, [F_10] = 10, [F_14] = 14, [F_15] = 15 }; for(int i = 0; i < F_COUNT; i++) if(no[i] == f) return i; return F_5; }
static float width_i(int f, const char *s, float sc, float sp) { float w = 0; for(; *s; s++) w += ((*s > 32 && *s < 127) ? FNT[f].g[*s - 33].adv : FNT[f].space) * sc + sp; return w; }
int ui_text_width(int font, const char *s, float sc, float sp) { return (int)width_i(font_index(font), s, sc, sp); }
static void text_i(int f, float x, float y, int align, float sc, float sp, uint32_t top, uint32_t bot, const char *s) {
    const ui_font_t *F = &FNT[f]; uint32_t tcw, tsp; int kind;
    if(!((top | bot) >> 24) || !*s || !spr_tex(F->spr, 0, &tcw, &tsp, &kind)) return;
    float iu = 1.0f / tw(tsp), iv = 1.0f / th(tsp), h = F->h * sc, w = width_i(f, s, sc, sp);
    if(align == UI_CENTER) x = floorf(x - w * .5f); else if(align == UI_RIGHT) x -= w;
    for(; *s; s++) {
        if(*s <= 32 || *s >= 127) { x += F->space * sc + sp; continue; }
        const ui_glyph_t *g = &F->g[*s - 33];
        if(g->w) {
            float u0 = (SPR[F->spr].x + g->x) * iu, v0 = (SPR[F->spr].y + g->y) * iv, u1 = u0 + g->w * iu, v1 = v0 + F->h * iv, x1 = x + g->w * sc;
            vt_t v[4] = { { x, y, u0, v0, top }, { x1, y, u1, v0, top }, { x, y + h, u0, v1, bot }, { x1, y + h, u1, v1, bot } };
            poly4(tcw, tsp, kind, v);
        }
        x += g->adv * sc + sp;
    }
}
void ui_text(int font, float x, float y, int align, float sc, float sp, uint32_t top, uint32_t bot, const char *s) { text_i(font_index(font), x, y, align, sc, sp, top, bot, s); }

/* ================= HUD ================= */
static struct {
    int t, low;                             /* 経過、10秒未満になってから */
    float dig[17], digv[17];                /* 運賃機械の数字の位置: 0 空白、1..10 = 数字 0..9。その速さ */
    int money, pay_kind, npay; float board_y, board_v;      /* 前の状態、払いのコインの色。3枚の板の揺れ (2bb17c, 2bb180) */
    struct { int life; float x, y, v, a; } pay[18];         /* 0x55560 */
    int sign, rate_t, rate; uint32_t rate_mix; int tip_t, tip_kind, tip_combo, tip_cents; float slide, word;
    struct { int t, cents, level, n; float x, y, vy; } coin[8]; int ncoin, tip_last;
    int cu, cu_b, cu_old; float cu_x, cu_y, cu_vx, cu_k, cu_kk, cu_s, cu_f;      /* 客の残り時間 (cust_step)、色 */
    int pan, pan_ev, pan_p, pan_t, pan_key; float pan_x;        /* 行き先の写真 (2c16f4): 0 隠れている 1 入る 2 出ている 3 出て行く 4 大きな名前が入る 5 名前が出て行く。出来事 (1cbc30) */
    int ndest, party, dest[4], city, big, ord[4], was[4]; float swap, dist[4]; int warn, warn_t, msg, msg_t, cls; float pulse;      /* 並び順、前の並び順、入れ替えの進み */
} H;
float ui_pulse(int frame) { return (float)(127 + (int)(127 * fsin((float)(frame & 31) * (0x40c * 6.2831853f / 65536)))) / 255; }      /* 0x61210: 32 ステップごとに半分から全部まで */
float ui_slide(int i, int right, int frame, float stop) {       /* 0x6A800: 左は -200-200i、右は 840+200i (0x1cd4d4、0x1cd510) から 45 ずつ。止まる所を過ぎたコマはそのまま見え、次のコマで stop に止まる */
    float x = right ? 840.0f + 200.0f * (float)i - 45.0f * (float)frame : -200.0f - 200.0f * (float)i + 45.0f * (float)frame;
    return right ? (x + 45 > stop ? x : stop) : x - 45 < stop ? x : stop;
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
void hud_reset(void) { memset(&H, 0, sizeof(H)); H.rate_t = H.tip_t = -1; H.pan_x = -300; H.swap = 1; H.pan_ev = 4; H.tip_last = 99; for(int i = 0; i < 8; i++) H.coin[i].t = -1; for(int i = 0; i < 4; i++) H.dest[i] = -1; }

static int seed = 1;
static float rnd1(void) { seed = (int)((uint32_t)seed * 214013u + 2531011u); return (float)((uint32_t)seed >> 16 & 0x7fff) * (1.0f / 32768.0f); }
/* 数字の帯 (0x560e7): ばねで目標へ。下がる時は空白を通って一方向に回り切る。spin = 払いの間、空白でない桁を速さ .3675 で回し続ける */
static void roll(int k, float t, int spin, int wrap) {
    float *p = &H.dig[k], *v = &H.digv[k], d = t - *p;
    if(!wrap || fabsf(d) < .8f || d > 0) { if(!spin) *v = *v * .54f + d * .1323f; else if(t > 0) *v = .3675f; *p += *v; }
    else { if(!spin) *v = *v * .54f + (d + 11) * .1323f; else if(t > 0) *v = .3675f; *p = fmodf(*p + *v, 11); }
}
static void set_digits(int first, int n, int v, int minimum, int spin, int wrap) {   /* first が最上位。頭の0は空白 (下から minimum 桁は必ず出す) */
    for(int i = n - 1; i >= 0; i--) { int show = n - 1 - i < minimum || v > 0; roll(first + i, show ? (float)(v % 10 + 1) : 0.0f, spin, wrap); v /= 10; }
}
/* 0x556a0: 板の揺れと、合計へ移す間に中央から運賃機械へ飛ぶコイン (3ステップに1枚) */
static int rank_shown(const hud_state_t *s) { return (s->money == 9 || s->money == 10 || s->money == 2) && s->ranking > 0 && !s->clock_mode; }
static void money_step(const hud_state_t *s) {
    int m = s->money, pay = m == 9 || m == 10, c = s->money_count;
    if(m != H.money) {
        if(m == 7) H.board_v = -1.8f; else if(m == 10) H.board_v = -1.7f; else if(m == 4 && H.money == 3) H.board_v = 1.8f;
        if(m == 9 || (m == 10 && H.money != 9)) H.pay_kind = s->fare < 100000 ? 0 : s->fare < 200000 ? 1 : 2;
        H.money = m;
    }
    H.board_v = (H.board_v - H.board_y * .25f) * .55f; H.board_y += H.board_v;
    set_digits(0, 8, clampi(s->total, 0, 99999999), 3, pay && c >= 60 && c < 90, 1);
    if(s->fare_on) set_digits(8, 7, clampi(s->fare, 0, 9999999), 3, pay && c < 30, 1);
    if(rank_shown(s)) set_digits(15, 2, clampi(s->ranking, 1, 99), 1, 0, 0);
    /* 0x55560、0x53820: 生まれたコインは同じコマのうちに 1 回動く。50 コマ見える */
    if(pay && c >= 0 && c < 70 && c % 3 == 0) {
        int k = H.npay++ % N(H.pay), a;
        H.pay[k].life = 51; H.pay[k].v = 20 - 10 * rnd1(); H.pay[k].x = 300 + 40 * rnd1(); H.pay[k].y = 220 + 40 * rnd1(); a = (int)(rnd1() * 20480); a += a < 0x2800 ? -0x1000 : 0x1000; H.pay[k].a = (float)a * TURN;
    }
    for(int i = 0; i < N(H.pay); i++) if(H.pay[i].life > 0) {
        float d = atan2f(480 - H.pay[i].x, H.pay[i].y - 70) - H.pay[i].a;
        H.pay[i].life--; H.pay[i].v *= .97f;
        while(d > 3.1415927f) d -= 6.2831853f;
        while(d < -3.1415927f) d += 6.2831853f;
        H.pay[i].a += d * .15f; H.pay[i].x += fsin(H.pay[i].a) * H.pay[i].v; H.pay[i].y -= fcos(H.pay[i].a) * H.pay[i].v;
    }
}

static void cust_step(const hud_state_t *s) {   /* 0x98290: 腰の所から出て、頭の右上へ引かれながら (0x98481、飛んでいる間も毎コマ) 回り込み、後は付いて行く。cu = 2 飛ぶ 3 付いて行く 4 残り少ない (大きさが脈打つ) 5 時間切れ: 止まる */
    static const float A[5] = { 1, 1.12f, 1.24f, 1.12f, 1 }, B[5] = { 1, 1.16f, 1.28f, 1.16f, 1 };
    float tx = s->cust_x + 28, ty = s->cust_y - 28, dx, dy, d; int f = s->cust_time, b = -1, r; static int last;
    if(!s->cust_on || !s->cust_near) { if(!s->cust_on) H.cu = 0; return; }
    if(!(fabsf(s->cust_x) < 4000 && fabsf(s->cust_y) < 4000 && fabsf(s->cust_hx) < 4000 && fabsf(s->cust_hy) < 4000)) return;
    if(!H.cu) { H.cu = 2; H.cu_x = s->cust_hx; H.cu_y = s->cust_hy; H.cu_s = 15; H.cu_vx = -1; H.cu_k = 1; H.cu_kk = .5f; H.cu_b = H.cu_old = 0; H.cu_f = 1; return; }
    if(H.cu_f < 1) H.cu_f += .075f;
    if(H.cu > 4) return;
    if(H.cu == 2) {
        dx = tx - H.cu_x; dy = ty - H.cu_y; d = fsqrt(dx * dx + dy * dy);
        if(d < 5) { H.cu = 3; H.cu_vx = 1; }
        else { dx /= d; dy /= d; H.cu_x += .9f * dx + H.cu_s * dy; H.cu_y += .9f * dy - H.cu_s * dx; H.cu_s *= .94f; }
    }
    H.cu_vx += (tx - H.cu_x - H.cu_vx) * .18f; H.cu_x += H.cu_vx; H.cu_y += (ty - H.cu_y) * .25f;
    if(H.cu < 4) { if(f <= s->cust_slow) { b = 2; H.cu++; } else if(f <= s->cust_fast) b = 1; }
    else {
        r = f > 0 ? f % 60 : 0;
        if(f < 180) { b = f > 0 ? 3 : 4; if(f <= 0) H.cu = 5; H.cu_kk = B[r % 30 % 5]; }
        else if(r < 30) H.cu_kk += .02f;
        else if(r < 45) H.cu_kk -= (H.cu_kk - 1) * .02f;
        else H.cu_kk = A[r % 5];
        H.cu_k = H.cu_kk;
    }
    if(b >= 0 && b != last) { H.cu_old = H.cu_b; H.cu_b = last = b; H.cu_f = 0; }        /* 0x523a6: 元は最後の色を客が替わっても忘れない。緑で降ろした次の客は、黄色になるまで青のまま */
}

/* 0x5b180 と 0x5afe0。写真: 乗車中は出したまま、走り出して 180 ステップで隠す。ボタンでまた出し、押している間は出したまま。出てから 20 ステップ過ぎに押すか離すと隠す。
 * 降車: 写真が隠れてから名前が中央へ。まだ客がいれば名前の後でまた写真。出来事: 1 走る 2 降車 4 降車の終わり 5 逃げた、時間切れ 6 乗車 (0 = 乗車の写真を出した後) */
static void panel_step(const hud_state_t *s) {
    int key = s->dest_key != 0, press = key && !H.pan_key, off = !key && H.pan_key, n = clampi(s->ndest, 0, 4), p = s->chosen ? 3 : s->board ? 1 : n > 0 ? 2 : 0;
    H.pan_key = key;
    if(p != H.pan_p) {
        int out = H.pan > 0 && H.pan < 3;
        if(p == 1) { H.pan_ev = 6; H.pan = 5; }
        else if(p == 3) { H.pan_ev = 2; if(out) H.pan = 3; H.big = s->reached; }
        else if(H.pan_p == 3) { H.pan_ev = 4; if(out) H.pan = 3; }
        else if(p == 2) { if(H.pan_p == 0 && !H.pan) H.pan = 1; H.pan_ev = 1; }
        else { H.pan_ev = 5; if(out) H.pan = 3; }
        H.pan_p = p;
    }
    if(n > 0 && H.pan < 3 && H.pan_ev != 2 && H.pan_ev != 5) {
        H.ndest = n; H.party = clampi(s->party, n, 4); H.city = s->city;
        for(int i = 0; i < 4; i++) { H.dest[i] = i < n ? s->dest[i] : -1; H.dist[i] = i < n ? s->dist[i] : 0; }
    }
    if(H.pan == 3) for(int i = 0; i < H.ndest; i++) for(int k = 0; k < n; k++) if(s->dest[k] == H.dest[i]) H.dist[i] = s->dist[k];         /* 隠れて行く間も距離は数える */
    switch(H.pan) {
    case 0: if(H.pan_ev == 2) H.pan = 4; else if(H.pan_ev == 6) { H.pan_ev = 0; H.pan = 1; } else if(H.pan_ev == 1 && press && n) H.pan = 1; H.pan_x = -300; break;
    case 1: H.pan_x += 48; if(H.pan_x >= 52) { H.pan_x = 52; H.pan_t = 180; H.pan = 2; } break;
    case 2:
        if(H.pan_ev == 0) H.pan_t = 180;
        if(--H.pan_t <= 0) { if(key) H.pan_t++; else H.pan = 3; }
        else if(H.pan_t < 160) { if(press || off) H.pan = 3; }
        else if(press) H.pan_t = 180;
        break;
    case 3:
        if(H.pan_ev == 1 && press) { H.pan = 1; break; }
        H.pan_x -= 48;
        if(H.pan_x <= -300) { H.pan_x = -300; H.pan = H.pan_ev == 2 ? 4 : H.pan_ev >= 4 ? 5 : 0; }
        break;
    case 4: if(H.pan_ev == 4 || H.pan_ev == 5) { H.pan = 5; break; } H.pan_x += 48; if(H.pan_x > 320) H.pan_x = 320; break;
    default:
        H.pan_x -= 48;
        if(H.pan_x > -300) break;
        H.pan_x = -300;
        if(H.pan_ev == 1 || (H.pan_ev == 4 && n > 0)) { H.pan_ev = 1; H.pan = 1; } else H.pan = 0;           /* 6: 1 コマ待ってから (0x5b407) */
    }
    /* 0x5b41d: 近い順に並べ、順が変わると .08 ずつ入れ替わる */
    int o[4] = { -1, -1, -1, -1 };
    for(int i = 0; i < H.ndest; i++) { int k = i; for(; k > 0 && H.dist[i] < H.dist[o[k - 1]]; k--) o[k] = o[k - 1]; o[k] = i; }
    for(int i = 0; i < 4; i++) o[i] = o[i] >= 0 ? H.dest[o[i]] : -1;
    if(memcmp(o, H.ord, sizeof(o))) {        /* 降りた客の分は動かずに詰まる。元の並びは降りた客も含む番号なので変わらない */
        int same = 1; for(int i = 0; i < 4; i++) { int k = 0; while(k < 4 && H.ord[k] != o[i]) k++; if(k == 4) same = 0; k = 0; while(k < 4 && o[k] != H.ord[i]) k++; if(k == 4) same = 0; }
        H.swap = same ? 0 : 1; memcpy(H.ord, o, sizeof(o));
    }
    if((H.swap += .08f) > 1 || H.pan < 1) { H.swap = 1; memcpy(H.was, o, sizeof(o)); }
}

void hud_step(const hud_state_t *s) {
    float ad = s->ndest > 0 && s->dist[0] >= 0 && s->dist[0] < 1800 ? s->dist[0] : 1800;
    H.t++; H.pulse += (288 + 1800 - ad) * TURN; if(H.pulse > 6.2831853f) H.pulse -= 6.2831853f;      /* 0x59353: 近いほど速い */
    H.low = s->time < 600 ? H.low + 1 : 0;
    money_step(s);
    if(s->rating != HUD_RATE_NONE && s->rating >= -2 && s->rating <= 2) { H.rate = s->rating; H.rate_t = 0; } else if(H.rate_t >= 0 && ++H.rate_t >= 164) H.rate_t = -1;
    if(s->tip > 0) {
        H.word = s->tip_kind == H.tip_last ? 0 : 100; H.tip_last = s->tip_kind;        /* 言葉は前と違う技の時だけ滑って入る (0x2BB164) */
        H.tip_t = 0; H.slide = 100; H.tip_kind = s->tip_kind; H.tip_combo = clampi(s->combo, 0, 99);
        for(int i = 0, n = clampi(s->tip_count, 0, 4); i < n; i++) {                   /* 0x53540: 1人に1枚 */
            int k = H.ncoin++ & 7; H.coin[k].t = 0; H.coin[k].cents = clampi(s->tip, 0, 99999); H.coin[k].level = s->tip_level; H.coin[k].n = i ? 0 : n;
            H.coin[k].x = 320 - (float)((n - 1) * 5 + i * 10); H.coin[k].y = 240 + 8 * (float)i; H.coin[k].vy = 12 + 1.5f * rnd1();
        }
    } else if(H.tip_t >= 0) { H.slide *= .7f; H.word *= .7f; if(++H.tip_t >= 84) { H.tip_t = -1; H.tip_last = 99; } }
    for(int i = 0; i < 8; i++) if(H.coin[i].t >= 0) {        /* 消えるかは動く前に見る (0x53550) */
        if(H.coin[i].vy < 0 && H.coin[i].y > 100) { H.coin[i].t = -1; continue; }
        H.coin[i].t++; H.coin[i].vy -= .5f; H.coin[i].x += 5; H.coin[i].y -= H.coin[i].vy;
    }
    cust_step(s);
    panel_step(s);
    if(s->warn != H.warn) { H.warn = s->warn; H.warn_t = 0; } else H.warn_t++;
    if(H.warn == HUD_WARN_EXIT || H.warn == HUD_WARN_BRAKE) H.warn_t = H.sign++;         /* この2つは点滅を営業の始めから通しで数える (2c16e4) */
    if(s->msg != H.msg) { H.msg = s->msg; H.msg_t = 0; } else H.msg_t++;
    H.cls = clampi(s->cls, 0, 10);
}

/* 大小の数字。cx = 中心、y = 上端 (0x51640 / 0x521f0)。縮めた数字も、縮める前の幅の半分だけ左から始まる (元のまま) */
static void big(int d, float cx, float y, float k, int bank, float a) { int id; static const uint16_t t[12] = { S_BIG0, S_BIG1, S_BIG2, S_BIG3, S_BIG4, S_BIG5, S_BIG6, S_BIG7, S_BIG8, S_BIG9, S_BIG10, S_BIG11 }; id = t[d]; float w = (float)(int)(SPR[id].w * k), h = SPR[id].h * k; spr_to(id, bank, cx - (float)(SPR[id].w >> 1), y, w, h, fade(WHITE, a)); }
static void small(int d, float x, float y, int bank, float a) { static const uint16_t t[14] = { S_SMALL0, S_SMALL1, S_SMALL2, S_SMALL3, S_SMALL4, S_SMALL5, S_SMALL6, S_SMALL7, S_SMALL8, S_SMALL9, S_SMALL10, S_SMALL11, S_SMALL12, S_SMALL13 }; spr_to(t[d], bank, x, y, SPR[t[d]].w, SPR[t[d]].h, fade(WHITE, a)); }

static void draw_time(const hud_state_t *s) {
    int fr = s->time < 0 ? 0 : s->time, t = fr / 60; float a = H.low * .075f;
    if(!s->clock_mode && t > 999) { t = 999; fr = 999 * 60 + 59; }
    if(fr > 99 * 3600 + 3599) { fr = 99 * 3600 + 3599; t = fr / 60; }
    if(s->clock_run && fr < 600 && (fr >= 360 ? fr % 60 > 50 : fr >= 180 ? fr % 30 > 20 : fr % 10 > 5)) a = -1;         /* 残り10秒からは点滅 (0x51d51, 0x5209a) */
    for(int b = 0; b < 2 && a >= 0; b++) {      /* 10秒を切ると 14 ステップかけて赤へ (0x51a50) */
        if((b == 0 && a >= 1) || (b == 1 && a <= 0)) continue;
        float al = b && a < 1 ? a : 1;
        if(!s->clock_mode) {
            if(t >= 100) { big(t % 10, 150, 35, 1, b, al); big(t / 10 % 10, 110, 35, 1, b, al); big(t / 100, 70, 35, 1, b, al); }       /* 一の位から。重なる所は上の位が前 */
            else { big(t % 10, 130, 35, 1, b, al); big(t / 10, 90, 35, 1, b, al); }
        } else {                                /* 0x51e20: 分:秒"1/100。1分未満は秒だけ、10分からは右へずれる */
            int c = fr ? (fr * 100 - 1) / 60 % 100 : 0, m = t / 60;           /* 元は fr x (1/60) の端数 x 100 を切り捨てる: 1/60 が少し小さいので、ちょうどの時は 99 と出る (0x520f8) */
            float x = m >= 10 ? 75 : m ? 45 : 15;
            big(c % 10, x + 197, 65, .5f, b, al); big(c / 10, x + 175, 65, .5f, b, al); big(11, x + 163, 35, 1, b, al);
            big(t % 10, x + 130, 35, 1, b, al); big(t / 10 % 6, x + 90, 35, 1, b, al);
            if(m) { big(10, x + 67.5f, 35, 1, b, al); big(m % 10, x + 40, 35, 1, b, al); }
            if(m >= 10) big(m / 10, x, 35, 1, b, al);
        }
    }
    spr(S_GAMETIME, (s->clock_mode ? 85 : 57) + X_GAMETIME, 98 + Y_GAMETIME, WHITE);
}

/* cut: この線 y = cut[0] x + cut[1] より上は描かない (上の板の陰)。NULL = 全部 */
static void digit(const float q[4][2], float p, const float *cut, uint32_t c) {     /* 物体22。上下を暗くして円筒に見せる: 画像9 (黒、濃さは縦だけに変わる。2枚目の絵、0xaabd9 = 前乗算の濃さで重ねる) を 3 枚の帯で写す。差は 32 段で最大 .052、平均 .027 */
    static const float at[4] = { 0, .29f, .51f, 1 };
    uint32_t tcw, tsp, a = c & 0xff000000u; int kind; vt_t v[4]; float o = -p * .0625f, from[2] = { 0, 0 };
    if(!spr_tex(S_STRIP, 0, &tcw, &tsp, &kind)) return;
    if(cut) for(int s = 0; s < 2; s++) { from[s] = (cut[0] * q[s][0] + cut[1] - q[s][1]) / (q[2 + s][1] - q[s][1]); if(from[s] >= 1) return; }
    for(int i = 0; i < 4; i++) {
        uint32_t k = a | (i % 3 ? 0xf5f5f5 : 0x333333);
        for(int s = 0; s < 2; s++) {
            float t = at[i] > from[s] ? at[i] : from[s], b = 1 - t;
            v[2 + s] = (vt_t){ q[s][0] * b + q[2 + s][0] * t, q[s][1] * b + q[2 + s][1] * t, QUV[s][0], QUV[s][1] * b + QUV[2 + s][1] * t + o, k };
        }
        if(i) poly4(tcw, tsp, kind, v);
        v[0] = v[2]; v[1] = v[3];
    }
}
/* 回りながら現れる (0x528d0, 0x556a0): 20 待って 40 で2回転。板は斜め (縦の軸で 17 度) に置かれ、その板の面の中で反時計回りに回って大きくなる。焼いた絵の点を面 (模型の高さ 1.06) へ戻し、回してから映し直す。c = 物体の場所 */
static void spin(float q[2], const float *c, float k) {
    const float bx = c[0] - .0087f * 1.06f, bz = c[2] + .0287f * 1.06f, a = (q[0] - 320) / FOCAL, w = 1 - bz, u = (a * w - bx) / (.0287f + a * .0087f), v = ((240 - q[1]) / FOCAL * (w - u * .0087f) - c[1]) / .03f;
    const float r = (1 - k) * 12.566371f, co = fcos(r) * k, si = fsin(r) * k, x = u * co - v * si, y = u * si + v * co, h = 1.06f * k, o = FOCAL / (1 - (c[2] + x * .0087f + h * .0287f));
    q[0] = 320 + o * (c[0] + x * .0287f - h * .0087f); q[1] = 240 - o * (c[1] + y * .03f);
}
static void intro(int id, float x, float y, const float *c, float k) {
    const ui_spr_t *s = &SPR[id]; float w = s->w, h = s->h; uint32_t tcw, tsp; int kind;
    if(k >= 1) spr(id, x, y, WHITE);
    if(k <= 0 || k >= 1 || !spr_tex(id, 0, &tcw, &tsp, &kind)) return;
    float iu = 1.0f / tw(tsp), iv = 1.0f / th(tsp); vt_t v[4];
    for(int i = 0; i < 4; i++) { float q[2] = { x + (i & 1 ? w : 0), y + (i & 2 ? h : 0) }; spin(q, c, k); v[i] = (vt_t){ q[0], q[1], (s->x + (i & 1 ? w : 0)) * iu, (s->y + (i & 2 ? h : 0)) * iv, WHITE }; }
    poly4(tcw, tsp, kind, v);
}
static const float AT_TOTAL[3] = { .279f, .321f, -.03f }, AT_GEAR[3] = { .441f, -.267f, -.03f };
/* 板は斜めなので、上下に動くと右 (手前) の端が左より 1 割余計に動く。y = 中央での動き */
static float lift(float x, float y) { return y * (1 + (x - 469.5f) * .000508f); }
static const float UNDER_TOTAL[2] = { -.0764f, 118.23f }, UNDER_FARE[2] = { -.0611f, 138.44f };         /* 上の板の銀の縁の下の線。その下の黒い裏板は、下の段の板より奥にある */
static void plate(int id, float x, float y, float dy, const float *cut) {
    const ui_spr_t *s = &SPR[id]; uint32_t tcw, tsp; int kind; if(!spr_tex(id, 0, &tcw, &tsp, &kind)) return;
    float iu = 1.0f / tw(tsp), iv = 1.0f / th(tsp); vt_t v[4];
    for(int i = 0; i < 2; i++) {
        float px = x + (i ? s->w : 0), py = y + lift(px, dy), c = cut ? cut[0] * px + cut[1] - py : 0, u = (s->x + (i ? s->w : 0)) * iu;
        if(c < 0) c = 0;
        if(c >= s->h) return;
        v[i] = (vt_t){ px, py + c, u, (s->y + c) * iv, WHITE }; v[2 + i] = (vt_t){ px, py + s->h, u, (s->y + s->h) * iv, WHITE };
    }
    poly4(tcw, tsp, kind, v);
}
static void drum(const float q[4][2], float p, float dy, const float *cut) { float r[4][2]; for(int j = 0; j < 4; j++) { r[j][0] = q[j][0]; r[j][1] = q[j][1] + lift(q[j][0], dy); } digit((const float (*)[2])r, p, cut, WHITE); }
static void cut_at(float out[2], const float in[2], float y) { out[0] = in[0] + y * .000508f; out[1] = in[1] + y * (1 - 469.5f * .000508f); }
static void board_rank(const hud_state_t *s, float y, float up) {
    int r = clampi(s->ranking, 1, 99); static const uint16_t ord[4] = { S_R_0, S_R_1, S_R_2, S_R_3 }; int o = r % 100 / 10 != 1 && r % 10 >= 1 && r % 10 <= 3 ? r % 10 - 1 : 3; static const int16_t ox[4][2] = { { X_R_0, Y_R_0 }, { X_R_1, Y_R_1 }, { X_R_2, Y_R_2 }, { X_R_3, Y_R_3 } };
    float dy = y - up, cut[2]; cut_at(cut, UNDER_FARE, y);
    plate(S_B_RANK, X_B_RANK, Y_B_RANK, dy, cut);
    for(int i = 0; i < 2; i++) drum(QRANK[i], H.dig[15 + i], dy, cut);
    plate(ord[o], ox[o][0], ox[o][1], dy, cut);
}
static void board_fare(float y, float up) {
    float dy = y - up, cut[2]; cut_at(cut, UNDER_TOTAL, y);
    plate(S_B_FARE, X_B_FARE, Y_B_FARE, dy, up > 0 ? cut : NULL); for(int i = 0; i < 7; i++) drum(QFARE[i], H.dig[8 + i], dy, up > 0 ? cut : NULL);
}
/* 0x556a0。位置は元のコードを動かした記録 (docs/UI.md)。上の段から描き、下の段は上の板の銀の縁の線で切って重ねる (上の板の黒い裏板よりは手前) */
static void draw_boards(const hud_state_t *s) {
    float k = clampi(H.t - 20, 0, 40) / 40.0f, y = -16.07f * H.board_y, t = s->money_t > 0 && s->money_t < 1 ? s->money_t : s->money_t >= 1;
    float fu = s->money == 3 || s->money == 6 ? 26.1f * t : 0, ru = s->money == 10 ? 0 : 52.2f * t;
    int rank = rank_shown(s);
    if(s->total >= 0) {
        float f = s->money == 5 ? fabsf(fcos(t * 6.2831853f)) : 1;     /* 客を乗せると縦の軸で1回転する */
        if(k < 1) {
            intro(S_B_TOTAL, X_B_TOTAL, Y_B_TOTAL, AT_TOTAL, k);          /* 数字の帯も板に付いて回る */
            for(int i = 0; i < 8 && k > 0; i++) { float q[4][2]; memcpy(q, QTOTAL[i], sizeof(q)); for(int j = 0; j < 4; j++) spin(q[j], AT_TOTAL, k); digit((const float (*)[2])q, H.dig[i], NULL, WHITE); }
        }
        else if(f > .02f) {
            if(f >= 1) plate(S_B_TOTAL, X_B_TOTAL, Y_B_TOTAL, y, NULL); else spr_to(S_B_TOTAL, 0, 470 + (X_B_TOTAL - 470) * f, Y_B_TOTAL + y, SPR[S_B_TOTAL].w * f, SPR[S_B_TOTAL].h, WHITE);
            for(int i = 0; i < 8; i++) { float q[4][2]; for(int j = 0; j < 4; j++) { q[j][0] = 470 + (QTOTAL[i][j][0] - 470) * f; q[j][1] = QTOTAL[i][j][1]; } drum((const float (*)[2])q, H.dig[i], y, NULL); }
        }
    }
    if(s->fare_on) board_fare(y, fu);
    if(rank) board_rank(s, y, ru);
    if(s->gear >= 0) intro(s->gear ? S_G_D : S_G_R, s->gear ? X_G_D : X_G_R, s->gear ? Y_G_D : Y_G_R, AT_GEAR, k);
}

static void draw_rating(const hud_state_t *s) {                 /* 0x53a90 */
    static const uint16_t word[4] = { S_BAD, S_SLOW, S_NORMAL, S_SPEEDY }, base[4] = { S_BADB, S_SLOWB, S_NORMALB, S_SPEEDYB };
    static const int16_t wo[4][2] = { { X_BAD, Y_BAD }, { X_SLOW, Y_SLOW }, { X_NORMAL, Y_NORMAL }, { X_SPEEDY, Y_SPEEDY } }, bo[4][2] = { { X_BADB, Y_BADB }, { X_SLOWB, Y_SLOWB }, { X_NORMALB, Y_NORMALB }, { X_SPEEDYB, Y_SPEEDYB } };
    static const int16_t bounce[17] = { 844, 783, 711, 629, 537, 435, 322, 256, 282, 299, 305, 301, 286, 262, 256, 265, 263 };         /* 元の幅。高さは 1/4 (切り捨て) */
    int t = H.rate_t, i = H.rate == HUD_RATE_BAD ? 0 : H.rate + 1; float a = t >= 154 ? (163 - t) * .1f : 1, x = t < 16 ? 725.0f - 30.0f * (float)t : 245.0f;
    if(t < 1) return;
    /* 0x53b8c: 飛んで来る板はふつうの混ぜ方。言葉が出てからは板を引き算 (0x800b) で描くので黒い影になり、言葉は 1-DESTCOLOR で重なる。その係数は次の評価の板に残る */
    if(t < 32) { mix = H.rate_mix; spr(base[i], x + bo[i][0], 300 + bo[i][1], WHITE); mix = 0; return; }
    spr(base[i], x + bo[i][0], 300 + bo[i][1], fade(BLACK, a));
    int w = t - 32 < N(bounce) ? bounce[t - 32] : 256, h = w >> 2; float k = (float)w * (1 / 256.0f);
    mix = H.rate_mix = MIX_WORD; spr_to(word[i], 0, 245 - (float)((w - 256) >> 2) + wo[i][0] * k, 300 - (float)((h - 64) >> 1) + wo[i][1] * k, SPR[word[i]].w * k, SPR[word[i]].h * (float)h * (1 / 64.0f), fade(WHITE, a)); mix = 0;
    if(i >= 2 && !s->clock_mode && t < 153) { int b = i == 3 ? 0 : 1; small(13, 233, 63, b, a); small(i == 3 ? 5 : 2, i == 3 ? 209 : 208, 40, b, a); small(12, 187, 53, b, a); }     /* +5 sec / +2 sec (0x52810) */
}

static const float METAL[3][3] = { { 1, .7f, .3f }, { .9f, .9f, .9f }, { 1, 1, .5f } };        /* 銅 銀 金 (0x535ea) */
/* 0x53640: 記号 (物体49) は正面を向いたまま、輪 (45、団体と2枚目からは薄い 50) だけが縦の軸で回る。金属の色は環境光だけに掛かり (0xa4480 の旗 2)、太陽の光は白のまま */
static void coin(const hud_state_t *s, float x, float y, float turn, int metal, int flat) {
    const float sc = .0037f / 512, px = (x - 320) * .0037f, py = (240 - y) * .0037f, *m = METAL[metal]; float co = fcos(turn), si = fsin(turn);
    if(!begin_poly(0, 0, 3, 1)) return;
    for(int part = 0; part < 2; part++) {
        const msg_letter_t *l = &MSG_LETTER[part ? flat ? MSG_FLAT : MSG_RING : MSG_SIGN]; const msg_vert_t *q = &MSG_VERT[l->vert]; float c = part ? co : 1, n = part ? si : 0;
        for(int k = 0; k < l->tris; k++) {
            const uint8_t *t = MSG_TRI[l->tri + k]; float p[3][3]; int j;
            for(j = 0; j < 3; j++) { const int16_t *v = q[t[j]].p; float w = FOCAL / (2 - ((float)v[2] * c - (float)v[0] * n) * sc); p[j][2] = mz + w * (2 / FOCAL); p[j][0] = 320 + (px + ((float)v[0] * c + (float)v[2] * n) * sc) * w; p[j][1] = 240 - (py + (float)v[1] * sc) * w; }
            if(!(part && flat) && (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[1][1] - p[0][1]) * (p[2][0] - p[0][0]) >= 0) continue;
            for(j = 0; j < 3; j++) {
                const int8_t *v = q[t[j]].n; float d = part ? (((float)v[0] * c + (float)v[2] * n) * s->sun[0] + (float)v[1] * s->sun[1] + ((float)v[2] * c - (float)v[0] * n) * s->sun[2]) * (1 / 127.0f) : 0, e = part ? 127 / 255.0f : 1; uint32_t rgb = 0xff;
                if(d < 0) d = 0;
                for(int i = 0; i < 3; i++) rgb = rgb << 8 | (uint32_t)clampi((int)((m[i] * e * s->sun_amb[i] + d * s->sun_dif[i]) * 255), 0, 255);
                vert(p[j][0], p[j][1], p[j][2], 0, 0, rgb, j == 2);
            }
        }
    }
}
static void draw_coins(const hud_state_t *s) {                  /* 運賃機械の後ろを通る */
    mz = zq;
    for(int i = 0; i < N(H.pay); i++) if(H.pay[i].life > 0) coin(s, H.pay[i].x, H.pay[i].y, (float)((51 - H.pay[i].life) * 0x200) * TURN, H.pay_kind, 0);
    for(int i = 0; i < N(H.coin); i++) if(H.coin[i].t >= 0) {   /* チップのコイン (0x53540) */
        int l = H.coin[i].level; coin(s, H.coin[i].x, H.coin[i].y, (float)((int)(H.coin[i].vy * H.coin[i].vy) << 11 & 0xffff) * TURN, l <= 1 ? 0 : l == 2 ? 1 : 2, H.coin[i].n != 1);
    }
    if(zq < mz + 2) zq = mz + 2;
}
static void draw_coin_text(void) {                              /* コインに付いて行く金額。字は 3D の物より前 */
    char b[32];
    for(int i = 0; i < N(H.coin); i++) if(H.coin[i].t >= 0 && H.coin[i].n) {
        int c = H.coin[i].cents, m = snprintf(b, sizeof(b), "$%d.%d", c / 100, c % 100);            /* 元のまま: 1ドルちょうどは $1.0 */
        if(H.coin[i].n > 1) snprintf(b + m, sizeof(b) - (size_t)m, "x%d", H.coin[i].n);
        text_i(F_5, 320, (float)(int)((H.coin[i].y - 140) * .5f + 140), UI_LEFT, 1, 0, 0xffffff00, 0xffa0a000, b);
    }
}
static void draw_tip(void) {                    /* 0x53290。言葉の色 0x1cb78c */
    static const char *const word[4] = { "Crazy Through!", "Crazy Jump!   ", "Crazy Drift!  ", "Crazy Finish! " }; char b[32];      /* 0x1951fc..: 後ろの空白も幅に入れて中央に置く */
    if(H.tip_t < 0) return;
    float a = H.tip_t >= 80 ? (84 - H.tip_t) * .25f : 1; int x = (int)H.slide, w = (int)H.word;
    if(H.tip_kind >= 0 && H.tip_kind < 4) text_i(F_5, 525 + w, 120, UI_CENTER, 1, 0, fade(0xfff0a000, a), fade(0xffffff00, a), word[H.tip_kind]);
    if(H.tip_combo > 1) {
        text_i(F_5, H.tip_combo < 10 ? 484 : 470, 150, UI_LEFT, 1, 0, fade(0xfff0f000, a), fade(0xfff0f0f0, a), "COMBO");
        snprintf(b, sizeof(b), "%d", H.tip_combo); text_i(F_14, 564 + x, 146, UI_RIGHT, 1, 0, fade(0xfff0f000, a), fade(0xfff0f0f0, a), b);
    }
}

static void cust_draw(int t) {                  /* 0x981C0 の後半: 数字の左 = x+15,40,65 (1桁は28) - 幅/2 */
    static const uint16_t S[10] = { S_SMALL0, S_SMALL1, S_SMALL2, S_SMALL3, S_SMALL4, S_SMALL5, S_SMALL6, S_SMALL7, S_SMALL8, S_SMALL9 };
    int d[3], n = 0; float x = H.cu_x, y = (float)((int)H.cu_y - 10 - (int)(16 * H.cu_k)); x = (float)(int)x;       /* 端で止めない (0x522f0) */
    if(x < -100 || x > 640 || y < -100 || y > 480) return;
    if(t >= 100) d[n++] = t / 100;
    if(t >= 10) d[n++] = t / 10 % 10;
    d[n++] = t % 10;
    for(int i = n - 1; i >= 0; i--) {        /* 0x52430: 一の位から。左の数字が上 */
        const ui_spr_t *g = &SPR[S[d[i]]]; float l = x + (float)((n == 1 ? 28 : 15 + 25 * i) - g->w / 2);
        if(H.cu_f < 1) spr_to(S[d[i]], H.cu_old, l, floorf(y), g->w * H.cu_k, g->h * H.cu_k, WHITE);
        spr_to(S[d[i]], H.cu_b, l, floorf(y), g->w * H.cu_k, g->h * H.cu_k, fade(WHITE, H.cu_f > 1 ? 1 : H.cu_f));
    }
}
static void draw_cust(const hud_state_t *s) {   /* 0x52430 */
    float x = s->cust_x, y = s->cust_y; int f = s->cust_time, t = clampi(f, 0, 999 * 60) / 60, b = f <= 0 ? 4 : f < 180 ? 3 : f > s->cust_fast ? 0 : f > s->cust_slow ? 1 : 2, d[3], n = 0;
    if(H.cu && s->cust_near) { cust_draw(t); return; }
    if(x == 0 && y == 0) { x = 420; y = 250; }
    if(!(x > -1000 && x < 2000 && y > -1000 && y < 2000)) return;
    x = floorf(x < 40 ? 40 : x > 520 ? 520 : x); y = floorf(y < 60 ? 60 : y > 440 ? 440 : y);
    if(t >= 100) d[n++] = t / 100;
    if(t >= 10) d[n++] = t / 10 % 10;
    d[n++] = t % 10;
    static const uint16_t w[10] = { 31, 23, 33, 31, 31, 31, 33, 34, 36, 33 };
    for(int i = 0; i < n; i++) small(d[i], floorf(x + (n == 1 ? 28 : 15 + 25 * i) - w[d[i]] * .5f), y - 26, b, 1);
}

const float (*ui_arrow_model(int *n))[4][3] { *n = N(ARROW); return ARROW; }
uint32_t hud_arrow_color(float dist, float rgb[3]) {            /* 0x59180、色の表 0x1cbb4c */
    static const float C[5][3] = { { 1, 0, 0 }, { 1, .4f, 0 }, { 1, 1, 0 }, { .7f, 1, .1f }, { .01f, 1, .35f } }; float p = (dist - 200) * .0025f; int i;
    p = !(p > 0) ? 0 : p > 4 ? 4 : p; i = p >= 4 ? 3 : (int)p; p -= (float)i;
    for(int k = 0; k < 3; k++) rgb[k] = C[i][k] + (C[i + 1][k] - C[i][k]) * p;
    return 0xff000000u | (uint32_t)(rgb[0] * 255) << 16 | (uint32_t)(rgb[1] * 255) << 8 | (uint32_t)(rgb[2] * 255);
}
/* 物体164 を (0, .65, -1) に置く。光 0x5C3E0 はカメラに付いている: 向き (-.15, -.4, -.5)、環境 .8、拡散 .9。物体の環境色は .498 (元の色に掛ける: 0xA4899) */
static void draw_arrow(const hud_state_t *s) {
    float rgb[3] = { s->arrow_rgb[0], s->arrow_rgb[1], s->arrow_rgb[2] }, k = s->arrow_scale, a = (float)(s->arrow_yaw & 0xffff) * TURN /* the tip of the model is at -z, away from the viewer (0x59180: no half turn) */, c = fcos(a), n = fsin(a); int i, j;
    if(rgb[0] + rgb[1] + rgb[2] <= 0) hud_arrow_color(s->ndest > 0 ? s->dist[0] : 1e9f, rgb);
    if(!(k > 0) || k > 8) k = s->ndest > 0 && s->dist[0] < 1800 ? 3.8f + fsin(H.pulse) : 2.8f;
    if(!begin_poly(0, 0, 3, 1)) return;
    for(i = 0; i < N(ARROW); i++) {
        float nx = ARROW[i][3][0] * c + ARROW[i][3][2] * n, ny = ARROW[i][3][1], nz = ARROW[i][3][2] * c - ARROW[i][3][0] * n, l = nx * .2281f + ny * .6083f + nz * .7603f, p[3][3];
        for(j = 0; j < 3; j++) { const float *q = ARROW[i][j]; float x = (q[0] * c + q[2] * n) * k, y = q[1] * k + .65f, z = (q[2] * c - q[0] * n) * k - 1, w = 1 / (1 - z); p[j][0] = 320 + FOCAL * x * w; p[j][1] = 240 - FOCAL * y * w; p[j][2] = w; }
        /* 裏向きは送らない: 並べ替えの負担を減らす */
        { const float *q = ARROW[i][0]; float x = (q[0] * c + q[2] * n) * k, y = q[1] * k + .65f, z = (q[2] * c - q[0] * n) * k - 1; if(nx * -x + ny * -y + nz * (1 - z) <= 0) continue; }
        l = .398f + .9f * (l > 0 ? l : 0); uint32_t col = 0xff000000u | (uint32_t)(clampi((int)(rgb[0] * l * 255), 0, 255)) << 16 | (uint32_t)(clampi((int)(rgb[1] * l * 255), 0, 255)) << 8 | (uint32_t)clampi((int)(rgb[2] * l * 255), 0, 255);
        for(j = 0; j < 3; j++) vert(p[j][0], p[j][1], 880 + p[j][2] * .4f, 0, 0, col, j == 2);             /* 元は 3D の物が先で、字と絵は全部その上: Crazy X の目標の字 (ending.c、900 から) も矢印の上 */
    }
}

static const ui_dest_t *dest_info(int city, int d) {
    static const ui_dest_t none = { "", 0 };
    if(city == 0 && d >= 0 && d < N(DEST_ac)) return &DEST_ac[d];
    if(city == 1 && d >= 0 && d < N(DEST_lv)) return &DEST_lv[d];
    if(city == 2 && d >= 0 && d < N(DEST_sa)) return &DEST_sa[d];
    return &none;
}
static void dist_text(char *b, size_t n, float d) { if(!(d >= 0)) d = 0; if(d > 9.99e6f) d = 9.99e6f; if(d >= 10000) snprintf(b, n, "%.2fkm", (double)(d * 1e-4f)); else snprintf(b, n, "%dm", (int)(d * .1f)); }
static int photo_op;                        /* 1 = このコマの写真は hud_solid() が不透明のリストで描いた */
static void photo(int dest, float x, float y, float z, uint32_t frame) {      /* 縁の色は地区 (0x19c140) */
    if(photo_op && cur_list != UI_OP) return;
    vt_t v[4] = { { x, y, 0, 0, frame }, { x + z, y, 0, 0, frame }, { x, y + z, 0, 0, frame }, { x + z, y + z, 0, 0, frame } }; float e = z > 100 ? 1 : 2;          /* 絵の外側 .01、小さい写真は .03 が縁の色 (0x5b592、0x5b802) */ int slot = 0;
    while(slot < 4 && !(land[slot].mem && land[slot].dest == dest)) slot++;
    if(slot < 4) {
        poly4(0, 0, cur_list == UI_OP ? 4 : 3, v);
        for(int i = 0; i < 4; i++) { v[i].x = x + (i & 1 ? z - e : e); v[i].y = y + (i & 2 ? z - e : e); v[i].u = (float)(i & 1); v[i].v = (float)(i >> 1); v[i].c = WHITE; }
        poly4(1u << 30 | 1u << 27 | (((uint32_t)(uintptr_t)land[slot].mem & 0x7fffff) >> 3), size_bits(128, 128), 2, v);
    }
}
const char *ui_dest_name(int city, int d) { return dest_info(city, d)->name; }
void ui_photo(int slot, int dest, float x, float y, float z) {   /* 0xABFB0。絵は -0.01..1.01 */
    const float a = -.01f, b = 1.01f; const uint32_t c = WHITE; int o = only_tr;
    if(!land[slot].mem || land[slot].dest != dest) return;
    vt_t v[4] = { { x, y, a, a, c }, { x + z, y, b, a, c }, { x, y + z, a, b, c }, { x + z, y + z, b, b, c } };
    only_tr = 1; poly4(1u << 30 | 1u << 27 | (((uint32_t)(uintptr_t)land[slot].mem & 0x7fffff) >> 3), size_bits(128, 128), 2, v); only_tr = o;      /* 地図と同じリストで、その上に */
}
static void draw_dest(void) {                   /* 0x5b180 */
    static const uint32_t zone[5] = { 0xffffffff, 0xffff0000, 0xff0000ff, 0xff00ff00, 0xffffff00 }; char b[16]; float x = H.pan_x;
    if(H.pan >= 4) { if(x > -300) text_i(F_14, x, 380, UI_CENTER, 1, -3, 0xffffff40, 0xff7f7f00, dest_info(H.city, H.big)->name); return; }      /* 0x5B92D、色 0x1cbe64 */
    if(H.pan < 1 || x <= -250) return;
    for(int text = 0; text < (cur_list == UI_OP ? 1 : 2); text++) for(int q = 0; q < (H.party < 2 ? 1 : 4); q++) {         /* 元は写真を全部描いてから字。前の並びの順に描くので、入れ替わる間は後の物が前に出る (0x1cbc50) */
        int i = 0; if(H.party > 1) while(i < H.ndest && H.dest[i] != H.was[q]) i++;
        if(i >= H.ndest || H.dest[i] < 0) continue;
        const ui_dest_t *d = dest_info(H.city, H.dest[i]); if(text) dist_text(b, sizeof(b), H.dist[i]);
        if(H.party < 2) {
            if(!text) photo(H.dest[i], x, 139, 128, zone[d->zone % 5]); else { text_i(F_9, x, 268, UI_LEFT, 1, -1, 0xffffff00, 0xffa0a000, d->name); text_i(F_9, x + 66, 283, UI_RIGHT, 1, -1, 0xffffffff, 0xff808080, b); }
            break;
        }
        int to = 0, from = 0;
        while(to < 3 && H.ord[to] != H.dest[i]) to++;
        while(from < 3 && H.was[from] != H.dest[i]) from++;
        float y = floorf(78 * ((float)from + (float)(to - from) * H.swap));
        if(!text) photo(H.dest[i], x, 125 + y, 64, zone[d->zone % 5]); else { text_i(F_9, x, 183 + y, UI_LEFT, 1, -1, 0xffffff00, 0xffa0a000, d->name); text_i(F_9, x + 131, 168 + y, UI_RIGHT, 1, -1, 0xffffffff, 0xff808080, b); }
    }
}

/* 写真は透けないので、不透明のリストへ: 後ろの街と水と煙が塗られずに済む。z はほかの HUD (1000 から) のすぐ後ろ。入れ替わりの間は文字と重なるので前のまま */
void hud_solid(void) {
    photo_op = 0;
    if(H.pan < 1 || H.pan >= 4 || H.swap < 1) return;
    zq = 990; draw_dest(); photo_op = 1;
}

/* 立体の文字 (msg_data.h) は鏡: 絵 CHROME を、目 (カメラの空間の原点。投影の中心 z = 1 ではない) から頂点への向きを面で返した向き r で引く (0xf3e6d)。u = .5 + env r.x、v = .5 - env r.y。
 * size: 模型の倍率、(px, py, pz): 場所、c, n: 画面の中の回り、alpha 0..255。裏向きの面は送らない */
/* 画素の中心を1つも含まない三角形 (画面の x, y、画面で裏表をそろえた後: 面積は負)。実機は1つのタイルの半透明の三角形が約 170 枚を超えると 0x0200 を出し、画素の無い物も数える (docs/PVR_NOTES.md)。
 * どの比べ方にも 1/64 画素の余裕。4 画素より大きい三角形は調べない */
static int no_pixel(const float s[3][3]) {
    int a[2], b[2];
    for(int k = 0; k < 2; k++) {
        const float p = s[0][k], q = s[1][k], r = s[2][k], lo = p < q ? p < r ? p : r : q < r ? q : r, hi = p > q ? p > r ? p : r : q > r ? q : r;
        if(hi - lo > 4) return 0;
        a[k] = (int)(lo + 4096.484375f) - 4096; b[k] = (int)(hi + 4095.515625f) - 4096;       /* 中心が k + .5 の画素 a..b */
    }
    for(int y = a[1]; y <= b[1]; y++) for(int x = a[0]; x <= b[0]; x++) {
        int in = 1;
        for(int k = 0; k < 3 && in; k++) {
            const float *p = s[k], *q = s[k < 2 ? k + 1 : 0], dx = q[0] - p[0], dy = q[1] - p[1];
            in = dx * ((float)y + .5f - p[1]) - dy * ((float)x + .5f - p[0]) <= (fabsf(dx) + fabsf(dy)) * .015625f;
        }
        if(in) return 0;
    }
    return 1;
}
static void letter(int id, float size, float px, float py, float pz, float c, float n, float env, int alpha) {
    const msg_letter_t *l = &MSG_LETTER[id]; const msg_vert_t *q = &MSG_VERT[l->vert]; const float sc = size / 4096; uint32_t tcw, tsp, col = (uint32_t)alpha << 24 | 0xffffff; int kind;
    if(!alpha || !spr_tex(ui_loaded(UI_SET_HUD) ? S_CHROME : S_CHROME_O, 0, &tcw, &tsp, &kind) || !begin_poly(tcw, tsp, kind, 1)) return;
    for(int k = 0; k < l->tris; k++) {
        const uint8_t *t = MSG_TRI[l->tri + k]; float p[3][3], s[3][3]; int j;
        for(j = 0; j < 3; j++) {
            const int16_t *v = q[t[j]].p; float x = (float)v[0] * sc, y = (float)v[1] * sc, o; p[j][0] = px + x * c - y * n; p[j][1] = py + x * n + y * c; p[j][2] = pz + (float)v[2] * sc;
            o = 1 / (1 - p[j][2]); s[j][0] = 320 + FOCAL * o * p[j][0]; s[j][1] = 240 - FOCAL * o * p[j][1]; s[j][2] = mz + o * 16;
        }
        if((s[1][0] - s[0][0]) * (s[2][1] - s[0][1]) - (s[1][1] - s[0][1]) * (s[2][0] - s[0][0]) >= 0) continue;
        if(view_k == 1 && no_pixel((const float (*)[3])s)) continue;
        for(j = 0; j < 3; j++) {
            const int8_t *v = q[t[j]].n; float nx = ((float)v[0] * c - (float)v[1] * n) * (1 / 127.0f), ny = ((float)v[0] * n + (float)v[1] * c) * (1 / 127.0f), nz = (float)v[2] * (1 / 127.0f), i = 1 / fsqrt(p[j][0] * p[j][0] + p[j][1] * p[j][1] + p[j][2] * p[j][2]), d = 2 * (p[j][0] * nx + p[j][1] * ny + p[j][2] * nz);
            vert(s[j][0], s[j][1], s[j][2], .5f + env * i * (p[j][0] - d * nx), .5f - env * i * (p[j][1] - d * ny), col, j == 2);
        }
    }
}
static int over255(int a) { return a > 255 ? 255 : a & 255; }          /* 元は負の数の下の 8 ビットがそのまま濃さになる */
static void draw_msg3(void) {
    int t = H.msg_t; mz = zq;
    if(H.msg == HUD_MSG_HERE || H.msg == HUD_MSG_WE || H.msg == HUD_MSG_READY) {       /* 0x52B00: 文字が上下から交互に飛んで来て、ばねで止まる */
        const msg_word_t *m = &MSG_WORD[H.msg - HUD_MSG_HERE]; float p = 8, v = 0;
        for(int i = 0; i <= t && i < 60; i++) { v = (v - p * .245f) * .535f; p += v; }
        for(int i = 0; i < m->n; i++) letter(m->letter[i], 1, m->x[i], i & 1 ? -p : p, -20, 1, 0, .5f, over255(500 - (int)(fabsf(p) * 62.5f)));
    } else if(H.msg == HUD_MSG_GO && t < 60) {         /* 0x52cde: 奥から近付きながら消えて行く */
        const msg_word_t *m = &MSG_WORD[3]; float p = 0, v = 1.2f;
        for(int i = 0; i <= t; i++) { v *= .945f; if(v < .1f) v = .1f; p += v; if(p > 19) p = 19; }
        for(int i = 0; i < m->n; i++) letter(m->letter[i], 1, m->x[i], 0, p - 20, 1, 0, .5f, over255(700 - (int)(p * (700 / 19.0f))));
    } else if(H.msg == HUD_MSG_TIMEUP) {        /* 0x54fd0: 6文字が交互に上下から寄り、全体が30ステップで1回転する */
        const msg_word_t *m = &MSG_WORD[4]; float p = 20, v = 0, r = t < 30 ? (float)(30 - t) * (6.2831853f / 30) : 0, c = fcos(r), n = fsin(r);
        for(int i = 0; i <= t && i < 200; i++) { v = (v - p * .036f) * .72f; p += v; }
        for(int i = 0; i < m->n; i++) { float x = .08f * m->x[i], y = i & 1 ? .08f * p : -.08f * p; letter(m->letter[i], .08f, x * c - y * n, x * n + y * c, -.48f, c, n, .2f, over255(600 - (int)(fabsf(p) * 75))); }
    } else if(H.msg == HUD_MSG_GAMEOVER) {      /* 0x552b0、0x53100: 8文字が奥から飛んで来て、ばねで止まる。端の字ほど遠くから (z = -500 - 300 k)、手前へ行き過ぎて戻る */
        const msg_word_t *m = &MSG_WORD[5];
        for(int i = 0; i < m->n; i++) {
            float p = -500 - 300.0f * (float)(i < 4 ? 3 - i : i - 4), v = 0;
            for(int j = 0; j <= t && j < 200; j++) { v = (v - p * .078f) * .64f; p += v; }
            letter(m->letter[i], 1, m->x[i], 0, p - 20, 1, 0, .5f, 255);
        }
    }
    if(zq < mz + 16) zq = mz + 16;
}
static void draw_class(void) {
    int t = H.msg_t;
    if(H.msg == HUD_MSG_CLASS) {         /* 0x54cc0、画像の表 0x1cb8a0 */
        static const uint16_t w[9] = { S_WORD0, S_WORD1, S_WORD2, S_WORD3, S_WORD4, S_WORD5, S_WORD6, S_WORD7, S_WORD8 }; static const int16_t o[9][2] = { { X_WORD0, Y_WORD0 }, { X_WORD1, Y_WORD1 }, { X_WORD2, Y_WORD2 }, { X_WORD3, Y_WORD3 }, { X_WORD4, Y_WORD4 }, { X_WORD5, Y_WORD5 }, { X_WORD6, Y_WORD6 }, { X_WORD7, Y_WORD7 }, { X_WORD8, Y_WORD8 } };
        int i = H.cls > 8 ? 8 : H.cls; const ui_spr_t *s = &SPR[w[i]]; float ox = o[i][0] + s->w * .5f, oy = o[i][1] + s->h * .5f;
        if(i < 2) {             /* 上の2つは反時計回りに1回転しながら 16 ステップで大きくなる */
            float k = clampi(t, 0, 16) / 16.0f, r = (1 - k) * 6.2831853f, c = fcos(r) * k, n = fsin(r) * k;
            if(t) spr_rot(w[i], 0, 320 + ox * c - oy * n, 220 + ox * n + oy * c, s->w * k, s->h * k, t < 16 ? r : 0, WHITE);
        } else if(i < 4) {      /* 半分の濃さの2枚が左右から 64 ずつ寄る。8 ステップ */
            float d = 64.0f * (float)(8 - clampi(t, 0, 8));
            if(t < 8) spr(w[i], 320 + o[i][0] - d, 220 + o[i][1], fade(WHITE, .5f));
            spr(w[i], 320 + o[i][0] + d, 220 + o[i][1], t < 8 ? fade(WHITE, .5f) : WHITE);
        } else {                /* その場で大きくなる。8 ステップ */
            float k = clampi(t, 0, 8) * .125f; if(t) spr_rot(w[i], 0, 320 + ox * k, 220 + oy * k, s->w * k, s->h * k, 0, WHITE);
        }
    }
}

void hud_message(int msg, int frame) { only_tr = 1; H.msg = msg; H.msg_t = frame; draw_msg3(); draw_class(); only_tr = 0; }
void hud_draw(const hud_state_t *s) {
    only_tr = 1;
    if(s->arrow_on) draw_arrow(s);
    /* 元 (0x5ea6c〜) は 3D の物を全部、奥行き付きで描いてから、数字や言葉の絵を重ねる: 立体の文字とコインは板の後ろ、時計は文字の前 */
    if(H.msg != HUD_MSG_TIMEUP) draw_msg3();
    draw_coins(s); if(H.msg == HUD_MSG_TIMEUP) draw_msg3();
    draw_boards(s); draw_time(s); draw_coin_text(); draw_dest();
    if(s->cust_on) draw_cust(s);
    if(H.warn && H.warn_t % 32 < 27 && !ja_warn(H.warn - HUD_WARN_PICKUP + JA_W_PICKUP, ui_put)) switch(H.warn) {           /* 0x54020 ほか */
        case HUD_WARN_PICKUP: spr(S_W_PICKUP, 60 + X_W_PICKUP, 240 + Y_W_PICKUP, WHITE); break;
        case HUD_WARN_WRONGWAY: spr(S_W_WRONG, 187 + X_W_WRONG, 240 + Y_W_WRONG, WHITE); break;
        case HUD_WARN_EXIT: spr(S_W_EXIT, 202 + X_W_EXIT, 90 + Y_W_EXIT, WHITE); break;
        case HUD_WARN_BRAKE: spr(S_W_BRAKE, 252 + X_W_BRAKE, 90 + Y_W_BRAKE, WHITE); break;
        default: break;
    }
    if(s->hard & 3) text_i(F_5, 320, 410, UI_CENTER, 1, 0, 0xfff0a040, 0xff805000, s->hard == 3 ? "EXPERT" : s->hard == 1 ? "no arrows" : "no destination mark");      /* 0x569c5、色 0x1cb7f0 */
    if(s->speed >= 0) { char b[16]; snprintf(b, sizeof(b), "%dkm", clampi(s->speed, 0, 999)); text_i(F_9, 585, 440, UI_RIGHT, 1, -1, WHITE, 0xff808080, b); }
    draw_tip(); draw_class();
    if(H.rate_t >= 0) draw_rating(s);
    only_tr = photo_op = 0;
}

/* ================= メニュー ================= */
static const char HELP[] = "Use the D-pad to select. / Press the A button to accept.", HELP_BACK[] = "Use the D-pad to select. / Press the B button to cancel.", HELP_CHANGE[] = "Use the D-pad to select. / Use the D-pad to change.";
static const struct { const char *s; uint8_t n; } ROW_MODE[8] = { { "WEST COAST", 23 }, { "GLITTER OASIS", 26 }, { "SMALL APPLE", 24 }, { "CRAZY X", 17 }, { "REPLAY", 15 }, { "OPTIONS", 16 }, { "RECORDS", 17 }, { "EXIT", 11 } },
    ROW_REPLAY[4] = { { "CRAZY DRIVIN'", 25 }, { "PLAY", 12 }, { "DELETE", 15 }, { "EXIT", 11 } }, ROW_RULE[7] = { { "PLAY BY NORMAL RULES", 41 }, { "WORK FOR 3 MINUTES", 37 }, { "WORK FOR 5 MINUTES", 37 }, { "WORK FOR 10 MINUTES", 38 }, { "ANOTHER DAY", 25 }, { "MAP", 10 }, { "EXIT", 10 } };
static const uint8_t FIRST_DRIVER[3] = { 0, 8, 4 };                      /* 都市 -> 運転手 (0x1a2ad0) */
static const uint8_t ORDER12[12] = { 0, 1, 2, 3, 8, 9, 10, 11, 4, 5, 6, 7 };

static struct { int cab, ride; } cx;                                    /* [+0x70]、[+0x6C]: クレイジーX の CABBIE と CAB。電源を切るまで残る。cab = ORDER12 の番号 */
static void go_screen(menu_t *m, int s) { if(s == MENU_TITLE) press_steps = 0; /* 0x1175C */ m->screen = s; m->gesture = 0; m->cursor = 0; m->frame = 0; m->car_x = 640; m->car_v = m->name_v = 0; m->name_x = s == MENU_STAGES ? 500 : -550; if(s == MENU_STAGES) { m->driver = ORDER12[cx.cab]; m->ride = cx.ride; } if(s != MENU_LOADING) m->hard = 0; /* 0x6A028、0x6BCBB */ }
void menu_init(menu_t *m, int unlock_day, int all) { memset(m, 0, sizeof(*m)); m->stage = -1; m->unlock_day = unlock_day; m->all_drivers = all; go_screen(m, MENU_TITLE); }
int menu_sets(int s) { return 1 << UI_SET_MENU | (s == MENU_TITLE || s == MENU_LOADING ? 1 << UI_SET_TITLE : s == MENU_DRIVER ? 1 << UI_SET_SELECT : 0); }
enum { ROW_DAY = 4, ROW_MAP, ROW_EXIT };                                /* [+0x2F4]: ANOTHER DAY と MAP は開いた時だけ */
static int rules(const menu_t *m) { return 5 + !!m->unlock_day + !!m->dest; }
static int rule_row(const menu_t *m, int i) { if(i >= ROW_DAY && !m->unlock_day) i++; if(i >= ROW_MAP && !m->dest) i++; return i; }
static int all12(const menu_t *m) { return m->all_drivers || m->stage >= 0; }          /* クレイジーX は最初から12人 */
static int driver_at(const menu_t *m) { return all12(m) ? ORDER12[m->cursor % 12] : FIRST_DRIVER[m->city] + (m->cursor & 3); }

static int list_n(const menu_t *m) { return m->kind ? m->nreplays : m->nstages; }
static int map_on(const menu_t *m) { return m->screen == MENU_STAGES && !m->kind && m->nstages == MAP_EXIT && win_loaded(WIN_MAP); }      /* 0x6C7D0。地図が無ければ一覧 */
static int dest_key(menu_t *m, uint32_t p, uint32_t b) {        /* 0x3FCE0、0x3FD50: 押し続けると 15 ステップごとにもう一度 */
    if(p & b) { m->hold = 1; return 1; }
    if(!(m->held & b) || !m->hold || ++m->hold <= 15) return 0;
    m->hold = 1; return 1;
}
/* CRAZY DRIVIN' の設定 0x6F1E0。選んだ物は電源を切るまで残る。cab = 街の順 (AC LV SA) の運転手 = ORDER12 の番号 */
static struct { int start, cab, ride, time; } dv;
enum { DV_START, DV_CAB, DV_RIDE, DV_TIME, DV_REC, DV_EXIT };
static int dv_row(const menu_t *m, int i) { return i >= DV_RIDE && !m->rides ? i + 1 : i; }      /* [+0x355]: CAB の行は乗り物が開いてから */
static int dv_range(const menu_t *m, int row, int **v) {      /* 値の最小を返し、*v に場所。個数は DV_N */
    *v = row == DV_START ? &dv.start : row == DV_CAB ? &dv.cab : row == DV_RIDE ? &dv.ride : &dv.time;
    return row == DV_CAB && !m->all_drivers ? dv.start / 5 * 4 : 0;
}
static int dv_count(const menu_t *m, int row) { return row == DV_START ? 15 : row == DV_CAB ? (m->all_drivers ? 12 : 4) : row == DV_RIDE ? 4 : 3; }
static void dv_fit(const menu_t *m) { if(!m->rides) dv.ride = 0; if(!m->all_drivers && dv.cab / 4 != dv.start / 5) dv.cab = dv.start / 5 * 4; }
static int dv_step(menu_t *m, uint32_t p, int ok) {
    int n = 5 + !!m->rides, c0 = m->cursor, row = dv_row(m, c0), *v;
    dv_fit(m); m->city = dv.start / 5; m->drivin = 1 + dv.start % 5; m->driver = ORDER12[dv.cab]; m->ride = dv.ride;      /* 先読みのために、いつも */
    if(p & UI_BTN_UP) m->cursor = (c0 + n - 1) % n; else if(p & UI_BTN_DOWN) m->cursor = (c0 + 1) % n;
    if(m->cursor != c0) { m->sound = MENU_SND_MOVE; return MENU_EV_NONE; }
    if(row < DV_REC && (p & (UI_BTN_LEFT | UI_BTN_RIGHT))) {
        int lo = dv_range(m, row, &v), to = *v + (p & UI_BTN_LEFT ? -1 : 1);
        if(to < lo || to >= lo + dv_count(m, row)) { m->sound = MENU_SND_END; return MENU_EV_NONE; }
        *v = to; dv_fit(m); m->frame = 10000; m->sound = MENU_SND_MOVE; return MENU_EV_NONE;
    }
    if((p & UI_BTN_B) || (ok && row == DV_EXIT)) { m->sound = MENU_SND_CANCEL; m->ride = 0; go_screen(m, MENU_REPLAY); return MENU_EV_NONE; }
    if(!ok || row != DV_REC) return MENU_EV_NONE;
    static const uint8_t mins[3] = { 3, 5, 10 };                /* 0x1BF9DC */
    m->sound = MENU_SND_OK; m->mode = 1; m->minutes = mins[dv.time]; m->another_day = 0; m->stage = -1;
    go_screen(m, MENU_LOADING);
    return MENU_EV_START;
}
/* 決めてから次へ進むまで。元はアナウンサーの声の長さではなく、表の数だけ待つ */
static const uint8_t RULE_WAIT[ROW_MAP] = { 126, 66, 72, 78, 132 };         /* 0x1CDE20 (0x6C766) */
/* 運転手 (画面の並び): 名前の声の長さ。声が終わると身振りが始まり (0x7EB50)、そこから表 0x1CDEB8 + 49 ステップで次へ (0x6F033)。
 * PC 版に音が無くても同じになるよう、声の長さは say.vox から数えた。遅れて鳴り始めた時は m->talking が終わるまで待つ */
static const uint8_t NAME_LEN[12] = { 50, 38, 57, 42, 58, 50, 41, 49, 31, 51, 34, 46 }, POSE_LEN[12] = { 78, 120, 132, 144, 180, 150, 156, 132, 126, 162, 168, 108 };
#define DRIVER_WAIT(d) (49 + POSE_LEN[d] + NAME_LEN[d])
static void hold_on(menu_t *m, int n) { m->wait = n; m->waited = 0; m->gesture = 0; }
int menu_person(const menu_t *m) { return m->screen == MENU_DRIVER ? clampi(m->driver, 0, 11) : m->screen == MENU_RULES && m->wait ? all12(m) ? ORDER12[0] : FIRST_DRIVER[m->city] : -1; }
int menu_fast(const menu_t *m) { return m->screen == MENU_STAGES && !map_on(m); }
int menu_ready(const menu_t *m) {               /* [+0x300] = 2: 最後の左の行が止まるまで (0x6A800、行の表 0x1A2C38 0x1A2D18)、運転手は車が止まるまで (0x6E8A0) */
    return m->frame >= (m->screen == MENU_MODE ? 30 : m->screen == MENU_RULES ? 25 : m->screen == MENU_DRIVER || m->screen == MENU_REPLAY ? 16 : m->screen == MENU_DRIVIN ? 33 : map_on(m) ? 21 : 0);
}
static void drive_in(menu_t *m) {               /* 0x6EBD4、0x6ECB8: 毎ステップ 8 ずつ速くなり、行き過ぎた所から 0.3 倍の速さで戻って止まる (車 16、名前 15 ステップ) */
    if(m->car_v > 0) { m->car_x += m->car_v; if(m->car_x > 0) m->car_x = 0; }
    else { m->car_v -= 8; m->car_x += m->car_v; if(m->car_x < -20) m->car_v *= -.3f; }
    if(m->stage >= 0) m->name_x = m->name_x < 0 ? 500 : m->name_x > 50 ? m->name_x - 50 : 0;      /* 0x60110: クレイジーX では右から 10 ステップで着く */
    else if(m->name_v < 0) { m->name_x += m->name_v; if(m->name_x < 0) m->name_x = 0; }
    else { m->name_v += 8; m->name_x += m->name_v; if(m->name_x > 0) m->name_v *= -.3f; }
}
static void start_in(menu_t *m) { m->car_x = 640; m->name_x = -550; m->car_v = m->name_v = 0; m->frame = 0; }      /* 0x6AAC0 */
int menu_step(menu_t *m, uint32_t p) {
    int n = m->screen == MENU_STAGES ? list_n(m) + 1 : m->screen == MENU_MODE ? 8 : m->screen == MENU_RULES ? rules(m) : m->screen == MENU_REPLAY ? 4 : 0, c0 = m->cursor, ok = (p & (UI_BTN_A | UI_BTN_START)) != 0, ev = MENU_EV_NONE;
    m->sound = MENU_SND_NONE; m->drivin = 0; if(m->frame < 1000000) m->frame++; if(m->screen == MENU_TITLE) press_steps++;
    if(m->wait) {                                                   /* 0x3FF30: 元はボタンを見ない。ここでは半秒の後の A と START で残りを飛ばせる (移植版だけ) */
        if(ok && m->waited >= 30) m->waited = m->wait;
        if(m->screen == MENU_DRIVER) {
            int d = m->driver % 12;
            drive_in(m);
            if(m->gesture) m->gesture++;
            else if(m->waited >= NAME_LEN[d] - 1 && (!m->talking || m->waited >= NAME_LEN[d] + 90)) { m->gesture = 1; if(m->waited < m->wait) m->wait = m->waited + 1 + POSE_LEN[d] + 49; }
        }
        if(++m->waited < m->wait) return ev;
        m->wait = m->waited = 0;
        if(m->screen == MENU_DRIVER) { go_screen(m, MENU_LOADING); return MENU_EV_START; }
        go_screen(m, MENU_DRIVER); m->driver = driver_at(m); return ev;
    }
    switch(m->screen) {
        case MENU_TITLE: m->advice = 0; if(m->frame >= 5 && (p & UI_BTN_START)) {              /* 0x11455 */ m->sound = MENU_SND_OK; go_screen(m, MENU_MODE); } break;
        case MENU_DRIVIN: ev = dv_step(m, p, ok); break;
        case MENU_REPLAY:                                               /* 0x6D2B0 */
            if(p & (UI_BTN_UP | UI_BTN_DOWN)) { m->cursor = (c0 + (p & UI_BTN_UP ? 3 : 1)) % 4; m->sound = MENU_SND_MOVE; break; }
            if((p & UI_BTN_B) || (ok && c0 == 3)) { m->sound = MENU_SND_CANCEL; go_screen(m, MENU_MODE); m->cursor = 4; break; }
            if(!ok) break;
            m->sound = MENU_SND_OK;
            if(c0 == 2) { m->stage = m->card; m->kind = 1; m->drivin = -1; ev = MENU_EV_REPLAY; go_screen(m, MENU_LOADING); break; }      /* 削除はカードの画面の中 */
            if(c0) m->kind = 1;
            go_screen(m, c0 ? MENU_STAGES : MENU_DRIVIN); break;
        case MENU_MODE: case MENU_RULES: case MENU_STAGES:
            if(map_on(m)) {                                             /* 0x6C7D0 */
                if(!m->rides) m->ride = cx.ride = 0;
                if(m->cursor >= MAP_CABBIE && m->name_x > -1000) m->name_x -= 50;      /* 免許証と経歴が滑り込む */
                int d = p & UI_BTN_RIGHT ? 1 : p & UI_BTN_LEFT ? -1 : 0, *v = m->cursor == MAP_CABBIE ? &cx.cab : &cx.ride, top = m->cursor == MAP_CABBIE ? 11 : 3;
                if(m->cursor >= MAP_CABBIE && d) {                      /* 0x6D038。端で止まる */
                    if(*v + d < 0 || *v + d > top) { m->sound = MENU_SND_END; break; }
                    *v += d; m->driver = ORDER12[cx.cab]; m->ride = cx.ride; if(top == 11) m->name_x = 500;
                    m->sound = MENU_SND_MOVE; break;
                }
                m->cursor = map_move(m->cursor, p, m->open | (m->rides ? MAP_RIDES : 0));
            }
            else if(menu_fast(m) && (p & UI_BTN_AGAIN) && (p & UI_BTN_UP ? !c0 : (p & UI_BTN_DOWN) && c0 == n - 1)) break;      /* 0x40FF0: 元の一覧は端で止まる。ここでは押し直すと反対の端へ */
            else if(p & UI_BTN_UP) m->cursor = (m->cursor + n - 1) % n;
            else if(p & UI_BTN_DOWN) m->cursor = (m->cursor + 1) % n;
            if(m->cursor != c0) { m->sound = MENU_SND_MOVE; break; }
            if(m->screen == MENU_STAGES && !m->kind && m->cursor < m->nstages && (p & UI_BTN_Y)) { m->advice = !m->advice; m->sound = MENU_SND_OK; break; }
            if(m->screen == MENU_STAGES && !map_on(m) && (p & (UI_BTN_LEFT | UI_BTN_RIGHT))) { m->cursor = clampi(m->cursor + (p & UI_BTN_LEFT ? -6 : 6), 0, list_n(m)); if(m->cursor != c0) { m->sound = MENU_SND_MOVE; break; } }
            if(m->screen == MENU_STAGES && ((p & UI_BTN_B) || (ok && c0 == list_n(m)))) { m->sound = MENU_SND_CANCEL; go_screen(m, m->kind ? MENU_REPLAY : MENU_MODE); m->cursor = m->kind ? 1 : 3; break; }
            if(p & UI_BTN_B) { m->sound = MENU_SND_CANCEL; c0 = m->city; go_screen(m, m->screen == MENU_MODE ? MENU_TITLE : MENU_MODE); if(m->screen == MENU_MODE) m->cursor = c0; break; }
            if(!ok || (map_on(m) && c0 > MAP_EXIT)) break;
            if(m->screen == MENU_STAGES && !m->kind && c0 < 25 && !(m->open >> c0 & 1)) { m->sound = MENU_SND_CANCEL; break; }      /* まだ選べないステージ (一覧の時だけ。地図では止まれない) */
            m->sound = MENU_SND_OK;
            if(m->screen == MENU_STAGES && m->kind) { m->stage = c0; ev = MENU_EV_REPLAY; go_screen(m, MENU_LOADING); }
            else if(m->screen == MENU_STAGES && map_on(m)) { m->stage = c0; m->minutes = m->mode = m->another_day = 0; go_screen(m, MENU_LOADING); ev = MENU_EV_START; }      /* 0x6C91E。運転手はもう地図の上で決めてある */
            else if(m->screen == MENU_STAGES) { m->stage = c0; m->minutes = m->mode = m->another_day = 0; go_screen(m, MENU_DRIVER); m->driver = driver_at(m); }
            else if(m->screen == MENU_MODE) {
                m->stage = -1;
                if(c0 == 3 && m->nstages) { m->kind = 0; go_screen(m, MENU_STAGES); break; }
                if(c0 == 4 && m->nreplays) { go_screen(m, MENU_REPLAY); break; }
                if(c0 < 3) { m->city = c0; go_screen(m, MENU_RULES); }
                else if(c0 == 7) { m->sound = MENU_SND_CANCEL; go_screen(m, MENU_TITLE); }
                else ev = MENU_EV_CRAZYX + (c0 - 3);
            } else {
                static const uint8_t mins[ROW_EXIT + 1] = { 0, 3, 5, 10 }; int r = rule_row(m, c0);
                if(r == ROW_MAP) { go_screen(m, MENU_DEST); m->photo_x = -250; m->hold = 0; }
                else if(r == ROW_EXIT) { m->sound = MENU_SND_CANCEL; go_screen(m, MENU_MODE); m->cursor = m->city; }
                else { m->minutes = mins[r]; m->mode = m->minutes != 0; m->another_day = r == ROW_DAY; hold_on(m, RULE_WAIT[r]); }
            }
            break;
        case MENU_DEST: {                                               /* 0x71330。端で止まる。選ぶ物は無く、B で戻る */
            int up = m->held & UI_BTN_UP || p & UI_BTN_UP;
            if(m->cursor > 0 && up && dest_key(m, p, UI_BTN_UP)) m->cursor--;
            else if(m->cursor < dest_count(m->city) - 1 && !up && dest_key(m, p, UI_BTN_DOWN)) m->cursor++;
            if(m->cursor != c0) { m->sound = MENU_SND_MOVE; m->photo_x = -250; }
            else if(m->photo == DEST_PHOTO(m->city, dest_number(m->city, m->cursor)) && m->photo_x < 98) { m->photo_x += 40; if(m->photo_x > 98) m->photo_x = 98; }      /* 0x6B2A0 */
            if(p & UI_BTN_B) { m->sound = MENU_SND_CANCEL; go_screen(m, MENU_RULES); m->cursor = ROW_DAY + !!m->unlock_day; }
            break; }
        case MENU_DRIVER:                                               /* 0x6e8a0 */
            if(all12(m)) {
                static const uint8_t up[12] = { 8, 9, 10, 11, 0, 1, 2, 3, 4, 5, 6, 7 }, down[12] = { 4, 5, 6, 7, 8, 9, 10, 11, 0, 1, 2, 3 };
                if((p & UI_BTN_LEFT) && m->cursor % 4 != 0) m->cursor--; else if((p & UI_BTN_RIGHT) && m->cursor % 4 != 3) m->cursor++;
                else if(p & UI_BTN_UP) m->cursor = up[m->cursor]; else if(p & UI_BTN_DOWN) m->cursor = down[m->cursor];
            } else if(p & UI_BTN_LEFT) m->cursor = (m->cursor + 3) & 3; else if(p & UI_BTN_RIGHT) m->cursor = (m->cursor + 1) & 3;
            m->driver = driver_at(m);
            drive_in(m);
            if(m->cursor != c0) { m->sound = MENU_SND_MOVE; start_in(m); break; }
            if(!m->rides) m->ride = 0;                                  /* [+0x355]: 開放段階 2 まではタクシーだけ */
            if((p & UI_BTN_X) && m->rides) { m->ride = (m->ride + 1) & 3; start_in(m); break; }      /* the original's [+0x2C0]: 0 own taxi, 1..3 = vehicles 12..14. 0x6F0F6 plays no sound */
            if(p & UI_BTN_B) { m->sound = MENU_SND_CANCEL; if(m->stage >= 0) { c0 = m->stage; go_screen(m, MENU_STAGES); m->cursor = c0; } else go_screen(m, MENU_RULES); break; }
            if((p & UI_BTN_A) && m->stage < 0) m->hard |= (m->held & UI_BTN_L ? 1 : 0) | (m->held & UI_BTN_R ? 2 : 0);       /* 0x6EDCE、0x6EDE7: White と Black */
            if(ok) { m->sound = MENU_SND_OK; if(m->stage < 0) hold_on(m, DRIVER_WAIT(m->driver % 12)); else { go_screen(m, MENU_LOADING); ev = MENU_EV_START; } }       /* クレイジーX は待たない (0x6C7D0) */
            break;
        default: break;
    }
    return ev;
}

static void help_tile(float x, float y) { spr_to(S_HELP_MID, 0, x, y, 32, 32, WHITE); }
static void help_line(float x, float y, const char *s) { text_i(F_15, x, y, UI_LEFT, 1, 0, WHITE, WHITE, s); }
static void help(const char *s) {               /* 0x60690 */
    if(ja_help(s, help_tile, ui_put)) return;
    for(int i = 0; i < 17; i++) spr_to(S_HELP_MID, 0, 10.0f + 30.0f * (float)i, 406, 32, 32, WHITE);
    spr(S_HELP_END, 522, 405, WHITE); text_i(F_15, 110, 410, UI_LEFT, 1, 0, WHITE, WHITE, s);
}
static void bar(float x, float y, int n, float a) {             /* 0x60d20 */
    const uint32_t c = fade(WHITE, a); uint32_t tcw, tsp; int kind;
    x -= (float)(n * 4); y -= 3;
    spr_to(S_BAR_END, 0, x, y, 8, 32, c);
    for(int i = 1; i < n - 1; i++) spr_to(S_BAR_MID, 0, x + 8.0f * (float)i, y, 8, 32, c);
    if(spr_tex(S_BAR_END, 0, &tcw, &tsp, &kind)) {              /* 右端は左右を返す */
        const ui_spr_t *s = &SPR[S_BAR_END]; float iu = 1 / tw(tsp), iv = 1 / th(tsp), x0 = x + 8.0f * (float)(n - 1);
        vt_t v[4] = { { x0, y, (s->x + 8) * iu, s->y * iv, c }, { x0 + 8, y, s->x * iu, s->y * iv, c }, { x0, y + 32, (s->x + 8) * iu, (s->y + 32) * iv, c }, { x0 + 8, y + 32, s->x * iu, (s->y + 32) * iv, c } };
        poly4(tcw, tsp, kind, v);
    }
}
static void paper(void) { spr(S_BG0, 0, 0, WHITE); spr(S_BG1, 512, 0, WHITE); }
static void backdrop(int header) { paper(); spr(header, 80, 0, WHITE); }
static void backdrop_tape(int k) { paper(); if(!tape_head(k, ui_put)) spr(S_H_MODE, 80, 0, WHITE); }      /* tape.pak の見出し */
static void rows(const menu_t *m, int n) {      /* 左右から毎フレーム45画素で中央へ (0x1cd4d4) */
    for(int i = 0; i < n; i++) {
        float x = menu_ready(m) ? 320 : ui_slide(i / 2, i & 1, m->frame, 320), y = 135 + 28.0f * (float)i; int r = m->screen == MENU_RULES ? rule_row(m, i) : i, on = i == m->cursor; const char *s = m->screen == MENU_MODE ? ROW_MODE[r].s : m->screen == MENU_REPLAY ? ROW_REPLAY[r].s : ROW_RULE[r].s;
        if(on) bar(x, y, m->screen == MENU_MODE ? ROW_MODE[r].n : m->screen == MENU_REPLAY ? ROW_REPLAY[r].n : ROW_RULE[r].n, m->wait ? (float)(m->waited >= 21 || m->waited % 5 < 2) : ui_pulse(m->frame));     /* 決めた行は点滅する (0x61210) */
        text_i(F_4, x, y, UI_CENTER, 1, 0, on ? WHITE : BLACK, on ? WHITE : BLACK, s);
    }
}
static const char *const RIDES[4] = { "CAR", "BIKE", "STROLLER", "CARRIAGE" }, *const WHO[12] = { "AXEL", "B.D.Joe", "GENA", "GUS", "ANGEL", "BIXBITE", "Mrs.VENUS", "ZAX", "SLASH", "ICEMAN", "CINNAMON", "HOT-D" };      /* 0x1BEBBC を 0x1A2D90 の順に */
static void value(float x, float y, const char *s, int less, int more) {      /* < と > は変えられる向きだけ */
    if(less) text_i(F_4, x, y, UI_LEFT, 1, 0, BLACK, BLACK, "<");
    text_i(F_4, x + 20, y, UI_LEFT, 1, 0, BLACK, BLACK, s);
    if(more) text_i(F_4, x + 20 + width_i(F_4, s, 1, 0) + width_i(F_4, " ", 1, 0), y, UI_LEFT, 1, 0, BLACK, BLACK, ">");
}
static void drivin_screen(const menu_t *m) {    /* 0x6F1E0。左の列は左から、値は右から、毎フレーム 45 画素 (0x1A2C88、0x1A2CD0) */
    static const struct { const char *s; uint8_t n; } L[6] = { { "START POINT", 0x17 }, { "CABBIE", 0xe }, { "CAB", 9 }, { "TIME", 9 }, { "REC", 9 }, { "EXIT", 10 } };
    static const char *const city[3] = { "WEST COAST", "GLITTER OASIS", "SMALL APPLE" }, *const mins[3] = { "3 MINUTES", "5 MINUTES", "10 MINUTES" };
    char b[24]; int n = 5 + !!m->rides;
    for(int i = 0; i < n; i++) {
        int r = dv_row(m, i), on = i == m->cursor, w = !m->rides && r == DV_TIME ? 10 : L[r].n, *v; float y = 135 + 28.0f * (float)i, x = ui_slide(i, 0, m->frame, 270), xv = ui_slide(i, 1, m->frame, 290);
        if(on) bar(x + 11 - 4.0f * (float)w, y, w, ui_pulse(m->frame));
        text_i(F_4, x, y, UI_RIGHT, 1, 0, on ? WHITE : BLACK, on ? WHITE : BLACK, L[r].s);
        if(r >= DV_REC) continue;
        int lo = dv_range(m, r, &v), hi = lo + dv_count(m, r) - 1, lit = on && m->frame % 40 < 20; const char *s = r == DV_CAB ? WHO[clampi(*v, 0, 11)] : r == DV_RIDE ? RIDES[*v & 3] : mins[clampi(*v, 0, 2)];
        if(r == DV_START) { snprintf(b, sizeof b, "%s-%02d", city[clampi(*v / 5, 0, 2)], *v % 5 + 1); s = b; }
        value(xv, y, s, lit && *v > lo, lit && *v < hi);
    }
    help(dv_row(m, m->cursor) < DV_REC ? HELP_CHANGE : HELP);
}
static void title(int t) {                      /* 0x5e2a0。すぐ全部見える。デモの前だけ、1ステップに 15 ずつ黒くなる (0x5e380)。t = その何ステップ目か */
    spr(S_T_L, 0, 0, WHITE); spr(S_T_MID, 64, 0, WHITE); spr(S_T_R, 576, 0, WHITE);
    if(t > 0) { uint32_t c = (uint32_t)(t < 17 ? 15 * t : 255) << 24; vt_t v[4] = { { 0, 0, 0, 0, c }, { 640, 0, 0, 0, c }, { 0, 480, 0, 0, c }, { 640, 480, 0, 0, c } }; poly4(0, 0, 3, v); }
}
static void driver_screen(const menu_t *m) {
    static const int16_t p4[4][2] = { { 397, 56 }, { 444, 50 }, { 491, 44 }, { 538, 38 } }, p12[12][2] = { { 374, 64 }, { 405, 60 }, { 436, 56 }, { 467, 52 }, { 417, 90 }, { 448, 86 }, { 479, 82 }, { 510, 78 }, { 458, 116 }, { 489, 112 }, { 520, 108 }, { 551, 104 } };   /* 0x1d1078, 0x1d10f8 */
    static const int16_t car[6][2] = { { 64, 64 }, { 0, 192 }, { 512, 192 }, { 512, 256 }, { 0, 320 }, { 0, 448 } };     /* 0x1d1038 */
    static const uint16_t city[3] = { S_CITY0, S_CITY1, S_CITY2 }; static const int16_t co[3][2] = { { X_CITY0, Y_CITY0 }, { X_CITY1, Y_CITY1 }, { X_CITY2, Y_CITY2 } };
    static const uint16_t cs[12] = { S_CAR0_0, S_CAR1_0, S_CAR2_0, S_CAR3_0, S_CAR4_0, S_CAR5_0, S_CAR6_0, S_CAR7_0, S_CAR8_0, S_CAR9_0, S_CAR10_0, S_CAR11_0 }, ns[12] = { S_NAME0, S_NAME1, S_NAME2, S_NAME3, S_NAME4, S_NAME5, S_NAME6, S_NAME7, S_NAME8, S_NAME9, S_NAME10, S_NAME11 };
    const vt_t bg[4] = { { 0, 0, 0, 0, WHITE }, { 640, 0, 0, 0, WHITE }, { 0, 480, 0, 0, WHITE }, { 640, 480, 0, 0, WHITE } }; int d = clampi(m->driver, 0, 11), n = all12(m) ? 12 : 4;
    poly4(0, 0, 4, bg);
    spr(ns[d], (float)(int)m->name_x, 18, WHITE);
    int home = m->stage < 0 ? m->city : d < 4 ? 0 : d < 8 ? 2 : 1; spr(city[home], 41 + co[home][0], 122 + co[home][1], WHITE);       /* 0x6EB87: 12人の時も選んだ街の名前で、運転手では変わらない */
    for(int i = 0; i < n; i++) {
        int k = all12(m) ? ORDER12[i] : FIRST_DRIVER[m->city] + i, on = i == m->cursor;
        spr(S_FACE0 + 4 * k + (all12(m) ? 2 : 0) + !on, all12(m) ? p12[i][0] : p4[i][0], all12(m) ? p12[i][1] : p4[i][1], WHITE);
    }
    for(int i = 0; i < 6; i++) spr((m->ride & 3 ? S_RIDE0_0 + 6 * ((m->ride & 3) - 1) : cs[d]) + i, (float)(int)m->car_x + car[i][0], car[i][1], WHITE);       /* 自転車などは車の代わりに出る (0x6EB65) */
    if(cur_list == UI_OP && drp) { sent += fig_draw(d, zq, drp); last[0] = last[1] = last[2] = 0; }       /* 0x7E7B0。元も絵 (0xAC0F0) の後、文字の前 */
    zq += FIG_DEPTH;
    if(m->rides) { static const char *const v[4] = { "X:  CAR", "X:  BIKE", "X:  STROLLER", "X:  CARRIAGE" };       /* names of 0x1B2710 */
        if(!ja_text(v[m->ride & 3], 606, 438, UI_RIGHT, WHITE, ui_put)) for(int i = 0; i < 5; i++) text_i(F_4, 606 + (i < 4 ? (i & 1 ? 2.f : -2.f) : 0), 440 + (i < 4 ? (i & 2 ? 2.f : -2.f) : 0), UI_RIGHT, .9f, 0, i < 4 ? WHITE : BLACK, i < 4 ? WHITE : BLACK, v[m->ride & 3]); }      /* 白い縁: 車の影の上でも読める */
    if(!ja_help_kind(all12(m) ? 1 : 3, help_tile, ui_put)) help(HELP);
}
/* クレイジーX の一覧。元は図の上で選ぶ画面 (0x6F0A0 付近)。ここでは7行の窓にして、下に元の RULE と ADVICE を元の位置で出す */
static int stage_id(const char *s) { return !s || !s[0] || s[1] != '-' ? -1 : s[0] == 'S' ? 24 : (s[0] == '1' ? 0 : s[0] == '2' ? 12 : 22) + s[2] - 'A'; }
static void stage_list(const menu_t *m) {
    int n = m->nstages + 1, top = clampi(m->cursor - 3, 0, n > 7 ? n - 7 : 0);
    for(int i = top; i < n && i < top + 7; i++) {
        uint32_t c = i == m->cursor ? WHITE : BLACK; float y = 128 + 22.0f * (float)(i - top);
        if(i == m->cursor) bar(320, y, 32, ui_pulse(m->frame));
        text_i(F_4, 320, y, UI_CENTER, .9f, 0, c, c, i < m->nstages ? m->stages[i] : "EXIT");
    }
    if(m->cursor < m->nstages) ja_brief(stage_id(m->stages[m->cursor]), m->advice, m->pad_b, ui_put, help_line);
}
static void stage_map(const menu_t *m) {        /* 0x6C7D0。名札は左から、値は右から、毎フレーム 45 画素 */
    static const struct { const char *s; uint8_t n; int8_t at; int16_t y; } L[4] = { { "CABBIE", 15, MAP_CABBIE, 47 }, { "CAB", 11, MAP_CAB, 71 }, { "EXIT", 10, MAP_EXIT, 384 }, { "CRAZY X", 17, -1, 99 } };
    const int on = m->cursor, stage = on < MAP_EXIT, lit = m->frame % 40 < 20;
    if(cur_list == UI_TR && drp) { sent += on >= MAP_CABBIE && win_loaded(WIN_CABBIE) ? cabbie_draw(cx.cab, (int)(500 - m->name_x) / 50, &zq, drp) : map_draw(on, m->open, m->cleared, stage, &zq, drp); last[0] = last[1] = last[2] = 0; }
    for(int i = 0; i < 4; i++) {
        float x = ui_slide(i, 0, m->frame, 120), xv = ui_slide(i, 1, m->frame, 200), y = (float)(L[i].y + (!i && !m->rides ? 20 : 0)); int k = i < 3 ? on == L[i].at : stage;
        if(i == 1 && !m->rides) continue;
        if(i == 3) x += 8;
        if(k) bar(x, y, L[i].n, ui_pulse(m->frame));
        text_i(F_4, x, y, UI_CENTER, 1, 0, k ? WHITE : BLACK, k ? WHITE : BLACK, L[i].s);
        if(!i) value(xv, y, WHO[cx.cab], k && lit && cx.cab, k && lit && cx.cab < 11); else if(i == 1) value(xv, y, RIDES[cx.ride], k && lit && cx.ride, k && lit && cx.ride < 3);
    }
}
void menu_draw(const menu_t *m) {
    static const uint16_t head[3] = { S_H_WC, S_H_GO, S_H_SA };
    switch(m->screen) {
        case MENU_TITLE:                        /* 0x11380: 消える間 (0x215591) は文が出ない */
            title(m->leaving); if(!m->leaving && cur_list == UI_TR && drp) { sent += press_draw(press_steps, drp); last[0] = last[1] = last[2] = 0; }
            if(!m->leaving && !win_loaded(WIN_PAUSE) && press_steps % 60 < 30) text_i(F_15, 320, 372, UI_CENTER, 1.25f, 0, WHITE, WHITE, "PRESS START");      /* no pause.pak */
            break;
        case MENU_MODE: backdrop(S_H_MODE); rows(m, 8); help(HELP); break;
        case MENU_STAGES: if(map_on(m)) paper(); else if(m->kind) backdrop_tape(0); else backdrop(S_H_MODE);      /* 0x1CCCF0 の 3 番は空: 地図には見出しが無い */
            if(map_on(m)) { stage_map(m); if(m->cursor < MAP_EXIT) ja_brief(stage_id(m->stages[m->cursor]), m->advice, m->pad_b, ui_put, help_line); help(m->cursor > MAP_EXIT ? HELP_CHANGE : HELP); break; }
            if(!m->kind) { stage_list(m); help(HELP); break; }
            int rows_all = list_n(m) + 1, top = clampi(m->cursor - 6, 0, rows_all > 13 ? rows_all - 13 : 0);      /* 13 rows, the rest scrolls */
            for(int i = top; i < rows_all && i < top + 13; i++) {
                float y = 124.0f + 22.0f * (float)(i - top); uint32_t c = i == m->cursor ? WHITE : BLACK; const char *t = i < list_n(m) ? (m->kind ? m->replays : m->stages)[i] : "EXIT"; int n = ((int)width_i(F_4, t, .9f, 0) + 31) / 8;
                if(i == m->cursor) bar(320, y, n > 15 ? n : 15, ui_pulse(m->frame));      /* as long as the name */
                text_i(F_4, 320, y, UI_CENTER, .9f, 0, c, c, t);
            }
            if(rows_all > 13) { char b[16]; snprintf(b, sizeof(b), "%d/%d", m->cursor + 1 < rows_all ? m->cursor + 1 : rows_all - 1, rows_all - 1); text_i(F_4, 520, 100, UI_RIGHT, .7f, 0, BLACK, BLACK, b); }
            help(HELP); break;
        case MENU_REPLAY: backdrop_tape(0); rows(m, 4); help(HELP); break;
        case MENU_DRIVIN: backdrop_tape(1); drivin_screen(m); break;
        case MENU_RULES: backdrop(head[clampi(m->city, 0, 2)]); rows(m, rules(m)); help(HELP); break;
        case MENU_DEST: paper(); dest_draw(m->city, m->cursor, m->frame % 61, m->photo_x); help(HELP_BACK); break;      /* 見出しは無い。地図の絵に入っている */
        case MENU_DRIVER: driver_screen(m); break;
        default: if(m->frame % 50 < 30) spr(S_LOADING, 261 + X_LOADING, 256 + Y_LOADING, WHITE); break;      /* now loading (0x5e2a0 付近) */
    }
}

/* ================= 結果 (0x7c3e0..0x7de00) ================= */
/* 0x7DEF0。state: 0 = 数える、1 = 一息、2 = クラス、3 = 順位、4 = ボタンで飛ばした後 */
static int digits(int v) { int n = 1; while(v > 9) { v /= 10; n++; } return n < 3 ? 3 : n; }
static int customer_wait(int n, int c) {        /* 0x7DB20: 次の1人までのステップ数 */
    if(n < 120) return c < 10 ? 10 : c < 12 ? 8 : c < 15 ? 6 : c < 18 ? 4 : c < 26 ? 2 : 1;
    return n >= 240 ? 1 : c < 10 ? 6 : c < 12 ? 4 : c < 15 ? 2 : 1;
}
/* 桁の帯は 6 ステップで1周し、桁 i は声が終わってから 2i 周目の終わりに止まる (0x406E8、0x40706)。最初の1つはすぐ、次は 6〜11 ステップ後、その後は 12 ステップおき。at0 = 声が終わったコマの frame */
static int digit_stop(int at0, int i) { return i > 0 ? (2 - at0 % 6 + 6) % 6 + 12 * i - 6 : 0; }
#define RES_INTRO 31
#define RES_OUT(r) ((r)->cls >= 10 || (r)->ranking <= 0)         /* 0x7C740: 順位の代わりに OUT OF RANKING の印 */
static void res_snd(result_t *r, uint32_t id) { if(r->nsnd < 4) r->snd[r->nsnd++] = id; }
int result_step(result_t *r, int button, int talking) {
    static const uint8_t hold[11] = { 144, 135, 210, 193, 192, 175, 180, 190, 205, 141, 230 }, word[4] = { 7, 5, 6, 8 };       /* 0x1D0FD4、0x7D3F0 */
    static const uint8_t cut[11] = { 45, 54, 102, 71, 118, 104, 104, 105, 121, 74, 132 };      /* 0x1D0F78: 時間制は声をここで切る (0x7C840) */
    static const uint8_t say[11] = { 0x81, 0x82, 0x8d, 0x8e, 0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x8f, 0x6e };        /* 0x1D0FA8 */
    int c = clampi(r->cls, 0, 10), n = digits(clampi(r->total, 0, 99999999));
    int first = c < 4 ? RES_INTRO : 0, voice = c < 4 ? first + 9 * word[c] + 2 : c < 10 ? 14 : 17, twice = c < 4 ? -4 : 1;      /* 文字は9ステップに1つ。声の時刻は元コードを動かした記録と同じ (docs/UI.md) */
    r->frame++; r->t++; r->nsnd = 0;
    if(r->frame == 1) { res_snd(r, 0x1010068); res_snd(r, RES_SPIN); r->t = 0; }        /* 0x7DFA8、0x405CA */
    if(button && r->state == 0) { r->count = r->customers; r->state = 1; r->t = 0; r->wait = -1; res_snd(r, RES_HUSH); res_snd(r, RES_STILL); }
    else if(button && (r->state == 2 || r->state == 3)) { res_snd(r, RES_HUSH); if(r->state == 2 && r->t < 3 && c > 3 && c < 10) res_snd(r, 0x40013); r->state = 4; r->t = 0; }      /* 0x7E359 */
    if(r->state < 2 && r->frame > 1 && r->wait >= 0 && r->count < r->customers) { r->wait %= customer_wait(r->customers, r->count); if(!r->wait) r->count++; r->wait++; }        /* 0x7DB20: 1人目はすぐ。クラスの表示は待たせない */
    switch(r->state) {
        case 0: {
            if(talking) r->t = 0;               /* 0x7E07A: 声が終わるまで桁は止まらない */
            int at0 = r->frame - r->t + 1; for(int i = 0; r->t && i < n; i++) if(r->t - 1 == digit_stop(at0, i)) { r->stopped = i + 1; res_snd(r, 0x40004); }        /* 0x40754 */
            if(r->t && r->t - 1 >= digit_stop(at0, n - 1)) { r->state = 1; r->t = 0; res_snd(r, RES_STILL); }       /* 0x407D0 */
            break;
        }
        case 1:
            if(r->t == 1) res_snd(r, RES_READY | 0x10000 | say[c]);
            if(r->t == 12 && n < 8 && r->wait >= 0) res_snd(r, 0x40004);                                  /* 残りの桁の分が1回 (0x4072C) */
            if(r->t >= (c < 4 ? 21 : 31)) { r->state = 2; r->t = 0; }
            break;
        case 2:
            r->count = r->customers;            /* 0x7E0D8、0x7DB46 */
            if(r->t == 1 && (c < 4 || c == 10)) res_snd(r, 0x4000e);                                 /* 0x7C26C、0x7C671 */
            if(c < 4 && r->t > first && r->t <= first + 9 * word[c] && (r->t - first - 1) % 9 == (r->t - first > 36 || (c && r->t - first > 27) ? 1 : 2)) res_snd(r, 0x40005);      /* 0x7D5CE。右半分の文字は1ステップ早い */
            if(c > 3 && c < 10 && r->t == 3) res_snd(r, 0x40013);                                    /* 0x7D9EF */
            if(r->t == voice) res_snd(r, 0x1010000 | say[c]);
            if(r->timed && r->t == voice + cut[c] + 2) res_snd(r, RES_HUSH);
            r->heard |= talking && r->t > voice;
            /* 0x7E1CF: 数は1ステップに1つ、印が付いて 10 ステップ後 (0x7D4C3、0x7D979、0x7C625) からは2つ進む。時間制は声を切ってから 230 まで (0x7E17A) */
            if(r->timed ? 2 * (r->t - voice) - cut[c] - 2 > (c < 4 ? 237 : 232) : 2 * r->t - voice + twice > hold[c]) { if(r->timed) return 1; r->state = 3; r->t = 0; }
            break;
        case 3:
            if(r->t == (RES_OUT(r) ? 1 : 3)) res_snd(r, RES_OUT(r) ? 0x4000e : 0x40006);                     /* 0x7CD37、0x7C781 */
            r->heard |= talking;
            return r->heard && r->t < 600 ? !talking && r->t > 4 : r->t > 150;                       /* 0x7E2AF: 順位は声の終わりまで。声が出ない時の長さは仮 */
        default: r->count = r->customers; return r->t > 105;              /* 0x7E36D: 210 まで、ここも1ステップに2つ */
    }
    return 0;
}
/* 絵 id のうち、線 x = lx + sl * (y - ly) の左 (right = 0) か右だけを置く。元の途中の絵 (rSprites 0..44) は、完成した絵をこの線で切ったものとほぼ同じ (docs/UI.md) */
static void spr_cut(int id, float x, float y, float lx, float ly, float sl, int right) {
    const ui_spr_t *s = &SPR[id]; uint32_t tcw, tsp; int kind;
    float w = s->w, h = s->h, a = lx + sl * (y - ly) - x, b = lx + sl * (y + h - ly) - x;
    a = a < 0 ? 0 : a > w ? w : a; b = b < 0 ? 0 : b > w ? w : b;
    if((right ? a + b >= 2 * w : a + b <= 0) || !spr_tex(id, 0, &tcw, &tsp, &kind)) return;
    float iu = 1.0f / tw(tsp), iv = 1.0f / th(tsp), v0 = s->y * iv, v1 = (s->y + h) * iv, a0 = right ? a : 0, a1 = right ? w : a, b0 = right ? b : 0, b1 = right ? w : b;
    vt_t v[4] = { { x + a0, y, (s->x + a0) * iu, v0, WHITE }, { x + a1, y, (s->x + a1) * iu, v0, WHITE }, { x + b0, y + h, (s->x + b0) * iu, v1, WHITE }, { x + b1, y + h, (s->x + b1) * iu, v1, WHITE } };
    poly4(tcw, tsp, kind, v);
}
#define NOCUT 9999.0f
/* クラス 0..3: 黒いタイヤの跡が左から伸び (0x7C190、表 0x1CCF38)、赤い文字が 9 ステップに 1 つ押される (0x7D3F0、表 0x1CCF90 0x1CD000 0x1CD058 0x1CD0B8)。線は 94,238 からの位置 */
static void result_word(int c, int f) {
    static const float wipe[4][2] = { { 30, .25f }, { 80, .25f }, { 144, .2f }, { 222, .2f } };
    static const float cut[4][8][2] = {
        { { 51, .375f }, { 71, .375f }, { 99, .4f }, { 120, .225f }, { 144, .375f }, { 144, .375f }, { NOCUT, 0 } },
        { { 47, .35f }, { 78, .325f }, { 105, .35f }, { NOCUT, 0 }, { NOCUT, 0 } },
        { { 43, .35f }, { 76, .275f }, { 106, .3f }, { 133, .4f }, { 156, .225f }, { NOCUT, 0 } },
        { { 40, .425f }, { 84, .35f }, { 107, .35f }, { 131, .275f }, { 154, .325f }, { 191, .35f }, { 213, .325f }, { NOCUT, 0 } } };
    static const uint8_t n[4] = { 7, 5, 6, 8 }; static const uint16_t C[4] = { S_CLS0, S_CLS1, S_CLS2, S_CLS3 };
    static const int16_t co[4][2] = { { X_CLS0, Y_CLS0 }, { X_CLS1, Y_CLS1 }, { X_CLS2, Y_CLS2 }, { X_CLS3, Y_CLS3 } };
    static const float zoom[2][6] = { { 1.25f, 1, .9f, 1.25f, 1, 1 }, { 1.25f, 1, .9f, 1.25f, .9f, 1 } };         /* 0x7D3F0 */
    if(f < 4) { spr_cut(S_CLSB, X_CLSB, Y_CLSB, 94 + wipe[f][0], 238 + 80, wipe[f][1], 0); return; }
    if(f < RES_INTRO + 1) { spr(S_CLSB, X_CLSB, Y_CLSB, WHITE); return; }
    int k = (f - RES_INTRO) / 9, d = (f - RES_INTRO) % 9; float keep = view_k;
    if(k < n[c]) view_k = zoom[k > (c ? 2 : 3)][d < 5 ? d : 5]; else k = n[c] - 1;
    const float *q = cut[c][k];
    if(q[0] >= NOCUT) spr(C[c], co[c][0], co[c][1], WHITE);
    else { spr_cut(S_CLSB, X_CLSB, Y_CLSB, 94 + q[0], 238 + 80, q[1], 1); spr_cut(C[c], co[c][0], co[c][1], 94 + q[0], 238 + 80, q[1], 0); }
    view_k = keep;
}
/* 赤い印: 2 ステップに 1 枚、4 枚目で完成 (0x7C5F0 0x7C740) */
static void result_stamp(int out, int f) {
    static const float cut[2][3][2] = { { { 37, .25f }, { 107, .25f }, { 196, .25f } }, { { 37, .25f }, { 106, .25f }, { 196, .25f } } };
    float lx = f < 6 ? cut[out][f / 2][0] : NOCUT, sl = f < 6 ? cut[out][f / 2][1] : 0;
    if(!out) spr_cut(S_CLS10, X_CLS10, Y_CLS10, 67 + lx, 276 + 64, sl, 0);
    else { spr_cut(S_OUT0, X_OUT0, Y_OUT0, 307 + lx, 274 + 64, sl, 0); spr_cut(S_OUT1, X_OUT1, Y_OUT1, 307 + lx, 274 + 64, sl, 0); }
}
/* 文字や印が当たるたびに、画面全体が 1 ステップずつ縮んで伸びる (+0xA4) */
static float result_shake(const result_t *r, int c, int f) {
    int d = -1;                                 /* 偶数 = 縮む、奇数 = 伸びる */
    if(r->state == 2 && c < 4) { static const uint8_t n[4] = { 7, 5, 6, 8 }; int q = f - RES_INTRO; if(q >= 0 && q < 9 * n[c] && (q % 9 == 3 || q % 9 == 4)) d = q % 9 - 3; }
    else if(r->state == 2 && c < 10 && f >= 4 && f <= 10) d = f - 4;
    else if(r->state == 3 && !r->timed && !RES_OUT(r) && f >= 1 && f <= 10 && f != 3) d = f < 3 ? f - 1 : f - 4;      /* 表 0x1D0F50 */
    return d < 0 ? 1 : d & 1 ? 1.04f : .96f;
}
static void mark(int id, float x, float y, float w, float z) { spr_to(id, 0, x, y, w * z, SPR[id].h * z, BLACK); }
/* 下線は大きさと高さを変えず、左右の位置だけ (0x7D185) */
static void res_line(int x, int n) {
    float k = view_k; x = 320 + (int)((float)(x - 320) * k); view_k = 1;
    for(int i = 0; i < n; i++) { spr_to(S_LINE, 0, (float)x, 377, 16, 16, BLACK); x += (int)(16 * k); x -= (int)((float)(x - 320) * (1 - k)); }
    view_k = k;
}
void result_draw(const result_t *r) {
    static const uint16_t L[14] = { S_L0, S_L1, S_L2, S_L3, S_L4, S_L5, S_L6, S_L7, S_L8, S_L9, S_L10, S_L11, S_L12, S_L13 }, M[13] = { S_M0, S_M1, S_M2, S_M3, S_M4, S_M5, S_M6, S_M7, S_M8, S_M9, S_M10, S_M11, S_M12 };
    static const uint16_t C[11] = { S_CLS0, S_CLS1, S_CLS2, S_CLS3, S_CLS4, S_CLS5, S_CLS6, S_CLS7, S_CLS8, S_CLS9, S_CLS10 }, card[12] = { S_CARD0, S_CARD1, S_CARD2, S_CARD3, S_CARD4, S_CARD5, S_CARD6, S_CARD7, S_CARD8, S_CARD9, S_CARD10, S_CARD11 };
    static const int16_t co[11][2] = { { X_CLS0, Y_CLS0 }, { X_CLS1, Y_CLS1 }, { X_CLS2, Y_CLS2 }, { X_CLS3, Y_CLS3 }, { X_CLS4, Y_CLS4 }, { X_CLS5, Y_CLS5 }, { X_CLS6, Y_CLS6 }, { X_CLS7, Y_CLS7 }, { X_CLS8, Y_CLS8 }, { X_CLS9, Y_CLS9 }, { X_CLS10, Y_CLS10 } };
    static const int16_t mx[8] = { 292, 270, 241, 219, 197, 169, 147, 125 };                  /* 0x4052f: 下の桁から */
    const uint32_t G = 0xff777777; int v = clampi(r->total, 0, 99999999), c = clampi(r->cls, 0, 10), k = clampi(r->ranking, 0, 99), f = r->state == 4 ? 1000 : r->t > 0 ? r->t - 1 : 0; char b[16];      /* f = 元の数え方のステップ (0 から) */
    view_k = result_shake(r, c, f);
    backdrop(S_H_RESULT);
    snprintf(b, sizeof(b), "%d", clampi(r->count, 0, 999)); text_i(F_1, 483, 46, UI_CENTER, 1, 0, WHITE, WHITE, b);
    spr(card[clampi(r->driver, 0, 11)], 320, 150, WHITE);
    text_i(F_4, 100, 182, UI_LEFT, 1, 0, G, G, "TOTAL EARNED"); text_i(F_4, 100, 216, UI_LEFT, 1, 0, G, G, "$");
    {                                           /* 0x40520: 8桁とも回り、下の桁から止まる。元は数字の帯が流れる */
        static const uint8_t roll[6] = { 0, 2, 4, 5, 7, 9 };          /* 1ステップに 56 画素、8桁とも同じ数字 (0x406AB) */
        int more = !r->state || (r->state == 1 && r->wait >= 0 && r->t < 12), stopped = r->state ? 8 : r->stopped;           /* 使わない桁は最後の桁の 12 ステップ後に消える */
        for(int i = 0; i < 8; i++, v /= 10) {
            int on = i < stopped && (i < 3 || v > 0);
            if(on || more) spr(M[on ? v % 10 : roll[(r->frame + 4) % 6]], mx[i], 210, BLACK);
            if(i == 1) spr(M[11], 261, 214, BLACK);
            if(i == 5 && on) spr(M[12], 188, 214, BLACK);        /* 0x40677、0x407A7: 6桁目が止まってから */
        }
    }
    text_i(F_4, 100, 290, UI_LEFT, 1, 0, G, G, "CLASS"); if(!r->timed) text_i(F_4, 320, 290, UI_LEFT, 1, 0, G, G, "RANKING"); text_i(F_10, 212, 365, UI_LEFT, 1, -1, G, G, "LICENSE");
    res_line(98, 7); if(!r->timed) res_line(315, 13);
    static const float land[3] = { 1.3f, 1.15f, 1 };      /* 印と順位は大きく現れて 3 ステップ目に着く。元は左下から寄る */
    int g = r->state == 2 ? f : 1000;
    if(r->state >= 2) {
        if(c < 4) result_word(c, g);
        else if(c > 9) result_stamp(0, g);
        else { int e = clampi(2 - g, 0, 2); mark(C[c], co[c][0] - 26.5f * (float)e, co[c][1] + 12.0f * (float)e, SPR[C[c]].w, land[2 - e]); }
    }
    if(r->state >= 3 && !r->timed) {
        g = r->state == 3 ? f : 1000;
        if(RES_OUT(r)) result_stamp(1, g);
        else {
            int t = k / 10, u = k % 10, o = t != 1 && u >= 1 && u <= 3 ? u - 1 : 3, e = clampi(2 - g, 0, 2); float z = land[2 - e], x = 354 + 5.0f * (float)e, y = 322 + 12.0f * (float)e, keep = view_k;
            view_k = 1;                         /* 順位の数字は揺れない */
            if(t) mark(L[t], x, y, SPR[L[t]].w, z);
            x += SPR[L[t]].w; mark(L[u], x, y, SPR[L[u]].w, z); mark(L[10 + o], x + SPR[L[u]].w, y, SPR[L[10 + o]].w, z);
            view_k = keep;
        }
    }
    view_k = 1;
}

void menu_open_replays(menu_t *m, int cursor) { m->kind = 1; go_screen(m, MENU_STAGES); m->cursor = clampi(cursor, 0, m->nreplays); }
void menu_open_drivin(menu_t *m, int replay) { go_screen(m, replay ? MENU_REPLAY : MENU_DRIVIN); if(replay) m->cursor = 2; }
void menu_open_stages(menu_t *m, int cursor) { m->kind = 0; go_screen(m, MENU_STAGES); m->cursor = clampi(cursor, 0, m->nstages); }
void stage_result_draw(const char *name, const char *l1, const char *l2, int cursor, int frame) {
    static const char *const row[3] = { "RETRY", "STAGE SELECTION", "EXIT" };
    backdrop(S_H_RESULT);
    text_i(F_4, 320, 135, UI_CENTER, 1, 0, BLACK, BLACK, name);
    text_i(F_4, 320, 185, UI_CENTER, 1, 0, BLACK, BLACK, l1); text_i(F_4, 320, 215, UI_CENTER, 1, 0, 0xff777777, 0xff777777, l2);
    for(int i = 0; i < 3; i++) { uint32_t c = i == cursor ? WHITE : BLACK; if(i == cursor) bar(320, 285 + 28.0f * i, 15, ui_pulse(frame)); text_i(F_4, 320, 285 + 28.0f * i, UI_CENTER, 1, 0, c, c, row[i]); }
    help(HELP);
}
static float panel_size(const char *s, float k, float max) { int n = (int)strlen(s); if(n > 38) k = k * 38.f / (float)n; float w = width_i(F_4, s, k, 0); return w > max ? k * max / w : k; }       /* 枠からはみ出さない */
static void panel_text(float y, float k, uint32_t c, const char *s, float max) {       /* 中央へ。0x80 以上の字は日本語の絵 (ja_card)。絵は等倍、長すぎる時だけ全体を縮める */
    const uint8_t *q = (const uint8_t *)s; char b[2] = ""; int ja = 0; float w = 0, f = 1, x;
    for(; *q; q++) { if(*q >= 0x80) { w += (float)ja_card_width(*q); ja = 1; } else { b[0] = (char)*q; w += width_i(F_4, b, k, 0); } }
    if(!ja) { text_i(F_4, 320, y, UI_CENTER, panel_size(s, k, max), 0, c, c, s); return; }
    if(w > 372) f = 372 / w;                /* 選んだ行の帯 (384) に入る幅 */
    x = floorf(320 - w * f * .5f);
    for(q = (const uint8_t *)s; *q; q++) {
        if(*q >= 0x80) { ja_card_put(*q, x, y + 9 - 9 * f, f, c, ui_put); x += (float)ja_card_width(*q) * f; }
        else { b[0] = (char)*q; text_i(F_4, x, y + 3, UI_LEFT, k * f, 0, c, c, b); x += width_i(F_4, b, k * f, 0); }
    }
}
void ui_panel_draw(const char *head, const char *const *row, int n, int cursor, const uint8_t *off, int frame, const char *l1, const char *l2, float part) {
    backdrop_tape(0);                                   /* replays on the memory card */
    panel_text(128, .75f, 0xff777777, head, 440);
    for(int i = 0; i < n; i++) { float y = 156 + 21.0f * (float)i; uint32_t c = off[i] ? 0xff999999 : i == cursor ? WHITE : BLACK; if(i == cursor) bar(320, y, 48, ui_pulse(frame)); panel_text(y, .8f, c, row[i], 372); }
    if(part >= 0) {
        if(part > 1) part = 1;
        for(int k = 0; k < 2; k++) { float x1 = k ? 120 + 400 * part : 520; uint32_t c = k ? 0xffe0a000 : 0xff555555; vt_t v[4] = { { 120, 240, 0, 0, c }, { x1, 240, 0, 0, c }, { 120, 256, 0, 0, c }, { x1, 256, 0, 0, c } }; poly4(0, 0, 4, v); }
    }
    panel_text(n > 6 ? 398 : 300, .8f, BLACK, l1, 440); panel_text(n > 6 ? 398 : 326, .8f, 0xff777777, l2, 440);
    help(HELP);
}
