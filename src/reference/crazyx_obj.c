/* クレイジーX 残り14ステージの物の動き。番地は default.xbe のもの。元の関数と毎フレーム比べた(cx2_check.py) */
#include <math.h>
#include <string.h>
#include "crazyx_obj.h"
#define ANG 9.58738e-05f
enum { O_NONE, O_BALLOON, O_UFO, O_BALL, O_DEBRIS, O_LOG, O_CHIP, O_HOP, O_BAT, O_RING, O_BOOM, O_SMOKE };
#define SHADOW 0x500026Au
#define M(n) (0x2000000u + (n))

static int rnd(CxObjs *b) { b->rnd = b->rnd * 1103515245u + 12345u; return (int)(b->rnd >> 16 & 0x7fff); }     /* 50120 */
static float rf(CxObjs *b) { return (float)rnd(b) * 3.0517578e-05f; }                                          /* 50140 */
static int crt(CxObjs *b) { b->crt = b->crt * 214013u + 2531011u; return (int)(b->crt >> 16 & 0x7fff); }       /* e581f */
static float dist3(const float *a, const float *b) { float x = a[0]-b[0], y = a[1]-b[1], z = a[2]-b[2]; return sqrtf(x*x + y*y + z*z); }
void cxo_sound(CxObjs *b, uint32_t id) { if (b->nsound < CXO_SND) b->sound[b->nsound++] = id; }

/* ---- 行列。元と同じ順に、後から掛けた物が先に効く ---- */
typedef float Mat[4][3];
static void unit(Mat m, const float *p) { memset(m, 0, sizeof(Mat)); m[0][0] = m[1][1] = m[2][2] = 1.f; m[3][0] = p[0]; m[3][1] = p[1]; m[3][2] = p[2]; }
static void turn(Mat m, int a, int b, int ang) {
    float t = (float)(ang & 0xffff) * ANG, s = sinf(t), c = cosf(t); int i;
    for (i = 0; i < 3; i++) { float x = m[a][i], y = m[b][i]; m[a][i] = c*x + s*y; m[b][i] = c*y - s*x; }
}
static void rx(Mat m, int a) { turn(m, 1, 2, a); }        /* 12170 */
static void ry(Mat m, int a) { turn(m, 2, 0, a); }        /* 121e0 */
static void rz(Mat m, int a) { turn(m, 0, 1, a); }        /* 14ed0 */
static void size3(Mat m, float x, float y, float z) { int i; for (i = 0; i < 3; i++) { m[0][i] *= x; m[1][i] *= y; m[2][i] *= z; } }
static CxDraw *put(CxObjs *b, uint32_t model, Mat m, int alpha) {
    CxDraw *d; if (b->nodraw || b->ndraw >= CXO_DRAW) return 0;
    d = &b->draw[b->ndraw++]; memset(d, 0, sizeof *d); d->model = model; memcpy(d->m, m, sizeof d->m); d->rgb[0] = d->rgb[1] = d->rgb[2] = 1.f; d->alpha = (uint8_t)alpha; return d;
}
static void tint(CxDraw *d, float r, float g, float b) { if (d) { d->rgb[0] = r; d->rgb[1] = g; d->rgb[2] = b; } }
static void shadow(CxObjs *b, float x, float y, float z) { Mat m; float p[3]; p[0] = x; p[1] = y; p[2] = z; unit(m, p); size3(m, 10.f, 1.f, 10.f); put(b, SHADOW, m, 255); }
static void faced(CxObjs *b, uint32_t model, const float *p, float s, float wide, int alpha) { Mat m; CxDraw *d; unit(m, p); size3(m, s * wide, s, s); d = put(b, model, m, alpha); if (d) d->face = 1; }
void cxo_face(CxDraw *d, const float r[3], const float u[3], const float k[3]) {
    float s = d->m[0][0], t = d->m[1][1], v = d->m[2][2]; int i; if (!d->face) return;
    d->face = 0; for (i = 0; i < 3; i++) { d->m[0][i] = r[i]*s; d->m[1][i] = u[i]*t; d->m[2][i] = k[i]*v; }
}
static float floor_at(CxObjs *b, const float *p, float tol, float n[3]) {
    float y = p[1], q[3]; if (!n) n = q;
    n[0] = n[2] = 0; n[1] = 1.f; if (b->w.ground) b->w.ground(b->w.user, p, tol, &y, n);
    return y;
}

