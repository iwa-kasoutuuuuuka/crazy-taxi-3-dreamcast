/* yard_ref.h - 街に置かれた運搬車と操車場の列車(CT3 Xbox default.xbe): 斜面になる運搬車 0x32EE0(3都市で23台)、AC の列車 0x38240(3編成)、LV のミラーボールの光の筋 0x30550。説明: docs/RAIL.md
 * どちらも絵だけ。運搬車の斜面は衝突ファイルの側にある。データは .ral の線の表のすぐ後ろ(tools/dc/convert_rail.py yard)。C99、float のみ。1ステップ=1/60秒 */
#ifndef YARD_REF_H
#define YARD_REF_H
#include <stdint.h>
#include <string.h>
#include <math.h>

typedef struct { uint32_t magic; int32_t size, ramps, lines; } YardHead;       /* "CTYD"。後ろに YardRamp、YardLine、点(float3)が続く */
typedef struct { float p[3]; int32_t r[3]; } YardRamp;
typedef struct { int32_t first, n, dir, lo, hi; } YardLine;
#define YARD_TRAINS 3
#define YARD_CARS 3
#define YARD_BEAMS 10
#define YARD_NEAR 4e6f          /* 0x189D54: 水平に2000まで */
typedef struct { int32_t at, wait, dir; float speed, d; } YardTrain;           /* 0x223610、0x48 バイトごと */
typedef struct { const YardHead *h; const YardRamp *ramp; const YardLine *line; const float *pt; YardTrain t[YARD_TRAINS]; int32_t near; uint32_t seed; YardRamp beam[YARD_BEAMS]; uint8_t colour[YARD_BEAMS]; } Yard;

