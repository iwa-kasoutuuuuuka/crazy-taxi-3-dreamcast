/* アーケードルールの進行。番地は default.xbe のもの。
   [確]=逆アセンブルどおり  [推]=推定  [仮]=元の規則が不明か他担当の処理のための仮の動作 */
#include <math.h>
#include <string.h>
#include "game_ref.h"
#define SND(o, i) do { if ((o)->nsound < G_MAXSND) (o)->sound[(o)->nsound++] = (i); } while (0)
typedef const float (*V3)[3];
/* 端の点が重なる同点の勝敗は x87 の倍精度の値と単精度で保存した最小値の比較で決まるため、そこだけ double を使う(運賃と矢印の隣の線選び) */
static double dd2(const float *a, const float *b) { double x = (double)a[0]-b[0], y = (double)a[1]-b[1], z = (double)a[2]-b[2]; return x*x + y*y + z*z; }
static float d2(const float *a, const float *b) { float x = a[0]-b[0], y = a[1]-b[1], z = a[2]-b[2]; return x*x + y*y + z*z; }
static float hd2(const float *a, const float *b) { float x = a[0]-b[0], z = a[2]-b[2]; return x*x + z*z; }
static void cp3(float *a, const float *b) { a[0] = b[0]; a[1] = b[1]; a[2] = b[2]; }

/* ================= 料金表 [確] ================= */
static const int16_t CAP[10]  = {1800,1620,1380,1380,1200,1200,1020,1020,900,840};   /* 1953e4 */
static const int16_t SLOW[10] = {300,300,300,300,300,300,300,300,300,300};           /* 195414 */
static const int16_t FAST[10] = {1500,1200,900,900,840,780,660,660,600,540};         /* 195444 */
static const float DECAY[14] = {1,1,1,.98f,.95f,.95f,.93f,.93f,.9f,.9f, .86f,.84f,.82f,.8f}; /* 195474: 経過分ごと、10/20/30/60分から */
static const int16_t BASE[9] = {210,180,90,0,-90,-180,-270,-360,-450};                              /* 1954ac */
static const int16_t START[9] = {4200,3900,3600,3300,3000,2700,2400,2100,1800};           /* 1953c4 */
static const int32_t RANK[10] = {10000000,5000000,2000000,1000000,500000,400000,300000,200000,100000,1}; /* 7c950 */

int game_fare_time(float D, int diff, int elapsed) {                                 /* 57900 前半。切り捨てを合わせるため double */
    int m = elapsed / 3600; double t = ((double)D * 0.11f + (double)(BASE[diff] + 240)) * DECAY[m < 10 ? m : m < 20 ? 10 : m < 30 ? 11 : m < 60 ? 12 : 13];
    return t < 300.0 ? 300 : (int)t;
}
int game_fare_cents(float D) {                                                       /* (int)(D*2.5)。元は倍精度なので端数を分けて誤差なしにする */
    int i = (int)D; float f = D - (float)i; return 2*i + i/2 + (int)((float)(i & 1) * 0.5f + f * 2.5f);
}
void game_limits(int n, int *cap, int *slow, int *fast) { if (n < 10) { *cap = CAP[n]; *slow = SLOW[n]; *fast = FAST[n]; } else { *cap = 840; *slow = 300; *fast = 540; } }
int game_rating(int left, int slow, int fast) { return left <= slow ? 0 : left < fast ? 1 : 2; }   /* 57ac0 */
int game_tip(int combo, int level) { return combo * (level > 4 ? 4 : level) * 25; }  /* 553c0: 1人分 */
int game_rank(int total) { int i = 0; while (i < 10 && total < RANK[i]) i++; return i; }

/* ================= 図形と経路網 [確] ================= */
int game_inside(const float p[3], const float (*v)[3], int n) {                      /* 58580 / 29a50: XZ平面の内外 */
    int i, j, c = 0;
    for (i = 0, j = n - 1; i < n; j = i++)
        if ((v[i][2] > p[2]) != (v[j][2] > p[2]) && p[0] < (v[j][0]-v[i][0]) * (p[2]-v[i][2]) / (v[j][2]-v[i][2]) + v[i][0]) c = !c;
    return c;
}
static const GLine *boxOf;                                                           /* lineBox() の箱が出来ている線 */
int game_data(GameData *d, const void *gam) {
    const char *b = gam; const GamHeader *h = gam; int k;
    if (memcmp(h->magic, "GAM1", 4) || h->ncust[0] > G_MAXCUST || h->ncust[1] > G_MAXCUST) return -1;
    boxOf = NULL; d->h = h; d->dest = (const GDest *)(b + h->o_dest); d->vert = (V3)(b + h->o_vert); d->line = (const GLine *)(b + h->o_line); d->point = (V3)(b + h->o_point);
    for (k = 0; k < 2; k++) d->cust[k] = (const GCust *)(b + h->o_cust[k]);
    d->ring = (const GRing *)(b + h->o_ring); d->way = (V3)(b + h->o_way); return 0;
}
static int has(const int16_t *l, int i) { return l[0] == i || l[1] == i || l[2] == i; }
#define PT(l, k) (d->point[(l)->first + (k)])
#define LAST(l) PT(l, (l)->n - 1)

