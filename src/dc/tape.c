/* tape.c - tape.h と docs/REPLAY2.md 8 を参照。番地は元の default.xbe */
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "tape.h"
#include "tape_data.h"
#include "crazyx_ref.h"

#define WHITE 0xffffffffu

/* ================= CRAZY LEVEL ================= */
static void clamp_level(level_t *l) { if(l->level > 99999.0f) l->level = 99999.0f; if(l->level < -99999.0f) l->level = -99999.0f; }
static float wave(int combo, int n, int from, int to) { int a = combo * 0x8000 / n + from; if(a > to) a = to; return (sinf((float)(a & 0xffff) * (6.2831853f / 65536.0f)) + 1.0f) * .5f; }
/* 0x5BC90、0x5BD20、0x5BDB0、0x5BE40、足すのは 0x5BAC0。続けるほど base から base + k へ増える。least = 最小 */
static void good(level_t *l, int type, float base, float k, int n, float least) {
    if(l->now - l->at > 90) l->combo = 0;
    if(l->kind == 3) l->combo = 0; else if(l->type != type) l->combo += 2;
    float v = base + wave(l->combo, n, 0xC000, 0x14000) * k;
    l->level += v > least ? v : least; clamp_level(l);
    l->combo++; l->at = l->now; l->type = type; l->kind = 2;
}
/* 0x5BEA0、0x5BF20、0x5BFA0、引くのは 0x5BB70。続けてぶつかる間はだんだん減らなくなる */
static void bad(level_t *l, int type, float base, float k, int n) {
    if(l->now - l->at > 90) l->combo = 0;
    if(l->kind != 3) l->combo = 0;
    if(l->combo <= 1) l->level += base;
    float v = wave(l->combo, n, 0x4000, 0xC000) * k;
    if(v < -.05f) l->level += v;
    clamp_level(l);
    l->combo++; l->at = l->now; l->type = type; l->kind = 3;
}
void level_start(level_t *l) { memset(l, 0, sizeof *l); l->type = 10; l->air = 40; l->air_n = l->drift_n = 1; l->drift = 20; }      /* 0x5BC30 */
void level_step(level_t *l, const GameIn *in, const float vel[3], const float ahead[3], unsigned hit, int aboard) {
    l->now++;
    /* 0x47900。GameOut のチップは客がいる時だけなので、ここで数え直す (game_ref.c の stunts と同じ条件) */
    unsigned a = (unsigned)(in->yaw - in->heading) & 0xffff, r = (unsigned)in->roll & 0xffff;
    int drift = (r < 0x800 || r > 0xf800) && a > 0x1800 && a < 0xe800 && in->velocity * in->velocity > 2.0f;
    if(in->wheels_air >= 4) {
        l->drift = 30; l->drift_n = 1;
        if(--l->air == 0) { if(!l->air_bad) { good(l, 5, 6, 6.0f * (float)(l->air_n + aboard), 8, 1); l->air = 20; l->air_n++; } }
        if(in->air_contact) l->air_bad = 1;
    } else {
        l->air = 40; l->air_n = 1; l->air_bad = 0;
        if(!drift) { l->drift = 20; l->drift_n = 1; }
        else if(--l->drift == 0) { good(l, 4, 3, (float)(l->drift_n + aboard), 8, 1); l->drift = 15; l->drift_n++; }
    }
    if(in->near_miss > 0) good(l, 3, 8, 8.0f * (float)(1 + (int)(in->near_miss * .2f) + aboard), 16, 1);       /* 0x7603B */
    /* 0x8D0A0: 1 つ前のステップの衝突と、その時の加速度 (速度の 10% ずつの平均 0x8CC30 の差) */
    float k = fabsf(ahead[0] * l->acc[0] + ahead[1] * l->acc[1] + ahead[2] * l->acc[2]); int hard = k > .75f ? 2 : k > .5f;
    if(l->hit & 0xfffffe) bad(l, 7, -6, -1.0f - (float)hard, 16);
    else if(l->hit & 0x80000000u) bad(l, 8, -9, -.1f - (float)hard, 16);
    else if(l->hit & 0x8000000) bad(l, 9, -3, 0, 8);
    else if(l->hit & 0x1f000000) good(l, 6, 1, 0, 16, .2f);
    l->hit = hit;
    for(int i = 0; i < 3; i++) { l->acc[i] = (vel[i] - l->avg[i]) * .1f; l->avg[i] += l->acc[i]; }
    /* 0x5BA50: 3 秒を超えて遅いまま (後退も) の間は減り続ける */
    if(in->speed >= 1.0f) l->slow = 0; else if(++l->slow > 180) { l->level += (in->speed - 1.0f) * .01f; clamp_level(l); }
}

