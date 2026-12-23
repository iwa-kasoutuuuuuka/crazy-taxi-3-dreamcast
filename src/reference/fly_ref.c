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
    if (f->told ? (f->told & 3) == 1 : !(x*x + z*z <= 2.5e7f) || below) { f->timer = -1; return; }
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
static void segment(FlyPath *f) {   /* 0x580A0 */
    const float *a = f->key[f->seg & 15], *b = f->key[(f->seg + 1) & 15], *c = f->key[(f->seg + 2) & 15], *d = f->key[(f->seg + 3) & 15]; int i;
    for (i = 0; i < 3; i++) { f->coef[i][0] = (d[i] - a[i] + 3.f*(b[i] - c[i]))/6.f; f->coef[i][1] = (a[i] + c[i])*.5f - b[i]; f->coef[i][2] = (c[i] - a[i])*.5f; f->coef[i][3] = (a[i] + 4.f*b[i] + c[i])/6.f; }
}
static float rate(const FlyPath *f, float t) {      /* 0x57EE0 */
    float s = 0; int i; for (i = 0; i < 3; i++) { float d = (3.f*f->coef[i][0]*t + 2.f*f->coef[i][1])*t + f->coef[i][2]; s += d*d; } return sqrtf(s);
}
static float ahead1(FlyPath *f, float by) {         /* by だけ進む。戻り値: 次の区間へはみ出した長さ、-1 = まだ同じ区間 */
    float v = rate(f, f->t); if (v < 1.f) v = 1.f;
    v = rate(f, f->t + by*.5f/v); if (v < 1.f) v = 1.f;
    f->t += by/v; return f->t >= 1.f ? (f->t - 1.f)*v : -1.f;
}
static void enter(FlyPath *f, float over) { float v; segment(f); v = rate(f, 0); f->t = over/(v < 1.f ? 1.f : v); }
static void lean(FlyPath *f, float k) {             /* 位置と、進んだ向きからの姿勢。k = 曲がり方から傾きへ */
    float d[3], q, h; int i;
    for (i = 0; i < 3; i++) { const float *c = f->coef[i]; q = ((c[0]*f->t + c[1])*f->t + c[2])*f->t + c[3]; d[i] = q - f->last[i]; f->last[i] = q; }
    h = sqrtf(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]); if (!(h > 0)) return;
    q = d[1]/h; f->pose[0] = -(int)(asinf(q > 1 ? 1 : q < -1 ? -1 : q)*R2A); f->pose[1] = 0x3fff - (int)(atan2f(d[2], d[0])*R2A);
    q = sqrtf(d[0]*d[0] + d[2]*d[2]); if (q > 0) { d[0] /= q; d[2] /= q; }
    i = (int)((d[2]*f->dir[0] - d[0]*f->dir[2])*k); f->pose[2] = i < -0x2fff ? -0x2fff : i > 0x2fff ? 0x2fff : i; f->dir[0] = d[0]; f->dir[2] = d[2];
}
static void nextKey(Fly *y, const float p[3], const float ahead[3]) {       /* 次の区間へ移った時に、先の点を1つ足す */
    FlyPath *f = &y->air; int n = f->seg + 5, i; const float *a = f->key[(n + 1) & 15], *b = f->key[(n + 2) & 15]; float *c = f->key[(n + 3) & 15], d[2] = { b[0] - a[0], b[2] - a[2] }, g[3], q, w, s, e[2];
    (void)rnd(y); q = sqrtf(d[0]*d[0] + d[1]*d[1]); if (q > 0) { d[0] /= q; d[1] /= q; }
    w = ((float)rnd(y)*.006714072f - 110.f)*.017453293f; s = sinf(w); w = cosf(w); e[0] = d[0]*w + d[1]*s; e[1] = d[1]*w - d[0]*s;
    c[0] = b[0] + e[0]*1500.f; c[1] = (float)rnd(y)*.02136296f + 500.f; c[2] = b[2] + e[1]*1500.f;
    for (i = 0, q = 0; i < 3; i++) { g[i] = p[i] + ahead[i]*3000.f; q += (g[i] - c[i])*(g[i] - c[i]); }
    if (y->told & 4) { if (y->aim == 2) (void)rnd(y); if (y->aim) memcpy(c, y->point, 12); return; }
    if (!(q > 1.6e7f)) return;
    e[0] = g[0] - b[0]; e[1] = g[2] - b[2]; q = sqrtf(e[0]*e[0] + e[1]*e[1]); if (q > 0) { e[0] /= q; e[1] /= q; }
    if (e[0]*d[0] + e[1]*d[1] < -.3f) {      /* 後ろにある: 90度だけ曲がる */
        s = d[1]*e[0] - d[0]*e[1] < 0 ? -1.f : 1.f; e[0] = d[1]*s; e[1] = -d[0]*s;
        c[0] = b[0] + e[0]*1500.f; c[1] = (float)rnd(y)*.02136296f + 500.f; c[2] = b[2] + e[1]*1500.f; y->aim = 2;
    } else { c[0] = g[0]; c[1] = p[1] + 1000.f; c[2] = g[2]; y->aim = 1; }
    memcpy(y->point, c, 12);
}
static void plane(Fly *y, const float p[3], const float ahead[3]) {
    FlyPath *f = &y->air; float over; int i;
    if (!(y->told & 4)) y->aim = 0;
    if (!y->plane) {        /* 0x309F0 */
        memcpy(f->key, firstKeys, sizeof firstKeys);
        for (i = 7; i < 9; i++) { float a = (float)rnd(y)*A2R; f->key[i][0] = cosf(a)*7000.f + 150.f; f->key[i][1] = (float)rnd(y)*3.051851e-05f*700.f + 900.f; f->key[i][2] = sinf(a)*7000.f - 12000.f; }
        y->plane = 1; f->seg = 0; f->t = 0; memset(f->last, 0, 12); memset(f->dir, 0, 12); segment(f);
    }
    over = ahead1(f, 11.f); if (over >= 0) { f->seg++; nextKey(y, p, ahead); enter(f, over); }
    lean(f, 1048575.f);
}

