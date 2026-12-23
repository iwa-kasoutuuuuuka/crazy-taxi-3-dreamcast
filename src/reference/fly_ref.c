/* Crazy Taxi 3 (Xbox default.xbe) 空を飛ぶ物の参照実装。番地は元コード、定数は元コードの値。検証: tools/fly_check.py。説明: docs/RAIL.md
 * 元と違う所: 飛行機の曲線上の位置は、弧長の数値積分を毎回二分法で解く(0x57FF0)代わりに、11進む分だけ媒介変数を進める。 */
#include <math.h>
#include <string.h>
#include "fly_ref.h"

#define A2R 9.58738e-05f
#define R2A 10430.378f

static const float heliSpot[3][3] = {{8873,0,-3480},{-3294,0,13192},{-2960,0,6985}};      /* 0x189BF0 */
static const float heliFrom[3][3] = {{8873,-204,-3480},{-3294,-917,13192},{-2960,18,7170}};      /* 0x189C18 の2つ目 */
static const float heliLow[3] = {-204,-917,18}, heliHigh[3] = {500,3000,500};        /* 0x189C28 は1つ目の高さ、0x189C60 */

static void turn(float m[3][3], int a, int i, int j) {      /* m の前に、軸 i, j の面の回転を掛ける */
    float s = sinf((float)(a & 0xffff)*A2R), c = cosf((float)(a & 0xffff)*A2R); int k;
    for (k = 0; k < 3; k++) { float p = m[i][k], q = m[j][k]; m[i][k] = p*c + q*s; m[j][k] = q*c - p*s; }
}
static void pose(float m[3][3], const int32_t r[3]) { memset(m, 0, 36); m[0][0] = m[1][1] = m[2][2] = 1; turn(m, r[1], 2, 0); turn(m, r[0], 1, 2); turn(m, r[2], 0, 1); }      /* Y, X, Z */
static int rnd(Fly *f) { f->seed = f->seed*0x41c64e6du + 0x3039u; return (int)(f->seed >> 16 & 0x7fff); }

/* ---- ヘリコプター 0x362B0 */
static void heli(Fly *f, const float p[3], int below) {
    float x = p[0] - heliSpot[f->city][0], z = p[2] - heliSpot[f->city][2], m[3][3], up, H = heliHigh[f->city]; int t, i;
    if (!(x*x + z*z <= 2.5e7f) || below) { f->timer = -1; return; }
    if (f->timer == -1) { memcpy(f->pos, heliFrom[f->city], 12); memset(f->vel, 0, 12); f->lift = 0; f->rot[0] = f->rot[2] = 0; f->rot[1] = 0x4000; f->rate[0] = f->rate[1] = 0; f->rotor = 0x2000; }
    t = f->timer;
    if (t < 500) { f->lift += .0002222222f; if (f->lift > .05f) f->lift = .05f; }
    if (t > 500 && t < 560) f->rate[0]++;
    if (t > 560 && t < 620) f->rate[0]--;
    if (t > 600 && t < 680) f->rate[1] -= 3;
    if (t > 740 && t < 820) f->rate[1] += 3;
    if (t > 1000) f->lift += .0002222222f;
    if (t > 1100 && t < 1160) f->rate[1] -= 2;
    if (t > 1160 && t < 1220) f->rate[1] += 2;
    if (t > 1000 && t < 1030) f->rate[0]--;
    if (t > 1030 && t < 1060) f->rate[0]++;
    pose(m, f->rot); up = f->pos[1] < H ? (heliLow[f->city] + H - f->pos[1])/H*m[1][1]*f->lift : 0;
    f->vel[0] = (f->vel[0] + m[1][0]*f->lift)*.99f; f->vel[1] = (f->vel[1] + up - .02722222f)*.99f; f->vel[2] = (f->vel[2] + m[1][2]*f->lift)*.99f;
    for (i = 0; i < 3; i++) f->pos[i] += f->vel[i];
    if (f->pos[1] < heliLow[f->city] + 15.f) f->pos[1] = heliLow[f->city] + 15.f;
    f->rot[0] += f->rate[0]; f->rot[1] += f->rate[1];
    f->rotor += f->lift*57344.f > 7680.f ? 0x1d00 : (int)(f->lift*57344.f);
    f->timer++;
}