/* ================= 見出しの値と段階 ================= */
void tape_pack(uint32_t user[4], int value, int end, int row) { user[2] = 1u << 31 | ((uint32_t)value & 0x7fffffff); user[3] = end < 0 ? 0 : (uint32_t)((end + 1) & 0xffffff) | (uint32_t)row << 24; }
void tape_place(uint32_t user[4], int start) { user[3] = (user[3] & 0x3ffffff) | (uint32_t)(start & 7) << 26; }
void tape_fail(uint32_t user[4], int tick, int why) { user[2] = 1u << 31 | ((uint32_t)tick & 0xffffff); user[3] = (uint32_t)((why & 7) + 1) << 24; }
int tape_failed(const uint32_t user[4], int stage, int *why) {
    if(stage < 0 || !(user[2] >> 31) || user[3] & 0xffffff || !(user[3] >> 24 & 15)) return -1;
    *why = (int)(user[3] >> 24 & 15) - 1; return (int)(user[2] & 0xffffff);
}
static int value_of(const uint32_t user[4]) { return (int)(user[2] << 1) >> 1; }
int tape_class(const uint32_t user[4], int stage) {
    int v = value_of(user), row = (int)(user[3] >> 24 & 3), i;
    if(!(user[2] >> 31) || !(user[3] & 0xffffff) || stage > 24) return -1;
    if(stage < 0) { for(i = 0; i < 9 && v < CITY_AT[row > 2 ? 2 : row][i]; i++) {} return i < 9 ? i : 8; }
    for(i = 0; i < 5; i++) if(STAGE_AT[stage][5] > 0 ? v >= STAGE_AT[stage][i] : v <= STAGE_AT[stage][i]) return i;
    return 5;
}