static inline int yardRand(Yard *y) { y->seed = y->seed * 0x41c64e6du + 0x3039u; return (int)(y->seed >> 16 & 0x7fff); }        /* 0xE581F */
static inline int yardWait(Yard *y) { return (yardRand(y) % 60 + 10) * 60; }
static void yardReset(Yard *y) {                                               /* 0x382B8: カメラが遠い間 */
    for(int i = 0; i < y->h->lines; i++) {
        YardTrain *t = &y->t[i]; const YardLine *l = &y->line[i];
        t->wait = yardWait(y); t->speed = 3.0f; t->d = 0.0f;
        if(l->dir == 1) { t->at = l->hi; t->dir = -1; } else { t->at = l->lo; t->dir = 1; }
    }
}
/* h = 表の先頭、left = そこからファイルの終わりまで。戻り値 0 = 無い */
static int yardInit(Yard *y, const void *h, uint32_t left, uint32_t seed) {
    memset(y, 0, sizeof(*y));
    const YardHead *q = (const YardHead *)h;
    if(left < sizeof(*q) || memcmp(h, "CTYD", 4) || (uint32_t)q->size > left || q->lines > YARD_TRAINS) return 0;
    y->h = q; y->ramp = (const YardRamp *)(q + 1); y->line = (const YardLine *)(y->ramp + q->ramps); y->pt = (const float *)(y->line + q->lines); y->seed = seed;
    yardReset(y);
    if(!q->lines) for(int i = 0; i < YARD_BEAMS; i++) {                          /* 0x304A0: 球に固定された向き。元は続けて2回引き、点滅用の値は使わない */
        y->beam[i].r[0] = (int32_t)((float)yardRand(y) * (180.0f / 32767.0f) * (65536.0f / 360.0f) + 0.5f) & 0xffff;
        y->beam[i].r[1] = (int32_t)((float)yardRand(y) * (360.0f / 32767.0f) * (65536.0f / 360.0f) + 0.5f) & 0xffff;
        y->colour[i] = (uint8_t)(yardRand(y) % 3); yardRand(y); yardRand(y);
    }
    return 1;
}
static float yardSeg(const Yard *y, const YardLine *l, int at, const float **a, float v[3]) {
    const float *p = y->pt + 3 * (l->first + at % l->n), *q = y->pt + 3 * (l->first + (at + 1) % l->n);
    for(int k = 0; k < 3; k++) v[k] = q[k] - p[k];
    *a = p;
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}
static void yardMove(const Yard *y, const YardLine *l, int32_t *at, float *d, float by) {      /* 0x34DA0 */
    const float *p; float v[3], len;
    *d += by;
    if(*d < 0.0f) for(int i = 0; i < 100 && *d < 0.0f; i++) { if(--*at < 0) *at = l->n - 1; *d += yardSeg(y, l, *at, &p, v); }
    else for(int i = 0; i < 100 && (len = yardSeg(y, l, *at, &p, v)) <= *d; i++) { ++*at; *d -= len; }
}
static void yardStep(Yard *y, const float eye[3]) {
    float x = eye[0] - 8500.0f, z = eye[2] + 7500.0f;                          /* 0x1C4350 */
    if(!y->h || !y->h->lines) return;
    y->near = x * x + z * z <= YARD_NEAR;
    if(!y->near) { yardReset(y); return; }
    for(int i = 0; i < y->h->lines; i++) {
        YardTrain *t = &y->t[i]; const YardLine *l = &y->line[i];
        if(t->wait) { t->wait--; continue; }
        yardMove(y, l, &t->at, &t->d, (float)t->dir * t->speed);
        if(l->dir == 1) {                                                       /* 出る時は最初から速さ3で、hi の駅へ入る時に減速 */
            if(t->dir == 1) { if(t->at <= l->lo) t->speed += 0.005f; if(t->at >= l->hi) { t->dir = -1; t->speed = 3.0f; t->d = 0.0f; t->wait = yardWait(y); } }
            else if(t->at <= l->lo && (t->speed -= 0.005f) < 0.0f) { t->dir = 1; t->speed = 0.0f; t->wait = yardWait(y); }
        } else if(t->dir == -1) { if(t->at >= l->hi) t->speed += 0.005f; if(t->at <= l->lo) { t->dir = 1; t->speed = 3.0f; t->d = 0.0f; t->wait = yardWait(y); } }
        else if(t->at >= l->hi && (t->speed -= 0.005f) < 0.0f) { t->dir = -1; t->speed = 0.0f; t->wait = yardWait(y); }
    }
}
/* 列車 i の車両 k の行列(3軸と位置)。2倍の大きさはモデルの側に入っている */
static void yardCar(const Yard *y, int i, int k, float m[4][3]) {
    float p[2][3];
    for(int e = 0; e < 2; e++) {                                                /* 0x34F70: 340 ごとの点 */
        int32_t at = y->t[i].at; float d = y->t[i].d, v[3], len; const float *a;
        yardMove(y, &y->line[i], &at, &d, (float)(k + e) * 340.0f);
        len = yardSeg(y, &y->line[i], at, &a, v); len = len > 0.0f ? d / len : 0.0f;
        for(int c = 0; c < 3; c++) p[e][c] = a[c] + v[c] * len;
    }
    float x = p[1][0] - p[0][0], z = p[1][2] - p[0][2], l = sqrtf(x * x + z * z);
    if(l > 0.0f) { x /= l; z /= l; } else z = -1.0f;
    m[0][0] = -z; m[0][1] = 0.0f; m[0][2] = x; m[1][0] = m[1][2] = 0.0f; m[1][1] = 1.0f; m[2][0] = -x; m[2][1] = 0.0f; m[2][2] = -z;
    m[3][0] = p[0][0] + x * 170.0f; m[3][1] = p[0][1]; m[3][2] = p[0][2] + z * 170.0f;
}
static int yardRampNear(const YardRamp *r, const float eye[3]) { float x = eye[0] - r->p[0], z = eye[2] - r->p[2]; return x * x + z * z < YARD_NEAR; }
static void yardRamp(const YardRamp *r, float m[4][3]) {                       /* 0x1A220: Z、X、Y の順 */
    float s[3], c[3];
    for(int k = 0; k < 3; k++) { float a = (float)(int16_t)r->r[k] * (3.14159265f / 32768.0f); s[k] = sinf(a); c[k] = cosf(a); m[3][k] = r->p[k]; }
    m[0][0] = c[2] * c[1] + s[2] * s[0] * s[1]; m[0][1] = s[2] * c[0]; m[0][2] = -c[2] * s[1] + s[2] * s[0] * c[1];
    m[1][0] = -s[2] * c[1] + c[2] * s[0] * s[1]; m[1][1] = c[2] * c[0]; m[1][2] = s[2] * s[1] + c[2] * s[0] * c[1];
    m[2][0] = c[0] * s[1]; m[2][1] = -s[0]; m[2][2] = c[0] * c[1];
}
/* 0x30550: 球 (RotZ t*200、RotY t*100) と一緒に回る光の筋 i。戻り値 0 = 下向きで描かない */
static int yardBeam(const Yard *y, int i, uint32_t frame, float m[4][3]) {
    YardRamp ball = { { -750.0f, 360.0f, 770.0f }, { 0, (int32_t)(frame * 100 & 0xffff), (int32_t)(frame * 200 & 0xffff) } };
    float a[4][3], b[4][3];
    yardRamp(&y->beam[i], a); yardRamp(&ball, b); memcpy(m[3], ball.p, 12);
    for(int k = 0; k < 3; k++) for(int c = 0; c < 3; c++) m[k][c] = a[k][0] * b[0][c] + a[k][1] * b[1][c] + a[k][2] * b[2][c];
    return m[1][1] > -0.1f;
}
#endif
