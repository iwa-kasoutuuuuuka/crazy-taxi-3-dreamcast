/* options.c - options.h と docs/OPTIONS.md を参照。番地は元の default.xbe */
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "options.h"
#include "options_data.h"
#include "ja.h"

#define PAL_BASE 0x1000
#define PAL_CFG  0x0108
#define WHITE 0xffffffffu
#define BLACK 0xff000000u
#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define NTEX 5
#define NPAL 6

/* ================= 素材 ================= */
static struct { uint32_t tcw, tsp; pvr_ptr_t mem; } tex[NTEX + 1];          /* 最後の1つは ja_put が使う */
static int loaded;
int opt_loaded(void) { return loaded; }
void opt_free(void) { for(int i = 0; i < NTEX; i++) if(tex[i].mem) pvr_mem_free(tex[i].mem); memset(tex, 0, sizeof tex); loaded = 0; }
static uint32_t tex_bytes(uint32_t tcw, uint32_t w, uint32_t h) { return tcw >> 30 & 1 ? 2048 + w * h / 4 : (tcw >> 27 & 7) == 5 ? w * h / 2 : w * h * 2; }
static int pow2(uint32_t v) { return v >= 8 && v <= 1024 && !(v & (v - 1)); }

int opt_load_mem(const void *image, size_t size) {
    const uint8_t *b = image; const uint32_t *h = image, *p, *q;
    if(!b || size < 64 || memcmp(b, "CTUI", 4) || h[1] != 1 || h[2] != NTEX || h[3] != NPAL || h[4] != OPT_DATA_ID || h[6] != size || h[5] > size || (h[5] & 31) || h[5] < 32 + 32 * NTEX) return 0;
    for(int i = 0; i < NTEX; i++) { const uint32_t *e = h + 8 + 8 * i; if(!pow2(e[1]) || !pow2(e[2]) || (e[3] & 31) || e[3] < h[5] || e[3] > size || e[4] > size - e[3] || e[4] < tex_bytes(e[0], e[1], e[2])) return 0; }
    p = q = h + 8 + 8 * NTEX;
    for(int i = 0; i < NPAL; i++) { if((uint32_t)(q - h) + 2 > h[5] / 4 || q[1] > 16 || q[0] < 42 * 16 || q[0] > 47 * 16 || (uint32_t)(q - h) + 2 + q[1] > h[5] / 4) return 0; q += 2 + q[1]; }
    opt_free();
    for(int i = 0; i < NTEX; i++) {
        const uint32_t *e = h + 8 + 8 * i, n = (e[4] + 31) & ~31u;
        tex[i].mem = pvr_mem_malloc(n);
        if(!tex[i].mem) { opt_free(); return 0; }
        pvr_txr_load(b + e[3], tex[i].mem, e[4]);                  /* convert_ui.py が 32 の倍数にそろえてある */
        tex[i].tcw = e[0] | (((uint32_t)(uintptr_t)tex[i].mem & 0x7fffff) >> 3); tex[i].tsp = (uint32_t)(__builtin_ctz(e[1]) - 3) << 3 | (uint32_t)(__builtin_ctz(e[2]) - 3);
    }
    PVR_SET(PAL_CFG, 3);                                           /* ARGB8888。ui.c と同じ */
    for(int i = 0; i < NPAL; i++) { for(uint32_t k = 0; k < p[1]; k++) PVR_SET(PAL_BASE + 4 * (p[0] + k), p[2 + k]); p += 2 + p[1]; }
    loaded = 1;
    return 1;
}
int opt_load_file(const char *fn) {
    file_t f = fs_open(fn, O_RDONLY); int ok = 0;
    if(f == FILEHND_INVALID) return 0;
    size_t n = fs_total(f); void *b = n > 64 && n < (1u << 20) ? memalign(32, (n + 31) & ~(size_t)31) : NULL;
    for(int k = 0; b && k < 3; k++) if(fs_seek(f, 0, SEEK_SET) == 0 && fs_read(f, b, n) == (ssize_t)n) { ok = opt_load_mem(b, n); break; }
    free(b); fs_close(f);
    return ok;
}