/* 当たったか。id: 風船と UFO は種類、丸太は出た順(256で一回り)、大玉と球は0 */
static int touch(CxObjs *b, int id, int now) {
    int i; id &= 255;
    if (b->told) { for (i = 0; i < b->nhit; i++) if (b->hit[i] == id) return 1; return 0; }
    if (now && b->nhit < CXO_HIT) b->hit[b->nhit++] = (uint8_t)id;
    return now;
}
static CxObj *make(CxObjs *b, int kind, float x, float y, float z) {
    CxObj *o; if (b->n >= CXO_MAX) return 0;
    o = &b->o[b->n++]; memset(o, 0, sizeof *o); o->kind = (uint8_t)kind; o->p[0] = x; o->p[1] = y; o->p[2] = z; return o;
}
static void boom(CxObjs *b, const float *p, float s) {                                     /* 31700 */
    CxObj *o = make(b, O_BOOM, p[0], p[1], p[2]); if (o) o->s = s;
    if (b->nfx < CXO_FX) { CxFx *f = &b->fx[b->nfx++]; f->kind = CXF_BOOM; memcpy(f->pos, p, 12); f->size = s; }
}
static void smoke(CxObjs *b, const float *p, float vx, float vy, float vz, float s, int life) {     /* 31950 */
    CxObj *o = make(b, O_SMOKE, p[0], p[1], p[2]); int k = crt(b) & 3; if (!o) return;
    o->v[0] = vx; o->v[1] = vy; o->v[2] = vz; o->s = s; o->t = life; o->model = 0xA000142u + (unsigned)k;
}

