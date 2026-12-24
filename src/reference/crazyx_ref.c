/* クレイジーX 組A の進行。番地は default.xbe のもの。[確]=逆アセンブルどおり [仮]=仮の動作
   アーケード(game_ref.c)との違い: 時間は増えない、お金なし、残り時間が乗車時間、降ろした人数で成功、落下・場外で失敗 */
#include <math.h>
#include <string.h>
#include "crazyx_ref.h"
#include "crazyx_tab.h"
#define SND(o, i) do { if ((o)->nsound < G_MAXSND) (o)->sound[(o)->nsound++] = (i); } while (0)
static float hd2(const float *a, const float *b) { float x = a[0]-b[0], z = a[2]-b[2]; return x*x + z*z; }
static void cp3(float *a, const float *b) { a[0] = b[0]; a[1] = b[1]; a[2] = b[2]; }

const CxStage *cx_stage(int i) { return i >= 0 && i < CX_STAGES ? &xstage[i] : 0; }
int cx_by_stage(int st) { int i; for (i = 0; i < CX_STAGES; i++) if (xstage[i].stage == st) return i; return -1; }
int cx_record(int frames) { int v = (int)((float)frames * 1.6666666f); return v + v / 6000 * 4000; }        /* 695e0 */
int cx_init(CxGame *g, int i, const GameCfg *cfg) {
    const CxStage *s = cx_stage(i); if (!s) return -1;
    memset(g, 0, sizeof *g); g->s = s; if (cfg) g->cfg = *cfg; else game_cfg_default(&g->cfg);
    g->counter = 170; g->time = s->time; g->cust = -1;                               /* 57800 */
    g->air_cnt = 40; g->air_lv = g->drift_lv = 1; g->drift_cnt = 20;
    g->group = -1; g->left = g->leftSeen = s->rule == CXR_PINS ? 70 : 0; for (i = 0; i < 6; i++) g->sector[i] = -1;
    for (i = 0; i < CX_LANES; i++) g->gcount[i] = -1;
    return 0;
}

void cx_game(const CxGame *g, Game *v) {
    const CxStage *s = g->s; int i;
    v->d.cust[0] = v->d.cust[1] = &xcust[s->cust0]; v->d.dest = &xdest[s->dest0]; v->cfg.variant = 0;
    v->cust = g->cust; v->cstate = g->cstate; v->party = 1; v->cur = 0; v->alive[0] = 0; v->clock_mode = g->clock_mode; v->slow = v->fast = 0;
    v->cdest[0] = (int8_t)(g->cust >= 0 ? xcust[s->cust0 + g->cust].dest[0][0] : 0);
    for (i = 0; i < s->ncust && i < 8; i++) v->slot[i] = g->slot[i] & 15;
}

/* ================= 時計 574c0 57550 [確] ================= */
static void clocks(CxGame *g, GameOut *o) {
    if (g->end_snd > 0 && --g->end_snd == 0) SND(o, 0x30018);
    if (g->phase == 0) { if (g->counter == 80) SND(o, 0x1010090); if (g->counter == 1) SND(o, 0x1010091); if (--g->counter <= 0) { g->time--; g->phase = 1; g->clock_mode = 1; g->drive = 1; } return; }
    if (g->clock_mode == 1 && g->time > 0) g->time--;
    if (g->clock_mode == 1 && g->time < 600) {                                       /* 51fae */
        int p = g->time >= 360 ? 60 : g->time >= 180 ? 30 : 10; if (g->time == 599) SND(o, 0x1010066); if (g->time % p == p - 1) SND(o, 0x30004);
    }
}
/* チップの段階。お金にはならないが、コンボの数と表示は動く */
static void tip(CxGame *g, GameOut *o, int kind, int level) { if (g->combo < 99) g->combo++; if (level > 0) { o->tip_now = game_tip(g->combo, level); o->tip_combo = g->combo; o->tip_kind = kind; o->tip_level = level; SND(o, 0x40009); } }
static void stunts(CxGame *g, const GameIn *in, GameOut *o) {                        /* 47900 後半 */
    unsigned a = (unsigned)(in->yaw - in->heading) & 0xffff, r = (unsigned)in->roll & 0xffff; int carry = g->cust >= 0 && g->cstate == 2;
    if (in->wheels_air >= 4) {
        g->drift_cnt = 30; g->drift_lv = 1;
        if (--g->air_cnt == 0) { if (!g->air_bad) { if (carry) tip(g, o, 1, g->air_lv); g->air_cnt = 20; g->air_lv++; } }
        if (in->air_contact) g->air_bad = 1;
    } else {
        g->air_cnt = 40; g->air_lv = 1; g->air_bad = 0;
        if ((r < 0x800 || r > 0xf800) && a > 0x1800 && a < 0xe800 && in->velocity * in->velocity > 2.0f) { if (--g->drift_cnt == 0) { if (carry) tip(g, o, 2, g->drift_lv); g->drift_cnt = 15; g->drift_lv++; } }
        else g->drift_cnt = 20, g->drift_lv = 1;
    }
    if (in->crash) g->combo = 0;
    if (in->near_miss > 0 && carry) tip(g, o, 0, (int)(in->near_miss * 0.2f + 0.5f) + 1);
}

