/* sea_ref.h - 街の細かい物(CT3 Xbox default.xbe): 水中を泳ぐ魚 24 匹 0x361E0(状態 0x325F0 0x32650 0x32B70)と、SMALL APPLE の時計台の針 0x30F80(針の形も魚)、首長竜、シャチ、海亀、クジラ、シーラカンス。どれも絵だけ。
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
/* 骨の行列。m = 体、ch = モーション(位置は長さ、角度は度)。base の印の骨は位置も持ち、体に付く。ほかは前の骨の先 LONG に付く */
static void seaBones(const float root[4][3], const float *ch, int n, const float *LONG, uint32_t based, float out[][4][3]) {
    const float *c = ch; float m[4][3];
    for(int i = 0; i < n; i++) {
        float r[4][3], q[3] = { LONG[i], 0, 0 };
        memcpy(m, i < 2 || based >> i & 1 ? root : (const float (*)[3])out[i - 1], sizeof(m));
        if(based >> i & 1) { float p[3]; for(int k = 0; k < 3; k++) p[k] = c[0] * m[0][k] + c[1] * m[1][k] + c[2] * m[2][k] + m[3][k]; memcpy(m[3], p, 12); c += 3; }
        const float d = 3.14159265f / 180.0f, sx = sinf(c[0] * d), cx = cosf(c[0] * d), sy = sinf(c[1] * d), cy = cosf(c[1] * d), sz = sinf(c[2] * d), cz = cosf(c[2] * d); c += 3;
        r[0][0] = cy * cz; r[0][1] = cy * sz; r[0][2] = -sy; r[1][0] = sx * sy * cz - cx * sz; r[1][1] = sx * sy * sz + cx * cz; r[1][2] = sx * cy;
        r[2][0] = cx * sy * cz + sx * sz; r[2][1] = cx * sy * sz - sx * cz; r[2][2] = cx * cy; memcpy(r[3], q, 12);
        for(int j = 0; j < 4; j++) for(int k = 0; k < 3; k++) out[i][j][k] = r[j][0] * m[0][k] + r[j][1] * m[1][k] + r[j][2] * m[2][k] + (j == 3 ? m[3][k] : 0);
    }
}
/* 0x88F90: 首と尾は前の骨の先に、ひれ4枚は体に付く */
static void nessBones(const float root[4][3], const float ch[NESS_CH], float out[NESS_BONES][4][3]) {
    static const float LONG[NESS_BONES] = { 0, 22.507799f, 26.941799f, 23.015200f, 23.042601f, 20.806000f, 15.405200f, 29.378201f, 36.808701f, 29.893200f, 19.942400f, 22.132601f, 24.000000f, 38.006401f };
    seaBones(root, ch, NESS_BONES, LONG, 0x3C103, out);
}

/* 体の位置と向き(行 = 右、上、前、位置)、モーションの時計(0x95F00: 進めて、終わりで 0 に戻る)、速さ */
typedef struct { float m[4][3], time, rate, speed; } Beast;
static const float beastEnd[4] = { 68, 200, 136, 120 };                                 /* シャチ、海亀、クジラ、シーラカンス */
static const uint32_t beastMotion[4] = { 0x24250C, 0x241F2C, 0x242134, 0x2428F4 };
enum { BEAST_ORCA, BEAST_TURTLE, BEAST_WHALE, BEAST_COEL };
static void beastClock(Beast *b, int kind) { b->time += b->rate; if(b->time >= beastEnd[kind]) b->time -= beastEnd[kind]; }
static void beastClear(Beast *b) { memset(b, 0, sizeof(*b)); b->m[0][0] = b->m[1][1] = b->m[2][2] = 1.0f; }
static void beastTurn(Beast *b, int k) { const float a = (float)k * (3.14159265f / 32768.0f), sn = sinf(a), cs = cosf(a); for(k = 0; k < 3; k++) seaTurn(sn, cs, b->m[k], b->m[k]); }
static int beastAngle(float c) { return (int)(acosf(c > 1 ? 1 : c < -1 ? -1 : c) * (32768.0f / 3.14159265f)); }
static float beastDot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float beastFlat(float v[3]) { v[1] = 0; float l = sqrtf(v[0] * v[0] + v[2] * v[2]); if(l > 0) { v[0] /= l; v[2] /= l; } return l; }
/* 模型の部品と骨。戻り値は骨の数 */
static int beastBones(const Beast *b, int kind, const float *ch, float out[6][4][3]) {
    static const float LONG[4][6] = { { 0, 12.887600f, 8.798300f, 11.399100f, 9.219500f, 10.475200f }, { 0 }, { 0, 139.584000f, 103.585200f, 106.291000f, 110.877400f }, { 0, 3.439500f, 4.734000f, 3.603600f, 4.120400f, 5.463400f } };
    int n = kind == BEAST_WHALE ? 5 : 6;
    if(kind == BEAST_TURTLE) {                                                          /* 0x89890: 胴 0x18E、ひれ 0x190、0x18F */
        static const float at[2][3] = { { -4.0f, 0.4f, 7.5f }, { 4.0f, 0.4f, 7.5f } }; static const float none[1] = { 0 }; float c[6];
        seaBones(b->m, ch, 1, none, 1, out);
        for(int i = 0; i < 2; i++) { memcpy(c, at[i], 12); memcpy(c + 3, ch + 6 + 3 * i, 12); seaBones((const float (*)[3])out[0], c, 1, none, 1, out + 1 + i); }
        return 3;
    }
    seaBones(b->m, ch, n, LONG[kind], kind == BEAST_WHALE ? 7 : 11, out);
    return n;
}