/* ================= 1-C と 1-K の破片 ================= */
static void debris(CxObjs *b, const CxCar *c, float s) {                                   /* 65410 → 61a70 */
    CxObj *o = make(b, O_DEBRIS, 0, 0, 0); float n = sqrtf(c->vel[0]*c->vel[0] + c->vel[2]*c->vel[2]); int k; if (!o) return;
    n = n > 0 ? 1.f / n : 0; o->timer = 120; o->s = (rf(b) * .9f + .1f) * s;
    o->p[0] = 25.f - rf(b) * 50.f; o->p[1] = rf(b) * 50.f; o->p[2] = 25.f - rf(b) * 50.f; o->v[1] = rf(b) * 2.f;
    o->v[0] = rf(b) * (o->p[0] > 0 ? 3.f : -3.f); o->v[2] = rf(b) * (o->p[2] > 0 ? 3.f : -3.f);
    o->v[0] += c->vel[0] * n * 4.5f + c->vel[0] * .75f; o->v[2] += c->vel[2] * n * 4.5f + c->vel[2] * .75f;
    k = (int)((float)crt(b) * .01953185f); o->w[2] = o->p[0] > 0 ? -384 - k : k + 384; o->w[0] = 384;
    o->p[0] += c->pos[0]; o->p[1] += c->pos[1]; o->p[2] += c->pos[2];
}
static void chip(CxObjs *b, const float *p, float dx, int ang, float vz, uint32_t model, int type, int small) {   /* 660c0 → 62cb0 */
    CxObj *o = make(b, O_CHIP, 0, 0, 0); float a = small ? 10.f : 3.f, e = small ? 4.f : 3.f, f = small ? 2.f : 3.f; int i, k; if (!o) return;
    o->timer = 120; o->type = (uint8_t)type; o->model = model; o->r[0] = ang; o->w[0] = 256;
    for (i = 0; i < 3; i++) o->p[i] = (i ? p[i] : p[0] + dx) + a - rf(b) * (2.f * a);
    o->v[1] = rf(b) * e + f; o->v[0] = o->p[0] > 0 ? rf(b) * e + f : -f - rf(b) * e; o->v[2] = vz * .7f + 1.f - rf(b) * 2.f;
    k = (int)((float)crt(b) * (small ? .01562548f : .009765923f)); i = small ? 256 : 320; o->w[2] = o->p[0] > 0 ? -i - k : k + i;
}
static void logtint(CxDraw *d, int type) { if (type == 1) tint(d, .7f, .3f, .3f); else if (type) tint(d, .6f, .6f, .2f); }
CxObj *cxo_log(CxObjs *b, float z, int type) {
    CxObj *o = make(b, O_LOG, 0, 0, z); if (!o) return 0;
    o->type = (uint8_t)type; o->t = b->logs++; o->r[0] = type ? 0x8000 : 0; o->p[1] = floor_at(b, o->p, 20000.f, 0) + 15.f; return o;
}
static void step_log(CxObjs *b, CxObj *o, const CxCar *c) {                                 /* 67280 */
    float n[3], y, q[3]; Mat m; CxDraw *d; int i;
    if (touch(b, o->t, dist3(o->p, c->pos) < 22.f)) {
        static const uint32_t S[8] = { M(0x1D), M(0x1E), M(0x20), M(0x21), M(0x22), M(0x20), M(0x21), M(0x22) };
        float vz = c->vel[2] + (o->p[2] < c->pos[2] ? -4.f : 4.f), p[3]; int a = o->r[0] & 0xffff, t = o->type; memcpy(p, o->p, 12); o->kind = O_NONE;
        for (i = 0; i < 8; i++) chip(b, p, i == 0 ? -40.f : i == 1 ? 40.f : 0, a, vz, S[i], t, i > 1);
        b->slow = 1; cxo_sound(b, 0x2000f); return;
    }
    o->r[0] = (o->r[0] + 448) & 0xffff; y = floor_at(b, o->p, 20000.f, n);
    if (!o->rest) {
        o->v[1] -= .16f; o->p[1] += o->v[1];
        if (o->p[1] < y + 15.f) { o->p[1] = y + 15.f; o->v[1] *= -.1f; if (o->p[2] > -15200.f && fabsf(o->v[1]) < .4f) o->rest = 1; }
    } else o->p[1] = y + 15.f;
    o->p[2] += 3.f;
    q[0] = o->p[0]; q[1] = o->p[1] + fabsf(cosf((float)o->r[0] * ANG) * 9.f); q[2] = o->p[2]; unit(m, q); rx(m, o->r[0]); rz(m, 0x480); size3(m, 1.f, .7f, .7f); d = put(b, M(0x1C), m, 255); logtint(d, o->type);
    q[1] = y + .2f; unit(m, q); rx(m, o->p[2] < -490.f ? 0xa81 : 0); put(b, M(0x1F), m, 255);
}

/* ================= 1-E 風船 655e0 ================= */
static const float BAL[15][6] = {
    {0,70,0,1,0,0}, {90,25,350,1,.4f,0}, {-90,25,350,1,.8f,0}, {0,40,-450,.8f,1,0}, {0,45,-550,.4f,1,0}, {-550,25,450,0,1,0}, {-550,70,450,0,1,.4f}, {600,45,-440,0,1,.8f},
    {560,45,-480,0,.8f,1}, {400,25,550,0,.4f,1}, {-650,25,220,0,0,1}, {280,25,-270,.4f,0,1}, {-350,60,-650,.8f,0,1}, {-450,25,-100,1,0,.8f}, {450,70,200,1,0,.4f} };
