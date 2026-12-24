/* sea_ref.h - 街の細かい物(CT3 Xbox default.xbe): 水中を泳ぐ魚 24 匹 0x361E0(状態 0x325F0 0x32650 0x32B70)と、SMALL APPLE の時計台の針 0x30F80(針の形も魚)。どちらも絵だけ。
 * tools/sea_check.py が元のコードと比べる。C99、float のみ。1ステップ=1/60秒 */
#ifndef SEA_REF_H
#define SEA_REF_H
#include <stdint.h>
#include <string.h>
#include <math.h>

#define SEA_FISH 24
typedef struct { int32_t state, timer, period, model, bottom, lost; float m[4][3], speed, push, want[3]; } SeaFish;      /* 0x2277F0、0x70 バイトごと。bottom: 底をはう物(+68) */
typedef struct { SeaFish f[SEA_FISH]; uint32_t seed; } Sea;
/* p の下の地面。戻り値は属性、無ければ -1 */
typedef int (*SeaGround)(void *user, const float p[3], float *y);

static inline int seaRand(Sea *s) { s->seed = s->seed * 0x41c64e6du + 0x3039u; return (int)(s->seed >> 16 & 0x7fff); }           /* 0xE581F */
static inline void seaTurn(float s, float c, const float v[3], float o[3]) { float x = v[0] * c + v[2] * s, z = v[2] * c - v[0] * s; o[1] = v[1]; o[0] = x; o[2] = z; }      /* 世界の Y 軸で回す */
static void seaClear(SeaFish *f) { memset(f, 0, sizeof(*f)); f->m[0][0] = f->m[1][1] = f->m[2][2] = f->want[2] = 1.0f; }                /* 0x32590 */
static int seaPeriod(Sea *s, int bottom) { float r = (float)(seaRand(s) & 255); return (int)(bottom ? r * (60.0f / 255.0f) + 80.0f : r * (120.0f / 255.0f) + 20.0f); }
/* 0x32650: カメラの左右の端に出る。右の端なら左へ、左の端なら右へ泳ぐ */
static int seaSpawn(Sea *s, SeaFish *f, int i, const float eye[3], const float fwd[3], const float rgt[3], float fov, float water, int kind, SeaGround ground, void *user) {
    static const uint8_t A[16] = { 0, 1, 2, 3, 5, 6, 9, 14, 12, 10, 11, 15, 16, 17, 19, 21 }, B[9] = { 4, 7, 8, 13, 10, 11, 18, 20, 21 };       /* 0x189B80 0x189BC0 */
    int left = seaRand(s) & 1; float a = i < 8 ? fov * 0.6f : (float)(seaRand(s) & 255) * fov * (0.5f / 255.0f);
    a = (float)(int)(a * (65536.0f / 360.0f) + 0.5f) * (left ? 3.14159265f / 32768.0f : -3.14159265f / 32768.0f);
    float d = (float)(seaRand(s) & 255) + (i < 8 ? 100.0f : 250.0f), sn = sinf(a), cs = cosf(a), p[3], y;
    for(int k = 0; k < 3; k++) p[k] = eye[k] + d * (fwd[k] * cs - rgt[k] * sn);
    int at = ground(user, p, &y);
    if(at != 14 && at != 25 && at != 9) return 0;                                /* 水底だけ */
    y += 10.0f + (float)(seaRand(s) & 255) * (50.0f / 256.0f);
    if(y > water - 10.0f) y = water - 10.0f;
    f->m[3][0] = p[0]; f->m[3][1] = y; f->m[3][2] = p[2];
    float *r = f->m[0], *u = f->m[1], *g = f->m[2];
    for(int k = 0; k < 3; k++) g[k] = left ? rgt[k] : -rgt[k];
    for(int k = 0; k < 3; k++) r[k] = u[(k + 1) % 3] * g[(k + 2) % 3] - u[(k + 2) % 3] * g[(k + 1) % 3];
    a = (float)((seaRand(s) & 255) * 512 / 255) * (3.14159265f / 32768.0f); sn = sinf(a); cs = cosf(a);
    for(int k = 0; k < 3; k++) { float *v = f->m[k], q = v[1] * cs - v[2] * sn; v[2] = v[1] * sn + v[2] * cs; v[1] = q; }
    memcpy(f->want, g, 12);
    f->bottom = i < 2; f->model = i < 2 ? kind == 3 ? B[6 + seaRand(s) % 3] : A[11 + seaRand(s) % 5] : kind == 3 ? B[seaRand(s) % 6] : A[seaRand(s) % 11];
    f->timer = 0; f->period = seaPeriod(s, 0); f->state = 2; return 1;
}
/* 0x32B70 */
static void seaSwim(Sea *s, SeaFish *f, const float eye[3], const float fwd[3], float fov) {
    int beat = f->timer % f->period < 5; float *g = f->m[2], d[3], a, n;
    f->push += f->bottom ? beat ? 0.01f : -0.01f : beat ? 0.02f : -0.03f;
    if(!beat && f->push < 0) f->push = 0;
    f->speed = (f->speed + f->push) * (f->bottom ? 0.99f : 0.975f); n = f->bottom ? 0.03f : 0.04f; if(f->speed < n) f->speed = n;
    if(!f->bottom) {                                                            /* 行きたい向きへ、残りの角度の 1/10 ずつ */
        a = f->want[0] * g[0] + f->want[1] * g[1] + f->want[2] * g[2]; a = a > 1 ? 1 : a < -1 ? -1 : a;
        int k = (int)(acosf(a) * (32768.0f / 3.14159265f)) / 10;
        if(f->want[0] * f->m[0][0] + f->want[1] * f->m[0][1] + f->want[2] * f->m[0][2] < 0) k = -k;
        a = (float)k * (3.14159265f / 32768.0f); float sn = sinf(a), cs = cosf(a);
        for(k = 0; k < 3; k++) seaTurn(sn, cs, f->m[k], f->m[k]);
    }
    for(int k = 0; k < 3; k++) f->m[3][k] += g[k] * f->speed;
    if(++f->timer > f->period) {
        f->timer = 0; f->period = seaPeriod(s, f->bottom);
        if(!f->bottom) { a = (float)(seaRand(s) * 2) * (3.14159265f / 32768.0f); f->want[0] = sinf(a); f->want[1] = 0; f->want[2] = cosf(a); }
    }
    for(int k = 0; k < 3; k++) d[k] = f->m[3][k] - eye[k];                       /* 2秒続けて見えなければ出直す */
    n = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2] + 1e-20f); a = (d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2]) / n;
    if(a < cosf((float)((int)(fov * (0.5f * 65536.0f / 360.0f) + 0.5f) + 1) * (3.14159265f / 32768.0f))) { if(++f->lost > 120) seaClear(f); } else f->lost = 0;
}
static void seaReset(Sea *s) { for(int i = 0; i < SEA_FISH; i++) seaClear(&s->f[i]); }
/* 1ステップ。fov = 横の画角(度)、kind = 水の種類(0x2234EC)。描くのは戻った後の state == 2 の物(元は進めた所で描く) */
static void seaStep(Sea *s, const float eye[3], const float fwd[3], const float rgt[3], float fov, float water, int kind, SeaGround ground, void *user) {
    for(int i = 0; i < SEA_FISH; i++) {
        SeaFish *f = &s->f[i];
        if(f->state == 0) { f->state = 1; f->timer = i * 4; }
        else if(f->state == 1) { if(--f->timer <= 0) seaSpawn(s, f, i, eye, fwd, rgt, fov, water, kind, ground, user); }
        else seaSwim(s, f, eye, fwd, fov);
    }
}
/* どの水に魚がいるか(0x223564 != 4)。0 = いない、2 か 3 = 種類(0x2234EC)。level = water.c の水面の高さ */
static inline int seaKind(int city, float level) { return city == 0 ? level == 1500.0f ? 3 : level < -700.0f ? 2 : 0 : city == 1 ? level < -40.0f ? 3 : 0 : level < -10.0f ? 2 : 3; }
/* 0x30F80: 時計台 (-1381, 86, 29) の針。hour = 1 短い針(モデル 5)、0 長い針(モデル 9)。始まりは 8 時、時計は実際の時間で進む */
static void seaHand(int hour, uint32_t frame, float m[4][3]) {
    const float a = (float)((frame + 1728000u) % (hour ? 2592000u : 216000u)) * (hour ? 6.2831853f / 2592000.0f : 6.2831853f / 216000.0f), h = 0.70710678f, s = sinf(a), c = cosf(a);
    m[0][0] = -h; m[0][1] = 0; m[0][2] = -h; m[2][0] = s * h; m[2][1] = c; m[2][2] = -s * h; m[1][0] = -c * h; m[1][1] = s; m[1][2] = c * h;
    m[3][0] = (hour ? -1381.28f : -1381.53f) + h + 5.0f * m[2][0]; m[3][1] = 86.0f + 5.0f * c; m[3][2] = (hour ? 28.7124f : 28.4648f) + h + 5.0f * m[2][2];
}

