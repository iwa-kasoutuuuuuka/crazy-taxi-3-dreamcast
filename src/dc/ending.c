/* ending.c - ending.h と docs/ENDING.md を参照。番地は元の default.xbe */
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ending.h"
#include "ending_data.h"
#include "progress.h"
#include "progress_data.h"
#include "ui.h"

#define WHITE 0xffffffffu
#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define NTEX 24                                                   /* 1 つの pak のテクスチャの最大数 */

/* ================= 素材 ================= */
static struct { uint32_t tcw, tsp; pvr_ptr_t mem; } tex[END_SETS][NTEX];
static uint8_t ready[END_SETS];
int  end_loaded(int set) { return set >= 0 && set < END_SETS && ready[set]; }
void end_free(int set) {
    if(set < 0 || set >= END_SETS) return;
    for(int i = 0; i < NTEX; i++) if(tex[set][i].mem) pvr_mem_free(tex[set][i].mem);
    memset(tex[set], 0, sizeof tex[set]); ready[set] = 0;
}
static int pow2(uint32_t v) { return v >= 8 && v <= 1024 && !(v & (v - 1)); }
static int textures(int set) { int n = 0; for(int i = 0; i < E_COUNT; i++) if(ESPR[i].set == set && ESPR[i].tex >= n) n = ESPR[i].tex + 1; return n; }

int end_load_mem(int set, const void *image, size_t size) {
    const uint8_t *b = image; const uint32_t *h = image;
    if(set < 0 || set >= END_SETS || !b || size < 64 || memcmp(b, "CTUI", 4) || h[1] != 1 || (int)h[2] != textures(set) || h[2] > NTEX || h[3] || h[4] != END_DATA_ID || h[6] != size || h[5] > size || (h[5] & 31) || h[5] < 32 + 32 * h[2]) return 0;
    int n = (int)h[2];
    for(int i = 0; i < n; i++) { const uint32_t *e = h + 8 + 8 * i; if(!(e[0] >> 30 & 1) || !pow2(e[1]) || !pow2(e[2]) || (e[3] & 31) || e[3] < h[5] || e[3] > size || e[4] > size - e[3] || e[4] < 2048 + e[1] * e[2] / 4) return 0; }
    end_free(set);
    for(int i = 0; i < n; i++) {
        const uint32_t *e = h + 8 + 8 * i;
        if(!(tex[set][i].mem = pvr_mem_malloc((e[4] + 31) & ~31u))) { end_free(set); return 0; }
        pvr_txr_load(b + e[3], tex[set][i].mem, e[4]);
        tex[set][i].tcw = e[0] | (((uint32_t)(uintptr_t)tex[set][i].mem & 0x7fffff) >> 3); tex[set][i].tsp = (uint32_t)(__builtin_ctz(e[1]) - 3) << 3 | (uint32_t)(__builtin_ctz(e[2]) - 3);
    }
    ready[set] = 1;
    return 1;
}
int end_load_file(int set, const char *fn) {
    file_t f = fs_open(fn, O_RDONLY); int ok = 0;
    if(f == FILEHND_INVALID) return 0;
    size_t n = fs_total(f); void *b = n > 64 && n < (1u << 20) ? memalign(32, (n + 31) & ~(size_t)31) : NULL;
    for(int k = 0; b && k < 3; k++) if(fs_seek(f, 0, SEEK_SET) == 0 && fs_read(f, b, n) == (ssize_t)n) { ok = end_load_mem(set, b, n); break; }
    free(b); fs_close(f);
    return ok;
}