static void step_balloon(CxObjs *b, CxObj *o, const CxCar *c) {
    const float *k = &BAL[o->type][3], z[3] = {0, 0, 0}; Mat m, u; float a = o->s; int i, j; CxDraw *d;
    if (!o->state && touch(b, o->type, dist3(o->p, c->pos) < 33.f)) {
        o->state = 1; b->left--; cxo_sound(b, 0x3000001);
        i = crt(b); o->w[0] = b->frame & 1 ? 0x600 + (int)((float)i * .04687643f) : -0x600 - (int)((float)i * .04687643f);
        i = crt(b); o->w[2] = b->frame & 2 ? 0x400 + (int)((float)i * .03125095f) : -0x400 - (int)((float)i * .03125095f);
        o->v[0] = c->vel[0] * .7f; o->v[2] = c->vel[2] * .7f;
    }
    if (!o->state) { unit(m, o->p); d = put(b, M(1), m, 255); tint(d, k[0], k[1], k[2]); return; }
    for (j = 0; j < 2; j++) {                                                    /* 裏返しの2枚に割れて縮む */
        float s = j ? 2.5f : 1.5f; unit(m, z); if (j) rx(m, 0x8000);
        { float y = a * 25.f - 28.f; for (i = 0; i < 3; i++) m[3][i] += m[1][i] * y; }
        size3(m, s, a * s, s); rx(m, o->r[0]); rz(m, o->r[2]); memcpy(u, m, sizeof u);
        for (i = 0; i < 3; i++) u[3][i] += o->p[i];
        d = put(b, M(3), u, 215); tint(d, k[0], k[1], k[2]);
    }
    o->r[0] += o->w[0]; o->r[2] += o->w[2]; o->p[0] += o->v[0]; o->p[2] += o->v[2]; o->v[0] *= .9f; o->v[2] *= .9f;
    o->s -= .08f; if (o->s < 0) o->kind = O_NONE;
}

/* ================= 1-G UFO 65ae0 ================= */
static void step_ufo(CxObjs *b, CxObj *o, const CxCar *c) {
    static const uint32_t MD[11] = { 0, M(0x2A), M(0x2B), M(0x2C), M(0x30), M(0x31), M(0x32), M(0x33), M(0x2F), M(0x2E), M(0x2D) };
    Mat m; int al = 255;
    o->p[0] += o->v[0];
    if (o->p[0] < o->lo) { o->v[0] = -o->v[0]; o->p[0] = o->lo - o->p[0] + o->lo; }
    if (o->hi < o->p[0]) { o->v[0] = -o->v[0]; o->p[0] = o->hi - (o->hi - o->p[0]); }
    if (!o->state) {
        if (o->type != 5) { o->t += 384; o->r[2] = (int)(sinf((float)(o->t & 0xffff) * ANG) * 2048.f); } else o->r[2] = 0;
        o->r[1] += 256;
        if (touch(b, o->type, dist3(o->p, c->pos) < 50.f)) {
            cxo_sound(b, 0x3000009); boom(b, o->p, 1.f); b->left--; o->state = 1; o->timer = 120;
            o->w[0] = (rnd(b) & 1023) + 0x600; o->w[1] = (rnd(b) & 1023) + 0x600; o->v[1] = 30.f; o->v[2] = c->vel[2] < 0 ? -80.f : 80.f;
        }
    } else {
        o->p[1] += o->v[1]; o->r[0] += o->w[0]; o->r[1] += o->w[1]; o->p[2] += o->v[2];
        al = (int)((float)o->timer * .03333334f * 255.f); if (al > 255 || al < 0) al = 255;
        if ((o->timer & 3) == 0) boom(b, o->p, 1.f);
        if (o->timer < 0) { o->kind = O_NONE; return; }
        o->timer--;
    }
    if (o->type == 9) { unit(m, o->p); ry(m, o->r[1]); rx(m, o->r[0]); rz(m, o->r[2]); ry(m, 0x8000 - o->r[1]); put(b, MD[10], m, al); }
    unit(m, o->p); ry(m, o->r[1]); rx(m, o->r[0]); rz(m, o->r[2]); put(b, MD[o->type], m, al);
    shadow(b, o->p[0], o->p[1] - 67.f, o->p[2]);
}

/* ================= 1-C 大玉 66da0 ================= */
static void step_ball(CxObjs *b, CxObj *o, const CxCar *c, int running) {
    Mat m; int i;
    o->r[1] += 48; if (o->timer > 0) o->timer--;
    if (o->timer <= 0 && b->left > 0 && running && touch(b, 0, dist3(o->p, c->pos) < o->lo * o->s + 10.f)) {
        b->left--; if (b->left > 0) for (i = 0; i < 24; i++) debris(b, c, 1.5f); else { for (i = 0; i < 48; i++) debris(b, c, 2.f); boom(b, o->p, 10.f); }
        o->timer = 120; o->s -= .04f; cxo_sound(b, 0x3000008);
    }
    if (b->left <= 0) return;
    unit(m, o->p); ry(m, o->r[1]); size3(m, o->s, o->s, o->s); put(b, M(0x26), m, 255);
    shadow(b, o->p[0], floor_at(b, o->p, 10000.f, 0) + 2.f, o->p[2]);
}