/* ================= 素材 (window.c と同じ形式) ================= */
static struct { uint32_t tcw, tsp; pvr_ptr_t mem; } tex[4];       /* 帯と字、言葉 (記録中は記号とカセット)、メニューの見出し 2 枚 */
static int word_w;
int  tape_loaded(void) { return tex[0].mem != NULL; }
void tape_free(void) { for(int i = 0; i < 2; i++) if(tex[i].mem) { pvr_mem_free(tex[i].mem); memset(&tex[i], 0, sizeof tex[i]); } }
static int pow2(uint32_t v) { return v >= 8 && v <= 1024 && !(v & (v - 1)); }
static int load(file_t f, uint32_t size, int from, int to) {
    uint32_t e[8] __attribute__((aligned(32))); void *b; int ok = 0;
    if(fs_seek(f, 32 + 32 * from, SEEK_SET) < 0 || fs_read(f, e, 32) != 32) return 0;
    if(!(e[0] >> 30 & 1) || !pow2(e[1]) || !pow2(e[2]) || (e[3] & 31) || e[3] > size || e[4] > size - e[3] || e[4] < 2048 + e[1] * e[2] / 4) return 0;
    if(!(b = memalign(32, (e[4] + 31) & ~31u))) return 0;
    if(fs_seek(f, (off_t)e[3], SEEK_SET) >= 0 && fs_read(f, b, e[4]) == (ssize_t)e[4] && (tex[to].mem = pvr_mem_malloc((e[4] + 31) & ~31u))) {
        pvr_txr_load(b, tex[to].mem, e[4]); ok = 1;
        tex[to].tcw = e[0] | (((uint32_t)(uintptr_t)tex[to].mem & 0x7fffff) >> 3); tex[to].tsp = (uint32_t)(__builtin_ctz(e[1]) - 3) << 3 | (uint32_t)(__builtin_ctz(e[2]) - 3);
        if(to == 1) word_w = (int)e[1];
    }
    free(b);
    return ok;
}
static file_t open_pak(const char *fn, uint32_t *size) {
    uint32_t h[8] __attribute__((aligned(32))); file_t f = fs_open(fn, O_RDONLY);
    if(f == FILEHND_INVALID) return f;
    if(fs_read(f, h, 32) == 32 && !memcmp(h, "CTUI", 4) && h[1] == 1 && h[2] == TAPE_PICTURES && h[4] == TAPE_DATA_ID && h[6] == fs_total(f)) { *size = h[6]; return f; }
    fs_close(f);
    return FILEHND_INVALID;
}
int tape_open(tape_t *t, const char *fn, int city, int stage, int kind, int number, const uint32_t user[4]) {
    uint32_t n; file_t f; int k, ok;
    tape_free(); memset(t, 0, sizeof *t); t->city = city; t->stage = stage; t->kind = kind; t->number = number; t->word_t = -1; memcpy(t->user, user, sizeof t->user);
    t->cls = tape_class(user, stage); k = t->cls < 0 ? -1 : t->cls + (stage < 0 ? 0 : 9);
    if((f = open_pak(fn, &n)) == FILEHND_INVALID) return 0;
    ok = load(f, n, 0, 0);
    if(ok && k >= 0 && load(f, n, 1 + k, 1) && k == TAPE_WIDE) word_w = TAPE_WIDTH;
    fs_close(f);
    return ok;
}
int tape_open_rec(tape_t *t, const char *fn, int city, int start, uint32_t date) {
    uint32_t n; file_t f; int ok;
    tape_free(); memset(t, 0, sizeof *t); t->city = city; t->stage = t->number = t->word_t = t->cls = -1; t->user[1] = date; tape_place(t->user, start);
    if((f = open_pak(fn, &n)) == FILEHND_INVALID) return 0;
    ok = load(f, n, 0, 0) && load(f, n, TAPE_REC, 1);
    fs_close(f);
    if(!ok) tape_free();
    return ok;
}
int tape_heads(const char *fn) {
    uint32_t n; file_t f;
    if(!fn) { for(int i = 2; i < 4; i++) if(tex[i].mem) { pvr_mem_free(tex[i].mem); memset(&tex[i], 0, sizeof tex[i]); } return 0; }
    if(tex[2].mem && tex[3].mem) return 1;
    tape_heads(NULL);
    if((f = open_pak(fn, &n)) == FILEHND_INVALID) return 0;
    for(int i = 0; i < 2; i++) load(f, n, TAPE_HEAD + i, 2 + i);
    fs_close(f);
    return tex[2].mem && tex[3].mem;
}
int tape_head(int k, tape_put_t put) {
    if(k < 0 || k > 1 || !tex[2 + k].mem) return 0;
    put(tex[2 + k].tcw, tex[2 + k].tsp, 80, 0, 512, 128, 0, 0, 512, 128, WHITE);
    return 1;
}