/* 0x3A0F0 0x33E00 0x33E60: シャチ。WEST COAST の海 (7430, -1251, 13740) から 6000 以内にタクシーがいる間、タクシーの 100 先を追う。
 * 1 = 描く(タクシーが水の中、カメラが水面の下)。描いた後に beastClock */
typedef struct { int32_t on, angle; Beast b; } Orca;
typedef void (*SeaWalls)(void *user, float p[3], float r);                              /* 0x28540 */
static int orcaStep(Orca *s, const float car[3], const float ahead[3], const float eye[3], int wet, float water, SeaWalls walls, void *user) {
    float x = car[0] - 7430.0f, z = car[2] - 13740.0f;
    if(x * x + z * z >= 3.6e7f) { s->on = 0; return 0; }
    if(!s->on) { beastClear(&s->b); s->angle = 0; s->b.m[3][0] = 7430.0f; s->b.m[3][1] = -1251.0f; s->b.m[3][2] = 13740.0f; s->b.rate = 0.4f; }
    s->on = 1;
    if(!wet || eye[1] >= water) return 0;
    Beast *b = &s->b;
    if(water - car[1] > 30.0f) {
        const int a = (int)(atan2f(car[0] + 100.0f * ahead[0] - b->m[3][0], car[2] + 100.0f * ahead[2] - b->m[3][2]) * (32768.0f / 3.14159265f));
        const uint32_t up = (uint32_t)(a - s->angle) & 0xffff, down = (uint32_t)(s->angle - a) & 0xffff;       /* 0x71FF0: 近い方へ 1/100 ずつ */
        if(up < down) s->angle += (int)((float)up * 0.01f); else s->angle -= (int)((float)down * 0.01f);
        const float v = (a > s->angle ? a - s->angle : s->angle - a) > 0x2000 ? 0.4f : 1.0f;
        if(v > b->speed) b->speed += 0.02f; else if(v < b->speed) b->speed -= 0.02f;
    }
    else if(b->speed > 0) b->speed -= 0.02f;                                            /* 水面の近くの車は追わない */
    else { b->speed = 0; if((int)b->time != 10) b->time += 0.1f; }
    const float a = (float)(s->angle & 0xffff) * (3.14159265f / 32768.0f), sn = sinf(a), cs = cosf(a);
    b->m[3][0] += sn * b->speed; b->m[3][2] += cs * b->speed;
    if(walls) walls(user, b->m[3], 21.0f);
    b->rate = b->speed; b->m[0][0] = b->m[2][2] = cs; b->m[0][2] = -sn; b->m[2][0] = sn;
    return 1;
}