/* ================= 四角形 ================= */
static pvr_dr_state_t *drp;
static int cur, sent;
static float zq;
static uint32_t last[3];
typedef struct { float x, y, u, v; uint32_t c; } vt_t;
static uint32_t premul(uint32_t c) { uint32_t a = c >> 24; return a == 255 ? c : a << 24 | ((c >> 16 & 255) * a / 255) << 16 | ((c >> 8 & 255) * a / 255) << 8 | (c & 255) * a / 255; }
/* t < 0: 色だけ。VQ は不透明リスト、4bpp (乗算済み) と半透明の色は半透明リスト */
static void quad(int t, int bank, const vt_t v[4]) {
    static const uint8_t no[3] = { 0, 4, 2 };
    int f = t >= 0 ? (int)(tex[t].tcw >> 27 & 7) : 0, list = t >= 0 ? (f == 5 || f == 2 ? UI_TR : UI_OP) : v[0].c >> 24 == 255 ? UI_OP : UI_TR;
    zq += 0.5f;
    if(list != cur) return;
    uint32_t w1 = 6u << 29 | (t >= 0 ? 1u << 25 : 0) | 1u << 23, w2 = 2u << 22 | (t >= 0 ? 1u << 13 | 3u << 15 | tex[t].tsp : 0) | 3u << 6 | (list == UI_TR ? 1u << 29 | 5u << 26 | 1u << 20 : 1u << 29), w3 = t < 0 ? 0 : tex[t].tcw | (f == 5 ? (uint32_t)bank << 21 : 0);
    if(!sent || last[0] != w1 || last[1] != w2 || last[2] != w3) {
        uint32_t *h = (uint32_t *)pvr_dr_target(*drp);
        h[0] = 0x808C0000u | (uint32_t)no[list] << 24 | (t >= 0 ? 8 : 0) | 2; h[1] = last[0] = w1; h[2] = last[1] = w2; h[3] = last[2] = w3; h[4] = h[5] = h[6] = h[7] = 0;
        pvr_dr_commit(h); sent += 32;
    }
    for(int i = 0; i < 4; i++) {
        pvr_vertex_t *o = pvr_dr_target(*drp);
        o->flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX; o->x = v[i].x; o->y = v[i].y; o->z = zq; o->u = v[i].u; o->v = v[i].v; o->argb = list == UI_TR ? premul(v[i].c) : v[i].c; o->oargb = 0;
        pvr_dr_commit(o); sent += 32;
    }
}
static void part(int t, int bank, float x, float y, float w, float h, float sx, float sy, float sw, float sh, uint32_t c) {
    float iu = 1.0f / (float)(8u << (tex[t].tsp >> 3 & 7)), iv = 1.0f / (float)(8u << (tex[t].tsp & 7));
    const vt_t v[4] = { { x, y, sx * iu, sy * iv, c }, { x + w, y, (sx + sw) * iu, sy * iv, c }, { x, y + h, sx * iu, (sy + sh) * iv, c }, { x + w, y + h, (sx + sw) * iu, (sy + sh) * iv, c } };
    quad(t, bank, v);
}
static void ja_put(uint32_t tcw, uint32_t tsp, float x, float y, float w, float h, float sx, float sy, float sw, float sh, uint32_t c) { tex[NTEX].tcw = tcw; tex[NTEX].tsp = tsp; part(NTEX, 0, x, y, w, h, sx, sy, sw, sh, c); }
static void spr(int id, float x, float y, uint32_t c) { const o_spr_t *s = &OSPR[id]; part(s->tex, s->bank, x, y, s->w, s->h, s->x, s->y, s->w, s->h, c); }
static void box(float x, float y, float w, float h, uint32_t c) { const vt_t v[4] = { { x, y, 0, 0, c }, { x + w, y, 0, 0, c }, { x, y + h, 0, 0, c }, { x + w, y + h, 0, 0, c } }; quad(-1, 0, v); }

static float width(int f, const char *s, float sc, float sp) { float w = 0; for(; *s; s++) w += (*s > 32 && *s < 127 ? OFNT[f].g[*s - 33].adv : OFNT[f].space) * sc + sp; return w; }
/* sc = 横、sy = 縦の倍率。戻り値は次の字の x */
static float text2(int f, float x, float y, int align, float sc, float sy, float sp, uint32_t c, const char *s) {
    const o_font_t *F = &OFNT[f]; const o_spr_t *S = &OSPR[F->spr];
    if(align) { float w = width(f, s, sc, sp); x = align == UI_CENTER ? floorf(x - w * .5f) : x - w; }
    for(; *s; s++) {
        if(*s <= 32 || *s >= 127) { x += F->space * sc + sp; continue; }
        const o_glyph_t *g = &F->g[*s - 33];
        if(g->w) part(S->tex, S->bank, floorf(x), y, g->w * sc, F->h * sy, S->x + g->x, S->y + g->y, g->w, F->h, c);
        x += g->adv * sc + sp;
    }
    return x;
}
static float text(int f, float x, float y, int align, uint32_t c, const char *s) { return text2(f, x, y, align, 1, 1, 0, c, s); }