/* ---- AC のジェットコースターの客 0x34930。線路 0x1C4040 の64点を回る。近くにいて、カメラが 276 より低い時だけ進み、見える */
static const float railKeys[RIDER_KEYS][3] = {
    {3400.389f,-94.84248f,892.2271f}, {3327.042f,-42.89151f,887.9637f}, {3249.478f,2.474001f,883.7584f}, {3166.383f,36.43935f,879.1112f}, {3078.61f,54.66499f,872.7143f},
    {2989.354f,59.95431f,862.8506f}, {2900.472f,60.23897f,848.7854f}, {2812.333f,58.23966f,830.7368f}, {2725.156f,53.809f,808.8588f}, {2639.327f,45.97922f,782.9929f},
    {2555.515f,33.95833f,752.5511f}, {2474.906f,17.73167f,716.0563f}, {2399.882f,-1.692998f,670.468f}, {2336.249f,-22.14983f,610.5967f}, {2296.958f,-39.08205f,532.1795f},
    {2292.274f,-48.42448f,443.3373f}, {2315.275f,-51.95417f,356.6574f}, {2356.949f,-52.72857f,277.0617f}, {2413.405f,-52.18185f,207.1742f}, {2483.274f,-49.82371f,150.7746f},
    {2563.15f,-45.05812f,109.8855f}, {2648.67f,-37.99292f,83.01884f}, {2736.779f,-29.13725f,67.19968f}, {2825.885f,-19.00293f,59.96016f}, {2915.189f,-8.017988f,59.98057f},
    {3004.122f,3.574963f,67.17854f}, {3091.927f,15.57911f,82.62937f}, {3177.006f,27.75825f,109.0472f}, {3255.326f,39.59525f,151.302f}, {3316.707f,49.67497f,215.668f},
    {3352.831f,56.36301f,297.4282f}, {3369.915f,59.69806f,385.6568f}, {3385.886f,60.17294f,474.145f}, {3435.49f,49.63911f,545.8434f}, {3510.657f,12.7f,577.1976f},
    {3582.078f,-38.95604f,595.0623f}, {3648.992f,-97.10254f,610.5063f}, {3713.85f,-157.7004f,625.3762f}, {3781.824f,-215.2622f,638.0099f}, {3857.629f,-262.8806f,645.5768f},
    {3941.286f,-295.6302f,644.5069f}, {4027.892f,-316.6391f,632.6498f}, {4114.437f,-330.9775f,612.6151f}, {4202.365f,-341.3056f,596.8094f}, {4291.761f,-349.2342f,598.7714f},
    {4378.276f,-355.0086f,622.1115f}, {4457.439f,-358.4033f,664.3995f}, {4526.167f,-359.7612f,722.2507f}, {4579.025f,-359.9866f,794.6481f}, {4589.302f,-359.9866f,882.0341f},
    {4543.971f,-359.9866f,958.828f}, {4471.912f,-359.9866f,1011.844f}, {4385.595f,-359.9828f,1035.78f}, {4295.73f,-359.7552f,1036.729f}, {4206.653f,-358.8383f,1024.311f},
    {4119.618f,-356.6291f,1001.706f}, {4035.343f,-352.3128f,970.491f}, {3952.298f,-345.1128f,936.5791f}, {3866.474f,-333.3983f,912.7038f}, {3778.952f,-314.5954f,904.4303f},
    {3693.122f,-287.722f,903.2779f}, {3611.821f,-249.3294f,902.6422f}, {3536.701f,-199.917f,900.0859f}, {3465.257f,-145.3297f,896.2037f},
};
static void riders(Fly *y, const float e[3]) {
    FlyPath *f = &y->rail; float x = e[0] - 2925.f, z = e[2] - 602.f, over;
    y->riders = !(e[1] > 276.f) && x*x + z*z <= 3.6e7f; if (!y->riders) return;
    over = ahead1(f, 10.f);
    if (over >= 0) { f->seg++; memcpy(f->key[(f->seg + 8) & 15], railKeys[f->seg & 63], 12); enter(f, over); }       /* 点を8つ先の場所に入れるので、最初の1周だけ8番の次が1番になり、9番から先を通らずに戻る(元コードどおり) */
    lean(f, 65535.f);
}