/* ================= 四角形。半透明リストだけ ================= */
static pvr_dr_state_t *drp;
static int sent, last;
static float zq;
static uint32_t fade(uint32_t c, int a) { return (uint32_t)a << 24 | (c >> 16 & 255) * (uint32_t)a / 255 << 16 | (c >> 8 & 255) * (uint32_t)a / 255 << 8 | (c & 255) * (uint32_t)a / 255; }      /* 絵が乗算済みなので色も掛ける */
static void quad(int k, const float x[4], const float y[4], float u, float v, float w, float h, uint32_t c0, uint32_t c1) {       /* 左上 右上 左下 右下。c0 = 上、c1 = 下 */
    uint32_t tsp = tex[k].tsp;
    zq += .5f;
    if(last != k) {
        uint32_t *q = (uint32_t *)pvr_dr_target(*drp);
        q[0] = 0x808C0000u | 2u << 24 | 8 | 2; q[1] = 6u << 29 | 1u << 25 | 1u << 23; q[2] = 2u << 22 | 1u << 13 | 3u << 15 | tsp | 3u << 6 | 1u << 29 | 5u << 26 | 1u << 20; q[3] = tex[k].tcw; q[4] = q[5] = q[6] = q[7] = 0;
        pvr_dr_commit(q); sent += 32; last = k;
    }
    float iu = 1.0f / (float)(8u << (tsp >> 3 & 7)), iv = 1.0f / (float)(8u << (tsp & 7));
    for(int i = 0; i < 4; i++) {
        pvr_vertex_t *o = pvr_dr_target(*drp);
        o->flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX; o->x = x[i]; o->y = y[i]; o->z = zq; o->u = (u + (i & 1 ? w : 0)) * iu; o->v = (v + (i & 2 ? h : 0)) * iv; o->argb = i & 2 ? c1 : c0; o->oargb = 0;
        pvr_dr_commit(o); sent += 32;
    }
}
static void box(const t_spr_t *s, float x, float y, float w, float h, float sx, float sy, float sw, float sh, uint32_t c0, uint32_t c1) {
    const float X[4] = { x, x + w, x, x + w }, Y[4] = { y, y, y + h, y + h };
    quad(0, X, Y, (float)s->x + sx, (float)s->y + sy, sw, sh, c0, c1);
}
static void spr(int id, float x, float y, float w, float h, uint32_t c0, uint32_t c1) { const t_spr_t *s = &TSPR[id]; box(s, x, y, w > 0 ? w : s->w, h > 0 ? h : s->h, 0, 0, s->w, s->h, c0, c1); }
static const t_glyph_t *glyph(const t_font_t *f, int c) { const char *q; return c > 32 && c <= 'Z' ? &f->g[c - 33] : c > ' ' && (q = strchr(TAPE_LOW, c)) ? &f->g['Z' - 32 + (q - TAPE_LOW)] : NULL; }
/* 0x4DDF0。at 0 = 左、1 = 中央、2 = 右 */
static void text(int font, float x, float y, int at, uint32_t c0, uint32_t c1, const char *s) {
    const t_font_t *f = &TFNT[font]; float w = 0;
    for(const char *q = s; *q; q++) { const t_glyph_t *g = glyph(f, *q); w += g ? g->adv : f->space; }
    x = floorf(x - w * .5f * (float)at);
    for(; *s; s++) {
        const t_glyph_t *g = glyph(f, *s);
        if(!g) { x += f->space; continue; }
        if(g->w) box(&TSPR[f->spr], x, y, g->w, f->h, g->x, g->y, g->w, f->h, c0, c1);
        x += g->adv;
    }
}