/* ================= 画面の部品 ================= */
static void backdrop(int word, int dx, int dy) { spr(O_BG0, 0, 0, WHITE); spr(O_BG1, 512, 0, WHITE); spr(O_BANNER, 80, 0, WHITE); spr(word, (float)(80 + dx), (float)dy, WHITE); }
static void help_tile(float x, float y) { spr(O_HELP_MID, x, y, WHITE); }
static void help(const char *s) {               /* 0x60690 */
    if(ja_help(s, help_tile, ja_put)) return;                     /* 「お待ちください」だけは独自なので、下で帯の上に置く */
    for(int i = 0; i < 17; i++) spr(O_HELP_MID, 10.0f + 30.0f * (float)i, 406, WHITE);
    spr(O_HELP_END, 522, 405, WHITE); if(!ja_text(s, 110, 410, UI_LEFT, WHITE, ja_put)) text(OF_15, 110, 410, UI_LEFT, WHITE, s);
}
static const char HELP_PICK[] = "Use the D-pad to select.", HELP_OK[] = "Use the D-pad to select. / Press the A button to accept.", HELP_CHANGE[] = "Use the D-pad to select. / Use the D-pad to change.";
/* 選択の帯。x = 左端、n = 8 画素の数。右端は左右を返す */
static void bar(float x, float y, int n, int frame) {
    uint32_t c = (uint32_t)(ui_pulse(frame) * 255 + .5f) << 24 | 0xffffff; const o_spr_t *s = &OSPR[O_BAR_END];
    spr(O_BAR_END, x, y, c); const o_spr_t *m = &OSPR[O_BAR_MID]; part(m->tex, m->bank, x + 8, y, 8.0f * (float)(n - 2), m->h, m->x + 2, m->y, 4, m->h, c);      /* 引き伸ばすので端の色がにじまない内側だけ */
    part(s->tex, s->bank, x + 8.0f * (float)(n - 1), y, 8, s->h, s->x + s->w, s->y, -(float)s->w, s->h, c);
}
/* 右揃えの行 (0x60e60)。n = 帯の長さ / 8 */
static void row_right(const options_t *o, int i, float x, float y, int n, const char *s) {
    int on = o->cursor == i;
    if(on) bar(x - 8.0f * (float)n + 11, y - 3, n, o->frame);
    text(OF_4, x, y, UI_RIGHT, on ? WHITE : BLACK, s);
}
static int blink(const options_t *o) { return o->frame % 40 >= 20; }              /* 0x14 / 0x28 */
static void arrows(const options_t *o, int on, float xl, float xr, float y, int less, int more) {
    if(!on || !blink(o)) return;
    if(less) text(OF_4, xl, y, UI_LEFT, BLACK, "<");
    if(more) text(OF_4, xr, y, UI_LEFT, BLACK, ">");
}
static void gauge(float x, float y, int v, const char *lo, const char *hi, float sy) {      /* "[" = 塗った目盛り、"]" = 空の目盛り */
    char b[9]; memset(b, ']', 8); b[8] = 0; if(v > 0) memset(b, '[', (size_t)(v > 8 ? 8 : v));
    x = text2(OF_4, x, y, UI_LEFT, .5f, sy, 1, BLACK, lo); x = text2(OF_4, x, y, UI_LEFT, 1, 1, 1, BLACK, b); text2(OF_4, x, y, UI_LEFT, .5f, sy, 1, BLACK, hi);
}

/* ================= 進める ================= */
static const uint8_t ROWS[5] = { 9, 7, 2, 5, 4 };
static int card_mask(void) { int m = 0; for(int i = 0; i < PROG_SLOTS; i++) m |= prog_card(i) << i; return m; }
static void go(options_t *o, int screen, int cursor) {
    o->screen = screen; o->cursor = cursor; o->frame = 0; o->undo = *prog_opt(); o->loads = prog_diag()->loads; o->kept = *prog_opt_kept(); o->ask = 0;
    if(screen == OPT_SAVE) {
        o->cards = card_mask(); o->slot = prog_slot();
        if(o->slot < 0 || !(o->cards >> o->slot & 1)) o->slot = o->cards ? __builtin_ctz((unsigned)o->cards) : 0;
        if(o->cards) prog_scan(o->slot);
    }
}
void opt_init(options_t *o, int screen) { memset(o, 0, sizeof *o); o->first = screen; go(o, screen, 0); }