float game_nearest(const GameData *d, const float p[3], int *line, int *idx) {       /* 3bb90 */
    float best = 3.4e38f; int i, k; *line = -1; *idx = 0;
    for (i = 0; i < d->h->nline; i++) { const GLine *l = d->line + i; V3 q = &d->point[l->first];
        for (k = 0; k < l->n; k++) { float t = d2(p, q[k]); if (t < best) { best = t; *line = i; *idx = k; } } }
    return sqrtf(best);
}
/* 車のいる線。前回の線 *line を先に調べ、上下に重なる場所では線ごとに高さの条件が変わる (3bf20) */
/* 線を囲む箱(x, z)。箱までの距離だけでもう遠い線は、点を見ない */
#define BOXES 128
static const float (*lineBox(const GameData *d))[4] {
    static float box[BOXES][4]; int i, k, n = d->h->nline;
    if (n > BOXES) return NULL;
    if (boxOf != d->line) for (boxOf = d->line, i = 0; i < n; i++) {
        V3 q = &d->point[d->line[i].first]; float *b = box[i]; b[0] = b[2] = 3e18f; b[1] = b[3] = -3e18f;
        for (k = 0; k < d->line[i].n; k++) { if (q[k][0] < b[0]) b[0] = q[k][0]; if (q[k][0] > b[1]) b[1] = q[k][0]; if (q[k][2] < b[2]) b[2] = q[k][2]; if (q[k][2] > b[3]) b[3] = q[k][2]; }
    }
    return (const float (*)[4])box;
}
static float beyond(float v, const float *b) { return v < b[0] ? b[0] - v : v > b[1] ? v - b[1] : 0; }
float game_locate(const GameData *d, const float p[3], int *line, int *idx) {
    const float (*box)[4] = lineBox(d);
    int city = d->h->city, cur = *line, mode = 0, i, k, pass; float v = 0, lim, best = 3.4e38f;
    if (city == 0) { if (cur == 0x15) mode = 1, v = 1.5f; }
    else if (city == 1) switch (cur) { case 13: case 26: case 48: mode = 2, v = 25; break; case 14: case 15: case 52: mode = 3, v = 10; break; case 27: case 54: mode = 1, v = 3.5f; break; case 58: mode = 4, v = 10; break; }
    else { if (cur == 0x2a) mode = 2, v = 25; else if (cur == 0x2b) mode = 3, v = 10; }
    lim = mode == 2 ? p[1] - v : p[1] + v; *line = -1; *idx = 0;
    for (pass = cur >= 0 ? -1 : 0; pass < d->h->nline; pass++) {
        const GLine *l; V3 q; i = pass < 0 ? cur : pass; if (pass >= 0 && i == cur) continue;
        if (box) { float x = beyond(p[0], box[i]), z = beyond(p[2], box[i] + 2); if (x*x >= best || z*z >= best) continue; }
        l = d->line + i; q = &d->point[l->first];
        for (k = 0; k < l->n; k++) {
            float t = p[0] - q[k][0];
            if (t*t >= best) continue;                                               /* x だけでもう遠い */
            if (pass < 0 ? mode == 4 && !(q[k][1] < lim) : mode >= 3 ? !(q[k][1] < lim) : mode == 2 && !(q[k][1] > lim)) continue;
            t = d2(p, q[k]); if (mode == 1) { float y = (q[k][1] - p[1]) * v; t += y*y; }
            if (t < best) { best = t; *line = i; *idx = k; }
        }
    }
    return sqrtf(best);
}
static float gate(const GameData *d, const GLine *l, int a, const float *g, float S) {
    float e0 = sqrtf(d2(PT(l, 0), g)), e1 = sqrtf(d2(LAST(l), g));
    return e0 < e1 ? e0 + (float)a * S : e1 + (float)(l->n - a - 1) * S;
}
float game_route(const GameData *d, const float A[3], const float B[3]) {            /* 3e5b0: 運賃の距離 */
    int i, j, a, b, k, s, u, w, head, tail, cnt = 0; float S = d->h->step, base = game_nearest(d, A, &i, &a) + game_nearest(d, B, &j, &b), best = 1e38f; const GLine *p = d->line + i, *q = d->line + j;
    if (i == j) return (float)(a > b ? a - b : b - a) * S + base;
    head = has(p->next, j); tail = has(p->prev, j);
    if (head || tail) {
        int t = head && (!tail || a >= (p->n - 1) / 2) ? p->n - a - 1 : a;
        for (k = 0; k < 3; k++) { if (q->next[k] == i) return base + (float)(t + q->n - b - 1) * S; if (q->prev[k] == i) return base + (float)(t + b) * S; }
        return base + (float)t * S;
    }
    if (d->h->city == 0) {                                                           /* ACは14区間の環。区間の間は長さの表を使う */
        int r1 = p->zone, r2 = q->zone, z = r1 > r2 ? r1 - r2 : r2 - r1;
        if (z % 13 > 1) {
            int fw = 0, bw = 0, e; const GRing *R = d->ring;
            for (k = (r1 + 1) % 14; k != r2; k = (k + 1) % 14) fw += R->len[k];
            for (k = (r1 + 13) % 14; k != r2; k = (k + 13) % 14) bw += R->len[k];
            e = fw < bw; return base + (float)(e ? fw : bw) * S + gate(d, p, a, R->g0[r1][e], S) + gate(d, q, b, R->g0[r2][!e], S);
        }
    }
    for (k = 0; k < 3; k++) for (s = 0; s < 2; s++) {                                /* 隣の線の端から目的地の線の端まで飛ぶ。同点は next[k], prev[k] の順で見る */
        int nb = s ? p->prev[k] : p->next[k], c; const GLine *m; if (nb < 0) continue;
        m = d->line + nb; c = m->n + (s ? a : p->n - a - 1);
        for (u = 0; u < 2; u++) for (w = 0; w < 2; w++) {
            double t = dd2(u ? LAST(m) : PT(m, 0), w ? LAST(q) : PT(q, 0));
            if (t < best) { best = (float)t; cnt = c + (w ? q->n - b - 1 : b); }
        }
    }
    return base + sqrtf(best) * d->h->gap + (float)cnt * S;
}