/* ================= 四角形 ================= */
static pvr_dr_state_t *drp;
static int cur, sent;
static float zq;
static uint32_t last[3];
static void begin(pvr_dr_state_t *dr, int list, float z) { drp = dr; cur = list; sent = 0; zq = z; last[0] = last[1] = last[2] = 0; }
static uint32_t premul(uint32_t c) { uint32_t a = c >> 24; return a == 255 ? c : a << 24 | ((c >> 16 & 255) * a / 255) << 16 | ((c >> 8 & 255) * a / 255) << 8 | (c & 255) * a / 255; }
/* p = 左上、右上、左下、右下。c0 = 上、c1 = 下の色。mode 0 不透明、1 半透明 (4444 乗算済み)、2 背景に掛ける (元は MIN 合成 0x8007。白は背景のまま、赤と黒の字だけが残る) */
static void quad(int id, float p[4][2], float sx, float sy, float sw, float sh, uint32_t c0, uint32_t c1) {
    const e_spr_t *s = &ESPR[id]; uint32_t tcw = tex[s->set][s->tex].tcw, tsp = tex[s->set][s->tex].tsp; int list = s->mode ? UI_TR : UI_OP;
    zq += 0.5f;
    if(list != cur || !ready[s->set]) return;
    uint32_t w1 = 6u << 29 | 1u << 25 | 1u << 23, w2 = 2u << 22 | 1u << 13 | 3u << 15 | tsp | 3u << 6 | (s->mode == 2 ? 2u << 29 : list == UI_TR ? 1u << 29 | 5u << 26 | 1u << 20 : 1u << 29);
    if(!sent || last[0] != w1 || last[1] != w2 || last[2] != tcw) {
        uint32_t *h = (uint32_t *)pvr_dr_target(*drp);
        h[0] = 0x808C0000u | (list == UI_TR ? 2u << 24 : 0) | 8 | 2; h[1] = last[0] = w1; h[2] = last[1] = w2; h[3] = last[2] = tcw; h[4] = h[5] = h[6] = h[7] = 0;
        pvr_dr_commit(h); sent += 32;
    }
    float iu = 1.0f / (float)(8u << (tsp >> 3 & 7)), iv = 1.0f / (float)(8u << (tsp & 7));
    if(list == UI_TR) { c0 = premul(c0); c1 = premul(c1); }
    for(int i = 0; i < 4; i++) {
        pvr_vertex_t *o = pvr_dr_target(*drp);
        o->flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX; o->x = p[i][0]; o->y = p[i][1]; o->z = zq; o->u = ((float)s->x + sx + (i & 1 ? sw : 0)) * iu; o->v = ((float)s->y + sy + (i & 2 ? sh : 0)) * iv; o->argb = i & 2 ? c1 : c0; o->oargb = 0;
        pvr_dr_commit(o); sent += 32;
    }
}
static void box(int id, float x, float y, float w, float h, float sx, float sy, float sw, float sh, uint32_t c0, uint32_t c1) { float p[4][2] = { { x, y }, { x + w, y }, { x, y + h }, { x + w, y + h } }; quad(id, p, sx, sy, sw, sh, c0, c1); }
static void spr(int id, float x, float y, uint32_t c) { const e_spr_t *s = &ESPR[id]; box(id, x, y, s->w, s->h, 0, 0, s->w, s->h, c, c); }

/* 0x4DDF0 / 0x4E1F0。字の場所と大きさは元と同じく整数へ切り捨てる。sp = 字の間に足す画素 (0x4DD20) */
static float width(const e_font_t *f, const char *s, float sc, float sp) { float w = 0; for(; *s; s++) w += (float)(*s > 32 && *s < 127 ? f->g[*s - 33].adv : f->space) * sc + sp; return w; }
static void text(int font, float x, float y, int center, float sc, float sp, uint32_t c0, uint32_t c1, const char *s) {
    const e_font_t *f = &EFNT[font];
    if(center) x -= width(f, s, sc, sp) * .5f;
    for(; *s; s++) {
        if(*s <= 32 || *s >= 127) { x += (float)f->space * sc + sp; continue; }
        const e_glyph_t *g = &f->g[*s - 33];
        if(g->w) box(f->spr, floorf(x), floorf(y), floorf((float)g->w * sc), floorf((float)f->h * sc), g->x, g->y, g->w, f->h, c0, c1);
        x += (float)g->adv * sc + sp;
    }
}

/* ================= 開放の通知 ================= */
void end_note_init(end_note_t *n, int kind) { memset(n, 0, sizeof *n); n->kind = kind < 0 ? 0 : kind > 3 ? 3 : kind; n->frame = -1; }
int end_note_step(end_note_t *n) {
    const e_note_t *t = &NOTES[n->kind];
    n->nsnd = 0;
    if(n->frame >= t->end) return 1;
    n->frame++;
    for(int i = t->ev0; i < t->ev1; i++) if(EVENTS[i].frame == n->frame && n->nsnd < N(n->snd)) n->snd[n->nsnd++] = EVENTS[i].id;
    return n->frame >= t->end;
}
int end_note_draw(const end_note_t *n, pvr_dr_state_t *dr, int list) {
    const e_note_t *t = &NOTES[n->kind]; int f = n->frame < 0 ? 0 : n->frame;
    begin(dr, list, 100);
    for(int i = t->row0; i < t->row1; i++) {
        const e_row_t *r = &ROWS[i]; const e_spr_t *s = &ESPR[r->spr];
        if(f < r->from || f >= r->to) continue;
        float a = (float)r->ang * (6.2831853f / 65536.0f), c = r->ang ? cosf(a) : 1, q = r->ang ? sinf(a) : 0, x = r->x, y = r->y, w = r->w, h = r->h;
        float p[4][2] = { { x, y }, { x + w * c, y + w * q }, { x - h * q, y + h * c }, { x + w * c - h * q, y + w * q + h * c } };
        quad(r->spr, p, 0, 0, s->w, s->h, WHITE, WHITE);
    }
    return sent;
}