void flyInit(Fly *f, int city, uint32_t seed) { memset(f, 0, sizeof *f); f->city = city; f->timer = -1; f->seed = seed; memcpy(f->rail.key, railKeys, sizeof f->rail.key); segment(&f->rail); }     /* 0x2FBF0 */
void flyStep(Fly *f, const float p[3], const float ahead[3], int below, const float eye[3]) { f->frame++; heli(f, p, below); if (f->city == 1 && !(f->told & 8)) plane(f, p, ahead); if (f->city == 0) riders(f, eye); }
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
    if (f->plane) { pose(m, f->air.pose); o = put(o, 0x48000000, m, f->air.last, 0, 0, 0); turn(m, (int)((f->frame - 1)*0x3039u), 0, 1); o = put(o, 0x48000001, m, f->air.last, 0, 0, 0); }
    if (f->riders) { int32_t r[3] = { f->rail.pose[0], f->rail.pose[1], f->rail.pose[2] + 0x17ff }; pose(m, r); o = put(o, 0x14000022, m, f->rail.last, 0, 25.f, 0); }       /* 5倍の大きさはモデルに入れてある */
    return (int)(o - out);
}
int flySound(const Fly *f, int which, const float p[3], float pos[3], float vel[3]) {
    const float *a = which ? f->air.last : f->pos; float d = 0; int i;
    if (which ? !f->plane : f->timer == -1) return 0;
    for (i = 0; i < 3; i++) { d += (p[i] - a[i])*(p[i] - a[i]); pos[i] = a[i]; vel[i] = which ? f->air.dir[i]*11.f : f->vel[i]; }
    return d < (which ? 3.6e7f : 9e6f);
}