/* ================= 案内矢印 [確] 3d150 ================= */
/* 戻り値1=道なり、0=目的地を直接指す。P は途中の目標 */
static int arrow_way(const GameData *d, const float *car, int line, const GDest *t, float *P, int *L) {
    int id = t->id, city = d->h->city, near_end = 0, same = t->line == line, w = -1; float D = hd2(t->c, car) + t->c[1] * t->c[1]; /* 元の式。高さは差でなく目的地の高さそのもの (3d1cb) */ const GLine *q = d->line + t->line; const GRing *R = d->ring; const float *c;
    *L = 5;
    if (city == 0) {
        int go = (D < 2560000.f && (same || id == 1)) || (D < 3240000.f && ((id == 3 && line == 3) || (id == 2 && line == 7)));
        if ((line == 1 || line == 7 || line == 8) && (id == 1 || id == 2)) *L = 3;
        if (D < 9000000.f && id == 0x13 && line == 0x15) return 0;
        if (go || D < 810000.f || line < 0 || ((line == 0x10 || line == 0x11) && id >= 9 && id <= 11)) if (line != 0x15 || id != 0x14) return 0;
        if (line < 0) return 0;
        cp3(P, t->idx > (q->n - 1) / 2 ? LAST(q) : PT(q, 0));
        { int a = d->line[line].zone, b = q->zone, z = a > b ? a - b : b - a;
          if (z % 13 > 1) {
              int fw = 0, bw = 0, k, n = (a + 1) % 14, m = (a + 13) % 14;
              for (k = n; k != b; k = (k + 1) % 14) fw += R->len[k];
              for (k = m; k != b; k = (k + 13) % 14) bw += R->len[k];
              cp3(P, fw <= bw ? R->g1[n][1] : R->g1[m][0]);
          } else if (a == 1) { if (id >= 6 && id <= 8) cp3(P, R->g1[2][1]); else if (id == 0x22) cp3(P, R->g1[0][0]); }
          else if (a == 7) { if (id >= 15 && id <= 19) cp3(P, R->g1[6][0]); }
          else if (a == 9) { if (id == 0x1f) cp3(P, R->g1[10][1]); }
          else if (a == 11) { if (id == 0x1d || id == 0x1e) cp3(P, R->g1[10][0]); }
        }
        return 1;
    }
    if (city == 1) {
        if (line == 0x3a) *L = 3; else if (id == 0x1f) { if (line == 0x25) *L = 6; else if (line == 0x24) *L = 3; }
        if ((D < 2250000.f && same) || (D < 4410000.f && id == 0x22 && (line == 0x34 || line == 0x35 || line == 0x38 || line == 0x39)) || (D < 810000.f && id != 0x11 && id != 0xf) || D < 490000.f || line < 0) return 0;
        near_end = id == 8 || id == 14 || id == 15 || id == 17 || id == 19 || (id >= 0x16 && id <= 0x18);
        if ((line >= 0 && line < 6) || line == 9 || line == 10) { if (id > 5) w = 9; }
        else if ((line >= 0x2b && line < 0x32) || line == 0x37 || line == 0x38) { if (id >= 0x16 && id <= 0x1d) w = line == 0x37 ? 11 : 10; else if (id <= 13 || id == 0x27) w = 12; }
        else if (id == 0x26) { if (line == 6 || line == 7 || (line >= 16 && line <= 19) || line == 0x16 || line == 0x17 || line == 0x1b) w = 13; }
        else if (id == 0x22) { if ((line >= 0x27 && line <= 0x2a) || line == 0x33 || line == 0x34) w = 14; }
    } else {
        if ((D < 4000000.f && (id == 8 || id == 9 || id == 0x14)) || (D < 1690000.f && (same || id == 0x17)) || (D < 810000.f && id != 0x18 && id != 0x10 && id != 0xf) || (D < 490000.f && id == 0x18) || D < 160000.f || line < 0) return 0;
        near_end = id <= 1 || (id >= 10 && id <= 12) || id == 0x12 || id == 0x13;
    }
    c = near_end ? (d2(PT(q, 0), car) > d2(LAST(q), car) ? LAST(q) : PT(q, 0)) : t->idx > (q->n - 1) / 2 ? LAST(q) : PT(q, 0);
    if (city == 2) {
        int common = 0;
        if (id >= 0x14 && id <= 0x18) {
            if (car[0] < 1300.f && line >= 0x20) w = 0;
            else if (id >= 0x16) { if (line >= 0x16 && line <= 0x1f) { if (id == 0x17 && (line == 0x16 || line == 0x1a)) w = 3; } else w = 1; }
        } else if (id > 0x18) { if (car[0] > 1000.f && car[2] > -3000.f) w = 2; else common = 1; }
        else if (line >= 0x17 && line < 0x20) w = 2;
        else if (line <= 1 && id > 1) w = 4;
        else common = 1;
        if (common) { int a = car[2] + 4400.f < -4400.f - c[2] || (c[2] >= -4400.f && car[2] + 4400.f == -4400.f - c[2]);
            if (car[0] < -1800.f && c[0] > 1000.f) w = a ? 5 : 6; else if (car[0] > 1000.f && c[0] < -2500.f) w = a ? 7 : 8; }
    }
    cp3(P, w >= 0 ? d->way[w] : c); return 1;
}
/* 矢印が指す点。線 line の idx 番目から L 点先 (3dbe0) */
int game_arrow_target(const GameData *d, const float car[3], int line, int idx, int dest, float out[3]) {
    const GDest *t = d->dest + dest; const GLine *l, *m = 0; float P[3]; int L, s, nb = -1, k, c, n, rev;
    if (!arrow_way(d, car, line, t, P, &L)) { cp3(out, t->c); return 0; }
    l = d->line + line; n = l->n;
    if (t->line == line) { if (t->idx < idx) { s = idx - L; if (s < 0) s = 0; } else { s = idx + L; if (s > n - 1) s = n - 1; } cp3(out, PT(l, s)); return 1; }
    s = idx;
    if (has(l->next, t->line)) nb = t->line, s = idx + L;
    if (has(l->prev, t->line) && (nb < 0 || idx < (n - 1) / 2)) nb = t->line, s = idx - L;
    if (nb < 0) {                                                                    /* 一番近い隣を選ぶ */
        int kn = l->num - idx + n - 1, kp = l->num + idx, side = 0, a; float best = 0; if (kn < 0) kn = 0; if (kp < 0) kp = 0;
        for (a = 0; a < 2; a++) for (k = 0; k < 3; k++) {
            int o = a ? l->prev[k] : l->next[k]; double f; const GLine *g; if (o < 0) break;
            g = d->line + o; f = (double)(g->num + (a ? kp : kn) + g->n - 1) * d->h->arrow_step; if (!a) f = (float)f;
            f = f*f + dd2(has(g->prev, line) ? LAST(g) : PT(g, 0), P);
            if (nb < 0 || f < best) best = (float)f, nb = o, side = a;
        }
        s = side ? idx - L : idx + L;
    }
    if (s >= 0 && s < n) { cp3(out, PT(l, s)); return 1; }
    m = d->line + nb; c = has(m->next, line) | has(m->prev, line) << 1;
    { const float *e = s < 0 ? PT(l, 0) : LAST(l); int far_ = d2(e, PT(m, 0)) > d2(e, LAST(m)); rev = c == 3 ? far_ : c & 1; }
    if (s >= n) { s -= n; if (rev) s = m->n - s - 1; } else s = rev ? s + m->n : -s;
    if (s < 0) s = 0;
    if (s > m->n - 1) s = m->n - 1;
    cp3(out, PT(m, s)); return 1;
}