/* ================= 案内矢印 3d150 [確] ================= */
void cx_arrow_target(const CxGame *g, const float car[3], const GDest *t, float out[3]) {
    const CxStage *s = g->s; const float (*q)[3] = &xway[s->way0]; int i, k = 0; float best = 3.4e38f;
    if (!s->nway) { cp3(out, t->c); return; }                                        /* 線の無いステージは目的地を直接指す */
    for (i = 0; i < s->nway; i++) { float x = car[0]-q[i][0], y = car[1]-q[i][1], z = car[2]-q[i][2], d = x*x + y*y + z*z; y *= 1.5f; d += y*y; if (d < best) best = d, k = i; }   /* 3bf20 */
    k = t->idx < k ? k - 5 : k + 5; cp3(out, q[k < 0 ? 0 : k >= s->nway ? s->nway - 1 : k]);     /* 3dbe0: 5点先。目的地の近くでも線を指す */
}
static void arrow(CxGame *g, const GameIn *in, GameOut *o, const GDest *t, int inside, float dist) {   /* 式と色はアーケードと同じ */
    const float (*RGB)[3];
    float P[3], u = (dist - 200.0f) * 0.0025f, f; int a, k, i; int16_t df;
    if (in->arrow_key) g->straight ^= 1;                                             /* 3d156 */
    RGB = game_arrow_rgb[g->straight];
    if (g->straight) cp3(P, t->c); else if (g->gd) game_arrow_target(g->gd, in->pos, g->nline, g->nidx, (int)(t - g->gd->dest), P); else cx_arrow_target(g, in->pos, t, P);
    a = (int)(atan2f(P[0] - in->pos[0], P[2] - in->pos[2]) * 10430.378f); df = (int16_t)(a - g->arrow);
    g->arrow = (uint16_t)(g->arrow + (df > 0 ? (int)((float)df * 0.08f) : -(int)((float)-df * 0.08f)));
    o->arrow_mode = !inside ? GA_ARROW : in->other_layer ? GA_OTHER_LAYER : fabsf(in->pos[1] - t->c[1]) < 40.0f ? GA_STOP : GA_ARROW;
    o->arrow_yaw = g->arrow; if (u < 0) u = 0; k = (int)u;
    if (k >= 4) { cp3(o->arrow_rgb, RGB[4]); o->arrow_scale = 2.8f; }
    else { f = u - (float)k; for (i = 0; i < 3; i++) o->arrow_rgb[i] = RGB[k][i] + (RGB[k+1][i] - RGB[k][i]) * f;
        g->pulse += (float)(0x120 - (int)(dist - 1800.0f)) * 9.58738e-5f; if (g->pulse > 6.2831853f) g->pulse -= 6.2831853f; o->arrow_scale = 3.8f + sinf(g->pulse); }
    df = (int16_t)(in->yaw - g->arrow); i = df < 0 ? -df : df;
    if (g->clock_mode == 3) return;                                                  /* 59569: no sign, and its counter stands still, once the time is up or the stage is over */
    if (in->speed < 0 ? i < 0x3000 : i > 0x5000) {    /* 59576: forwards away from the arrow, or backwards with the front to it */ if (++g->wrong >= 250) { o->hint = 2; if ((g->wrong - 250) % 360 == 0) SND(o, 0x1010064); } } else g->wrong = 0;
}