/* ================= 終わりの言葉 0x54CC0 ================= */
static int swing(int cls) { return cls < 2 ? 16 : 8; }            /* 0x54C9A */
unsigned tape_voice(const tape_t *t) {
    static const uint8_t say[2][9] = { { 0x70, 0x71, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c }, { 0x70, 0x71, 0x76, 0x77, 0x78, 0x79, 0x79, 0x79, 0x79 } };      /* 0x1CB8DC、0x1CB900 */
    return t->cls < 0 ? 0 : 0x1010000u | say[t->stage >= 0][t->cls];
}
unsigned tape_step(tape_t *t, int tick) {
    int end = (int)(t->user[3] & 0xffffff) - 1, was = t->word_t;
    t->t++; t->word_t = t->cls >= 0 && tick >= end ? tick - end : -1;
    return t->word_t >= swing(t->cls) - 1 && was >= 0 && was < swing(t->cls) - 1 ? tape_voice(t) : 0;
}
static void word(const tape_t *t) {
    int n = swing(t->cls) - t->word_t; float w = (float)word_w, X[4], Y[4];
    if(!tex[1].mem || t->word_t < 0 || t->word_t > 300) return;   /* 0x69814 */
    if(n < 0) n = 0;
    float s = t->cls < 2 ? (float)(16 - n) / 16.0f : t->cls < 4 ? 1.0f : (float)(8 - n) / 8.0f, a = t->cls < 2 ? (float)(n << 12 & 0xffff) * (6.2831853f / 65536.0f) : 0, c = cosf(a) * s, d = sinf(a) * s;
    int two = t->cls >= 2 && t->cls < 4 && n; uint32_t col = two ? fade(WHITE, 0x7f) : WHITE;
    for(int k = 0; k <= two; k++) {
        float off = two ? (k ? 64.0f : -64.0f) * (float)n : 0;
        for(int i = 0; i < 4; i++) { float x = i & 1 ? w * .5f : w * -.5f, y = i & 2 ? 32.0f : -32.0f; X[i] = 320 + off + x * c - y * d; Y[i] = 220 + x * d + y * c; }
        quad(1, X, Y, 0, 0, (float)(8u << (tex[1].tsp >> 3 & 7)), 64, col, col);
    }
}