/* 0x34100, 0x37A00, 0x37BB0: 首長竜。GLITTER OASIS の湖(水面 -50)。カメラが 10000 以内にいる間、点の間の B スプライン(0x57D70 の基底)の上を泳ぐ。
 * 0 = 水面に首を出して止まる(初めは 10 秒、後は 10〜69 秒) 1 = もぐる 2 = 水中を泳ぐ(10〜309 秒) 3 = 上がる。向きと首の動きは fcvdata のモーション、骨は 18 本(0x88F90) */
#define NESS_BONES 18
#define NESS_CH 75
static const uint32_t nessMotion[4] = { 0x242DA4, 0x243764, 0x2443CC, 0x244F30 };       /* 0x1F78F0、どれも 120 コマ */
typedef struct { int32_t on, state, timer, limit, seg; float t, v, push, y, vy, lift, rate, want, time, at[3], p[16][2], root[4][3]; uint32_t seed; } Ness;
static inline int nessRand(Ness *s) { s->seed = s->seed * 0x41c64e6du + 0x3039u; return (int)(s->seed >> 16 & 0x7fff); }
static const float nessPoint[18][2] = { { -18006.209f, 272.35297f }, { -19126.804f, -902.68288f }, { -18057.648f, -2241.8478f }, { -16760.428f, -3644.6735f }, { -20471.141f, -2055.8348f }, { -19341.65f, -3605.4158f }, { -17925.742f, -5188.808f }, { -16363.127f, -6744.314f }, { -22060.354f, -3027.1989f }, { -20856.46f, -4974.1378f }, { -19417.361f, -6767.7764f }, { -17712.214f, -8463.2847f }, { -15936.503f, -9981.6572f }, { -12821.319f, -9932.7944f }, { -13886.133f, -11328.111f }, { -11641.891f, -12420.488f }, { -13364.912f, -6958.2195f }, { -14504.496f, -8062.9663f } };       /* 0x1C6480: 0x181BD8 の区画の中央 */
static void nessCurve(const Ness *s, float t, float at[2], float *step) {               /* 0x57E50。step = 1 あたりの長さ */
    const float u = 1.0f - t, a = u * u * u * (1.0f / 6.0f), d = t * t * t * (1.0f / 6.0f), b = 2.0f / 3.0f + t * t * (0.5f * t - 1.0f), c = 1.0f - a - b - d;
    const float *p0 = s->p[s->seg & 15], *p1 = s->p[(s->seg + 1) & 15], *p2 = s->p[(s->seg + 2) & 15], *p3 = s->p[(s->seg + 3) & 15]; float q[2];
    for(int k = 0; k < 2; k++) { at[k] = a * p0[k] + b * p1[k] + c * p2[k] + d * p3[k]; q[k] = 0.5f * (u * u * (p1[k] - p0[k]) + t * t * (p3[k] - p2[k])) + (0.5f + t * u) * (p2[k] - p1[k]); }
    if(step) { *step = sqrtf(q[0] * q[0] + q[1] * q[1]); if(*step < 100.0f) *step = 100.0f; }      /* 折り返す所では 0 に近づき、t が飛ぶ */
}
static void nessNext(Ness *s, int state, float push, float lift, float want) { s->state = state; s->time = 0; s->push = push; s->lift = lift; s->want = want; }
/* 1ステップ。1 = いる(root と time を描く) */
static int nessStep(Ness *s, const float eye[3], SeaGround ground, void *user) {
    float x = eye[0] + 17400.0f, z = eye[2] + 10150.0f, a[2], b[2], l, g;
    if(x * x + z * z > 1e8f) { s->on = 0; return 0; }
    if(!s->on) {
        uint32_t seed = s->seed; memset(s, 0, sizeof(*s)); s->seed = seed; s->on = 1; s->limit = 600; s->y = -55.0f; s->want = 0.25f;
        int k = nessRand(s) % 18; for(int i = 0; i < 16; i++) memcpy(s->p[i], nessPoint[(i + k) % 18], 8);
        return 0;                                                               /* 最初の1コマは描かない */
    }
    switch(s->state) {
        case 0: if(s->limit < s->timer && s->time >= 119.0f) nessNext(s, 1, 0, -0.0017f, s->want); break;
        case 1: if(s->time >= 119.0f) { s->timer = 0; s->limit = (nessRand(s) % 300 + 10) * 60; nessNext(s, 2, 0, -0.0017f, 0.5f); } break;
        case 2:
            s->push = s->time >= 5.0f && s->time <= 60.0f ? 0.04f : 0; s->lift = 0;
            if(s->limit >= s->timer) { if(s->at[1] > -155.0f) s->lift = -0.03f * s->push; }
            else { if(s->at[1] < -115.0f) s->lift = 0.03f * s->push; if(s->time >= 119.0f && s->at[1] > -105.0f) nessNext(s, 3, 0, 1e-4f, 0.25f); }
            break;
        default: if(s->time >= 119.0f) { s->timer = 0; s->limit = (nessRand(s) % 60 + 10) * 60; nessNext(s, 0, 0, 1e-4f, 0.25f); } break;
    }
    s->v += s->push - s->v * s->v * 0.006f; if(s->v < 0) s->v = 0;
    s->vy = (1.0f - 0.02f * fabsf(s->vy)) * s->vy + s->lift; s->y += s->vy;
    if(s->rate < s->want) s->rate += 0.01f;
    if(s->rate > s->want) s->rate -= 0.01f;
    s->timer++;
    nessCurve(s, s->t, a, &l); nessCurve(s, s->t + 0.5f * s->v / l, a, &l); s->t += s->v / l;      /* 元は長さを積分して二分法で探す(0x57FF0) */
    if(s->t >= 1.0f) { s->t -= 1.0f; s->seg++; memcpy(s->p[(s->seg + 8) & 15], nessPoint[nessRand(s) % 18], 8); }
    nessCurve(s, s->t, a, NULL); nessCurve(s, s->t + 0.02f, b, NULL);
    s->at[0] = a[0]; s->at[1] = s->y; s->at[2] = a[1];
    if(ground(user, s->at, &g) != -1 && s->at[1] - 20.0f < g) s->at[1] = g + 20.0f;
    if(s->at[1] > -55.0f) s->at[1] = -55.0f;
    s->y = s->at[1];
    x = b[0] - a[0]; z = b[1] - a[1]; l = 1.0f / sqrtf(x * x + z * z + 1e-12f); x *= l; z *= l;
    memset(s->root, 0, sizeof(s->root)); s->root[0][0] = z; s->root[0][2] = -x; s->root[1][1] = 1.0f; s->root[2][0] = x; s->root[2][2] = z; memcpy(s->root[3], s->at, 12);
    return 1;
}
/* 描いた後: モーションの時計 0x95F00 */
static void nessClock(Ness *s) { s->time += s->rate; if(s->time >= 119.0f) { if(s->state & 1) s->time = 119.0f; else if(s->time >= 120.0f) s->time -= 120.0f; } }
/* 0x88F90: 首と尾は前の骨の先に、ひれ4枚は体に付く。ch = モーション(位置は長さ、角度は度) */
static void nessBones(const float root[4][3], const float ch[NESS_CH], float out[NESS_BONES][4][3]) {
    static const float LONG[NESS_BONES] = { 0, 22.507799f, 26.941799f, 23.015200f, 23.042601f, 20.806000f, 15.405200f, 29.378201f, 36.808701f, 29.893200f, 19.942400f, 22.132601f, 24.000000f, 38.006401f };
    const float *c = ch; float m[4][3], base[4][3];
    for(int i = 0; i < NESS_BONES; i++) {
        float r[4][3], q[3] = { LONG[i], 0, 0 };
        memcpy(m, i < 2 || i == 8 || i > 13 ? root : (const float (*)[3])out[i - 1], sizeof(m));
        if(i == 0 || i == 1 || i == 8 || i > 13) { for(int k = 0; k < 3; k++) base[3][k] = c[0] * m[0][k] + c[1] * m[1][k] + c[2] * m[2][k] + m[3][k]; memcpy(m[3], base[3], 12); c += 3; }
        const float d = 3.14159265f / 180.0f, sx = sinf(c[0] * d), cx = cosf(c[0] * d), sy = sinf(c[1] * d), cy = cosf(c[1] * d), sz = sinf(c[2] * d), cz = cosf(c[2] * d); c += 3;
        r[0][0] = cy * cz; r[0][1] = cy * sz; r[0][2] = -sy; r[1][0] = sx * sy * cz - cx * sz; r[1][1] = sx * sy * sz + cx * cz; r[1][2] = sx * cy;
        r[2][0] = cx * sy * cz + sx * sz; r[2][1] = cx * sy * sz - sx * cz; r[2][2] = cx * cy; memcpy(r[3], q, 12);
        for(int j = 0; j < 4; j++) for(int k = 0; k < 3; k++) out[i][j][k] = r[j][0] * m[0][k] + r[j][1] * m[1][k] + r[j][2] * m[2][k] + (j == 3 ? m[3][k] : 0);
    }
}
#endif