static int dial(uint8_t *v, int hi, uint32_t p) {                 /* 端で止まる */
    int n = *v + ((p & UI_BTN_RIGHT) != 0) - ((p & UI_BTN_LEFT) != 0);
    if(n < 0 || n > hi || n == *v) return 0;
    *v = (uint8_t)n; return 1;
}
static int page_open(int s) { return prog_stage_open(s) || (s + 1 < SAVE_STAGES && prog_stage_open(s + 1)); }
static int page_next(int s, int dir) { for(s += dir * 2; s >= 0 && s < SAVE_STAGES; s += dir * 2) if(page_open(s)) return s; return -1; }
static int rule_count(void) { return prog_unlock_day() ? 5 : 4; }
static int leave(options_t *o, int snd) {
    o->sound = snd;
    if(o->screen == OPT_SOUND || o->screen == OPT_CONTROL || (o->screen == OPT_SAVE && o->first == OPT_OPTIONS)) { go(o, OPT_OPTIONS, o->screen == OPT_SOUND ? 5 : o->screen == OPT_CONTROL ? 4 : 6); return OPT_EV_NONE; }
    if(o->changed) { prog_touch(); o->changed = 0; }
    return OPT_EV_EXIT;
}
static int do_save(options_t *o, uint32_t p, int ok) {
    int m = card_mask(), was = o->cards; const ProgSlot *q;
    if(m != was) {                                                /* 抜き差し */
        o->cards = m; o->ask = 0;
        if(!(m >> o->slot & 1) && m) o->slot = __builtin_ctz((unsigned)m);
        if(m) prog_scan(o->slot);
    }
    q = prog_slot_info(o->slot);
    if(o->ask) {
        if(p & (UI_BTN_LEFT | UI_BTN_RIGHT)) { o->yes = !o->yes; o->sound = MENU_SND_MOVE; }
        else if(p & UI_BTN_B) { o->ask = 0; o->sound = MENU_SND_CANCEL; }
        else if(ok) { int k = o->ask; o->ask = 0; o->sound = o->yes ? MENU_SND_OK : MENU_SND_CANCEL; if(o->yes) { if(k == 1) prog_save(o->slot, 1); else prog_load(o->slot); } }
        return OPT_EV_NONE;
    }
    if(p & UI_BTN_B) return leave(o, MENU_SND_CANCEL);
    if(o->cursor == 0 && (p & (UI_BTN_LEFT | UI_BTN_RIGHT))) {
        int d = p & UI_BTN_RIGHT ? 1 : -1;
        for(int s = o->slot + d; s >= 0 && s < PROG_SLOTS; s += d) if(m >> s & 1) { o->slot = s; o->sound = MENU_SND_MOVE; prog_scan(s); break; }
    }
    if(!ok) return OPT_EV_NONE;
    if(o->cursor == 3) return leave(o, MENU_SND_CANCEL);
    if(prog_busy() || !m || !q->known || o->cursor == 0) return OPT_EV_NONE;
    if(o->cursor == 1) {
        if(q->st == SV_NEWER) { o->sound = MENU_SND_CANCEL; return OPT_EV_NONE; }
        o->sound = MENU_SND_OK;
        if((q->st == SV_OK && !q->same) || q->st == SV_BROKEN) { o->ask = 1; o->yes = 0; } else prog_save(o->slot, 0);
    } else if(q->st == SV_OK) { o->sound = MENU_SND_OK; o->ask = 2; o->yes = 0; } else o->sound = MENU_SND_CANCEL;
    return OPT_EV_NONE;
}
int opt_step(options_t *o, uint32_t p) {
    SaveOpt *s = prog_opt(); int n = ROWS[o->screen], c0 = o->cursor, ok = (p & (UI_BTN_A | UI_BTN_START)) != 0, ch = 0;
    if(o->loads != prog_diag()->loads) {             /* 前の画面で決めた項目 (まだ保存を頼んでいない) は、戻す値もそのまま */
        const uint8_t *k = (const uint8_t *)prog_opt_kept(); uint8_t *u = (uint8_t *)&o->undo; const uint8_t *was = (const uint8_t *)&o->kept;
        for(unsigned i = 0; i < sizeof o->undo; i++) if(u[i] == was[i]) u[i] = k[i];
        o->loads = prog_diag()->loads; o->kept = *prog_opt_kept();
    }
    o->sound = MENU_SND_NONE; if(++o->frame >= 1200000) o->frame = 0;
    if(!o->ask) {
        if(p & UI_BTN_UP) o->cursor = (o->cursor + n - 1) % n;
        else if(p & UI_BTN_DOWN) o->cursor = (o->cursor + 1) % n;
        if(o->cursor != c0) { o->sound = MENU_SND_MOVE; if(o->screen == OPT_RECORDS) o->rule = o->stage = 0; return OPT_EV_NONE; }
    }
    switch(o->screen) {
        case OPT_OPTIONS:                                         /* 0x6d700 */
            if(p & UI_BTN_B) {                                    /* 0x143c0 */
                s->time_setting = o->undo.time_setting; s->time_difficulty = o->undo.time_difficulty; s->traffic_difficulty = o->undo.traffic_difficulty; s->vibration = o->undo.vibration; s->locks = o->undo.locks;
                return leave(o, MENU_SND_CANCEL);
            }
            switch(o->cursor) {
                case 0: ch = dial(&s->time_setting, 8, p); break;
                case 1: ch = dial(&s->time_difficulty, 8, p); break;
                case 2: ch = dial(&s->traffic_difficulty, 8, p); break;
                case 3: ch = dial(&s->vibration, 1, p); break;                              /* 0x6E11B、0x6E1B3 */
                case 7: ch = dial(&s->locks, 1, p); break;                                  /* 独自 */
                case 8: if(ok) { o->changed |= memcmp(s, &o->undo, sizeof *s) != 0; return leave(o, MENU_SND_CANCEL); } break;
                default: if(ok) { o->changed |= memcmp(s, &o->undo, sizeof *s) != 0; o->sound = MENU_SND_OK; n = o->cursor == 4 ? OPT_CONTROL : o->cursor == 5 ? OPT_SOUND : OPT_SAVE; if(n == OPT_SAVE && o->changed) { prog_touch(); o->changed = 0; } go(o, n, 0); o->sound = MENU_SND_OK; }
            }
            break;
        case OPT_SOUND:                                           /* 0x70190 */
            if(p & UI_BTN_B) {                                    /* 0x143f0 */
                memcpy(s->bgm, o->undo.bgm, sizeof s->bgm); s->vol_music = o->undo.vol_music; s->vol_se = o->undo.vol_se; s->vol_voice = o->undo.vol_voice;
                leave(o, MENU_SND_CANCEL); return OPT_EV_APPLY;
            }
            if(c0 < 3) ch = dial(&s->bgm[c0], 3, p); else if(c0 < 6) ch = dial(c0 == 3 ? &s->vol_music : c0 == 4 ? &s->vol_se : &s->vol_voice, 8, p);
            else if(ok) { o->changed |= memcmp(s, &o->undo, sizeof *s) != 0; return leave(o, MENU_SND_CANCEL); }
            break;
        case OPT_CONTROL:                                         /* 0x6aaf0 */
            if(p & UI_BTN_B) { s->pad_layout = o->undo.pad_layout; return leave(o, MENU_SND_CANCEL); }
            if(c0 == 0) ch = dial(&s->pad_layout, 1, p); else if(ok) { o->changed |= s->pad_layout != o->undo.pad_layout; return leave(o, MENU_SND_CANCEL); }
            break;
        case OPT_RECORDS:                                         /* 0x6e330 */
            if((p & UI_BTN_B) || (ok && c0 == 4)) return leave(o, MENU_SND_CANCEL);
            if(!(p & (UI_BTN_LEFT | UI_BTN_RIGHT)) || c0 == 4) break;
            if(c0 < 3) { int r = o->rule + (p & UI_BTN_RIGHT ? 1 : -1); if(r >= 0 && r < rule_count()) { o->rule = r; o->sound = MENU_SND_MOVE; } }
            else { int g = page_next(o->stage, p & UI_BTN_RIGHT ? 1 : -1); if(g >= 0) { o->stage = g; o->sound = MENU_SND_MOVE; } }
            break;
        default: return do_save(o, p, ok);
    }
    if(ch) { o->sound = MENU_SND_MOVE; return OPT_EV_APPLY; }
    if((p & (UI_BTN_LEFT | UI_BTN_RIGHT)) && !o->sound && o->cursor == c0 && (o->screen == OPT_OPTIONS ? c0 < 4 || c0 == 7 : o->screen == OPT_SOUND ? c0 < 6 : o->screen == OPT_CONTROL && !c0)) o->sound = MENU_SND_END;      /* 0x6D77A、0x70291、0x6AB5C */
    return OPT_EV_NONE;
}