/* ================= 初期化 ================= */
void game_cfg_default(GameCfg *c) { memset(c, 0, sizeof *c); c->difficulty = 3; c->time_index = 4; c->board_frames = 90; c->alight_frames = 90; c->flee_frames = 90; }  /* 3つのフレーム数は[仮]: 元はアニメーションの長さ */
int game_init(Game *g, const void *gam, const GameCfg *cfg, const float start[3]) {
    memset(g, 0, sizeof *g); if (cfg) g->cfg = *cfg; else game_cfg_default(&g->cfg);
    if (game_data(&g->d, gam)) return -1;
    g->rnd = g->cfg.seed ? g->cfg.seed : 1; cp3(g->prev, start);
    g->counter = 321; g->time = START[g->cfg.time_index < 0 ? 0 : g->cfg.time_index > 8 ? 8 : g->cfg.time_index];                        /* 57800, 57760 */
    g->n_flag = g->fares_flag = 1; g->ride_run = 1; g->cap = 1800; g->slow = 300; g->hint_wait = 900;
    g->mwait = 20; g->mqueue = 4; g->air_cnt = 40; g->air_lv = g->drift_lv = 1; g->drift_cnt = 20;
    g->cust = g->nline = -1; g->last_rating = -1; return 0;
}

void game_regions(Game *g, int (*at)(const float pos[3]), int (*seen)(int region)) {
    int i, k = g->cfg.variant != 0; const GCust *C = g->d.cust[k]; for (i = 0; i < g->d.h->ncust[k]; i++) g->region[i] = (int16_t)at(C[i].pos); g->seen = seen;
}

/* ================= チップ 553c0 / 47900 ================= */
static void tip(Game *g, GameOut *o, int kind, int level) {
    int i, k, c;
    if (g->combo < 99) g->combo++;                                                   /* 段階0でもコンボは増える [確] */
    if (level == 0 || g->left <= 0) return;
    c = game_tip(g->combo, level); o->tip_now = c; o->tip_combo = g->combo; o->tip_kind = kind; o->tip_level = level;
    SND(o, g->left == 1 ? 0x40009 : 0x4000a);
    for (k = 0; k < g->left; k++) {                                                  /* コインが上がって落ち始めた所で加算: 25〜40フレーム [確] 0x53550, 0x554ab */
        float v = 12.0f + (float)((g->rnd = g->rnd * 214013u + 2531011u) >> 16 & 0x7fff) * 4.57778e-5f, y = 240.0f + 8.0f * (float)k; int t = 1;
        while (!(v < 0 && y > 100.0f)) v -= 0.5f, y -= v, t++;
        for (i = 0; i < G_MAXTIP && g->fly[i].t; i++) {}
        if (i < G_MAXTIP) { g->fly[i].t = t; g->fly[i].cents = c; } else g->pend_tip += c;
    }
}
static void stunts(Game *g, const GameIn *in, GameOut *o) {                          /* 47900 後半 [確] */
    unsigned a = (unsigned)(in->yaw - in->heading) & 0xffff, r = (unsigned)in->roll & 0xffff; int carry = g->cstate == 2 && g->cust >= 0;
    int drift = (r < 0x800 || r > 0xf800) && a > 0x1800 && a < 0xe800 && in->velocity * in->velocity > 2.0f;
    if (in->wheels_air >= 4) {
        g->drift_cnt = 30; g->drift_lv = 1;
        if (--g->air_cnt == 0) { if (!g->air_bad) { if (carry) tip(g, o, 1, g->air_lv); g->air_cnt = 20; g->air_lv++; } }
        if (in->air_contact) g->air_bad = 1;
    } else {
        g->air_cnt = 40; g->air_lv = 1; g->air_bad = 0;
        if (drift) { if (--g->drift_cnt == 0) { if (carry) tip(g, o, 2, g->drift_lv); g->drift_cnt = 15; g->drift_lv++; } }
        else g->drift_cnt = 20, g->drift_lv = 1;
    }
    if (in->crash) g->combo = 0;                                                     /* 75f45 */
    if (in->near_miss > 0 && carry) tip(g, o, 0, (int)(in->near_miss * 0.2f + 0.5f) + 1);   /* 75ef0 */
}