/* ================= 客 5ab30, 59690 [確] ================= */
static float ring_s(const GCust *c) { float t = (c->D[0] - 2000.0f) * 5.88235307e-5f; return t < 0 ? 0 : t > 1 ? 1 : t; }
static void customers(CxGame *g, const GameIn *in, GameOut *o) {
    static const uint32_t COL[5] = {0xcfbf0000,0xcfb83808,0xcfbfbf00,0xcf68b808,0xd800b818};
    const GCust *C = &xcust[g->s->cust0]; int i, n = g->s->ncust, born = 0;      /* 出た最初のフレームは乗車を調べない (59b88) */
    for (i = 0; i < n; i++) switch (g->slot[i]) {                                    /* 5ab30。開始の合図の前でも動く */
    case 0: if ((i & 1) != (g->parity & 1) && hd2(C[i].pos, in->pos) < 490000.f) g->slot[i] = 1, born |= 1 << i; break;      /* 客の居るステージには地区の表が無く (0x2D93A)、元も距離だけ [確] */
    case 3: if (!g->boarding && g->phase != 2) { g->slot[i] = 4; g->boarding = 1; g->drive = 0; SND(o, 6); } else g->slot[i] = 1; break;
    case 6: g->boarding = 0; g->slot[i] = 7; break;
    }
    g->parity++;
    for (i = 0; i < n; i++) {
        const GCust *c = C + i; int st = g->slot[i]; float d, k = ring_s(c); if (st != 1 && st != 4) continue;
        d = hd2(c->pos, in->pos);
        if (st == 1 && born >> i & 1) d = sqrtf(d);
        else if (st == 1) {
            if (d > 562500.f) { g->slot[i] = 0; continue; }
            d = sqrtf(d); if (d < 100.0f - 48.0f * k && fabsf(in->speed) <= 0.15f && fabsf(in->pos[1] - c->pos[1]) < 40.0f && in->on_ground) g->slot[i] = 3;
        } else {                                                                     /* 57900: 乗車時間 = 残り時間 */
            d = sqrtf(d); g->slot[i] = 5; g->cust = i; g->cstate = 1; g->anim = g->cfg.board_frames; g->ride = g->time; g->carrying = 1; continue;
        }
        if (o->near_n < G_MAXNEAR) { GNear *q = &o->near_[o->near_n++];
            q->idx = i; q->type = c->type; q->state = g->slot[i]; cp3(q->pos, c->pos); q->dist = d; q->radius = 80.0f - 48.0f * k; q->people = 1; q->mood = (int)(k * 4.0f); q->color = COL[q->mood]; q->ring = d < 450.0f && !g->boarding; }
    }
}
static void riding(CxGame *g, const GameIn *in, GameOut *o) {
    static const int S[3] = {0x30009, 0x30008, 0x30007};
    const GCust *c = &xcust[g->s->cust0 + g->cust]; const GDest *t = &xdest[g->s->dest0 + c->dest[0][0]]; float d; int in_, k;
    if (g->cstate == 1) { g->near_snd = 0; if (g->cfg.ext_anim ? in->board_done : --g->anim <= 0) { g->cstate = 2; g->drive = 1; } return; }   /* 59ddf */
    if (g->cstate == 4) {
        if (g->anim > 0) g->anim--;
        if (g->cfg.ext_anim ? !in->alight_done || (g->anim > 0 && g->cfg.alight_frames - g->anim < 60) : g->anim > 0) return;
        g->drive = 1; g->clock_mode = 1; g->count++; g->slot[g->cust] = 6; g->cust = -1; g->cstate = 0; return;   /* 5a1d3: 降り終わって1人。失敗の後でも同じ */
    }
    d = sqrtf(hd2(t->c, in->pos)); in_ = game_inside(in->pos, &xvert[t->vfirst], t->nv);
    o->dest = t->id; o->dest_poly = &xvert[t->vfirst]; o->dest_verts = t->nv; cp3(o->dest_pos, t->c); o->dest_radius = t->r; o->dest_dist = d; o->inside = in_;
    arrow(g, in, o, t, in_, d);
    if (!g->near_snd && (in_ || d < 1200.f)) { g->near_snd = 1; SND(o, 0x3000a); }        /* 5885c */
    if (in_ && d < t->r && fabsf(in->speed) <= 0.15f && in->yaw_rate < 0x40 && in->yaw_rate > -0x40 && fabsf(in->pos[1] - t->c[1]) < 40.0f && g->phase != 2 && in->on_ground) {
        g->clock_mode = 2; g->drive = 0; g->carrying = 0; o->rating = g->time > 0 ? 2 : 0; g->combo = 0; g->wrong = 0; g->cstate = 4;   /* 59f54 */
        g->anim = g->cfg.alight_frames < 60 ? 60 : g->cfg.alight_frames; SND(o, 0x30017); g->end_snd = 31; k = g->cfg.driver; SND(o, k < 12 ? 5 : k == 12 ? 0x30000 : k == 13 ? 0x30005 : S[o->rating]);
    }
}