/* 0x36D80 0x33750 0x337B0 0x36E20 0x37100: 海亀 6 匹。SMALL APPLE の海(水面 -20)。カメラの横に出て、カメラの前へ泳ぐ */
#define TURTLES 6
typedef struct { int32_t state, timer, lost; Beast b; } Turtle;
typedef struct { Turtle t[TURTLES]; uint32_t seed; } Turtles;
static void turtleReset(Turtles *s) { for(int i = 0; i < TURTLES; i++) { s->t[i].state = s->t[i].timer = s->t[i].lost = 0; beastClear(&s->t[i].b); } }
/* 1ステップ(タクシーが水の中、カメラが水面の下の時)。戻り値: ビット i = i 番を描く */
static int turtleStep(Turtles *s, const float car[3], const float eye[3], const float fwd[3], const float rgt[3], float fov, float water, SeaGround ground, void *user) {
    int out = 0; const float d = 4.0f * sqrtf((eye[0] - car[0]) * (eye[0] - car[0]) + (eye[1] - car[1]) * (eye[1] - car[1]) + (eye[2] - car[2]) * (eye[2] - car[2]));
    for(int i = 0; i < TURTLES; i++) {
        Turtle *t = &s->t[i]; Beast *b = &t->b; float far = d + 30.0f * (float)i, v[3], y; int k;
        if(!t->state) { t->timer = (i + 2) * 60; t->state = 1; continue; }
        if(t->state == 1) {
            if(--t->timer > 0) continue;
            float a = (float)(int)(fov * 0.6f * (65536.0f / 360.0f) + 0.5f) * (3.14159265f / 32768.0f), sn, cs, p[3];
            s->seed = s->seed * 0x41c64e6du + 0x3039u; if(!(s->seed >> 16 & 1)) a = -a;
            sn = sinf(a); cs = cosf(a); a = b->time; beastClear(b); b->time = a;
            for(k = 0; k < 3; k++) p[k] = eye[k] + far * (fwd[k] * cs - rgt[k] * sn);
            p[1] += 10.0f; k = ground(user, p, &y); y += 10.0f * (float)i + 70.0f;              /* 元は 10 上の地面まで見る */
            if(k != 14 || y >= water) continue;
            b->m[3][0] = p[0]; b->m[3][1] = y; b->m[3][2] = p[2]; b->time = 0; b->rate = 0.5f;
            for(k = 0; k < 3; k++) v[k] = eye[k] + far * fwd[k] - b->m[3][k];
            beastFlat(v); memcpy(b->m[2], v, 12); b->m[0][0] = v[2]; b->m[0][1] = 0; b->m[0][2] = -v[0];
            t->state = 2; continue;
        }
        for(k = 0; k < 3; k++) v[k] = eye[k] + far * fwd[k] - b->m[3][k];
        if(beastFlat(v) > 0.01f) {                                                      /* 遅い時ほど大きく曲がる */
            k = beastAngle(beastDot(v, b->m[2])); if(k > 256) k = 256;
            k = (int)((0.4f - b->speed) * (float)k * 2.5f); if(k < 0) k = 0;
            beastTurn(b, beastDot(v, b->m[0]) < 0 ? -k : k);
        }
        if(b->time < 25.0f) b->speed *= 0.975f; else if(b->time < 30.0f) b->speed += 0.03f; else b->speed *= 0.9975f;      /* ひれで1回かく */
        for(k = 0; k < 3; k++) v[k] = b->m[3][k] + b->speed * b->m[2][k];
        if(ground(user, v, &y) == 14 && y < water) memcpy(b->m[3], v, 12);
        out |= 1 << i;
        for(k = 0; k < 3; k++) v[k] = b->m[3][k] - eye[k];
        if(beastDot(v, fwd) >= 0) t->lost = 0; else if(++t->lost > 300) t->state = 3;   /* 5秒続けて後ろなら出直す。3 = この1コマを描いてから */
    }
    return out;
}
/* 描いた後 */
static void turtleClock(Turtles *s, int drawn) {
    for(int i = 0; i < TURTLES; i++) { if(drawn >> i & 1) beastClock(&s->t[i].b, BEAST_TURTLE); if(s->t[i].state == 3) { s->t[i].state = s->t[i].timer = s->t[i].lost = 0; beastClear(&s->t[i].b); } }
}