/* ================= 描く ================= */
/* 行と値は、画面に入るたびに左右から来る (0x6A800、止まる所 0x1a2bc0 0x1a2bfc)。入力は待たせない。値は止まる所からの差 */
static float from_left(const options_t *o, int i, float stop) { return ui_slide(i, 0, o->frame, stop); }
static float from_right(const options_t *o, int i, float stop) { return ui_slide(i, 1, o->frame, stop) - stop; }
static void draw_options(const options_t *o) {
    static const char *const L[9] = { "TIME SETTING", "TIME DIFFICULTY", "TRAFFIC DIFFICULTY", "VIBRATION", "CONTROLLER SETTING", "SOUND", "SAVE & LOAD", "STAGES & CABS", "EXIT" };     /* SAVE & LOAD と STAGES & CABS は移植で足した行 */
    static const uint8_t W[9] = { 24, 28, 33, 19, 37, 13, 24, 27, 10 }; const SaveOpt *s = prog_opt(); int c = o->cursor; char b[8];
    backdrop(O_W_OPTIONS, X_W_OPTIONS, Y_W_OPTIONS);
    for(int i = 0; i < 9; i++) row_right(o, i, from_left(o, i, 340), 135 + 28.0f * (float)i, W[i], L[i]);
    float d = from_right(o, 0, 360); snprintf(b, sizeof b, "%d", 70 - 5 * s->time_setting); text(OF_4, 390 + d, 135, UI_LEFT, BLACK, b); arrows(o, c == 0, 360 + d, 430 + d, 135, s->time_setting > 0, s->time_setting < 8);
    d = from_right(o, 1, 360); gauge(360 + d, 163, s->time_difficulty, "EASY ", " HARD", .5f); arrows(o, c == 1, 344 + d, 548 + d, 163, s->time_difficulty > 0, s->time_difficulty < 8);
    d = from_right(o, 2, 360); gauge(360 + d, 191, s->traffic_difficulty, "EASY ", " HARD", .5f); arrows(o, c == 2, 344 + d, 548 + d, 191, s->traffic_difficulty > 0, s->traffic_difficulty < 8);
    d = from_right(o, 3, 360); text(OF_4, 380 + d, 219, UI_LEFT, BLACK, s->vibration ? "ON" : "OFF"); arrows(o, c == 3, 360 + d, 430 + d, 219, !s->vibration, s->vibration);
    d = from_right(o, 7, 360); { const char *v = s->locks ? "ORIGINAL" : "ALL OPEN"; float x = ja_text(v, 380 + d, 329, UI_LEFT, BLACK, ja_put) ? 380.0f + d + (float)ja_text_width(v) : text(OF_4, 380 + d, 331, UI_LEFT, BLACK, v); arrows(o, c == 7, 360 + d, x + 9, 331, s->locks, !s->locks); }
    help(c < 4 || c == 7 ? HELP_CHANGE : HELP_OK);
}
static void draw_sound(const options_t *o) {
    static const char *const L[7] = { "MUSIC OF WC", "MUSIC OF GO", "MUSIC OF SA", "MUSIC VOLUME", "SE VOLUME", "VOICE VOLUME", "EXIT" }, *const M[4] = { "THE OFFSPRING", "SILVER BULLIT", "BAD RELIGION", "SHUFFLE" };
    static const uint8_t W[7] = { 23, 23, 23, 26, 20, 26, 10 }; const SaveOpt *s = prog_opt(); const uint8_t v[6] = { s->bgm[0], s->bgm[1], s->bgm[2], s->vol_music, s->vol_se, s->vol_voice };
    backdrop(O_W_SOUND, X_W_SOUND, Y_W_SOUND);
    for(int i = 0; i < 7; i++) {
        float y = 135 + 28.0f * (float)i, d = from_right(o, i, 290);
        row_right(o, i, from_left(o, i, 270), y, W[i], L[i]);
        if(i < 3) { float x = text(OF_4, 310 + d, y, UI_LEFT, BLACK, M[v[i] & 3]); arrows(o, o->cursor == i, 290 + d, x + 9, y, v[i] > 0, v[i] < 3); }
        else if(i < 6) { gauge(290 + d, y, v[i], "min ", " max", .8f); arrows(o, o->cursor == i, 274 + d, 458 + d, y, v[i] > 0, v[i] < 8); }
    }
    help(o->cursor < 6 ? HELP_CHANGE : HELP_OK);
}
static void draw_control(const options_t *o) {  /* 元は Xbox のコントローラーの絵。Dreamcast の絵は元データに無いので表にする */
    static const char *const K[6] = { "R TRIGGER", "L TRIGGER", "A BUTTON", "B BUTTON", "Y BUTTON", "ANALOG STICK" }, *const F[2][6] = { { "accelerator", "brake", "R gear", "D gear", "CRAZY HOP", "steering wheel" }, { "D gear", "R gear", "accelerator", "brake", "CRAZY HOP", "steering wheel" } };
    int t = prog_opt()->pad_layout == 1, on = o->cursor == 0;
    backdrop(O_W_CONTROL, X_W_CONTROL, Y_W_CONTROL);
    float x0 = from_left(o, 0, 110), x1 = from_left(o, 1, 110);
    if(on) bar(x0 - 44, 132, 11, o->frame); else bar(x1 - 40, 188, 10, o->frame);                 /* 0x60d20 */
    text(OF_4, x0, 135, UI_CENTER, on ? WHITE : BLACK, "TYPE"); text(OF_4, x1, 191, UI_CENTER, on ? BLACK : WHITE, "EXIT");
    text(OF_4, 200, 135, UI_LEFT, BLACK, t ? "B" : "A"); arrows(o, on, 176, 224, 135, t, !t);
    for(int i = 0; i < 6; i++) { float y = 191 + 28.0f * (float)i; text(OF_4, 350, y, UI_RIGHT, BLACK, K[i]); text(OF_4, 370, y, UI_LEFT, BLACK, F[t][i]); }
    help(on ? HELP_CHANGE : HELP_OK);
}