/* ================= お金の表示機械 556a0 [確] ================= */
static void money(Game *g, GameOut *o) {
    int i;
    for (i = 0; i < G_MAXTIP; i++) if (g->fly[i].t && --g->fly[i].t == 0) g->pend_tip += g->fly[i].cents;
    switch (g->mstate) {
    case 0: if (--g->mwait <= 0) { g->mstate = 1; g->mwait = 40; } break;
    case 1: if (g->mwait == 40 || g->mwait == 20 || g->mwait == 1) SND(o, g->mwait == 1 ? 0x3000f : 0x3000c);   /* 55c9f 55cb9 */
        if (--g->mwait <= 0) g->mstate = 4;
        break;
    case 2: if ((g->mtimer += 0.25f) >= 1.0f) { g->mstate = 3; g->mtimer = 0; } break;
    case 3: if ((g->mtimer += 0.25f) >= 1.0f) { g->mstate = 4; g->mtimer = 0; } break;
    case 4: if (g->mqueue != 4) { g->mstate = g->mqueue; g->mqueue = 4; g->mtimer = 1; SND(o, 0x3000d); } break;
    case 5: if ((g->mtimer -= 0.05f) <= -0.1f) { g->mtimer = 1; g->mstate = 6; SND(o, 0x3000e); } break;
    case 6: if ((g->mtimer -= 0.2f) <= 0) g->mstate = 7, g->mtimer = 0; break;
    case 7: g->shown += g->pend_fare; g->pend_fare = 0; g->mstate = 8; g->mcount = 0; break;
    case 8: if (g->pend_tip > 0) { g->shown += g->pend_tip; g->pend_tip = 0; if (g->shown > 0x98967f) g->shown = 0x98967f; } break;
    case 9: if ((g->mtimer -= 0.2f) <= 0) { g->mtimer = 0; g->mstate = 10; }         /* 続けて10も実行 */
        /* fall through */
    case 10:
        if (g->bonus > 0) { g->shown += g->bonus; g->bonus = 0; if (g->shown > 0x98967f) g->shown = 0x98967f; }
        if (g->mcount == 0 || g->mcount == 60) SND(o, 0x60000);
        if (g->mcount == 30 || g->mcount == 90) SND(o, 0x30020);
        if (g->mcount >= 60 && g->shown > 0) { g->total += g->shown; if (g->total > 0x5f5e0ff) g->total = 0x5f5e0ff; g->shown = 0; }
        if (g->mcount < 70 && !(g->mcount & 7)) SND(o, 0x40008);
        if (g->mcount > 120) { g->mstate = 2; g->mcount = 0; g->mtimer = 0; SND(o, 0x30010); } else g->mcount++;
        break;
    }
}

/* ================= 運賃 ================= */
static void fare_start(Game *g, GameOut *o, const GCust *c) {                        /* 57900 */
    float D = c->D[g->tslot]; int t = game_fare_time(D, g->cfg.difficulty, g->elapsed), k;
    game_limits(g->n, &g->cap, &g->slow, &g->fast); k = g->time + g->time_add;
    if (g->cfg.work) { g->ride = t + g->cap; if (g->ride > k) g->ride = g->cap = k < 600 ? 600 : k; g->time_add = 0; }   /* 57a2e [確]: 時計は増えず、客の時間は残り時間 (最低10秒) まで */
    else { if (g->cap > k) g->cap = k; g->ride = t + g->cap; g->time_add += t; }
    g->pend_fare += game_fare_cents(D); g->carrying = 1; g->ride_run = 1; g->started++;
    cp3(g->seg, c->pos); g->seg_acc = 0; g->seg_ride = g->ride;                      /* 57b80 */
    if (g->mstate == 4) { g->mstate = 5; g->mtimer = 1; SND(o, 0x3000d); } else g->mqueue = 5;   /* 51590 */
}
static int fare_part(Game *g, const GCust *c, const float *dst) {                    /* 57bc0: 団体の途中の客。時間もお金も増えない */
    int left; g->seg_acc += game_route(&g->d, g->seg, dst); cp3(g->seg, dst);
    left = (int)((float)g->seg_ride - c->D[g->tslot] / g->seg_acc * (float)(g->seg_ride - g->ride));
    return game_rating(left, g->slow, g->fast);
}
static int fare_end(Game *g, GameOut *o) {                                           /* 57ac0 */
    int r = game_rating(g->ride, g->slow, g->fast);
    if (r && !g->cfg.work) g->time_add += r == 1 ? 120 : 300;                        /* 57aed */
    g->bonus = g->ride * 10; g->carrying = 0; g->ride = 0; g->fares_flag = 1; g->done++; g->finished++; g->hint_wait = 900; g->hint_show = 0;
    if (r && !g->cfg.work) SND(o, 0x1010063);                                                        /* 53b1d */
    SND(o, 0x30017); g->end_snd = 31;                                                /* 53aec: 最後の1人だけ */
    g->mstate = 9; g->mtimer = 1; SND(o, 0x3000f); return r;                         /* 515e0 */
}
static void fare_lost(Game *g) {                                                     /* 57cb0, 51610 */
    g->ride = 0; g->carrying = 0;
    if (g->fares_flag && g->done > 0) { g->done--; g->fares_flag = 0; }
    if (g->n_flag && g->n > 0) { g->n--; g->n_flag = 0; }
    g->mcount = 0; g->mstate = 3; g->mtimer = 0; g->shown = g->pend_fare = g->bonus = 0;
}