/* 0x37450 0x37500 0x37660: クジラ。SMALL APPLE の海の決まった線(ベジエ4本、0x1C6460)を往復する。水に入るたびに、タクシーから遠い方の端から始まる */
typedef struct { int32_t state, ahead, spray; float u, du; Beast b; } Whale;
static const float whaleLine[4][4][2] = {                                               /* x、z。y は全部 -80 */
    { { 1925.3580322265625f, 7674.06005859375f }, { 2251.74755859375f, 8464.1328125f }, { 1728.259033203125f, 9109.0498046875f }, { 1261.0811767578125f, 9500.7392578125f } },
    { { 1261.0811767578125f, 9500.7392578125f }, { -576.6909790039062f, 9679.677734375f }, { -1502.4945068359375f, 9709.14453125f }, { -2284.695068359375f, 9382.6279296875f } },
    { { -2284.695068359375f, 9382.6279296875f }, { -4423.9404296875f, 7746.02978515625f }, { -5380.0107421875f, 7656.47265625f }, { -6858.14306640625f, 6225.82861328125f } },
    { { -6858.14306640625f, 6225.82861328125f }, { -7175.78076171875f, 5576.57421875f }, { -7242.7880859375f, 4565.224609375f }, { -6711.77294921875f, 4208.5419921875f } } };
/* 1ステップ(タクシーが水の中、カメラが水面の下の時)。1 = 描く。spray: 尾をふる間、4コマに1回 泡を出す(0x33B80) */
static int whaleStep(Whale *s, const float car[3]) {
    Beast *b = &s->b; const float *p0 = whaleLine[0][0], *p1 = whaleLine[3][3];
    if(!s->state) {
        const float y = (car[1] + 80.0f) * (car[1] + 80.0f), a = (car[0] - p0[0]) * (car[0] - p0[0]) + (car[2] - p0[1]) * (car[2] - p0[1]) + y, c = (car[0] - p1[0]) * (car[0] - p1[0]) + (car[2] - p1[1]) * (car[2] - p1[1]) + y;
        beastClear(b); s->state = 1; s->ahead = a > c; s->u = a > c ? 0.1f : 3.9f; s->du = a > c ? 0.0003f : -0.0003f; s->spray = 0;
        b->m[3][0] = a > c ? p0[0] : p1[0]; b->m[3][1] = -80.0f; b->m[3][2] = a > c ? p0[1] : p1[1]; b->rate = 0.2f;
        return 0;
    }
    const float t = b->time; float v[3]; int k;
    s->spray = (t >= 27.0f && t < 45.0f) || (t >= 80.0f && t < 98.0f);
    if(s->spray) s->du += s->ahead ? 3.000000106112566e-06f : -3.000000106112566e-06f; else s->du *= t < 27.0f ? 0.975f : 0.9975f;
    if(s->du > 0.0003f) s->du = 0.0003f; else if(s->du < -0.0003f) s->du = -0.0003f;
    k = (int)s->u; k = k < 0 ? 0 : k > 3 ? 3 : k;
    float f = s->u - (float)k; if(f < 0) f = 0; else if(f > 1) f = 1;                    /* 0x337D0 0x96600 */
    const float g = 1.0f - f; const float (*p)[2] = whaleLine[k];
    for(k = 0; k < 2; k++) v[2 * k] = g * g * g * p[0][k] + 3.0f * f * g * g * p[1][k] + 3.0f * f * f * g * p[2][k] + f * f * f * p[3][k] - b->m[3][2 * k];
    s->u += s->du; if(s->u >= 4.0f) s->ahead = 0; else if(s->u <= 0) s->ahead = 1;
    const float w[2] = { v[0], v[2] };
    if(beastFlat(v) > 0.1f) {
        k = beastAngle(beastDot(v, b->m[2])) / 10; if(k > 64) k = 64;
        beastTurn(b, beastDot(v, b->m[0]) < 0 ? -k : k);
        b->m[3][0] += 0.6f * w[0]; b->m[3][2] += 0.6f * w[1];
    }
    return 1;
}
/* 0x33B80 0x33850: クジラの胸びれと頭の泡と水煙。90 コマ、水面で消える。小さい向きの乱れは簡単にした */
#define WHALE_FOAM 72
typedef struct { struct { float p[3], v[3], size; int32_t age, kind; } f[WHALE_FOAM]; int32_t n; uint32_t seed; } WhaleFoam;       /* kind: -1 泡、0..3 水煙の絵 */
static int foamRand(WhaleFoam *s) { s->seed = s->seed * 0x41c64e6du + 0x3039u; return (int)(s->seed >> 16 & 0x7fff); }
static void foamStep(WhaleFoam *s, float water) {
    int n = 0;
    for(int i = 0; i < s->n; i++) {
        for(int k = 0; k < 3; k++) s->f[i].v[k] *= 0.95f;
        s->f[i].v[0] += 0.0006f * ((float)(foamRand(s) & 511) * (1.0f / 511.0f)); s->f[i].v[1] += 0.025f; s->f[i].v[2] += 0.0006f * ((float)(foamRand(s) & 511) * (1.0f / 511.0f));
        for(int k = 0; k < 3; k++) s->f[i].p[k] += s->f[i].v[k];
        if(++s->f[i].age <= 90 && s->f[i].p[1] <= water) s->f[n++] = s->f[i];
    }
    s->n = n;
}
static void foamMake(WhaleFoam *s, const float bone[][4][3]) {
    static const float at[3][3] = { { 30.5f, 11.0f, 115.5f }, { -30.5f, 11.0f, 115.5f }, { 0, 10.3f, -5.7f } }; static const uint8_t from[3] = { 0, 0, 1 }; static const int8_t dir[3][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 } };
    for(int i = 0; i < 3 && s->n < WHALE_FOAM; i++) {
        const float (*m)[3] = bone[from[i]], v = 0.5f + 0.1f * (float)(foamRand(s) & 15); float d[3]; int k;
        for(k = 0; k < 3; k++) d[k] = (float)dir[i][k] + 0.05f * ((float)(foamRand(s) & 1023) * (2.0f / 1023.0f) - 1.0f);
        for(k = 0; k < 3; k++) { s->f[s->n].p[k] = at[i][0] * m[0][k] + at[i][1] * m[1][k] + at[i][2] * m[2][k] + m[3][k]; s->f[s->n].v[k] = v * (d[0] * m[0][k] + d[1] * m[1][k] + d[2] * m[2][k]); }
        s->f[s->n].size = 2.0f + (float)(foamRand(s) & 15) * 0.13333334f; k = foamRand(s) & 15; s->f[s->n].kind = k < 12 ? -1 : k - 12; s->f[s->n++].age = 0;
    }
}
/* 大きさ(1 = 泡の直径、水煙は 10 倍)と濃さ */
static float foamLook(const WhaleFoam *s, int i, float *a) {
    const float k = (float)s->f[i].age * (1.0f / 45.0f);
    if(s->f[i].kind < 0) { *a = 1.0f; return s->f[i].size; }
    if(k < 1.0f) { *a = k; return k * s->f[i].size; }
    *a = 2.0f - k; return s->f[i].size;
}