/* ================= エンディング ================= */
void end_show_init(end_show_t *s, int city) { memset(s, 0, sizeof *s); s->city = city < 0 || city > 2 ? 0 : city; s->wait = 60; for(int i = 0; i < N(s->line); i++) s->line[i].line = -1; }
static void roll_step(end_show_t *s) {                            /* 0x4A330。先に動かし、それから次の行を出す: 元は描いてから動かすので、見える物は同じ */
    for(int i = 0; i < N(s->line); i++) {
        end_line_t *l = &s->line[i];
        if(l->line < 0) continue;
        if(l->phase == 3) { l->line = -1; continue; }
        l->y--;
        if(l->phase == 0) { if((l->alpha += .04f) > 1) { l->alpha = 1; l->phase = 1; } }
        else if(l->phase == 1) { if(l->y < 75) l->phase = 2; }
        else if((l->alpha -= .04f) < 0) { l->alpha = 0; l->phase = 3; }
    }
    if(s->wait > 0) { s->wait--; return; }
    if(s->next >= N(STAFF)) return;
    int t = STAFF[s->next].type, u = s->next + 1 < N(STAFF) ? STAFF[s->next + 1].type : -1;
    if(t) for(int i = 0; i < N(s->line); i++) if(s->line[i].line < 0) { s->line[i] = (end_line_t){ (int16_t)s->next, 400, 0, 0 }; break; }
    s->next++; s->wait = u == 2 || u == 5 ? 22 : t == 4 ? 13 : u == 10 || u == 20 ? 24 : 18;
}
int end_show_step(end_show_t *s, int start) {                     /* 0x250D0 */
    if(s->state == END_SHOW_OVER) return END_EV_OVER;
    if(start) { int q = s->state == END_SHOW_ROLL ? END_EV_QUIET : 0; s->state = END_SHOW_OVER; return q | END_EV_OVER; }
    if(s->state == END_SHOW_THANKS) { if(++s->count < 200) return 0; s->state = END_SHOW_OVER; return END_EV_OVER; }
    s->frame++; roll_step(s);
    if(s->frame >= END_FRAME[s->city]) { s->state = END_SHOW_THANKS; s->count = 0; return END_EV_QUIET; }
    if(s->frame == END_VOICE[s->city].frame) { s->voice = END_VOICE[s->city].id; return END_EV_VOICE; }
    return 0;
}
int end_show_draw(const end_show_t *s, pvr_dr_state_t *dr, int list) {
    begin(dr, list, 1100);
    if(!ready[END_ROLL] || list != UI_TR) return 0;
    if(s->state == END_SHOW_THANKS) {                             /* 0x4A41A */
        static const float Y[3] = { 150, 180, 250 };
        float a = s->count <= 10 ? (float)s->count * .1f : s->count >= 160 ? (float)(170 - s->count) * .1f : 1;
        uint32_t c = (uint32_t)((a < 0 ? 0 : a > 1 ? 1 : a) * 255) << 24;
        if(c) for(int i = 0; i < 3; i++) text(EF_ROLL, 320, Y[i], 1, 1, 0, c | 0xffffff, c | 0xa0a0a0, DEDICATION[i]);
        return sent;
    }
    if(s->state != END_SHOW_ROLL) return 0;
    for(int i = 0; i < N(s->line); i++) {                         /* 0x49EF0、色と左端は 0x4A1E0 */
        const end_line_t *l = &s->line[i];
        if(l->line < 0) continue;
        const e_line_t *t = &STAFF[l->line]; uint32_t c = (uint32_t)(l->alpha * 255) << 24, c0 = c | 0xffffff, c1 = c | 0xa0a0a0; float x = 60;
        if(!c) continue;
        if(t->type == 10) { spr(E_HITMAKER, x + X_HITMAKER, (float)(l->y + Y_HITMAKER), c0); continue; }
        if(t->type == 20) { spr(E_SEGA, x + X_SEGA, (float)(l->y + Y_SEGA), c0); continue; }
        switch(t->type) {
            case 2: case 5: c0 = c | 0xffff00; c1 = c | 0xa0a000; x = t->type == 2 ? 50 : 75; break;
            case 3: c0 = c | 0xff2f2f; c1 = c | 0xc01010; x = 50; break;
            case 4: case 6: x = 70; break;
        }
        text(EF_ROLL, x, l->y, 0, t->type == 4 ? .85f : 1, 0, c0, c1, t->text);
    }
    return sent;
}