/* ---- 記録 */
static const char *const WHO[13] = { "AXEL", "B.D.Joe", "GENA", "GUS", "SLASH", "ICEMAN", "CINNAMON", "HOT-D", "ANGEL", "BIXBITE", "Mrs.VENUS", "ZAX", "- -" };        /* 0x1bebbc を menu_t.driver の順に */
static const uint32_t RIDE[4] = { 0xffffffff, 0xff55ff55, 0xff5555ff, 0xffff5555 };                                                                                /* 0x1a3708 */
static float cell(float x, float y, int id, int dx, int dy, int w) { if(id >= 0) spr(id, x + (float)dx, y + (float)dy, WHITE); return x + (float)w; }
static void table(float y, int rows, int city) {                  /* 0x788a0、0x78980、0x791f0。橙 416x16、縞 416x16 */
    float x = 0x82 + 16;
    box(0x82, y, 416, 16, 0xffffa000);
    for(int i = 0; i < rows; i++) box(0x82, y + 16 * (float)(i + 1), 416, 16, i & 1 ? 0xff000000 : 0xff707070);
    if(city) { x = cell(x, y, O_C_LICENSE, X_C_LICENSE, Y_C_LICENSE, 64) + 32; x = cell(x, y, O_C_EARNED, X_C_EARNED, Y_C_EARNED, 112) + 16; }
    else { x = cell(x, y, O_C_RANKING, X_C_RANKING, Y_C_RANKING, 80) + 32; x = cell(x, y, O_C_RECORD, X_C_RECORD, Y_C_RECORD, 64) + 48; }
    x = cell(x, y, O_C_CABBIE, X_C_CABBIE, Y_C_CABBIE, 64) + 32; cell(x, y, O_C_DATE, X_C_DATE, Y_C_DATE, 64);
}
static void t9(float x, float y, int align, uint32_t c, const char *s) { text2(OF_9, x, y, align, 1, 1, -2, c, s); }
static void who(const SaveRec *r, float y) {
    char b[24]; int e = r->cabbie >= 12;
    t9(0x18e, y, UI_CENTER, e ? WHITE : RIDE[r->vehicle & 3], WHO[e ? 12 : r->cabbie]);
    if(e || r->date <= 0) strcpy(b, "- - - -/- -/- -"); else snprintf(b, sizeof b, "%d/%02d/%02d", (int)(r->date / 10000), (int)(r->date / 100 % 100), (int)(r->date % 100));
    t9(0x1ec, y, UI_CENTER, WHITE, b);
}
static void money(char *b, size_t n, int v) { int d = v / 100, c = v % 100; if(v <= 0) snprintf(b, n, "-. - -"); else if(d >= 1000) snprintf(b, n, "%d,%03d.%02d", d / 1000, d % 1000, c); else snprintf(b, n, "%d.%02d", d, c); }        /* 0x3f1c0 */
static void draw_city(int city, int rule) {     /* 0x791f0、0x792d0、0x78f40。10 位まで1画面 */
    static const char *const CLS[11] = { "MENTAL", "LOCO", "CRAZY", "AWESOME", "S", "A", "B", "C", "D", "E", "--" }; char b[24];
    table(150, SAVE_PLACES, 1);
    for(int i = 0; i < SAVE_PLACES; i++) {
        const SaveRec *r = &prog_data()->arcade[city][rule][i]; float y = 0xa6 + 16.0f * (float)i; int v = r->cabbie == SAVE_EMPTY ? 0 : (int)r->value;
        t9(0xaf, y, UI_CENTER, WHITE, CLS[game_rank(v)]); t9(0xe2, y, UI_CENTER, WHITE, "$"); money(b, sizeof b, v); t9(0x146, y, UI_RIGHT, WHITE, b); who(r, y);
    }
}
static void draw_stage(int st, float y) {       /* 0x78ac0 */
    char b[32], m[24]; int n = 0;
    table(y, SAVE_RANKS, 0);
    for(int i = 0; i < SAVE_RANKS * 2 && n < SAVE_RANKS; i++) {
        static const SaveRec none = { -1, 0, SAVE_EMPTY, 0 }; const SaveRec *r = i < SAVE_RANKS ? &prog_data()->crazy[st][i] : &none; float yy = y + 16.0f * (float)(n + 1);
        if(i < SAVE_RANKS && r->cabbie >= SAVE_EMPTY) continue;    /* 空と隠しコマンドの分は飛ばして詰める */
        int v = r->cabbie == SAVE_EMPTY ? -1 : (int)r->value;
        if(v < 0) strcpy(b, "- -"); else snprintf(b, sizeof b, "%d", prog_crazy_rank(st, i));
        t9(0xaf, yy, UI_CENTER, WHITE, b);
        if(st == 7) { if(v < 0) strcpy(b, "- - pts"); else snprintf(b, sizeof b, "%d pts", v); }
        else if(!save_lower_better(st)) { money(m, sizeof m, v); snprintf(b, sizeof b, "%s  m", m); }
        else if(v < 0) strcpy(b, "-'- -\" - -   ");
        else { int t = (int)prog_pack_time(v); if(t >= 10000) snprintf(b, sizeof b, "%d'%02d\"%02d   ", t / 10000, t / 100 % 100, t % 100); else snprintf(b, sizeof b, "%d\"%02d   ", t / 100, t % 100); }      /* 0x3f4b0 */
        t9(0x146, yy, UI_RIGHT, WHITE, b); who(r, yy); n++;
    }
}
static void draw_records(const options_t *o) {
    static const char *const L[5] = { "WC", "GO", "SA", "CX", "EXIT" }, *const R[5] = { "PLAY BY NORMAL RULES", "WORK FOR 3 MINUTES", "WORK FOR 5 MINUTES", "WORK FOR 10 MINUTES", "ANOTHER DAY" };
    static const char *const S[SAVE_STAGES] = { "JUMP", "HOME-RUN", "BALL", "TORNADO", "BALLOONS", "FOOTBALL", "UFOS", "RING", "POLES", "RAMPS", "LOGS", "PLATES", "HOPPER", "RISE", "FLOOR", "CANYON", "AIR", "BOWLING", "TURN", "INFINITY", "RUSH", "ZIGZAG", "ATTACK", "TOUR", "SPECIAL" };
    int c = o->cursor; char b[40];
    backdrop(O_W_RECORDS, X_W_RECORDS, Y_W_RECORDS);
    for(int i = 0; i < 5; i++) { float x = from_left(o, i, 95), y = 135 + 28.0f * (float)i; int n = i == 4 ? 10 : 8; if(c == i) bar(x - 4.0f * (float)n, y - 3, n, o->frame); text(OF_4, x, y, UI_CENTER, c == i ? WHITE : BLACK, L[i]); }
    if(c < 3) { text(OF_4, 150, 130, UI_LEFT, BLACK, R[o->rule]); arrows(o, 1, 130, 470, 130, o->rule > 0, o->rule < rule_count() - 1); draw_city(c, o->rule); }
    else if(c == 3) {
        for(int k = 0; k < 2 && o->stage + k < SAVE_STAGES; k++) {
            int s = o->stage + k; float y = k ? 260 : 130;
            if(!prog_stage_open(s)) continue;
            if(s == 24) strcpy(b, "S-S"); else snprintf(b, sizeof b, "%c-%c", s < 12 ? '1' : s < 22 ? '2' : '3', 'A' + (s < 12 ? s : s < 22 ? s - 12 : s - 22));
            text(OF_4, 150, y, UI_LEFT, BLACK, b); snprintf(b, sizeof b, "CRAZY %s", S[s]); text(OF_4, 200, y, UI_LEFT, BLACK, b); draw_stage(s, y + 20);
        }
        arrows(o, 1, 130, 470, 130, page_next(o->stage, -1) >= 0, page_next(o->stage, 1) >= 0);
    }
    help(c == 4 ? HELP_OK : HELP_PICK);
}