/* ================= 帯 0x54690 とカメラの案内 0x541D0 ================= */
static void record_text(char *s, size_t n, int kind, int v) {     /* 0x69660 */
    if(kind == CXK_POINT) snprintf(s, n, "RECORD:  %d COMBO", v);
    else if(kind == CXK_METRE) snprintf(s, n, "RECORD:  %d.%02d m", v / 100, v % 100);
    else if(v < 10000) snprintf(s, n, "RECORD:  %d\"%02d", v / 100, v % 100);
    else snprintf(s, n, "RECORD:  %d'%02d\"%02d", v / 10000, v / 100 % 100, v % 100);
}
static void picture(float x, float y, float u, float w, float h, uint32_t c) { const float X[4] = { x, x + w, x, x + w }, Y[4] = { y, y, y + h, y + h }; quad(1, X, Y, u, 0, w, h, c, c); }      /* 記録中の 2 枚の絵 */
static void strip(const tape_t *t, int icon, int hold) {          /* icon = T_COUNT: 記録中 */
    static const char *const place[3] = { "WC", "GO", "SA" };
    const uint32_t g0 = 0xff707070, g1 = 0xffe0e0e0; char b[40]; uint32_t d = t->user[1], at = t->user[3] >> 26 & 7;
    spr(T_LEFT, 250, 40, 0, 0, WHITE, WHITE); box(&TSPR[T_MID], 266, 40, 296, 32, 2, 0, 4, 32, WHITE, WHITE); spr(T_RIGHT, 562, 40, 0, 0, WHITE, WHITE);      /* 横には一様な絵 */
    if(icon < T_COUNT) spr(icon, 266, 40, 0, 0, WHITE, WHITE);
    if(hold) spr(T_RUN, 282, 40, 0, 0, WHITE, WHITE);
    for(int i = 0; i < 3; i++) { static const int16_t x[3] = { 298, 362, 442 }; spr(T_SEP, x[i], 40, 0, 0, WHITE, WHITE); }
    if(t->number >= 0) snprintf(b, sizeof b, "%03d", t->number % 1000); else strcpy(b, "--");
    text(TF_9, 335, 49, 1, g0, g1, b);
    if(t->stage >= 0) { int s = t->stage; snprintf(b, sizeof b, s < 12 ? "CX/1-%c" : s < 22 ? "CX/2-%c" : s < 24 ? "CX/3-%c" : "CX/S-S", 'A' + (s < 12 ? s : s < 22 ? s - 12 : s - 22)); }
    else snprintf(b, sizeof b, "%s/%02d", place[t->city % 3 < 0 ? 0 : t->city % 3], at ? (int)at : 1);
    text(TF_9, 407, 49, 1, g0, g1, b);
    if(d) snprintf(b, sizeof b, "%04u/%02u/%02u", (unsigned)(d / 10000 % 10000), (unsigned)(d / 100 % 100), (unsigned)(d % 100)); else strcpy(b, "- - - -/- -/- -");
    text(TF_9, 511, 49, 1, g0, g1, b);
}
int tape_draw_rec(const tape_t *t, int time, int hold, pvr_dr_state_t *dr) {
    int r = (time + 59) % 60, a = time > 300 || r <= 30 ? 0 : (r - 30) * 255 / 29;      /* 0x54AAF */
    if(!tex[0].mem || !tex[1].mem) return 0;
    drp = dr; sent = 0; zq = 2100; last = -1;
    strip(t, time <= 0 ? T_STOP : T_COUNT, hold);
    if(time > 0) picture(266, 40, 64, 16, 32, WHITE);             /* 0x1CB88C */
    if(a) picture(288, 270, 0, 64, 64, fade(WHITE, a));           /* 0x1F28D8 */
    return sent;
}
int tape_draw(const tape_t *t, int hold, int over, int view, pvr_dr_state_t *dr) {
    static const struct { int16_t x, y, w; uint32_t c0, c1; int16_t lx, ly; char s[2]; } key[6] = {      /* 0x1CB7E8.. 最後の 2 つは元の Black (前) と White (後ろ)。ここでは R と L。字は元には無い */
        { 495, 185, 32, 0x40f040, 0x208020, 503, 191, "A" }, { 530, 150, 32, 0xf04040, 0x802020, 539, 158, "B" }, { 460, 150, 32, 0x4040f0, 0x202080, 468, 158, "X" }, { 495, 115, 32, 0xf0f040, 0x808020, 504, 124, "Y" },
        { 555, 180, 25, 0x000000, 0x202020, 562, 184, "R" }, { 525, 210, 25, 0xf0f0f0, 0x808080, 532, 214, "L" } };
    const uint32_t g0 = 0xff707070, g1 = 0xffe0e0e0, y0 = 0xfff0a000, y1 = 0xffffff00; char b[40];
    if(!tex[0].mem) return 0;
    drp = dr; sent = 0; zq = 2100; last = -1;
    strip(t, over ? T_STOP : T_PLAY, hold);
    if(t->user[2] >> 31 && !t->off) {
        int v = value_of(t->user);
        if(t->stage < 0) snprintf(b, sizeof b, v < 0 ? "CRAZY LEVEL: -%d" : "CRAZY LEVEL:  %d", v < 0 ? -v : v); else record_text(b, sizeof b, t->kind, v);
        if(t->stage < 0 || t->user[3] & 0xffffff) text(TF_5, 570, 80, 2, y0, y1, b);
    }
    if(t->word_t < 0 && !t->off) {                                /* 0x1CB918: 言葉が出るまで */
        int p = t->t % 18, a = p < 9 ? 10 - p : p - 8;            /* 0x1CB7E8: 1.0 と 0.1 の間を 0.1 ずつ */
        spr(T_CAMERA, 495, 150, 0, 0, WHITE, WHITE);
        for(int i = 0; i < 6; i++) { int al = i == view ? a * 255 / 10 : 0xc8; spr(T_RING, key[i].x, key[i].y, key[i].w, key[i].w, fade(key[i].c0, al), fade(key[i].c1, al)); }
        for(int i = 0; i < 6; i++) text(i < 4 ? TF_4 : TF_9, key[i].lx, key[i].ly, 0, g0, g1, key[i].s);
    }
    word(t);
    return sent;
}