/* ================= クレイジーX ================= */
static const char *const WHO[13] = { "AXEL", "B.D.Joe", "GENA", "GUS", "SLASH", "ICEMAN", "CINNAMON", "HOT-D", "ANGEL", "BIXBITE", "Mrs.VENUS", "ZAX", "- -" };
static int packed(int stage) { return save_lower_better(stage); }       /* 時間のステージ: 記録は 1/60 秒、目標値は分秒 1/100 の 10 進詰め */
void end_clear_init(end_clear_t *c, int stage, int value, int rank) {
    int a = 0, b = 0;
    memset(c, 0, sizeof *c);
    c->stage = stage < 0 || stage >= SAVE_STAGES ? 0 : stage; c->value = value; c->rank = rank; stage = c->stage;
    for(int i = 0; i < 3; i++) {
        const SaveRec *r = a < SAVE_RANKS ? &prog_data()->crazy[stage][a] : NULL; int32_t v = r ? (packed(stage) ? prog_pack_time(r->value) : r->value) : 0, t = PROG_TARGET[stage][b];
        if(r && r->cabbie < SAVE_EMPTY && (packed(stage) ? v <= t : v >= t)) { c->top[i].value = v; c->top[i].cabbie = r->cabbie; c->top[i].vehicle = r->vehicle & 3; a++; }
        else if(r && r->cabbie == SAVE_CHEAT) { a++; i--; }        /* 隠しコマンドで埋めた物は数えない */
        else { c->top[i].value = t; c->top[i].cabbie = 12; b++; }
    }
}
uint32_t end_clear_voice(const end_clear_t *c) {                  /* 0x698E6 */
    if(c->rank == 1) return 0x1010093;
    switch(c->stage) { case 1: return c->value < 72000 ? 0x1010046 : 0x1010047; case 2: return 0x101004D; case 5: return 0x1010044; default: return 0x1010092; }
}
uint32_t end_fail_voice(int why) { static const uint8_t v[8] = { 0x94, 0x95, 0x96, 0x97, 0x45, 0x48, 0x49, 0x4A }; return 0x1010000u + v[why & 7]; }