/* ---- 飛行機 0x352F0。16個の点を順に使う一様3次Bスプライン */
static const float firstKeys[7][3] = {{150,400,-12000},{150,200,-5000},{150,50,-2000},{150,30,0},{150,30,1000},{150,1200,1800},{-2550,1200,1500}};       /* 0x1C55B8 */
static void segment(Fly *f) {       /* 0x580A0 */
    const float *a = f->key[f->seg & 15], *b = f->key[(f->seg + 1) & 15], *c = f->key[(f->seg + 2) & 15], *d = f->key[(f->seg + 3) & 15]; int i;
    for (i = 0; i < 3; i++) { f->coef[i][0] = (d[i] - a[i] + 3.f*(b[i] - c[i]))/6.f; f->coef[i][1] = (a[i] + c[i])*.5f - b[i]; f->coef[i][2] = (c[i] - a[i])*.5f; f->coef[i][3] = (a[i] + 4.f*b[i] + c[i])/6.f; }
}
static float rate(const Fly *f, float t) {  /* 0x57EE0 */
    float s = 0; int i; for (i = 0; i < 3; i++) { float d = (3.f*f->coef[i][0]*t + 2.f*f->coef[i][1])*t + f->coef[i][2]; s += d*d; } return sqrtf(s);
}
static void nextKey(Fly *f, const float p[3], const float ahead[3]) {       /* 次の区間へ移った時に、先の点を1つ足す */
    int n = f->seg + 5, i; const float *a = f->key[(n + 1) & 15], *b = f->key[(n + 2) & 15]; float *c = f->key[(n + 3) & 15], d[2] = { b[0] - a[0], b[2] - a[2] }, g[3], q, w, s, e[2];
    (void)rnd(f); q = sqrtf(d[0]*d[0] + d[1]*d[1]); if (q > 0) { d[0] /= q; d[1] /= q; }
    w = ((float)rnd(f)*.006714072f - 110.f)*.017453293f; s = sinf(w); w = cosf(w); e[0] = d[0]*w + d[1]*s; e[1] = d[1]*w - d[0]*s;
    c[0] = b[0] + e[0]*1500.f; c[1] = (float)rnd(f)*.02136296f + 500.f; c[2] = b[2] + e[1]*1500.f;
    for (i = 0, q = 0; i < 3; i++) { g[i] = p[i] + ahead[i]*3000.f; q += (g[i] - c[i])*(g[i] - c[i]); }
    if (!(q > 1.6e7f)) return;
    e[0] = g[0] - b[0]; e[1] = g[2] - b[2]; q = sqrtf(e[0]*e[0] + e[1]*e[1]); if (q > 0) { e[0] /= q; e[1] /= q; }
    if (e[0]*d[0] + e[1]*d[1] < -.3f) {      /* 後ろにある: 90度だけ曲がる */
        s = d[1]*e[0] - d[0]*e[1] < 0 ? -1.f : 1.f; e[0] = d[1]*s; e[1] = -d[0]*s;
        c[0] = b[0] + e[0]*1500.f; c[1] = (float)rnd(f)*.02136296f + 500.f; c[2] = b[2] + e[1]*1500.f;
    } else { c[0] = g[0]; c[1] = p[1] + 1000.f; c[2] = g[2]; }
}
static void plane(Fly *f, const float p[3], const float ahead[3]) {
    float v, d[3], q, h; int i;
    if (!f->plane) {        /* 0x309F0 */
        memcpy(f->key, firstKeys, sizeof firstKeys);
        for (i = 7; i < 9; i++) { float a = (float)rnd(f)*A2R; f->key[i][0] = cosf(a)*7000.f + 150.f; f->key[i][1] = (float)rnd(f)*3.051851e-05f*700.f + 900.f; f->key[i][2] = sinf(a)*7000.f - 12000.f; }
        f->plane = 1; f->seg = 0; f->t = 0; memset(f->last, 0, 12); memset(f->dir, 0, 12); segment(f);
    }
    v = rate(f, f->t); if (v < 1.f) v = 1.f;
    v = rate(f, f->t + 5.5f/v); if (v < 1.f) v = 1.f;
    f->t += 11.f/v; if (f->t >= 1.f) { float over = (f->t - 1.f)*v; f->seg++; nextKey(f, p, ahead); segment(f); v = rate(f, 0); f->t = over/(v < 1.f ? 1.f : v); }
    for (i = 0; i < 3; i++) { const float *c = f->coef[i]; q = ((c[0]*f->t + c[1])*f->t + c[2])*f->t + c[3]; d[i] = q - f->last[i]; f->last[i] = q; }
    h = sqrtf(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]); if (!(h > 0)) return;
    q = d[1]/h; f->pose[0] = -(int)(asinf(q > 1 ? 1 : q < -1 ? -1 : q)*R2A); f->pose[1] = 0x3fff - (int)(atan2f(d[2], d[0])*R2A);
    q = sqrtf(d[0]*d[0] + d[2]*d[2]); if (q > 0) { d[0] /= q; d[2] /= q; }
    i = (int)((d[2]*f->dir[0] - d[0]*f->dir[2])*1048575.f); f->pose[2] = i < -0x2fff ? -0x2fff : i > 0x2fff ? 0x2fff : i; f->dir[0] = d[0]; f->dir[2] = d[2];
}