/* ================= 時計 578e0 [確] ================= */
static void clocks(Game *g, GameOut *o) {
    if (g->end_snd > 0 && --g->end_snd == 0) SND(o, 0x30018);                          /* 53ce9 */
    if (g->phase == 0) { if (g->counter == 233) SND(o, 0x1010087); if (g->counter == 40) SND(o, 0x1010088); if (--g->counter <= 0) { g->time--; g->phase = 1; g->clock_mode = 1; } return; }
    if (g->phase == 2) { if (g->counter > 0 && --g->counter == 0) g->result = 1; return; }
    if (g->time_add > 0) { g->time += g->time_add; g->time_add = 0; }
    if (g->carrying && g->ride > 0 && g->ride_run) g->ride--;
    if (g->dist_acc > 1200.0f) { g->dist_acc -= 1200.0f; g->n++; g->n_flag = 1; }
    g->elapsed++;
    if (g->clock_mode == 1 && g->time > 0) g->time--;
    if (g->time <= 0) { g->phase = 2; g->counter = 150; g->clock_mode = 3; SND(o, 0x1010067); return; }
    if (g->started > 1 || g->carrying) {}                                            /* 57660 [確]: 「客を拾え」は2人目を乗せるまで。客を乗せている間は数えず、出さない */
    else if (g->hint_show > 0) g->hint_show--;
    else if (--g->hint_wait <= 0) { g->hint_wait = 600; g->hint_show = 180; SND(o, 0x1010065); }
    if (g->clock_mode == 1 && g->time < 600) {                                       /* 残り10秒からの秒読み 51fae */
        int p = g->time >= 360 ? 60 : g->time >= 180 ? 30 : 10; if (g->time == 599) SND(o, 0x1010066); if (g->time % p == p - 1) SND(o, 0x30004);
    }
}