static void record(char *b, size_t n, int stage, int v) {         /* 0x69660 */
    if(stage == 7) snprintf(b, n, "%d pts", v);
    else if(!packed(stage)) snprintf(b, n, "%d.%02d m", v / 100, v % 100);
    else if(v >= 10000) snprintf(b, n, "%d'%02d\"%02d", v / 10000, v / 100 % 100, v % 100);
    else snprintf(b, n, "%d\"%02d", v / 100, v % 100);
}
/* 走行中の右上。文は書体 5 を x の中央に、数は書体 1 を右端 x に揃える。色は上と下の半分 (0x1CC4C0 黄、0x1CC4D0 赤 = 目標に届いていない、0x1CC4E0 緑 = 区間の目標より速い) */
int end_goal_draw(const end_goal_t *g, pvr_dr_state_t *dr, int list) {
    static const struct { uint8_t stage, y2; int16_t x, xn, yn; const char *a, *b; } T[] = {
        { 0, 56, 500, 570, 84, "target 400m", "your leap" },                /* 0x61857 */
        { 1, 56, 490, 570, 84, "target 450m", "your distance" },            /* 0x686D5 */
        { 7, 56, 500, 560, 84, "target 8pts", "Get FireRing(s)" },          /* 0x62663 */
        { 2, 0, 500, 555, 58, "remaining Hit(s)", 0 },                      /* 0x6902B */
        { 4, 0, 480, 540, 58, "remaining balloon(s)", 0 },                  /* 0x68B03 */
        { 6, 0, 495, 535, 58, "remaining UFO(s)", 0 },                      /* 0x68E03 */
        { 17, 0, 490, 555, 54, "remaining pin(s)", 0 },                     /* 0x63ECD */
        { 8, 0, 470, 0, 0, "remaining customer(s)", 0 }, { 20, 0, 470, 0, 0, "remaining customer(s)", 0 },      /* 0x61350: 人の印 */
        { 23, 0, 470, 470, 54, "remaining customer(s)", 0 }, { 24, 0, 470, 470, 54, "remaining customer(s)", 0 },
        { 22, 0, 520, 0, 0, "sector time", 0 } };                           /* 0x682A6 */
    const uint32_t hi = 0xffffff00u, lo = 0xffa0a000u; char b[24]; int i, k = -1;
    begin(dr, list, 900);
    for(i = 0; i < N(T); i++) if(T[i].stage == g->stage) k = i;
    if(k < 0 || !ready[END_STAGE] || list != UI_TR) return 0;
    text(EF_5, T[k].x, g->stage == 22 ? 30 : 32, 1, 1, 0, hi, lo, T[k].a);
    if(T[k].b) text(EF_5, T[k].x, T[k].y2, 1, 1, 0, hi, lo, T[k].b);
    if(g->stage == 22) {
        for(i = 0; i < 6 && g->sector; i++) {
            int t = g->sector[i], ok = t >= 0 && t <= g->sector_goal[i];
            if(t < 0) snprintf(b, sizeof b, "s%d: --'--\"--", i + 1); else { t = prog_pack_time(t); snprintf(b, sizeof b, "s%d: %02d'%02d\"%02d", i + 1, t / 10000, t / 100 % 100, t % 100); }
            text(EF_5, 520, (float)(50 + 23 * i), 1, 1.1f, 0, g->sector[i] < 0 ? hi : ok ? 0xff00ff00u : 0xffff0000u, g->sector[i] < 0 ? lo : ok ? 0xff00a000u : 0xffa00000u, b);
        }
        return sent;
    }
    if(g->stage == 8 || g->stage == 20) {                                   /* 残っている人は明るく、運んだ人は暗く */
        for(i = 0; i < g->total && i < 12; i++) { const e_spr_t *s = &ESPR[E_GUEST]; uint32_t c = i < g->value ? WHITE : 0xff404040u; box(E_GUEST, (float)((g->total > 3 ? 400 : 418) + 36 * (i & 3)), (float)(60 + 38 * (i / 4)), s->w, s->h, 0, 0, s->w, s->h, c, c); }
        return sent;
    }
    int red = T[k].b && g->value < g->total;
    if(g->stage == 0) snprintf(b, sizeof b, "%d.%02d m", g->value / 100, g->value % 100);
    else if(g->stage == 1) snprintf(b, sizeof b, "%4d.%02d m", g->value / 100, g->value % 100);
    else if(g->stage == 7) snprintf(b, sizeof b, "%d pts", g->value);
    else snprintf(b, sizeof b, "%d/%d", g->value, g->total);
    text(EF_1, (float)T[k].xn - (g->stage >= 23 ? 0 : width(&EFNT[EF_1], b, 1, 0)), T[k].yn, g->stage >= 23, 1, 0, red ? 0xffff0000u : hi, red ? 0xffa00000u : lo, b);
    if(g->pins >= 0 && g->stage == 17) {                                    /* 0x63C37: 列の図。倒れたピンは灰色。全部なら STRIKE */
        static const int16_t P[10][2] = { { 52, 66 }, { 38, 44 }, { 66, 44 }, { 24, 22 }, { 52, 22 }, { 80, 22 }, { 10, 0 }, { 38, 0 }, { 66, 0 }, { 94, 0 } };      /* 0x19F5A8 */
        if(g->strike) { spr(E_STRIKE1, 425, 100, WHITE); spr(E_STRIKE2, 425, 164, WHITE); }
        else for(i = 0; i < 10; i++) { const e_spr_t *s = &ESPR[E_PIN]; int d = g->pins >> i & 1; box(E_PIN, (float)(425 + P[i][0]), (float)(100 + P[i][1]), s->w * .7f, s->h * .7f, 0, 0, s->w, s->h, d ? 0xff909090u : 0xfff0e000u, d ? 0xff606060u : 0xff908000u); }
    }
    return sent;
}
/* 0x79DA0: 角と辺の絵で作る枠。x, y は左上の角 + 20、絵 1 枚 = w x h、横に n 枚 */
static void frame(int x, int y, int w, int h, int n) {
    const float fw = (float)w, fh = (float)h;
    x -= 20; y -= 20;
    for(int k = 0; k < 2; k++) {                                  /* 上の段、下の段 (上下逆) */
        float yy = (float)(y + k * h), v = k ? fh : 0, vh = k ? -fh : fh;
        box(E_FR_END, (float)x, yy, fw, fh, 0, v, fw, vh, WHITE, WHITE);
        box(E_FR_MID, (float)(x + w), yy, fw * (float)(n - 1), fh, 4, v, 4, vh, WHITE, WHITE);      /* 横には一様なので 1 枚に引き伸ばす */
        box(E_FR_END, (float)(x + n * w), yy, fw, fh, fw, v, -fw, vh, WHITE, WHITE);
    }
}
#define GREY0 0xfff0f0f0u
#define GREY1 0xffa0a0a0u
int end_clear_draw(const end_clear_t *c, int t, pvr_dr_state_t *dr, int list) {       /* 0x6987B */
    static const uint32_t RIDE[4][2] = { { GREY0, GREY1 }, { 0xff00f000, 0xff00a000 }, { 0xff3030f0, 0xff1010a0 }, { 0xfff03030, 0xffa01010 } };
    char b[32]; int d5, d8;
    begin(dr, list, 1100);
    if(!ready[END_STAGE] || list != UI_TR) return 0;
    if(c->rank == 1) spr(E_NEWREC, 115 + X_NEWREC, 140 + Y_NEWREC, WHITE); else spr(E_CLEARED, 192 + X_CLEARED, 140 + Y_CLEARED, WHITE);
    if(t < 60) return sent;
    float k = (float)(65 - t) * .2f; if(k > 1) k = 1; if(k < 0) k = 0;
    d5 = (int)(k * SLIDE_FRAME); d8 = (int)(k * SLIDE_TEXT);        /* 枠と題名、文字で動く幅が違う */
    text(EF_5, (float)(320 - d5), 190, 1, 1, 0, 0xffffff00, 0xffa0a000, "YOUR RECORD");
    record(b, sizeof b, c->stage, packed(c->stage) ? (int)prog_pack_time(c->value) : c->value); text(EF_1, (float)(320 - d8), 215, 1, .75f, 0, GREY0, GREY1, b);
    frame(0xaa - d5, 0x136, 16, 60, 20);
    text(EF_5, (float)(200 - d8), 295, 1, 1, 0, GREY0, GREY1, "RANKING"); text(EF_5, (float)(310 - d8), 295, 1, 1, 0, GREY0, GREY1, "RECORD"); text(EF_5, (float)(430 - d8), 295, 1, 1, 0, GREY0, GREY1, "CABBIE");
    for(int i = 0; i < 3; i++) {
        float y = 318 + 27.0f * (float)i; int own = i + 1 == c->rank; uint32_t c0 = own ? 0xffffff00 : GREY0, c1 = own ? 0xffa0a000 : GREY1; int w = c->top[i].cabbie, v = c->top[i].vehicle;
        snprintf(b, sizeof b, "%d", i + 1); text(EF_5, (float)(200 - d8), y, 1, 1.2f, 0, c0, c1, b);
        record(b, sizeof b, c->stage, c->top[i].value); text(EF_5, (float)(310 - d8), y, 1, 1.2f, 0, c0, c1, b);
        if(!own) { c0 = RIDE[v & 3][0]; c1 = RIDE[v & 3][1]; }
        text(EF_5, (float)(430 - d8), y, 1, 1, 0, c0, c1, WHO[w < 12 ? w : 12]);
    }
    return sent;
}
int end_fail_draw(pvr_dr_state_t *dr, int list) { begin(dr, list, 1100); if(ready[END_STAGE] && list == UI_TR) spr(E_FAILED, 219 + X_FAILED, 140 + Y_FAILED, WHITE); return sent; }
int end_ask_draw(int cursor, int t, pvr_dr_state_t *dr, int list) {                   /* 0x738E0 で [2C3870]=1 */
    static const char *const L[2] = { "YES", "NO" };
    begin(dr, list, 1300);
    if(!ready[END_STAGE] || list != UI_TR) return 0;
    frame(165, 0x87, 31, 63, 10);
    text(EF_9, 320, 124, 1, 1, -1, ASK_TOP, ASK_BOTTOM, "Try again?");
    for(int i = 0; i < 2; i++) if(i != cursor || t % 61 < 30) { uint32_t c = i == cursor ? 0xff00f0ff : WHITE; text(EF_9, 320, 160 + 26.0f * (float)i, 1, 1, -1, c, c, L[i]); }
    return sent;
}