/* ---- SAVE & LOAD (独自。元は名前だけがあり、画面は見つからない) */
static void draw_save(const options_t *o) {
    static const char *const L[4] = { "MEMORY CARD", "SAVE", "LOAD", "EXIT" }; static const uint8_t W[4] = { 26, 11, 11, 10 }; const ProgSlot *q = prog_slot_info(o->slot); int any = o->cards != 0, lo = 0, hi = 0, busy = prog_busy(); char b[96]; const char *s;
    backdrop(O_W_SAVE, X_W_SAVE, Y_W_SAVE);
    for(int i = 0; i < 4; i++) row_right(o, i, 270, 135 + 28.0f * (float)i, W[i], L[i]);
    text(OF_4, 320, 135, UI_LEFT, BLACK, any ? prog_slot_name(o->slot) : "--");
    for(int i = 0; i < PROG_SLOTS; i++) if(o->cards >> i & 1) { lo |= i < o->slot; hi |= i > o->slot; }
    arrows(o, o->cursor == 0 && !o->ask, 296, 356, 135, lo, hi);
    s = !any ? "No memory card" : !q->known ? "Checking..." : q->st == SV_OK ? (q->same ? "This game is saved here" : "Another saved game") : q->st == SV_NONE ? (q->free_blocks < 8 ? "Not enough free blocks" : "No saved game") : q->st == SV_BROKEN ? "The save is damaged" : q->st == SV_NEWER ? "Save of a newer version" : "Unable to read";
    if(o->ask) {
        const char *t = o->ask == 1 ? "OVERWRITE THE SAVED GAME?" : "LOAD THE SAVED GAME?";
        if(!ja_text(t, 320, 256, UI_CENTER, WHITE, ja_put)) text(OF_4, 320, 258, UI_CENTER, BLACK, t);
        t = prog_dirty() ? "Changes that are not saved will be lost." : "Records and options are replaced.";
        if(o->ask == 2 && !ja_text(t, 320, 280, UI_CENTER, WHITE, ja_put)) text2(OF_4, 320, 282, UI_CENTER, .7f, .8f, 0, BLACK, t);
        for(int i = 0; i < 2; i++) { int on = o->yes == !i; float x = i ? 380 : 260; if(on) bar(x - 32, 305, 8, o->frame); if(!ja_text(i ? "NO" : "YES", x, 306, UI_CENTER, WHITE, ja_put)) text(OF_4, x, 308, UI_CENTER, on ? WHITE : BLACK, i ? "NO" : "YES"); }
    } else {
        int three = ja_on() && any && q->known && q->st != SV_IO; float y = 286;
        if(three) {                                 /* 日本語: 状態、空きブロック数 (pfont 47)、自動保存の3行 */
            if(!ja_text(s, 320, 256, UI_CENTER, WHITE, ja_put)) text2(OF_4, 320, 258, UI_CENTER, .8f, .9f, 0, BLACK, s);
            snprintf(b, sizeof b, "%d", q->free_blocks);
            if(ja_text("Free blocks", 340, 280, UI_RIGHT, WHITE, ja_put)) text2(OF_4, 352, 282, UI_LEFT, .8f, .9f, 0, BLACK, b);
            y = 306;
        } else if(ja_text(s, 320, 256, UI_CENTER, WHITE, ja_put)) ;
        else if(any && q->known && q->st != SV_IO) { snprintf(b, sizeof b, "%s   Free blocks %d", s, q->free_blocks); text2(OF_4, 320, 258, UI_CENTER, .8f, .9f, 0, BLACK, b); }
        else text2(OF_4, 320, 258, UI_CENTER, .8f, .9f, 0, BLACK, s);
        int on = prog_state() == PROG_OK && prog_card(prog_slot());
        if(on) snprintf(b, sizeof b, "AUTOSAVE: %s", prog_slot_name(prog_slot())); else strcpy(b, "AUTOSAVE: OFF");
        if(on && ja_text(b, 340, y - 2, UI_RIGHT, WHITE, ja_put)) text2(OF_4, 352, y, UI_LEFT, .8f, .9f, 0, BLACK, prog_slot_name(prog_slot()));
        else if(on || !ja_text(b, 320, y - 2, UI_CENTER, WHITE, ja_put)) text2(OF_4, 320, y, UI_CENTER, .8f, .9f, 0, BLACK, b);
#ifndef CT3_FINAL
        if(!prog_notice()) text2(OF_4, 320, 331, UI_CENTER, .6f, .7f, 0, BLACK, prog_diag_text());      /* 独自: 写真1枚で様子が分かるように (docs/OPTIONS.md) */
#endif
    }
    s = prog_notice();
    if(s) { for(int i = 0; i < 17; i++) spr(O_HELP_MID, 10.0f + 30.0f * (float)i, 346, WHITE); spr(O_HELP_END, 522, 345, WHITE); if(!ja_text(s, 110, 350, UI_LEFT, WHITE, ja_put)) text(OF_15, 110, 350, UI_LEFT, WHITE, s); }
    help(o->ask || o->cursor == 0 ? HELP_CHANGE : busy ? "Please wait." : HELP_OK);
}

int opt_draw(const options_t *o, pvr_dr_state_t *dr, int list) {
    if(!loaded) return 0;
    drp = dr; cur = list; sent = 0; zq = 100.0f; last[0] = last[1] = last[2] = 0;
    switch(o->screen) { case OPT_OPTIONS: draw_options(o); break; case OPT_SOUND: draw_sound(o); break; case OPT_CONTROL: draw_control(o); break; case OPT_RECORDS: draw_records(o); break; default: draw_save(o); break; }
    return sent;
}
void opt_notice_draw(void) {
    const char *s = prog_notice();
    if(!s || !ui_loaded(UI_SET_MENU) || ja_text(s, 320, 437, UI_CENTER, WHITE, ui_put)) return;      /* 案内の帯の下、画面の下から 5% の内側 */
    ui_text(15, 321, 437, UI_CENTER, 1, 0, BLACK, BLACK, s); ui_text(15, 320, 436, UI_CENTER, 1, 0, WHITE, WHITE, s);
}