/* 0x341D0 0x34270 0x34420: シーラカンス。GLITTER OASIS の湖の深い所。カメラが (-8400, -11900) から 7000 以内にいる間、区画の中央を結ぶ B スプラインの上を泳ぐ */
typedef struct { int32_t on, timer, seg; float s, top, p[16][3], len[16]; uint32_t seed; Beast b; } Coel;
static const float coelPoint[8][2] = { { -13886.133f, -11328.111f }, { -11641.891f, -12420.488f }, { -8850.9707f, -10966.507f }, { -7219.1895f, -10843.327f }, { -5398.5969f, -10802.652f }, { -9537.5752f, -12774.522f }, { -7437.8591f, -12782.422f }, { -5808.1572f, -12563.163f } };            /* 0x1C64D8 の区画の中央 */
static int coelRand(Coel *s) { s->seed = s->seed * 0x41c64e6du + 0x3039u; return (int)(s->seed >> 16 & 0x7fff); }
static void coelCoef(const Coel *s, int seg, float m[3][4]) {                           /* 0x580A0: t の3次、2次、1次、0次の係数 */
    const float *a = s->p[seg & 15], *b = s->p[(seg + 1) & 15], *c = s->p[(seg + 2) & 15], *d = s->p[(seg + 3) & 15];
    for(int k = 0; k < 3; k++) { m[k][0] = (d[k] - a[k]) * (1.0f / 6.0f) + (b[k] - c[k]) * 0.5f; m[k][1] = (a[k] + c[k]) * 0.5f - b[k]; m[k][2] = (c[k] - a[k]) * 0.5f; m[k][3] = (a[k] + 4.0f * b[k] + c[k]) * (1.0f / 6.0f); }
}
static void coelAt(const float m[3][4], float t, float p[3]) { for(int k = 0; k < 3; k++) p[k] = ((m[k][0] * t + m[k][1]) * t + m[k][2]) * t + m[k][3]; }
static float coelLong(const float m[3][4], float t) {                                   /* 0x57F50: 0..t の長さ、10 等分のシンプソン */
    float h = t * 0.1f, sum = 0;
    for(int i = 0; i <= 10; i++) { const float u = h * (float)i; float q = 0; for(int k = 0; k < 3; k++) { const float d = (3.0f * m[k][0] * u + 2.0f * m[k][1]) * u + m[k][2]; q += d * d; } sum += sqrtf(q + 1e-12f) * (i == 0 || i == 10 ? 1.0f : i & 1 ? 4.0f : 2.0f); }
    return sum * h * (1.0f / 3.0f);
}
static void coelNew(Coel *s, int at, int area) { s->p[at][0] = coelPoint[area][0]; s->p[at][2] = coelPoint[area][1]; s->p[at][1] = -55.0f - (float)coelRand(s) * 0.009155552834272385f; }
/* 1ステップ。1 = 描く。描いた後に beastClock */
static int coelStep(Coel *s, const float eye[3], SeaGround ground, void *user) {
    float x = eye[0] + 8400.0f, z = eye[2] + 11900.0f, m[3][4], a[3], b[3], g; int i;
    if(x * x + z * z > 4.9e7f) { s->on = 0; return 0; }
    if(!s->on) {
        uint32_t seed = s->seed; memset(s, 0, sizeof(*s)); s->seed = seed; beastClear(&s->b); s->on = 1; s->timer = 600; s->top = 1.0f; s->b.rate = 1.0f;
        int k = coelRand(s) % 8; for(i = 0; i < 16; i++) coelNew(s, i, (i + k) % 8);
        for(i = 0; i < 6; i++) { coelCoef(s, i, m); s->len[i] = coelLong((const float (*)[4])m, 1.0f); }
        return 0;
    }
    if(s->timer < 0) { s->timer = (coelRand(s) % 20 + 10) * 60; s->top = (float)coelRand(s) * 3.0518509447574615e-05f + 0.2f; }
    s->timer--;
    if(s->b.speed < s->top) s->b.speed += 0.01f;
    if(s->b.speed > s->top) s->b.speed -= 0.01f;
    s->b.rate = 3.0f * s->b.speed; s->s += s->b.speed;
    if(s->s >= s->len[s->seg & 15]) {
        s->s -= s->len[s->seg & 15]; s->seg++;
        i = coelRand(s) % 8; coelNew(s, (s->seg + 8) & 15, i);
        coelCoef(s, s->seg + 5, m); s->len[(s->seg + 5) & 15] = coelLong((const float (*)[4])m, 1.0f);
    }
    coelCoef(s, s->seg, m);
    float t = 0.5f, step = 0.5f; const float l = s->len[s->seg & 15], want = s->s / l;   /* 0x57FF0: 長さから場所を、半分ずつ探す */
    for(i = 0; i < 20; i++) { const float q = coelLong((const float (*)[4])m, t) / l; if(q > want + 1e-5f) t -= step; else if(q < want - 1e-5f) t += step; else break; step *= 0.5f; }
    coelAt((const float (*)[4])m, t, a); coelAt((const float (*)[4])m, t + 0.02f, b);
    x = b[0] - a[0]; z = b[2] - a[2];
    if(ground(user, a, &g) != -1 && a[1] - 5.0f < g) a[1] = g + 5.0f;
    if(a[1] > -55.0f) a[1] = -55.0f;
    g = 1.0f / sqrtf(x * x + z * z + 1e-12f); x *= g; z *= g;
    memcpy(s->b.m[3], a, 12); s->b.m[2][0] = x; s->b.m[2][2] = z; s->b.m[0][0] = z; s->b.m[0][2] = -x;
    return 1;
}
#endif