/* ================= ステージの判定 621b0 62820 62b30 63210 638e0 64020 64210 64390 [確] ================= */
static void fail(CxGame *g, int why) { g->clock_mode = 3; g->why = why; g->frames = 0; g->state = CX_FAIL; }   /* 69460 */
void cx_fell(CxGame *g) { if (g->state == CX_RUN && g->s->axis == 2 && g->count < g->s->need) { fail(g, g->s->why); g->falling = 1; } }   /* [独] 元 (2255c) はクレイジーXの戻し先の表が空なので、その場で 30 上げて速さ 0 にするだけ */
static void clear(CxGame *g) { g->time++; g->clock_mode = 3; g->frames = 0; g->state = CX_CLEAR; }               /* 69620 */

/* ---- 残りの14ステージ。[確] は CRAZYX2.md の番地を読み、元コードと並べて動かした物 */
static void leap(CxGame *g, const GameIn *in, const CxCar *c) {                      /* 616c0 1-A。跳んだ後は時間切れを見ない */
    int i, land = 0; for (i = 0; i < 4; i++) land |= c->attr[i] == 3 ? 3 : c->attr[i] == 0;
    if (in->pos[2] < -3100.f || land & 2) g->hold = 1;                               /* 2c287c: 跳び始めた印。属性3 = 着地する面 */
    if (g->hold) {
        float d = (in->pos[2] + 3000.f) * -.1f; if (d < 0) d = 0;
        g->value = (int)(d * 100.f);
        if (land || c->hit) { if (d >= 400.f) clear(g); else fail(g, 0); return; }
    }
    if (g->time <= 0) { fail(g, 1); g->drive = 0; }
}
static int ring(const float p[3], const float v[3]) {                                 /* 723b0 1-H。どちら向きでもよい */
    float a = p[2] + v[2] - 100.f, b = p[2] - 100.f, s, x, y; if (!((a >= 0 && b < 0) || (a <= 0 && b > 0))) return 0;     /* 0 と 0 の間は数えない */
    s = a != b ? a / (a - b) : 0; x = p[0] + v[0] * (1.f - s); y = p[1] + v[1] * (1.f - s) - 75.f; return x*x + y*y <= 2500.f;
}
static void belt(CxGame *g, const GameIn *in) {                                       /* 63370 2-C: 一番近い点の、道の横向きへ押す */
    int i, k = 0; float best = 3.4e38f, x, z, y, l, s = 0;
    for (i = 0; i < 819; i++) { const float *q = xbelt[i]; x = q[0]-in->pos[0]; y = q[1]-in->pos[1]; z = q[2]-in->pos[2]; l = x*x + y*y + z*z; if (l < best) best = l, k = i; }
    for (i = 0; i < 15; i++) if (k + 1 <= xpush[i].last) { s = xpush[i].speed; break; }
    x = xbelt[k+2][2] - xbelt[k][2]; z = xbelt[k][0] - xbelt[k+2][0]; l = x*x + z*z; l = l > 0 ? s * .25f / sqrtf(l) : 0;
    for (i = 0; i < 4; i++) g->on[i] = 2, g->push[i][0] = x * l, g->push[i][1] = z * l;
}
static int stopped(const GameIn *in) { return fabsf(in->speed) <= .15f && in->yaw_rate < 16 && in->yaw_rate > -16 && in->on_ground; }
static void cheer(CxGame *g, GameOut *o) { int k = g->cfg.driver; SND(o, k < 12 ? 5 : k == 12 ? 0x30000 : k == 13 ? 0x30005 : 0x30007); }
static void check(CxGame *g, const GameIn *in, GameOut *o) {                          /* 68040 3-A。矢印は出ない */
    const GDest *t = &xdest[g->s->dest0]; int i;
    for (i = 0; i < 6 && g->sector[i] >= 0; i++) {}
    if (i < 6 && game_inside(in->pos, &xvert[t[i+1].vfirst], t[i+1].nv)) { g->sector[i++] = g->elapsed; g->dens = -4; }
    if (i == 6) {                                                                    /* 6つ通ったら 0 番の枠で停車。高さは見ない */
        o->dest = 0; o->dest_poly = &xvert[t->vfirst]; o->dest_verts = t->nv; cp3(o->dest_pos, t->c); o->dest_radius = t->r; o->dest_dist = sqrtf(hd2(t->c, in->pos)); o->inside = game_inside(in->pos, &xvert[t->vfirst], t->nv);
        if (o->inside && stopped(in)) { clear(g); g->drive = 0; cheer(g, o); return; }
    }
    if (g->time <= 0) { fail(g, 1); g->drive = 0; }
    if (g->clock_mode == 1) g->elapsed++;
}
static void tour(CxGame *g, const GameIn *in, GameOut *o) {                           /* 66450 3-B、66860 S-S */
    const GameData *d = g->gd; const GDest *t; int i, n = g->s->goal, any = g->s->rule == CXR_FREE, in_; float dist;
    if (!d || d->h->ndest < n) return;
    if (any && g->hold != 2) { float best = 3.4e38f; int k = g->cur;                  /* 668fd: 残りの中で一番近い所。毎フレーム選び直す */
        for (i = 0; i < n; i++) if (!g->done[i]) { const float *c = d->dest[i].c; float x = c[0]-in->pos[0], y = c[1]-in->pos[1], z = c[2]-in->pos[2], l = x*x + y*y + z*z; if (l < best) best = l, k = i; }
        g->cur = k; }
    if (g->hold == 1) { if (++g->timer > 90) g->hold = 0, g->timer = 0; }
    else if (g->hold == 2) { g->timer++; if (g->cfg.ext_anim ? in->alight_done : g->timer >= g->cfg.alight_frames) g->hold = 1, g->timer = 0, g->drive = 1; }     /* 990d0: 運転手の動作の終わり。長さは [仮] */
    game_locate(d, in->pos, &g->nline, &g->nidx);
    t = d->dest + (any ? g->cur : xtour[g->cur]); dist = sqrtf(hd2(t->c, in->pos)); in_ = game_inside(in->pos, d->vert + t->vfirst, t->nv);
    o->dest = t->id; o->dest_poly = d->vert + t->vfirst; o->dest_verts = t->nv; cp3(o->dest_pos, t->c); o->dest_radius = t->r; o->dest_dist = dist; o->inside = in_;
    arrow(g, in, o, t, in_, dist);
    if (in_ && !(any && g->done[g->cur]) && stopped(in) && fabsf(in->pos[1] - t->c[1]) < 40.f) {
        cheer(g, o); if (any) g->done[g->cur] = 1; else g->cur++;
        g->timer = 0; g->drive = 0; if (++g->value >= n) { g->cur = any ? g->cur : n - 1; clear(g); return; }
        g->hold = 2; g->dens = -1;
    }
    if (g->time <= 0) { fail(g, 1); g->drive = 0; }                                  /* 失敗したフレームも数える */
    if (g->clock_mode == 1) g->elapsed++;
}
void cx_pin(CxGame *g, int i) { if (g->s->rule == CXR_PINS && i >= 0 && i < 70 && !g->pin[i]) { g->pin[i] = 1; g->left--; } }     /* 80d40 */
static int fallen(const CxGame *g, int k) { int i, n = 0; for (i = 10*k; i < 10*k + 10 && i < 70; i++) n += g->pin[i] != 0; return n; }
static void pins(CxGame *g, GameOut *o) {                                             /* 63a40 2-F: 10本ずつ7列。最後の1本から30フレーム後に本数が決まり、150フレームまで出す */
    int i, k; g->strike = 0;
    for (i = 69; i >= 0 && g->pin[i] != 1; i--) {}
    if (i >= 0) {
        k = i / 10;
        if (g->group >= 0 && g->group != k) { g->gcount[g->group] = fallen(g, g->group); k = g->group < CX_LANES - 1 ? g->group + 1 : g->group; }      /* 63a97: 数える輪が esi を使うので、倒れた列ではなく前の列+1 になる */
        g->group = k; g->gtimer = 150;
    }
    for (i = 0; i < 70; i++) if (g->pin[i]) g->pin[i] = 2;                            /* 80e02 */
    if ((k = g->group) < 0) return;
    if (--g->gtimer <= 0) { g->group = -1; return; }
    if (g->gcount[k] < 0) { if (g->gtimer <= 120) g->gcount[k] = fallen(g, k); return; }
    if (!g->shown[k]) { int all = g->gcount[k] == 10, r = g->elapsed & 3; g->shown[k] = 1; g->strike = all ? 2 : 1;
        SND(o, all ? 0x3000004 : 0x3000003); SND(o, (all ? 0x101009bu : 0x101009eu) + (unsigned)(r > 2 ? 2 : r)); }        /* 声の選び方 0,1,2,2。元は乱数 [仮] */
}
static void judge(CxGame *g, const GameIn *in, const CxCar *c, GameOut *o) {
    const CxStage *s = g->s; CxObjs *b = g->ob;
    g->floor = g->state == CX_RUN && (s->rule == CXR_OBJ_FARE || s->rule == CXR_BELT) ? 2 : 0;      /* 21cc0c: 67f80 633a9。走行中だけ書く */
    if (s->rule == CXR_PINS && g->state != CX_READY) pins(g, o);
    switch (g->state) {
    case CX_READY: g->state = CX_RUN; g->elapsed = 0; g->hold = s->rule == CXR_TOUR || s->rule == CXR_FREE; if (b) cxo_begin(b); break;
    case CX_RUN:
        switch (s->rule) {                                                           /* 組A と違う判定のステージ */
        case CXR_LEAP: if (c) leap(g, in, c); return;
        case CXR_RING: if (c && ring(c->pos, c->vel)) { g->value++; SND(o, 0x3000005); }     /* 62430。時間切れの時に数える */
            if (g->time <= 0) { if (g->value >= s->goal) { g->time--; clear(g); } else fail(g, 1); g->drive = 0; } return;
        case CXR_CHECK: check(g, in, o); return;
        case CXR_TOUR: case CXR_FREE: tour(g, in, o); return;
        case CXR_BAT:                                                                /* 68460。成功も失敗(5 6 7)も球の結果 */
            if (b && g->clock_mode == 1 && !b->left) cxo_launch(b);
            if (b && b->left == 3) clear(g); else if (b && b->left == -1) { fail(g, b->why); g->drive = 0; } else if (g->time <= 0) { fail(g, 1); g->drive = 0; }
            return;
        case CXR_OBJ: case CXR_PINS:                                                 /* 68f60 68860 68be0 63e05: 全部壊したら成功。車は止めない */
            if (s->rule == CXR_PINS ? g->leftSeen <= 0 : b && b->left <= 0) clear(g);
            else if (g->time <= 0) { fail(g, 1); g->drive = 0; } else if (g->clock_mode == 1) g->elapsed++;
            return;
        case CXR_LOGS: if (b && --b->spawn < 0) { static const int16_t T[10] = {270,320,50,320,320,100,300,280,350,280}; cxo_log(b, -16000.f, b->spawn_i & 3); b->spawn_i = (b->spawn_i + 1) % 10; b->spawn = T[b->spawn_i]; } break;      /* 69230 */
        case CXR_BELT: belt(g, in); break;
        }
        if (g->count >= s->need) { clear(g); g->drive = 0; }                         /* 69620 */
        else if (s->axis == 1 ? in->pos[0] < -s->limit || in->pos[0] > s->limit : s->axis == 2 && in->pos[1] < s->limit) { fail(g, s->why); g->falling = s->axis == 2; }   /* 車は止めない */
        else if (g->time <= 0) { fail(g, 1); g->drive = 0; }
        else if (g->clock_mode == 1) g->elapsed++;
        break;
    case CX_FAIL: {                                                                  /* 69480: 声は20フレーム後 */
        static const uint32_t V[8] = {0x1010094, 0x1010095, 0x1010096, 0x1010097, 0x1010045, 0x1010048, 0x1010049, 0x101004a};
        if (g->frames == 0x14 && g->why < 8) SND(o, V[g->why]);
        if (g->frames >= 0xb4) { g->clock_mode = 3; if (g->frames == 0xb4) SND(o, 0x1010098); }
        g->frames++; break; }
    default: g->frames++;
    }
}
static void step(CxGame *g, const GameIn *in, const CxCar *c, GameOut *o, CxOut *x) {
    int k; memset(o, 0, sizeof *o); o->rating = -1; o->dest = -1; o->cust_type = -1; g->dens = g->strike = 0;
    clocks(g, o);
    if (g->phase == 1) stunts(g, in, o);
    customers(g, in, o); if (g->cust >= 0) riding(g, in, o);
    judge(g, in, c, o); g->leftSeen = g->left;      /* 63eb4: 残りは判定の後に数え直すので、成功は1フレーム後 */
    if (g->phase == 0) g->drive = 0;                                /* 69f10 */
    o->phase = g->state >= CX_FAIL ? GP_OVER : g->phase == 0 ? GP_COUNTDOWN : g->cust < 0 ? GP_CRUISE : g->cstate == 1 ? GP_BOARDING : g->cstate == 2 ? GP_CARRY : GP_ALIGHT;
    o->can_drive = g->drive; o->aboard = g->cust >= 0 && g->cstate < 4; o->cust = g->cust; if (g->cust >= 0) o->cust_type = xcust[g->s->cust0 + g->cust].type;
    o->time = g->time; o->ride = g->ride; o->countdown = g->phase == 0 ? g->counter : 0; o->combo = g->combo; o->rank = 10; o->served = o->fares = g->count;
    if (g->ob && c) {                                                                /* 246f0: ステージの後で物 (884c0) */
        CxObjs *b = g->ob; cxo_step(b, c, g->clock_mode, g->state == CX_RUN); for (k = 0; k < b->nsound; k++) SND(o, b->sound[k]);
        b->nsound = b->nfx = 0; if (g->s->rule == CXR_BAT) g->value = b->value; else if (g->s->rule == CXR_OBJ) g->left = b->left;
        if (g->s->rule == CXR_OBJ_FARE) { memcpy(g->on, b->on, sizeof g->on); memcpy(g->push, b->push, sizeof g->push); }
    }
    if (x) {
        const CxStage *s = g->s; int num = s->kind != CXK_TIME, n;
        x->state = g->state; x->why = g->why; x->need = s->need; x->left = s->need > g->count ? s->need - g->count : 0; x->elapsed = g->elapsed;
        x->record = g->state != CX_CLEAR ? 0 : num ? g->value : cx_record(g->elapsed); x->frames = g->frames; x->retry = g->state == CX_FAIL && g->frames > 0xb4; x->falling = g->falling;
        x->kind = s->kind; x->value = g->value; x->goal = num ? s->goal : 0; x->hold = g->hold; x->dens = g->dens; x->strike = g->strike; x->slow = g->ob ? g->ob->slow : 0;
        if ((n = s->rule == CXR_OBJ ? s->stage == 2 ? 10 : s->stage == 4 ? 15 : 9 : s->rule == CXR_PINS ? 70 : 0)) x->value = x->left = g->left, x->need = x->goal = n;
        if (s->rule == CXR_TOUR || s->rule == CXR_FREE) x->need = x->goal = s->goal, x->value = x->left = s->goal - g->value;
        for (k = 0; k < 6; k++) x->sector[k] = g->sector[k], x->sector_goal[k] = xsector[k];
        x->floor = g->floor; memcpy(x->on, g->on, sizeof x->on); memcpy(x->push, g->push, sizeof x->push);
        x->clock = g->state != CX_RUN ? 0 : g->clock_mode == 1 ? 1 : 2;
        x->group = s->rule == CXR_PINS && g->group >= 0 && g->shown[g->group] ? g->group : -1; x->down = 0; if (x->group >= 0) for (k = 0; k < 10 && 10*x->group + k < 70; k++) x->down |= (g->pin[10*x->group + k] != 0) << k;
    }
}
void cx_step(CxGame *g, const GameIn *in, GameOut *o, CxOut *x) { step(g, in, 0, o, x); }
void cx_step2(CxGame *g, const GameIn *in, const CxCar *car, GameOut *o, CxOut *x) { step(g, in, car, o, x); }
void cx_bind(CxGame *g, CxObjs *ob, const CxWorld *w, const GameData *gd, uint32_t seed) {
    int r = g->s->rule; if (ob) cxo_init(ob, g->s->stage, w, seed);
    g->ob = r == CXR_BAT || r == CXR_OBJ || r == CXR_RING || r == CXR_LOGS || r == CXR_OBJ_FARE ? ob : 0; g->gd = r == CXR_TOUR || r == CXR_FREE ? gd : 0;
}