/* ================= 2-A 動く足場 62f80 ================= */
static void step_hop(CxObjs *b, CxObj *o, const CxCar *c, int clock_mode) {
    Mat m; int i;
    if (clock_mode != 3) o->p[0] += o->v[0];
    if (o->lo > o->p[0]) { o->v[0] = -o->v[0]; o->p[0] = o->lo - o->p[0] + o->lo; }
    if (o->hi < o->p[0]) { o->v[0] = -o->v[0]; o->p[0] = o->hi - (o->hi - o->p[0]); }
    for (i = 0; i < 4; i++) if (o->p[0] - 300.f <= c->wheel[i][0] && o->p[0] + 300.f >= c->wheel[i][0] && o->p[2] - 900.f <= c->wheel[i][1] && o->p[2] + 900.f >= c->wheel[i][1]) { b->on[i] = 2; b->push[i][0] = o->v[0] * .25f; b->push[i][1] = 0; }
    unit(m, o->p); size3(m, 1.2f, 1.f, 3.6f); put(b, M(0x17), m, 255);
}

/* ================= 1-B 球 648e0 ================= */
void cxo_launch(CxObjs *b) {                                                               /* 68460 の 684d7 */
    static const float P[3] = {0, 83.35f, 583.5f}, Q[3] = {0, 48.55f, 618.9f};   /* ホームベースの前 */
    b->left = 1; cxo_sound(b, 0x3000002); boom(b, P, 10.f); smoke(b, Q, 0, 0, 1.f, 150.f, 90); smoke(b, Q, -17.f, 5.f, 0, 40.f, 45); smoke(b, Q, 17.f, 5.f, 0, 40.f, 45);
}
static void land(CxObjs *b, const CxObj *o) {                                              /* 落ちた所で決まる */
    if (b->left == 2) {
        int a = (int)(atan2f(-o->p[0], o->p[2] + 965.6f) * 10430.378f);
        if (a < -0x2000 || a > 0x2000) b->left = -1, b->why = 5; else if (b->dist < 450.f) b->left = -1, b->why = 6; else b->left = 3;
    } else if (b->left == 1) b->left = -1, b->why = 7;
}
static void step_bat(CxObjs *b, CxObj *o, const CxCar *c) {
    float q[3], d, k = .004f, y = 0; Mat m; int i, st = b->left;
    if (st) { o->v[1] -= st == 1 ? .04f : .07f; for (i = 0; i < 3; i++) o->r[i] += o->w[i]; }
    q[0] = c->pos[0]; q[1] = c->pos[1] - 5.f; q[2] = c->pos[2]; d = dist3(o->p, q);
    if (st == 1 && touch(b, 0, d < 75.f)) {
        float n[3], l, t = 0, bz, cz;
        for (i = 0; i < 3; i++) n[i] = o->p[i] - q[i];
        l = sqrtf(n[0]*n[0] + n[1]*n[1] + n[2]*n[2]); l = l > 0 ? 1.f / l : 0; for (i = 0; i < 3; i++) n[i] *= l;
        cz = c->vel[0]*n[0] + c->vel[2]*n[2]; bz = o->v[0]*n[0] + o->v[1]*n[1] + o->v[2]*n[2];       /* 当たった向きの速さ */
        if (bz != 0) t = -((75.f - d) / bz);
        for (i = 0; i < 3; i++) o->p[i] -= t * o->v[i];
        if (bz < 0) cz -= bz * 2.f;
        o->v[0] += cz * n[0]; o->v[1] += cz * n[1] * 1.4f; o->v[2] += cz * n[2] * 1.9f;
        o->w[0] = (int)(o->v[1] * 190.f) & 0xffff; o->w[1] = (int)(o->v[0] * -190.f) & 0xffff; st = b->left = 2; cxo_sound(b, 0x3000006);
    }
    if (st && o->timer < 0) {
        float e[3]; unsigned hit = 0; memcpy(e, o->v, 12);
        if (b->w.sweep) hit = b->w.sweep(b->w.user, o->p, e, 50.f); else for (i = 0; i < 3; i++) o->p[i] += e[i];
        y = floor_at(b, o->p, 10000.f, 0);
        if (hit) {
            land(b, o); o->v[1] *= -.85f; o->v[0] = e[0] * .85f; o->v[2] = e[2] * .85f;
            o->w[0] = (int)(o->v[2] * 170.f) & 0xffff; o->w[1] = (int)(o->v[0] * -170.f) & 0xffff;
        } else if (o->p[1] - 50.f <= y) {
            float g = o->p[1] - 50.f; o->w[0] = (int)(o->v[2] * 170.f) & 0xffff; o->w[1] = (int)(o->v[0] * -170.f) & 0xffff;
            o->v[1] *= -.85f; o->v[0] *= .85f; o->v[2] *= .85f; o->p[1] = (y - g) * .75f + y + 50.f; land(b, o); goto drag;
        }
    } else if (st == 1) { o->timer--; for (i = 0; i < 3; i++) o->p[i] += o->v[i]; k = .005f; goto drag; }
    if (b->left == 2) { float z = o->p[2] + 965.6f; b->dist = sqrtf(o->p[0]*o->p[0] + z*z) * .1f;       /* 本塁(0,-965.6)からの水平距離 */
        b->value = (int)(b->dist * 100.f); }
    if (b->left == 0) k = 0; else if (b->left == 1) k = .005f;
drag:
    for (i = 0; i < 3; i++) o->v[i] -= o->v[i] * k;
    unit(m, o->p); ry(m, o->r[1]); rx(m, o->r[0]); rz(m, o->r[2]); put(b, M(0x25), m, 255);
    shadow(b, o->p[0], y + 3.5f, o->p[2]);
}