/* ================= 客 5ab30, 59690 ================= */
static const uint32_t COL[9] = {0xcfbf0000,0xcfb83808,0xcfbfbf00,0xcf68b808,0xd800b818, 0xcf1933ff,0xcf408cff,0xcf66e5ff,0xcf66e5ff};   /* 1cbaf0: 近い赤→遠い緑、団体2/3/4人 */
void game_mark(GMark *m, int start) {                                                /* 97c0b, 97f1c */
    if (start) { m->y = 35.f; m->v = .7f; m->turn = 0; return; }
    { double y = (double)m->y + m->v; m->y = (float)y; if (y < 35.) m->y = 35.f, m->v = .7f; }      /* 比較は丸める前 */
    m->v -= .025f; m->turn += 0x100;
}
uint32_t game_mark_rgb(int people, int mood) {                                       /* 1B5DD0: 1人、近い赤→遠い緑。1B5D94: 団体 */
    static const uint32_t ONE[5] = {0xff0000, 0xff6600, 0xffff00, 0xb2ff1a, 0x00ff59}, G[3] = {0x1a33ff, 0x408cff, 0x66e6ff};
    return people > 1 ? G[people > 4 ? 2 : people - 2] : ONE[mood < 0 ? 0 : mood > 4 ? 4 : mood];
}
static float ring_s(const GCust *c, int s) { float t = (c->D[s] - 2000.0f) * 5.88235307e-5f; return t < 0 ? 0 : t > 1 ? 1 : t; }
/* 客4人の枠を一度に見る。0 = 4人とも空き */
static uint32_t four(const Game *g, int i) { uint32_t w; __builtin_memcpy(&w, &g->slot[i], 4); return w & 0x07070707u; }
static void slots(Game *g, const GameIn *in, GameOut *o, const GCust *C, int n) {
    int i, k, near = 1; float trip = g->trip + (fabsf(in->pos[0] - g->trip_at[0]) + fabsf(in->pos[2] - g->trip_at[1]))*1.01f + .01f;    /* 2つの差の和は、動いた長さより短くならない */
    g->trip_at[0] = in->pos[0]; g->trip_at[1] = in->pos[2];
    if (!(trip < 60000.f)) { trip = 0; for (i = 0; i < G_MAXCUST / 4; i++) g->away[i] = 0; }
    g->trip = trip;
    for (i = 0; i < n; i++) {
    if (!(i & 3)) {                                  /* 遠い4人は、車が届くまで動いたかだけを見る */
        near = !(trip < g->away[i >> 2]);
        if (near) {
            float best = 1e12f, d; for (k = i; k < i + 4 && k < n; k++) { d = hd2(C[k].pos, in->pos); if (d < best) best = d; }
            if (best > 500000.f) { g->away[i >> 2] = trip + sqrtf(best) - 702.f; near = 0; }
        }
        if (!near && !four(g, i)) { i += 3; continue; }
    }
    switch (g->slot[i] & 7) {
    case 0: if (near && (i & 1) != (g->parity & 1) && hd2(C[i].pos, in->pos) < 490000.f && (!g->seen || g->region[i] < 0 || g->seen(g->region[i]))) {   /* 5ab8b: 地区の無い客は距離だけ */
                int s = g->slot_frame / 600 % 3; if (C[i].nd[s]) g->slot[i] = (uint8_t)(1 | s << 4); } break;
    case 3: if (!g->boarding && g->phase != 2) { g->slot[i] = (uint8_t)((g->slot[i] & 0x30) | 4); g->boarding = 1; SND(o, 6); } else g->slot[i] = (uint8_t)((g->slot[i] & 0x30) | 1); break;
    case 6: g->boarding = 0; g->slot[i] = 7; break;                                  /* 7=この試合では二度と出ない [確] */
    } }
    g->slot_frame++; g->parity++;
}
static void waiting(Game *g, const GameIn *in, GameOut *o, const GCust *C, int n) {
    int i;
    for (i = 0; i < n; i++) {
        int st = g->slot[i] & 7, s = g->slot[i] >> 4; float d, k; const GCust *c = C + i; if (!(i & 3) && !four(g, i)) { i += 3; continue; } if (st != 1 && st != 4) continue;
        d = hd2(c->pos, in->pos); k = ring_s(c, s);
        if (st == 1) {
            if (d > 562500.f) { g->slot[i] = 0; continue; }                          /* 750 */
            d = sqrtf(d);
            if (d < 100.0f - 48.0f * k && fabsf(in->speed) <= 0.15f && fabsf(in->pos[1] - c->pos[1]) < 40.0f && in->on_ground && g->phase == 1 && g->cust < 0) g->slot[i] = (uint8_t)(3 | s << 4);
        } else {                                                                     /* 乗車成立 */
            int j; d = sqrtf(d); g->slot[i] = (uint8_t)(5 | s << 4); g->cust = i; g->tslot = s; g->cstate = 1; g->party = g->left = c->nd[s]; g->cur = 0; g->hold = -1; g->anim = g->cfg.board_frames;
            for (j = 0; j < 4; j++) { g->cdest[j] = c->dest[s][j]; g->alive[j] = j < g->party; }
            fare_start(g, o, c); continue;
        }
        if (o->near_n < G_MAXNEAR) { GNear *q = &o->near_[o->near_n++];
            q->idx = i; q->type = c->type; q->state = g->slot[i] & 7; cp3(q->pos, c->pos); q->dist = d; q->radius = 80.0f - 48.0f * k;
            q->people = c->nd[s]; q->mood = (int)(k * 4.0f);      /* 97c00: 1人なら近い0〜遠い4 */
            q->color = COL[c->nd[s] == 1 ? (int)(k * 4.0f) : c->nd[s] + 3]; q->ring = d < 450.0f && !g->boarding; }
    }
}
const float game_arrow_rgb[2][5][3] = {{{1,0,0},{1,.4f,0},{1,1,0},{.7f,1,.1f},{.01f,1,.35f}}, {{1,0,0},{1,0,.4f},{1,0,.7f},{.7f,0,1},{0,0,1}}};
static void arrow(Game *g, const GameIn *in, GameOut *o, const GDest *t, int inside, float dist) {
    const float (*RGB)[3];
    float P[3], u = (dist - 200.0f) * 0.0025f, f; int a, k, i; int16_t df;
    if (in->arrow_key) g->straight ^= 1;                                             /* 3d156: 矢印が出ている間だけ効く */
    RGB = game_arrow_rgb[g->straight]; if (g->straight) cp3(P, t->c); else game_arrow_target(&g->d, in->pos, g->nline, g->nidx, (int)(t - g->d.dest), P);      /* 3d1b9 */
    a = (int)(atan2f(P[0] - in->pos[0], P[2] - in->pos[2]) * 10430.378f); df = (int16_t)(a - g->arrow);
    g->arrow = (uint16_t)(g->arrow + (df > 0 ? (int)((float)df * 0.08f) : -(int)((float)-df * 0.08f)));   /* 71ff0 */
    o->arrow_yaw = g->arrow; if (g->cfg.no_arrow) return;                            /* 599db: 59180 を全部飛ばす */
    o->arrow_mode = !inside ? GA_ARROW : in->other_layer ? GA_OTHER_LAYER : fabsf(in->pos[1] - t->c[1]) < 40.0f || (g->d.h->city == 0 && t->id == 15) ? GA_STOP : GA_ARROW;
    u = u < 0 ? 0 : u; k = (int)u;
    if (k >= 4) { cp3(o->arrow_rgb, RGB[4]); o->arrow_scale = 2.8f; }
    else { f = u - (float)k; for (i = 0; i < 3; i++) o->arrow_rgb[i] = RGB[k][i] + (RGB[k+1][i] - RGB[k][i]) * f;
        g->pulse += (float)(0x120 - (int)(dist - 1800.0f)) * 9.58738e-5f; if (g->pulse > 6.2831853f) g->pulse -= 6.2831853f; o->arrow_scale = 3.8f + sinf(g->pulse); }
    /* 逆走の警告: 250フレーム以上逆向き、その後360フレームごと [確] 59576〜59616 */
    df = (int16_t)(in->yaw - g->arrow); i = df < 0 ? -df : df;
    if (g->clock_mode == 3) return;                                                  /* 59569: no sign, and its counter stands still, once the time is up or the stage is over */
    if (in->speed < 0 ? i < 0x3000 : i > 0x5000) {    /* 59576: forwards away from the arrow, or backwards with the front to it */ if (++g->wrong >= 250) { o->hint = 2; if ((g->wrong - 250) % 360 == 0) SND(o, 0x1010064); } } else g->wrong = 0;
}
static void riding(Game *g, const GameIn *in, GameOut *o, const GCust *c) {
    const GDest *t; float d; int k, in_; o->rating = -1;
    if (g->cstate == 1) {                                                            /* 乗車中: 車は動けない。時計は両方進む [確] */
        g->near_snd = 0;
        if (g->cfg.ext_anim ? in->board_done : --g->anim <= 0) { g->boarding = 0; g->cstate = 2; }
        return;
    }
    if (g->cstate == 4 && g->left == 0) goto anim;
    if (g->cstate == 2 || g->cstate == 4) {
        int best = g->cur; float bd = 1e30f;                                         /* 59730: 近い行き先を選ぶ。今の行き先は0.75倍で優遇、変更後300フレーム固定 */
        if (!(g->hold > 0 && g->alive[g->cur])) for (k = 0; k < g->party; k++) if (g->alive[k]) { d = sqrtf(hd2(g->d.dest[g->cdest[k]].c, in->pos)); if (k == g->cur) d *= 0.75f; if (d < bd) bd = d, best = k; }
        if (best != g->cur) g->cur = best, g->hold = 300, g->near_snd = 0; else g->hold--;
        t = g->d.dest + g->cdest[g->cur]; d = sqrtf(hd2(t->c, in->pos)); in_ = game_inside(in->pos, g->d.vert + t->vfirst, t->nv);
        o->dest = t->id; o->dest_poly = g->d.vert + t->vfirst; o->dest_verts = t->nv; cp3(o->dest_pos, t->c); o->dest_radius = t->r; o->dest_dist = d; o->inside = in_;
        arrow(g, in, o, t, in_, d);
        if (g->cstate == 2) {
            if (!g->near_snd && (in_ || d < 1200.f)) { g->near_snd = 1; SND(o, 0x3000a); }   /* 5885c */
            if (in_) {
                if (d < t->r && fabsf(in->speed) <= 0.15f && in->yaw_rate < 0x40 && in->yaw_rate > -0x40 && (fabsf(in->pos[1] - t->c[1]) < 40.0f || (g->d.h->city == 0 && t->id == 15)) && g->phase != 2 && in->on_ground) {
                    static const int S[3] = {0x30009, 0x30008, 0x30007};
                    g->clock_mode = 2; g->left--; g->served++;
                    if (g->left == 0) { o->rating = fare_end(g, o); g->combo = 0; }
                    else { g->ride_run = 0; o->rating = fare_part(g, c, t->c); }
                    g->alive[g->cur] = 0; g->last_rating = o->rating; g->cstate = 4; g->anim = g->cfg.alight_frames < 60 ? 60 : g->cfg.alight_frames; g->wrong = 0; k = g->cfg.driver; SND(o, k < 12 ? 5 : k == 12 ? 0x30000 : k == 13 ? 0x30005 : S[o->rating]);
                }
            } else if (d > t->r + 120.0f && g->ride <= 0) { if (g->time > 0) { SND(o, 0x30017); g->end_snd = 31; } g->cstate = 3; g->combo = 0; g->anim = g->cfg.flee_frames; o->rating = -2; }   /* 5a14d: BAD の絵は時計が残っている時だけ (viewer) */   /* 時間切れ: 客が逃げる */
            return;
        }
    }
anim:
    if (g->anim > 0) g->anim--;
    if (g->cfg.ext_anim ? !in->alight_done || (g->cstate == 4 && g->anim > 0 && g->cfg.alight_frames - g->anim < 60) : g->anim > 0) return;
    if (g->cstate == 3) { fare_lost(g); if (g->clock_mode != 3) g->clock_mode = 1; g->slot[g->cust] = 6; g->cust = -1; g->left = 0; g->cstate = 0; }
    else {
        g->ride_run = 1; if (g->clock_mode != 3) g->clock_mode = 1;
        if (g->left == 0) { g->slot[g->cust] = 6; g->cust = -1; g->cstate = 0; } else g->cstate = 2;
    }
}