void flyInit(Fly *f, int city, uint32_t seed) { memset(f, 0, sizeof *f); f->city = city; f->timer = -1; f->seed = seed; }
void flyStep(Fly *f, const float p[3], const float ahead[3], int below) { f->frame++; heli(f, p, below); if (f->city == 1) plane(f, p, ahead); }
static FlyPart *put(FlyPart *o, uint32_t id, float m[3][3], const float at[3], float x, float y, float z) {
    int k; o->id = id; memcpy(o->m, m, 36); for (k = 0; k < 3; k++) o->m[3][k] = at[k] + x*m[0][k] + y*m[1][k] + z*m[2][k]; return o + 1;
}
int flyParts(const Fly *f, FlyPart out[FLY_PARTS]) {
    FlyPart *o = out; float m[3][3], w[3][3];
    if (f->timer != -1) {
        float at[3] = { f->pos[0], f->pos[1] + 10.f, f->pos[2] }; pose(m, f->rot); o = put(o, 0x7000016, m, at, 0, 0, 0);
        memcpy(w, m, 36); turn(w, -f->rotor, 2, 0); o = put(o, 0x7000018, w, at, 0, 0, 0); o[-1].m[3][0] += 18.f*m[1][0]; o[-1].m[3][1] += 18.f*m[1][1]; o[-1].m[3][2] += 18.f*m[1][2];
        put(o, 0, m, at, -5.f, 21.f, -111.f); memcpy(w, m, 36); turn(w, f->rotor*5, 1, 2); o->id = 0x7000019; memcpy(o->m, w, 36); o++;
    }
    if (f->plane) { pose(m, f->pose); o = put(o, 0x48000000, m, f->last, 0, 0, 0); turn(m, (int)((f->frame - 1)*0x3039u), 0, 1); o = put(o, 0x48000001, m, f->last, 0, 0, 0); }
    return (int)(o - out);
}
int flySound(const Fly *f, int which, const float p[3], float pos[3], float vel[3]) {
    const float *a = which ? f->last : f->pos; float d = 0; int i;
    if (which ? !f->plane : f->timer == -1) return 0;
    for (i = 0; i < 3; i++) { d += (p[i] - a[i])*(p[i] - a[i]); pos[i] = a[i]; vel[i] = which ? f->dir[i]*11.f : f->vel[i]; }
    return d < (which ? 3.6e7f : 9e6f);
}