CxObj *cxo_bat(CxObjs *b) { int i; for (i = 0; i < b->n; i++) if (b->o[i].kind == O_BAT) return &b->o[i]; return 0; }
int cxo_camera(CxCam *k, const CxObjs *b) {                                               /* 65031 */
    const CxObj *o = 0; float x, y, z; int i;
    if (b->stage != 1 || b->left == 0 || b->left == 1) { k->on = 0; return 0; }          /* 2=飛んでいる、3 と -1=終わった。その後もそのまま */
    for (i = 0; i < b->n; i++) if (b->o[i].kind == O_BAT) o = &b->o[i];
    if (!o || (!k->on && b->left != 2)) return k->on;                                       /* 空振りでは変わらない */
    if (!k->on) {                                                                            /* 65117: 球の横の動きと反対側の、本塁の横に置く */
        k->on = 1; k->eye[0] = o->v[0] >= 0 ? -700.f : 700.f; k->eye[1] = 40.f; k->eye[2] = -600.f; k->fov = 60.f;
        memcpy(k->at, o->p, 12); memcpy(k->goal, o->p, 12); k->v[0] = k->v[1] = k->v[2] = 0; return 1;
    }
    if (b->left == 2) memcpy(k->goal, o->p, 12);                                            /* 結果が出た後は、最後の位置へ寄り切るだけ */
    for (i = 0; i < 3; i++) { k->v[i] = k->v[i]*.28f + (k->goal[i] - k->at[i])*.78f; k->at[i] += k->v[i]; }      /* 15470, 15d30。係数は走行カメラの 4f094 のまま */
    if (b->left != 2) return 1;
    x = o->p[0] - k->eye[0]; y = o->p[1] - k->eye[1]; z = o->p[2] - k->eye[2]; x = sqrtf(x*x + y*y + z*z) - 1200.f; x = x > 1800.f ? 1800.f : x < 0 ? 0 : x;
    x = (1800.f - x)*(1.f/1800.f); k->fov = x*x*40.f + 15.f; return 1;                       /* 652eb: 遠いほど望遠 */
}