/* ================= 1フレーム ================= */
void game_step(Game *g, const GameIn *in, GameOut *o) {
    const GCust *C = g->d.cust[g->cfg.variant]; int n = g->d.h->ncust[g->cfg.variant];
    memset(o, 0, sizeof *o); o->rating = -1; o->dest = -1; o->cust_type = -1;
    game_locate(&g->d, in->pos, &g->nline, &g->nidx);
    g->dist_acc += sqrtf(d2(in->pos, g->prev)) * 0.1f; cp3(g->prev, in->pos);        /* 57490: 走行12000ごとに制限時間の段階が上がる */
    clocks(g, o);
    if (g->phase == 1) stunts(g, in, o);
    money(g, o);
    slots(g, in, o, C, n); waiting(g, in, o, C, n);
    if (g->cust >= 0) riding(g, in, o, C + g->cust);
    o->phase = g->result ? GP_RESULT : g->phase == 2 ? GP_OVER : g->phase == 0 ? GP_COUNTDOWN : g->cust < 0 ? GP_CRUISE : g->cstate == 1 ? GP_BOARDING : g->cstate == 2 ? GP_CARRY : g->cstate == 3 ? GP_FLEE : GP_ALIGHT;
    o->can_drive = g->phase == 1 && !(g->boarding && (g->cust < 0 || g->cstate == 1)) && g->cstate != 4;
    o->aboard = g->left; o->cust = g->cust; if (g->cust >= 0) o->cust_type = C[g->cust].type;
    o->time = g->time; o->ride = g->ride; o->countdown = g->phase == 0 ? g->counter : 0;
    o->fare = g->shown; o->tip = g->pend_tip; o->total = g->total; o->combo = g->combo; o->money_state = g->mstate; o->money_count = g->mstate >= 9 ? g->mcount - 1 : 0; o->money_timer = g->mtimer;
    if (g->hint_show > 0 && !g->carrying && g->phase == 1 && !o->hint) o->hint = 1;
    o->rank = game_rank(g->total); o->served = g->served; o->fares = g->finished;
}