/* ================= 全体 ================= */
void cxo_init(CxObjs *b, int stage, const CxWorld *w, uint32_t seed) { memset(b, 0, sizeof *b); b->stage = stage; if (w) b->w = *w; b->rnd = b->crt = seed ? seed : 1; }
void cxo_begin(CxObjs *b) {
    CxObj *o; int i;
    switch (b->stage) {
    case 1: if ((o = make(b, O_BAT, 0, 61.85f, 690.f))) { o->timer = 30; o->v[1] = 2.3f; o->v[2] = -21.5f; o->w[0] = 436; } break;
    case 2: if ((o = make(b, O_BALL, 0, 105.f, 0))) { o->lo = 50.f; o->s = 1.2f; } b->left = 10; break;                  /* 68810 */
    case 4: for (i = 0; i < 15; i++) if ((o = make(b, O_BALLOON, BAL[i][0], BAL[i][1], BAL[i][2]))) o->type = (uint8_t)i, o->s = 1.f; b->left = 15; break;
    case 6: for (i = 0; i < 9; i++) if ((o = make(b, O_UFO, 0, 0, -1950.f - 2500.f * (float)i))) {                       /* 671d0 */
            o->type = (uint8_t)(i + 1); o->v[0] = i & 1 ? -1.f : 1.f; o->lo = -250.f; o->hi = 250.f; o->p[1] = floor_at(b, o->p, 10000.f, 0) + 70.f; } b->left = 9; break;
    case 7: for (i = 0; i < 24; i++) if ((o = make(b, O_RING, 0, 75.f, 100.f))) o->r[0] = (int)((float)i * 2730.625f), o->t = crt(b) % 24; break;     /* 31500 */
    case 10: { static const int16_t L[14] = {2700,3600,5100,5200,6800,8300,9800,11000,12800,12900,13000,14300,15500,16000}; static const uint8_t T[14] = {0,1,2,0,1,2,0,1,2,0,1,1,0,1};
        for (i = 0; i < 14; i++) cxo_log(b, -(float)L[i], T[i]);
        b->spawn = 270; b->spawn_i = 0; break; }                /* 69110 */
    case 12: { static const int16_t H[28][6] = {                                           /* 679c0: x y z 速さ×2 左端 右端 */
        {300,0,-1150,-4,0,600},{-300,0,-1150,-4,-600,0},{-450,50,-3150,7,-650,-250},{450,50,-3150,7,250,650},{0,100,-5150,4,-50,50},{-800,100,-5150,-6,-1000,-650},{800,100,-5150,6,650,1000},
        {0,150,-7150,11,-600,600},{-800,150,-7150,11,-1400,-200},{800,150,-7150,11,200,1400},{300,200,-9150,5,300,1100},{-300,200,-9150,-5,-1100,-300},{0,250,-11150,-2,-100,100},{-600,250,-11150,-2,-700,-500},{600,250,-11150,-2,500,700},
        {800,300,-13150,11,700,1500},{-800,300,-13150,-11,-1500,-700},{-1350,350,-15150,-4,-1500,-1200},{-550,350,-15150,-4,-700,-400},{550,350,-15150,-4,400,700},{1350,350,-15150,-4,1200,1500},
        {-300,400,-17150,14,-1300,700},{300,400,-17150,14,-700,1300},{300,450,-19150,-8,300,800},{-300,450,-19150,8,-800,-300},{500,500,-21150,-4,300,700},{-500,500,-21150,-4,-700,-300},{0,550,-23150,-11,-900,900} };
        for (i = 0; i < 28; i++) if ((o = make(b, O_HOP, H[i][0], H[i][1], H[i][2]))) o->v[0] = (float)H[i][3] * .5f, o->lo = H[i][4], o->hi = H[i][5];
        break; }
    default: break;
    }
}
int cxo_loops(const CxObjs *b, const float car[3], CxLoop *l, int max) {
    float best[2] = { 3.4e38f, 3.4e38f }; const CxObj *near_[2] = { 0, 0 }; int i, n = 0;
    for (i = 0; i < b->n; i++) { const CxObj *o = &b->o[i]; float d;
        if (o->kind == O_UFO) {                              /* 65ac0: 800 より近いとうなり、当たった後は落ちる音 */
            if (n < max && (o->state || dist3(o->p, car) < 800.f)) { l[n].id = o->state ? 0x3010002 : 0x3010000; memcpy(l[n++].pos, o->p, 12); }
        } else if (o->kind == O_LOG) {                       /* 6763c 69337: 近い2本 */
            d = dist3(o->p, car);
            if (d < best[0]) { best[1] = best[0]; near_[1] = near_[0]; best[0] = d; near_[0] = o; } else if (d < best[1]) { best[1] = d; near_[1] = o; }
        }
    }
    for (i = 0; i < 2; i++) if (near_[i] && n < max) { l[n].id = 0x3010001; memcpy(l[n++].pos, near_[i]->p, 12); }
    return n;
}
void cxo_logs(CxObjs *b) {
    static const int16_t T[10] = {270,320,50,320,320,100,300,280,350,280};
    if (--b->spawn < 0) { cxo_log(b, -16000.f, b->spawn_i & 3); b->spawn_i = (b->spawn_i + 1) % 10; b->spawn = T[b->spawn_i]; }
}
void cxo_step(CxObjs *b, const CxCar *c, int clock_mode, int running) {
    int i, j, more; Mat m;
    if (!b->told) b->nhit = 0;
    b->ndraw = 0; b->slow = 0; memset(b->on, 0, sizeof b->on);
    if (b->stage == 1) { static const float P[3] = {0, 65.f, 690.f}; unit(m, P); put(b, M(0x28), m, 255); }              /* ホームベース */
    for (i = 0, more = b->n > 0; more; i++) { CxObj *o = &b->o[i]; int k; more = i + 1 < b->n;      /* 最後の物が作った物は次のフレームから動く。元の 0x884C0 と同じ */
        switch (o->kind) {
        case O_BALLOON: step_balloon(b, o, c); break;
        case O_UFO: step_ufo(b, o, c); break;
        case O_BALL: step_ball(b, o, c, running); break;
        case O_LOG: step_log(b, o, c); break;
        case O_HOP: step_hop(b, o, c, clock_mode); break;
        case O_BAT: step_bat(b, o, c); break;
        case O_DEBRIS: case O_CHIP: { int log = o->kind == O_CHIP; float e = log ? .98f : .96f; CxDraw *d;               /* 61a70 62cb0 */
            if (--o->timer < 0) { o->kind = O_NONE; break; }
            o->v[0] *= e; o->v[1] = (o->v[1] - (log ? .11f : .06f)) * e; o->v[2] *= e; for (k = 0; k < 3; k++) { o->r[k] += o->w[k]; o->p[k] += o->v[k]; }
            unit(m, o->p); ry(m, o->r[1]); rz(m, o->r[2]); rx(m, o->r[0]); if (log) size3(m, 1.f, .7f, .7f); else size3(m, o->s, o->s, o->s);
            d = put(b, log ? o->model : M(0x27), m, 255); if (log) logtint(d, o->type); break; }
        case O_RING: { float a = (float)o->r[0] * ANG, p[3]; p[0] = o->p[0] - sinf(a) * 45.f; p[1] = o->p[1] + cosf(a) * 45.f; p[2] = o->p[2];     /* 31200 */
            faced(b, 0xA000102u + (unsigned)(o->t % 24), p, 5.f, .7f, 255); o->t = (o->t + 1) % 24; break; }
        case O_BOOM: faced(b, 0xA00000Fu + (unsigned)o->t, o->p, o->s, 1.f, 255); if (++o->t >= 28) o->kind = O_NONE; break;                             /* 31570 */
        case O_SMOKE: { int h = o->t - o->t / 2; float a = 1.f;                                                          /* 31740 */
            if (h < o->timer) a = 1.f - (float)(o->timer - o->t / 2) / (float)h;
            faced(b, o->model, o->p, (float)o->timer * o->s / (float)o->t, 1.f, (int)(a * 255.f)); for (k = 0; k < 3; k++) o->p[k] += o->v[k]; if (++o->timer > o->t) o->kind = O_NONE; break; }
        default: break;
        }
    }
    for (i = j = 0; i < b->n; i++) if (b->o[i].kind != O_NONE) { if (i != j) b->o[j] = b->o[i]; j++; }
    b->n = j;
    b->frame++;
}
