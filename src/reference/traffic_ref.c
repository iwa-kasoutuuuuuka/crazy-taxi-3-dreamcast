/* Crazy Taxi 3 (Xbox default.xbe) 一般車の参照実装: 出現・線に沿った運転・車線変更・分岐・停止・消滅。
 * 番地は元コード、定数は元コードの値。検証: tools/traf_check.py。説明: docs/TRAFFIC.md
 *
 * 1フレーム(0x246F0 から): 占有表の作成 0x19D70 → 出現 0x86DE0 → 衝突 0x272A0(hit_ref.c) → 車の更新 0x884C0(0x77820 / 0x78020)
 * 別のファイル: 当たりとすれ違い 0x75EF0(drive.c)、置かれた車 0x86690 と CRAZY X 用 0x76580(crazyx_cars.c)、列車と路面電車 0x4CEF0(rail_ref.c)。0x75740 は2個目のパッドで車を動かす開発用で、省いた。
 */
#include <math.h>
#include <string.h>
#include "traffic_ref.h"

#define A2R 9.58738e-05f
#define R2A 10430.378f
#define BIG 3.402823466e38f

/* ---- 表 */
/* 0x12BA98 + 種類*0x94 のうち使う欄 */
static const struct { float mass, axle; uint8_t hull, nVar; const char *pal; } tfType[TF_TYPES] = {
    {1800,14.5f,2,4,"3"},{1800,14.5f,2,4,"3"},{1800,15,3,4,"4"},{2000,15,4,4,"1"},{2000,14.5f,6,4,"4"},
    {1800,14.5f,2,3,"012345"},{1800,15,3,3,"012345"},{2000,15,4,3,"012345"},{2000,14.5f,6,3,"012345"},
    {1600,13.5f,1,0,"012345678"},{1800,14.5f,2,0,"0124567"},{1800,15,3,0,"2356"},{2000,15,4,0,"0234567"},{1800,15,5,0,"01234567"},{2000,14.5f,6,0,"012356"},
    {2300,15.5f,7,3,"012"},{2300,15.5f,8,0,""},{2300,15.5f,9,4,"0123"},{2200,30,10,0,"01235"},
    {8000,36,14,5,""},{8000,33.3f,14,0,""},{8000,28.2f,16,0,""},{8000,33.3f,14,0,""},{8000,42,15,0,""},{10000,32,11,0,"0123"},
    {10000,40,12,0,""},{10000,40,13,0,""},
    {8000,40,20,0,""},{10000,40,21,0,""},{12000,40,22,0,""},{30000,40,20,0,""},{30000,40,21,0,""},{30000,40,20,0,""},{50000,40,22,0,""},{30000,40,20,0,""}};
static const char *const tfPal15[3] = {"012","014","123"};
/* 0x1BFE50 {半幅, 高さ, 前, 後} */
static const float tfHull[23][4] = {{10,11,23.5f,-30},{7.5f,14,20,-19.5f},{8.5f,14.5f,23,-24},{9.5f,14.5f,26,-26},{8.5f,17,23,-24},{8.5f,15.5f,21.5f,-24},{9.5f,18,23,-25},{10,23,20,-28},
    {11,27,27,-30},{12,28,34.5f,-40},{9.5f,14.5f,41,-41},{15,43,43.5f,-45},{16,45,111,-24},{17,41,111,-24},{14.5f,33.4f,55,-71},{14.7f,45.5f,71,-68},{15,39.4f,40,-55},
    {13,35,42,-42},{12.5f,35,79.5f,-79.5f},{15,35,79.5f,-79.5f},{14.5f,33.4f,30,-30},{14.5f,33.4f,40,-45},{14.5f,33.4f,50,-60}};
static const float tfSpeed[16] = {.8333333f,1.157407f,1.851852f,2.777778f,3.472222f,4.166667f,4.62963f,5.555555f,6.481482f,7.407407f,8.333333f};     /* 0x18A780 */
static const uint8_t tfDens[16] = {100,70,50,40,30,20,15,10,7,5,4};     /* 0x18A7AC */
static const uint8_t tfCat[20][2] = {{1,24},{9,10},{19,1},{20,1},{21,1},{22,1},{23,1},{24,1},{9,6},{15,4},{10,5},{9,9},{13,2},{13,5},{9,6},{1,4},{5,4},{27,5},{32,3},{1,1}};     /* 0x12AA10 {先頭, 数} */
static const uint8_t tfMix[3][10][16] = {       /* 0x1C659C */
    {{1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},{2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2},{1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,2},{1,1,1,1,1,1,2,2,2,2,7,7,7,7,7,7},{1,1,2,2,2,2,2,2,7,7,7,7,7,7,7,7},{15,15,15,15,8,8,8,8,8,8,8,8,8,8,8,8}},
    {{16,16,16,8,8,8,8,8,8,8,8,8,8,9,9,9},{16,16,16,8,8,8,8,8,8,8,8,9,9,4,4,4},{11,11,11,11,11,11,11,11,11,11,7,7,7,7,7,7},{10,10,10,10,10,10,10,10,10,10,10,10,10,10,10,10},{12,12,12,12,12,12,12,12,12,12,3,3,3,3,3,3},{10,10,10,10,10,10,10,10,10,10,10,10,3,3,3,3},{10,10,10,10,10,10,10,10,10,10,7,7,7,7,7,7}},
    {{15,15,15,15,8,8,8,8,8,8,8,8,9,9,9,9},{15,15,15,15,15,15,15,8,8,8,8,8,9,9,9,5},{15,15,15,15,15,15,15,8,8,8,8,8,9,9,9,6},{15,15,15,15,15,8,8,8,8,8,9,9,5,5,6,6},{15,15,15,15,15,15,8,8,8,8,8,8,9,9,5,5},{15,15,15,15,15,15,15,8,8,8,9,5,5,5,6,6},{15,15,15,15,15,15,8,8,8,8,8,8,8,8,9,9},{15,15,15,15,15,15,15,15,8,8,8,9,9,9,5,6},{15,15,15,15,15,15,15,15,8,8,8,9,9,9,6,6},{5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5}}};
/* 0x1A6770: 信号のある交差点。{組の区切り(0 = 6,6,1,1  1 = 6,1,6,1), 線14}。0 は空き。AC の負の値(線 289 の点)は、線 289 が無いので省く */
static const uint16_t tfCross[94][15] = {
    {0,1,2,7,8,0,0,49,50,55,56,0,0,0,0},{0,5,6,11,12,0,0,84,83,78,77,0,0,0,0},{0,9,10,15,16,0,0,92,91,86,85,0,0,0,0},
    {0,13,14,0,0,0,0,72,71,66,65,0,0,0,0},{0,68,67,19,20,0,0,61,62,0,0,0,0,0,0},{0,52,51,74,73,0,0,82,81,0,0,0,0,0,0},
    {0,53,54,59,60,0,0,80,79,0,0,0,0,0,0},{0,76,75,70,69,0,0,90,89,0,0,0,0,0,0},{0,57,58,63,64,0,0,88,87,0,0,0,0,0,0},
    {0,241,242,0,0,0,0,96,97,98,135,136,137,0,0},{0,93,94,95,102,103,104,143,144,0,0,0,0,0,0},{0,99,100,101,108,109,110,163,164,0,0,0,0,0,0},
    {0,105,106,107,114,115,116,147,148,0,0,0,0,0,0},{0,111,112,113,120,121,122,23,24,0,0,0,0,0,0},{0,117,118,119,126,127,128,151,152,0,0,0,0,0,0},
    {0,123,124,125,132,133,134,171,172,0,0,0,0,0,0},{0,129,130,131,138,139,140,155,156,0,0,0,0,0,0},{0,153,154,159,160,0,0,141,142,0,0,0,0,0,0},
    {0,157,158,165,166,0,0,161,162,169,170,0,0,0,0},{0,145,146,167,168,0,0,149,150,0,0,0,0,0,0},{0,21,22,0,0,0,0,175,176,193,70,0,0,0,0},
    {0,173,174,179,180,0,0,200,199,0,0,0,0,0,0},{0,177,178,183,184,0,0,204,203,0,0,0,0,0,0},{0,182,181,188,187,0,0,27,28,0,0,0,0,0,0},
    {0,192,191,186,185,0,0,207,208,0,0,0,0,0,0},{0,190,189,196,195,0,0,211,212,0,0,0,0,0,0},{0,197,198,206,205,0,0,201,202,209,210,0,0,0,0},
    {0,245,246,251,252,0,0,254,0,0,0,0,0,0,0},{0,249,250,35,36,0,0,253,0,0,0,0,0,0,0},{0,33,34,39,40,0,0,220,219,230,229,0,0,0,0},
    {0,37,38,43,44,0,0,233,234,239,240,0,0,0,0},{0,41,42,47,48,0,0,221,222,227,228,0,0,0,0},{0,217,218,223,224,0,0,235,236,0,0,0,0,0,0},
    {0,232,231,226,225,0,0,237,238,0,0,0,0,0,0},
    {0,60,62,0,0,0,0,11,8,2,5,0,0,0,0},{0,10,7,3,6,0,0,13,14,0,0,0,0,0,0},{0,59,61,65,63,0,0,16,15,0,0,0,0,0,0},
    {0,56,52,47,40,66,64,1,4,12,9,0,0,0,0},{1,57,53,48,35,31,26,38,78,75,72,91,89,86,67},{1,41,20,0,0,0,0,17,69,83,0,0,0,0,80},
    {1,58,54,49,36,32,27,39,110,108,105,123,121,118,97},{1,43,22,0,0,0,0,18,100,114,0,0,0,0,111},{0,131,129,0,0,0,0,106,102,119,115,0,0,0,0},
    {0,128,126,0,0,0,0,104,99,117,112,0,0,0,0},{0,145,141,139,0,0,0,120,116,0,0,0,0,0,0},{0,30,25,0,0,0,0,152,149,0,0,0,0,0,0},
    {0,151,147,0,0,0,0,144,0,0,0,0,0,0,0},{0,148,150,0,0,0,0,156,0,0,0,0,0,0,0},{0,153,0,0,0,0,0,157,158,0,0,0,0,0,0},
    {0,136,133,0,0,0,0,103,98,0,0,0,0,0,0},
    {0,2,17,0,0,0,0,237,236,0,0,0,0,0,0},{0,93,105,0,0,0,0,154,155,0,0,0,0,0,0},{0,150,151,0,0,0,0,15,30,0,0,0,0,0,0},
    {0,1,16,0,0,0,0,152,153,0,0,0,0,0,0},{0,92,104,0,0,0,0,164,165,160,161,0,0,0,0},{0,37,47,57,0,0,0,167,166,94,106,0,0,0,0},
    {0,171,170,175,174,0,0,3,18,0,0,0,0,0,0},{0,120,129,138,36,46,56,178,179,172,173,0,0,0,0},{0,119,128,137,0,0,0,38,48,58,309,308,307,0,0},
    {0,319,318,315,314,313,0,305,306,0,0,0,0,0,0},{0,35,45,55,0,0,0,40,50,60,122,131,140,0,0},{0,310,311,312,121,130,139,5,20,0,0,0,0,0,0},
    {0,118,127,136,34,44,54,145,147,149,0,0,0,0,0},{0,117,126,135,0,0,0,182,183,184,0,0,0,0,0},{0,188,191,97,109,0,0,194,195,0,0,0,0,0,0},
    {0,8,23,98,110,0,0,99,111,0,0,0,0,0,0},{0,9,24,0,0,0,0,193,192,0,0,0,0,0,0},{0,7,22,0,0,0,0,199,198,228,229,0,0,322,0},
    {0,232,233,231,230,0,0,320,0,0,0,0,0,0,0},{0,203,202,96,108,0,0,10,25,100,112,0,0,321,0},{0,124,133,142,0,0,0,11,26,101,113,0,0,0,0},
    {0,41,51,61,323,0,0,12,27,235,234,0,0,0,0},{0,125,134,143,42,52,62,200,201,6,21,0,0,0,0},{0,43,53,63,0,0,0,207,206,208,209,0,0,0,0},
    {0,303,304,0,0,0,0,298,297,0,0,0,0,0,0},{0,302,301,0,0,0,0,296,295,271,272,0,0,0,0},{0,286,285,284,0,0,0,283,281,282,0,0,0,0,0},
    {0,277,276,275,0,0,0,280,279,278,0,0,0,0,0},{0,250,251,270,269,268,0,258,259,274,273,0,0,0,0},{0,264,263,262,0,0,0,244,245,249,248,0,0,0,0},
    {0,257,256,0,0,0,0,246,247,253,252,0,0,0,0},{0,215,214,0,0,0,0,216,217,0,0,0,0,0,0},{0,14,29,0,0,0,0,218,219,0,0,0,0,0,0},
    {0,13,28,116,0,0,0,102,114,0,0,0,0,0,0},{0,159,158,157,156,0,0,103,115,0,0,0,0,0,0},{0,68,75,82,89,0,0,163,162,0,0,0,0,0,0},
    {0,69,76,83,90,0,0,168,169,0,0,0,0,0,0},{0,70,77,84,91,0,0,316,317,0,0,0,0,0,0},{0,189,190,0,0,0,0,64,71,78,85,0,0,0,0},
    {0,204,205,0,0,0,0,65,72,79,86,0,0,0,0},{0,287,288,289,290,0,0,242,243,267,266,265,0,0,0},{0,66,73,80,87,0,0,212,213,0,0,0,0,0,0},
    {0,33,0,0,0,0,0,223,222,221,220,0,0,0,0},{0,238,239,0,0,0,0,67,74,81,88,0,0,0,0}};
static const uint8_t tfCrossAt[4] = {0,34,50,94};
static const TfVec tfNoPark[3] = {{14374.5f,-1200,11853},{-8133.81f,34.99261f,-8273.8975f},{3047,2,-5497}};     /* 0x1C6440 の先頭。元コードは先頭しか比べない */

/* ---- 計算 */
static TfVec vv(float x, float y, float z) { TfVec v; v.x = x; v.y = y; v.z = z; return v; }
static TfVec vadd(TfVec a, TfVec b) { return vv(a.x+b.x, a.y+b.y, a.z+b.z); }
static TfVec vsub(TfVec a, TfVec b) { return vv(a.x-b.x, a.y-b.y, a.z-b.z); }
static TfVec vmul(TfVec a, float s) { return vv(a.x*s, a.y*s, a.z*s); }
static float vdot(TfVec a, TfVec b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static TfVec vcross(TfVec a, TfVec b) { return vv(a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x); }
static TfVec vnorm(TfVec a) { float d = vdot(a, a); return d > 0 ? vmul(a, 1.f/sqrtf(d)) : a; }
static TfVec vmix(TfVec a, float s, TfVec b, float t) { return vadd(vmul(a, s), vmul(b, t)); }
static float ang(int a) { return (float)(a & 0xffff) * A2R; }
static int rnd(Traffic *t) { t->seed = t->seed*0x41c64e6du + 0x3039u; return (int)(t->seed >> 16 & 0x7fff); }    /* 0x50120 */
static int isgn(int a) { return a > 0 ? 1 : a < 0 ? -1 : 0; }
static int angStep(int a, int b, float k) {     /* 0x501A0: a から b へ近い方向で k 倍 */
    int d = b - a; if (d >= 0x8000 || d <= -0x8000) d += b > a ? -0x10000 : 0x10000; return (int)((float)d * k);
}
static void spin(TfVec *a, TfVec *b, float s, float c) { TfVec o = *a; *a = vmix(o, c, *b, s); *b = vmix(*b, c, o, -s); }   /* a を b の側へ回す */
static void rotX(TfOrient *o, int a) { spin(&o->up, &o->fwd, sinf(ang(a)), cosf(ang(a))); }
static void rotY(TfOrient *o, int a) { TfVec r = vcross(o->up, o->fwd); spin(&o->fwd, &r, sinf(ang(a)), cosf(ang(a))); }
static void rotZ(TfOrient *o, int a) { TfVec r = vcross(o->up, o->fwd); spin(&r, &o->up, sinf(ang(a)), cosf(ang(a))); }
static TfVec toLocal(const TfOrient *o, TfVec v) { return vv(vdot(vcross(o->up, o->fwd), v), vdot(o->up, v), vdot(o->fwd, v)); }
static TfVec toWorld(const TfOrient *o, TfVec v) { return vadd(vmul(vcross(o->up, o->fwd), v.x), vmix(o->up, v.y, o->fwd, v.z)); }

/* ---- 線 */
static TfVec pt(const Traffic *t, int line, int i) {
    const TfLine *l = &t->line[line]; const int16_t *p = t->pt + 3*(l->first + (uint32_t)i);
    return vv(l->org[0] + p[0]*l->scale, l->org[1] + p[1]*l->scale, l->org[2] + p[2]*l->scale);
}
static float dist2(const Traffic *t, int line, int i, TfVec p) { TfVec d = vsub(p, pt(t, line, i)); return vdot(d, d); }
void tfPoint(const Traffic *t, int line, int i, TfVec *out) { *out = pt(t, line, i); }
float tfHalfLength(int type) { const float *h = tfHull[tfType[type].hull]; return (h[2] - h[3])*.5f; }

static void norm(const Traffic *t, int *line, int *idx, int alt) {     /* 0x3B1E0 */
    const TfLine *l = &t->line[*line]; int k = alt;
    if (*idx < 0) { do { if (!l->link[2]) { *idx = 0; return; } *line = l->link[2]; l = &t->line[*line]; *idx += l->n; } while (*idx < 0); return; }
    while (*idx >= l->n) {
        *idx -= l->n; *line = l->link[k & 3];
        if (!*line) { *line = l->link[(alt + 1) & 1]; alt++; k++; }
        l = &t->line[*line];
    }
}
static float nearest(const Traffic *t, int mode, int line, int32_t *idx, TfVec p) {     /* 0x3A7A0。距離の2乗 */
    int n = t->line[line].n, i, f, b; float d, df, db;
    if (mode == 0) {
        for (d = BIG, f = i = 0; i < n; i++) if ((df = dist2(t, line, i, p)) < d) { d = df; f = i; }
        *idx = f; return d;
    }
    f = b = *idx; df = db = dist2(t, line, f, p);
    if (mode == 2) for (;;) { i = b - 1 < 0 ? n - 1 : b - 1; if (!(db > (d = dist2(t, line, i, p)))) break; db = d; b = i; }
    for (;;) { i = f + 1 < n ? f + 1 : 0; if (!(df > (d = dist2(t, line, i, p)))) break; df = d; f = i; }
    if (mode == 2 && db < df) { *idx = b; return db; }
    *idx = f; return df;
}
static void track(const Traffic *t, int mode, int alt, int32_t *line, int32_t *idx, TfVec p) {     /* 0x3AF70 の mode 1, 2 */
    float best = nearest(t, mode, *line, idx, p), d; int32_t j; int l = *line, i = *idx, k = alt, old, guard = 0;
    if (mode == 2) while (i == 0 && guard++ < 8) {
        old = l; l = t->line[l].link[2]; if (l == old || !l) { l = old; break; }
        j = t->line[l].n - 1; d = nearest(t, mode, l, &j, p);
        if (best > d) { best = d; *line = l; *idx = j; }
        i = j;
    }
    while (i == t->line[l].n - 1 && guard++ < 16) {
        old = l; l = t->line[old].link[k & 3];
        if (!l) { l = t->line[old].link[(alt + 1) & 1]; alt++; k++; }
        if (l == old) break;
        j = 0; d = nearest(t, mode, l, &j, p);
        if (best > d) { best = d; *line = l; *idx = j; }
        i = j;
    }
}
static void mark(Traffic *t, int line, int i) { t->occ[t->line[line].occ + (i >> 5)] |= 1u << (i & 31); }      /* 0x85FE0 */
static uint32_t occupied(const Traffic *t, int line, int i, int alt, int count) {      /* 0x86010 */
    int n = count < 0 ? -count : count, sh = n >> 5, k, a = alt, l2; uint32_t r = 0; const TfLine *l = &t->line[line]; const uint32_t *o = t->occ + l->occ;
    if (count >= 0 && i >= 0) for (k = 0; ; ) {         /* 前向き: 線の上の点を32個ずつ見る。結果は1個ずつ見る下の書き方と同じ */
        int m = n - k + 1, left = l->n - i, end;
        if (m > left) m = left;
        for (end = k + m; k < end; ) {
            int b = i & 31, len = 32 - b; uint32_t w = o[i >> 5] >> b;
            if (len > end - k) len = end - k;
            if (len < 32) w &= (1u << len) - 1;
            for (int q = k; w; w >>= 1, q++) if (w & 1) r |= 1u << ((q ? ((q - 1) >> sh) + 1 : 0) & 31);
            k += len; i += len;
        }
        if (k > n) return r;
        l2 = l->link[a & 3]; if (!l2) { alt++; a++; l2 = l->link[alt & 1]; }
        if (!l2) return r;       /* 線0は空。続きが無ければ終わり(3都市のデータでは起きない) */
        i = 0; l = &t->line[l2]; o = t->occ + l->occ;
    }
    for (k = 0; k <= n; k++) {
        if (o[i >> 5] >> (i & 31) & 1) r |= 1u << ((k ? ((k - 1) >> sh) + 1 : 0) & 31);
        if (count >= 0) {
            if (++i < l->n) continue;
            l2 = l->link[a & 3]; if (!l2) { alt++; a++; l2 = l->link[alt & 1]; }
            i = 0;
        } else { if (--i >= 0) continue; l2 = l->link[2]; if (!l2) break; i = t->line[l2].n - 1; }
        l = &t->line[l2]; o = t->occ + l->occ;
    }
    return r;
}
/* occupied() != 0 だけを答える。車を置く時に1ステップで数千回呼ばれる(街へ入った最初のステップで 3 ms)。語ごとに見て、最初の1で終わる */
static int busy(const Traffic *t, int line, int i, int count) {
    int left = (count < 0 ? -count : count) + 1, alt = 0, a = 0, l2, m, b; const TfLine *l = &t->line[line]; const uint32_t *o = t->occ + l->occ;
    if ((count >= 0 && i < 0) || i >= l->n) return occupied(t, line, i, 0, count) != 0;
    if (count >= 0) for (;;) {
        for (m = l->n - i < left ? l->n - i : left, left -= m; m > 0; ) {
            uint32_t w = o[i >> 5] >> (b = i & 31); b = 32 - b;
            if (b > m) w <<= 32 - m;                /* 範囲より上のビットを落とす(m は 1..31) */
            if (w) return 1;
            m -= b; i += b;
        }
        if (left <= 0) return 0;
        l2 = l->link[a & 3]; if (!l2) { alt++; a++; l2 = l->link[alt & 1]; }
        if (!l2) return 0;
        i = 0; l = &t->line[l2]; o = t->occ + l->occ;
    }
    for (;;) {
        for (m = i + 1 < left ? i + 1 : left, left -= m; m > 0; ) {
            uint32_t w = o[i >> 5] << (31 - (b = i & 31)); b++;
            if (b > m) w >>= 32 - m;
            if (w) return 1;
            m -= b; i -= b;
        }
        if (left <= 0) return 0;
        l2 = l->link[2]; if (!l2) return 0;
        l = &t->line[l2]; i = l->n - 1; o = t->occ + l->occ;
    }
}
void tfMark(Traffic *t, int line, int i) { if (line < t->lines) mark(t, line, i < 0 ? t->line[line].n + i : i); }
uint32_t tfOccupied(const Traffic *t, int line, int i, int count) { return line < t->lines ? occupied(t, line, i, 0, count) : 0; }

/* 0x81440 / 0x81530: 信号。車の更新より前に、赤の線の終わりから2番目の点を占有表へ記入する。車はそこを前の車と同じに見て止まる。
 * 周期 781 ステップ、終わりの 179 は全部赤。街の全部の交差点が同時に変わる */
static void signals(Traffic *t) {
    const uint16_t *x = tfCross[tfCrossAt[t->city]], *end = tfCross[tfCrossAt[t->city + 1]]; int red, key, m;
    if (!t->sigLeft) t->sigTurn++;                                  /* 0x8146C */
    red = t->sigLeft > 0 && t->sigLeft < 180;
    key = red ? 1 : t->sigTurn + 2;
    if (key != t->sigKey) for (t->sigKey = key, t->nSig = 0; x < end; x += 15) {        /* 変わった時だけ、赤の点を並べ直す */
        int at[5], n, j, k, go;                    /* 組の先頭 */
        at[0] = 1; at[1] = 7; at[2] = x[0] ? 8 : 13; at[3] = 14; at[4] = 15;
        n = (x[at[0]] != 0) + (x[at[1]] != 0) + (x[at[2]] != 0) + (x[at[3]] != 0);
        go = red || !n ? -1 : t->sigTurn % n;       /* 青の組 */
        for (j = 0; j < n; j++) if (j != go) for (k = at[j]; k < at[j + 1] && x[k]; k++) if (x[k] < t->lines && t->nSig < TF_MAX_SIG) t->sig[t->nSig++] = (uint16_t)(t->line[x[k]].occ*32 + t->line[x[k]].n - 2);
    }
    for (m = 0; m < t->nSig; m++) t->occ[t->sig[m] >> 5] |= 1u << (t->sig[m] & 31);
    if (--t->sigLeft < 0) t->sigLeft = 780;
}

/* ---- 地面 */
static int ground(Traffic *t, TfCar *c, TfVec p, float tol, float *y, TfVec *n) {
    TfVec a, b, d; int l, i; float q, w;
    t->groundCalls++;
    if (t->ground) return t->ground(t->user, &p, tol, y, n);
    l = c->line; i = c->idx + 1; norm(t, &l, &i, (c->flags & TF_NEXT1) != 0);       /* 線の高さと前後の傾きだけを使う */
    a = pt(t, c->line, c->idx); b = pt(t, l, i); d = vsub(b, a); w = d.x*d.x + d.z*d.z;
    if (w < .01f) { *y = a.y; *n = vv(0, 1, 0); return 0; }
    q = ((p.x - a.x)*d.x + (p.z - a.z)*d.z) / w; *y = a.y + d.y*(q < -1.f ? -1.f : q > 1.5f ? 1.5f : q);
    *n = vnorm(vv(-d.x*d.y, w, -d.z*d.y)); return 0;
}
static void align(TfCar *c) {       /* 0x17F20: 上を地面の法線に合わせ、前は面に沿わせる */
    TfVec r = vnorm(vcross(c->normal, c->o.fwd)); c->o.fwd = vcross(r, c->normal); c->o.up = c->normal;
}

/* ---- 出現 */
static TfCar *carNewAt(Traffic *t, int type, int line, TfVec pos, int at) {      /* 0x76090 */
    TfCar *c; int id, r, k; const char *p;
    if (t->count >= t->maxCars || !t->nFree) return 0;
    id = t->freeList[--t->nFree]; t->order[t->count++] = (uint8_t)id; c = &t->car[id]; memset(c, 0, sizeof *c);
    c->serial = t->serial++; c->type = type; c->line = line; c->pos = pos; c->pos.y += 1.f; c->color = c->variant = -1; c->owner = -1;
    p = type == 15 ? tfPal15[t->city] : tfType[type].pal; k = tfType[type].nVar;
    r = -1;
    if (*p || type == 15 || type == 17) {
        int q; r = rnd(t); q = r & 31; if (type == 15 && t->city == 2 && q >= 30) c->color = q - 30; else if (*p) c->color = p[q % (int)strlen(p)] - '0';
        if (type == 15) c->variant = q % 3 + t->city*3; else if (type == 17) c->variant = q % k;
    }
    if (k && type != 15 && type != 17) c->variant = rnd(t) % k;
    c->mass = tfType[type].mass; c->dir = 1; c->normal = c->o.up = vv(0, 1, 0); c->o.fwd = vv(0, 0, 1); c->flags = TF_ALIVE | TF_DYNAMIC | TF_INHIT;
    c->laneTimer = rnd(t) & 0x7ff; c->maxAccel = 0; c->horn = 120;
    if (type <= 5 && (!(rnd(t) & 15) || !type)) c->flags |= TF_FAST;
    c->hit.type = tfType[type].hull; c->hit.o = &c->o; c->hit.pos = c->pos;
    if (line) { if (at >= 0) c->idx = at; else nearest(t, 0, line, &c->idx, c->pos); }
    /* at: pos がその点の時。-1 = 分からない。3都市の全 68745 点で、線を全部調べる元の答えはその点自身(点の間隔は 8 以上、高さの差は 1) */
    return c;
}
static TfCar *carNew(Traffic *t, int type, int line, TfVec pos) { return carNewAt(t, type, line, pos, -1); }
static void carFree(Traffic *t, int k) {    /* k = order の位置 */
    t->freeList[t->nFree++] = t->order[k]; memmove(t->order + k, t->order + k + 1, (size_t)(t->count - k - 1)); t->count--;
}
static void place(Traffic *t, TfCar *c, const int *yaw) {      /* 0x76430 */
    float y; TfVec n; int a = ground(t, c, c->pos, 30.f, &y, &n);
    if (a == -1 || a == 12) c->flags &= ~TF_ALIVE; else { c->normal = n; c->contacts = 5; c->groundY = y; }
    if (yaw) c->o.fwd = vv(sinf(ang(*yaw)), 0, cosf(ang(*yaw)));
    align(c);
}
static void carReady(Traffic *t, TfCar *c) {
    if (t->city == 1 || t->city == 2) c->flags |= TF_LIGHTS;
    c->maxAccel = 1000.f/c->mass*.01f + .06f;
}
static void trailer(Traffic *t, TfCar *c) {     /* 0x4CA40 */
    TfCar *a = carNew(t, 25 + (rnd(t) & 1), c->line, vadd(c->pos, vmul(c->o.fwd, -132.f)));
    if (!a) return;
    a->owner = (int)(c - t->car); a->o = c->o; a->normal = c->normal; a->vel = c->vel; a->flags |= TF_TRAILER;
    if (a->line) a->pos.y = pt(t, a->line, a->idx).y + 1.f; else { float y; TfVec n; if (ground(t, a, a->pos, 30.f, &y, &n) != -1) a->pos.y = y + 1.f; }
    a->hit.pos = a->pos; a->hit.disp = a->vel;
    if (a->line) { int l = a->line, i = a->idx + 1; mark(t, l, a->idx); if (i < t->line[l].n) mark(t, l, i); }
}
static void spawn(Traffic *t, int type, int line, TfVec pos, int at) {     /* 0x77BF0 */
    TfCar *c = carNewAt(t, type, line, pos, at); int l = line, i; float s;
    if (!c) return;
    carReady(t, c); i = c->idx + 3; norm(t, &l, &i, 0); c->target = pt(t, l, i);
    c->o.fwd = vnorm(vsub(c->target, c->pos));
    s = tfSpeed[t->line[line].flags & 15]; if (c->idx > t->line[line].n - 6) s *= .1f;
    c->vel = vmul(c->o.fwd, s*.7f); c->accel += .001f;
    place(t, c, 0); c->flags |= TF_ALIVE; c->hit.pos = c->pos; c->hit.disp = c->vel;
    mark(t, c->line, c->idx);
    if (type == 23) c->flags |= TF_TRAILER;     /* 元コードはここで後ろの部品6個(0x4CC40)も作る。未移植 */
#ifndef TF_NO_TRAILER
    if (type == 24) trailer(t, c);
#endif
}
static void park(Traffic *t, int line, TfVec pos, int at) {        /* 0x85E70, 0x78470: 道端に止まっている車 */
    TfCar *c; TfVec d; int l, i, yaw;
    if (!(t->line[line].flags & 0x2000) || !(t->serial & 0x18)) return;
    d = vsub(pos, tfNoPark[t->city]); if (vdot(d, d) < 100.f) return;
    c = carNewAt(t, 9 + rnd(t) % 10, line, pos, at); if (!c) return;
    c->flags |= TF_PARKED; c->brake = .01f;
    l = line; i = c->idx + 3; norm(t, &l, &i, 0); c->target = pt(t, l, i);
    yaw = (int)(atan2f(c->target.x - c->pos.x, c->target.z - c->pos.z) * R2A);
    d = vv(-50.f*cosf(ang(yaw)), 0, 50.f*sinf(ang(yaw))); c->pos = vadd(c->pos, d); c->target = vadd(c->target, d);
    if ((rnd(t) & 3) && c->type < 15) yaw += 0x1800; else c->flags |= TF_LANE;
    place(t, c, &yaw); c->pos.y = c->groundY; c->hit.pos = c->pos;
    if (!(c->flags & TF_ALIVE)) carFree(t, t->count - 1);
}
static int pickType(Traffic *t, int line) {
    int k = tfMix[t->city][(t->line[line].flags >> 4 & 15) % 10][rnd(t) & 15]; return rnd(t) % tfCat[k][1] + tfCat[k][0];
}
static int trySpawn(Traffic *t, int mode, int line, int i, int gap, int *step, int side, int *left) {      /* 0x86470 */
    int type, from, n = t->line[line].n, cnt; uint32_t o; TfVec p, d;
    if (t->count >= t->maxCars) return 0;
    type = pickType(t, line); if (type >= 19) *step += 6;
    if (mode) {
        cnt = *step + 10; from = i > 10 ? i - 10 : 0;
        if (mode == 2) { int c = 0, k; o = occupied(t, line, n - 20 < 0 ? 0 : n - 20, 0, 20); for (k = 0; k < 20; k++) c += o >> k & 1; if (c >= 5) return 0; }
    } else { from = i + 10 <= n - 1 ? i + 10 : n - 1; cnt = -10 - *step; }
    if (busy(t, line, from, cnt)) return 0;
    p = pt(t, line, i);
    if (mode == 2) { d = vsub(t->player, p); if (t->radius*t->radius*.25f > vdot(d, d)) return 0; }
    if (!*left) *step = gap; else --*left;
    if ((!*left || !side) && i < n - 2) spawn(t, type, line, p, i);
    if (mode != 2 && (!*left || side == 1) && i > 4) park(t, line, p, i);
    return 1;
}
static void spawnAll(Traffic *t) {     /* 0x86DE0: 点15個ごとの区間が半径に入った所へ車を置く */
    uint32_t (*now)[5], (*was)[5]; float r2 = t->radius*t->radius, trip; int line, k, nIn = 0, m; uint16_t in[TF_MAX_LINES];
    t->parity ^= 1; now = t->seg[t->parity]; was = t->seg[t->parity ^ 1];
    /* 遠い線は、center が届くまで動いたかだけを見る。そこまでは now も was も0のまま。3つの差の和は、動いた長さより短くならない(足したのは丸めの分) */
    trip = t->trip + (fabsf(t->center.x - t->trackAt.x) + fabsf(t->center.y - t->trackAt.y) + fabsf(t->center.z - t->trackAt.z))*1.01f + .01f; t->trackAt = t->center;
    if (!(trip < 60000.f)) { trip = 0; for (line = 1; line < t->lines; line++) t->awake[line] = t->calm[line] = 0; }
    t->trip = trip;
    for (line = 1; line < t->lines; line++) {
        if (trip < t->awake[line]) continue;
        const TfLine *l = &t->line[line]; const int16_t *p = t->pt + 3*l->first; uint32_t *b = now[line]; float rr = t->radius + l->radius + 1.f, s = l->scale, x, y, z, edge = 1e12f;
        if (trip < t->calm[line]) {                 /* どの区間も境から遠い: 前と同じ */
            const uint32_t *a = was[line]; if ((b[0] = a[0]) | (b[1] = a[1]) | (b[2] = a[2]) | (b[3] = a[3]) | (b[4] = a[4])) in[nIn++] = (uint16_t)line;
            continue;
        }
        b[0] = b[1] = b[2] = b[3] = b[4] = 0;
        x = l->org[0] - t->center.x; y = l->org[1] - t->center.y; z = l->org[2] - t->center.z;
        if (x*x + y*y + z*z > rr*rr) {              /* 元コードに無い早期判定。結果は同じ */
            if (!(was[line][0] | was[line][1] | was[line][2] | was[line][3] | was[line][4])) t->awake[line] = trip + sqrtf(x*x + y*y + z*z) - rr - 2.f;
            continue;
        }
        if (l->n < 150 && dist2(t, line, 0, t->center) > r2*50.f) continue;
        for (k = 0; k*15 < l->n && k < 160; k++, p += 45) {
            float dx = x + p[0]*s, dy = y + p[1]*s, dz = z + p[2]*s, d; d = dx*dx + dy*dy + dz*dz - r2;
            if (d < 0) b[k >> 5] |= 1u << (k & 31);
            d = fabsf(d); if (d < edge) edge = d;
        }
        edge /= 3.2f*t->radius; if (edge > t->radius) edge = t->radius;       /* |距離 - 半径| はこれより短くない */
        if (l->n >= 150 && edge > 4.f) t->calm[line] = trip + edge - 2.f;
        if (b[0] | b[1] | b[2] | b[3] | b[4]) in[nIn++] = (uint16_t)line;
    }
    for (m = 0; m < nIn; m++) {
        const TfLine *l = &t->line[line = in[m]]; int n = l->n, gap, base, i, step, left, side, pl, pb;
        gap = tfDens[l->flags >> 8 & 15]*(t->city == 1 ? 6 : 2); if (gap > 8) { gap -= t->dens; if (gap < 8) gap = 8; }
        if (l->flags & 0x1000) gap <<= 1;
        for (k = base = 0; base < n && k < 160; k++, base += 15) {
            if (!(now[line][k >> 5] >> (k & 31) & 1)) continue;
            if (k) { pl = line; pb = k - 1; } else { pl = l->link[2]; pb = pl ? (t->line[pl].n/15 >> 5)*32 + ((t->line[pl].n - 1)/15 & 31) : 0; if (pb > 159) pb = 159; }
#define SEEN (now[pl][pb >> 5] >> (pb & 31) & 1)
            if (was[line][k >> 5] >> (k & 31) & 1) {       /* 前から見えている区間: 線の上流の端なら、遠い時だけ補充 */
                if (!SEEN) { step = gap; left = 0; trySpawn(t, 2, line, base, gap, &step, 0, &left); }
                continue;
            }
            if (SEEN) {        /* 0x87353: 進行方向の奥に現れた区間 */
                i = base - 14 > 0 ? 14 : base - 1; step = gap; left = 0;
                if (!(rnd(t) & 15)) { step = 3; left = rnd(t) % 3; }
                side = rnd(t) & 1;
                for (; i >= 0; i--) if (base - i >= n - step || trySpawn(t, 0, line, base - i, gap, &step, side, &left)) i -= step;
            } else {            /* 0x87156 */
                i = base + 14 < n ? 14 : n - 1 - base; step = gap; left = 0;
                if (!(rnd(t) & 15)) { step = 3; left = rnd(t) % 3; }
                side = rnd(t) & 1;
                for (; i >= 0; i--) {
                    int q = base + i, type; TfVec p;
                    if (q < n - step) {
                        if (t->count >= t->maxCars) continue;
                        type = pickType(t, line); if (type >= 19) step += 6;
                        if (busy(t, line, q > 10 ? q - 10 : 0, step + 10)) continue;
                        p = pt(t, line, q);
                        if (!left) step = gap; else left--;
                        if ((!left || !side) && q < n - 2) spawn(t, type, line, p, q);
                        if ((!left || side == 1) && q > 4) park(t, line, p, q);
                    }
                    i -= step;
                }
            }
        }
    }
}

/* ---- 運転 */
static void chooseWay(Traffic *t, TfCar *c) {      /* 0x75460 */
    const TfLine *l = &t->line[c->line]; int lim = l->n - 14, turn;
    if (lim < 2) lim = 2;
    if (c->idx < lim && c->idx > 0) { c->flags &= ~(TF_CHOSEN | TF_NEXT1 | TF_BLINK1 | TF_BLINK2); return; }
    if (c->flags & TF_CHOSEN) return;
    c->flags = (c->flags & ~TF_LANE) | TF_CHOSEN; turn = l->flags >> 16 & 3;
    if (l->link[1] && (rnd(t) & 1)) { c->flags |= TF_NEXT1; turn = l->flags >> 18 & 3; }
    if (turn == 2) c->flags |= TF_BLINK2; else if (turn == 1) c->flags |= TF_BLINK1;
}
static int sideFree(Traffic *t, const TfCar *c, int side, int *out) {
    int32_t i = c->idx; if (i >= t->line[side].n) i = t->line[side].n - 1;   /* 元コードは範囲を調べない */
    nearest(t, 2, side, &i, c->pos); *out = i; return !busy(t, side, i > 2 ? i - 2 : 0, 8);
}
static void changeLane(Traffic *t, TfCar *c) {     /* 0x75520 */
    const TfLine *l = &t->line[c->line]; int side = l->link[3], i, inside = c->idx > 23 && c->idx < l->n - 23;
    if (!(c->flags & TF_LANE)) {
        if (!side) return;
        if (c->flags & TF_FAST) { if (!(c->flags & TF_BRAKE)) return; }
        else { if (c->laneTimer) c->laneTimer--; if (c->laneTimer) return; }
        if (!inside || !sideFree(t, c, side, &i)) return;
        c->flags |= l->flags & 0x4000 ? TF_LANE_R : TF_LANE_L; c->laneTimer = c->flags & TF_FAST ? 360 : 450;
        return;
    }
    if (c->laneTimer) c->laneTimer--;
    if (c->laneTimer == 150) c->laneTimer = 0;
    else if (c->laneTimer < 330 && c->laneTimer > 150 && inside && sideFree(t, c, side, &i)) { c->line = side; c->idx = i; c->laneTimer = 150; }
    if (c->flags & TF_FAST ? c->laneTimer != 0 : c->laneTimer && c->speed >= .462963f) return;
    c->flags &= ~TF_LANE; c->laneTimer = rnd(t) & 0x7ff;
}
static int steerTo(TfCar *c, int *angle) {     /* 0x16CC0 */
    TfVec l = toLocal(&c->o, vsub(c->target, c->pos)); int a = (int)(atan2f(l.x, l.z) * R2A), w; *angle = a;
    w = (int)((float)a * .6f); w = w < -0x1800 ? -0x1800 : w > 0x1800 ? 0x1800 : w; w -= c->steer;
    w = (int)((float)w * (isgn(c->steer) == isgn(w) ? .4f : .5f)); return w < -64 ? -64 : w > 64 ? 64 : w;
}
uint32_t tfHornSound(int type) {               /* 0x1A3608 */
    static const uint8_t T[23] = { 0xd, 0xd, 0xd, 0xe, 0xe, 0xd, 0xd, 0xe, 0xe, 5, 6, 7, 8, 0xb, 0xc, 5, 6, 0xa, 0xa, 0xa, 0xa, 0xa, 9 };
    return type >= 0 && type < 23 ? 0x1020000u | T[type] : 0;
}
static void horn(Traffic *t, TfCar *c, float s) {       /* 0x77766: 自車から800以内で止められている車。待つ時間は 60..571 ステップ */
    if (!(c->hit.dist < 800.f)) return;
    if (s != 0) { c->horn = 120; return; }
    if (--c->horn >= 0) return;
    t->hornSeed = t->hornSeed*0x41c64e6du + 0x3039u; c->horn = (int)(t->hornSeed >> 16 & 0x1ff) + 60; t->honk = (int32_t)(c - t->car) + 1;
}
static void drive(Traffic *t, TfCar *c) {      /* 0x76B30 */
    int alt, l, i, a, reason = 0; float s, d;
    chooseWay(t, c); alt = (c->flags & TF_NEXT1) != 0;
    if (!(c->flags & TF_CHOSEN)) changeLane(t, c);
    track(t, c->idx ? 2 : 1, alt, &c->line, &c->idx, c->pos);
    l = c->line; i = c->idx + 3; if ((c->flags & TF_LANE) && c->laneTimer < 150) i += c->laneTimer >> 4;
    norm(t, &l, &i, alt);
    if (c->dir > 0 && c->stuck >= 0) {
        const TfLine *cl = &t->line[c->line];
        if (i < 1) c->target = pt(t, c->line, cl->n - 1);
        else if (i < 3) {      /* 線と線の間を曲線でつなぐ */
            TfVec e = pt(t, c->line, cl->n - 1), e0 = pt(t, c->line, cl->n - 2), p0 = pt(t, l, 0), p1 = pt(t, l, 1), gap = vsub(p0, e), run = e, b, c1, c2; float k = sqrtf(vdot(gap, gap))*.008333334f, best = BIG, u = .2f, v; int j;
            gap = vmul(gap, .125f); c1 = vadd(e, vmul(vsub(e, e0), k)); c2 = vadd(p0, vmul(vsub(p0, p1), k));
            for (j = 0; j < 4; j++) { TfVec q; run = vadd(run, gap); q = vsub(c->pos, run); d = vdot(q, q); if (!(d < best)) break; best = d; u += .2f; }
            v = 1.f - u; b = vadd(vmix(e, v*v*v, c1, 3.f*v*v*u), vmix(c2, 3.f*v*u*u, p0, u*u*u));      /* 0x96600 */
            c->target = vmix(c->target, .6f, b, .4f);
        } else c->target = vmix(c->target, .6f, pt(t, l, i), .4f);
    } else c->target = vmix(c->target, .7f, pt(t, l, i), .3f);
    c->steer += steerTo(c, &a); c->flags &= ~TF_BRAKE; c->reason = 0;
    if ((c->hit.hit & 1) && (c->o.lateral > .05f || c->o.lateral < -.1f)) c->hitTimer = 180;       /* 自車に当てられた */
    if (c->hitTimer > 0) { c->hitTimer--; c->accel = c->brake = 0; return; }
    if (c->hit.near & 0x10a0001) { c->flags |= TF_BRAKE; reason = 5; }
    else {
        int k = c->type >= 19 ? 9 : 7; uint32_t o = occupied(t, c->line, c->idx, alt, k) >> 1;
        if (o & ((1u << (k >> 1)) - 1)) { c->flags |= TF_BRAKE; reason = 4; }
        else if (o) { c->flags |= TF_BRAKE; reason = c->idx != t->line[c->line].n - 1 ? 3 : 2; }
    }
    if (!reason) {
        if (c->dir > 0) {
            if (c->accel*2.f > fabsf(c->speed)) c->stuck++; else if (c->stuck > 0) c->stuck--; else if (c->stuck < 0) c->stuck++;
            if (c->stuck > 120) c->dir = -1;
            if (a < 0) a = -a;
            if (a > 0x1000) reason = 3; else if (a > 0xd00) reason = 2; else if (a > 0xa00) reason = 1;
            else {      /* 8点先の線の向きと、目標への向きのずれ */
                TfVec p, q; l = c->line; i = c->idx + 8; norm(t, &l, &i, 0); p = pt(t, l, i); i--; norm(t, &l, &i, 0); p = vsub(p, pt(t, l, i)); q = vsub(c->target, c->pos);
                p.y = q.y = 0; d = fabsf(vdot(vnorm(p), vnorm(q))); if (d < .85f) reason = 2; else if (d < .9f) reason = 1;
            }
        } else { if (!c->stuck) { c->dir = 1; c->stuck = -180; } c->stuck--; reason = 6; }
    }
    c->reason = reason; s = tfSpeed[t->line[c->line].flags & 15]; c->wantSpeed = s;
    if (reason >= 2 && reason <= 5) c->stuck = 0;
    switch (reason) {
    case 1: if (s > 2.083333f) s = 2.083333f; break;
    case 2: if (s > 1.388889f) s = 1.388889f; break;
    case 3: s = .6944444f; break;
    case 4: case 5: s = 0; break;
    case 6: s = -.6944444f;
    }
    if ((c->flags & TF_FAST) && reason <= 1) { s *= 1.5f; if (s > 4.62963f) s = 4.62963f; }
    d = fabsf(s - c->speed); c->brake = 0;
    {
        float m = c->maxAccel, inc = m*.03f; if (inc > .0015f) inc = .0015f;
        if (s == 0) { c->accel = 0; c->brake = d > 1.388889f ? m + m : m; }
        else if (s > 0) {
            if (s >= c->speed) { if (m + m > c->accel) c->accel += inc; }
            else if (d < .6944444f) c->accel *= .5f;
            else { c->accel = 0; if (d > 1.388889f) c->brake = m*.5f; }
            if (m + m < c->accel) c->accel = m;
        } else if (d < .6944444f) c->accel -= inc; else c->accel = 0;
    }
    horn(t, c, s);
}

/* ---- 動き */
static void rollOn(TfCar *c) {     /* 0x16E30: 後輪の軸を中心に向きを変え、加速する */
    if (c->steer) {
        float ax = tfType[c->type].axle, r = ax / tanf(ang(c->steer)), s, k; int w = (int)(atan2f(c->speed, fabsf(r)) * R2A); TfVec d;
        if (r < 0) w = -w;
        s = sinf(ang(w)); k = cosf(ang(w)); d = vadd(vmul(vcross(c->o.up, c->o.fwd), ax*s), vmul(c->o.fwd, ax*k - ax));
        c->pos = vadd(c->pos, d); c->vel = vadd(c->vel, vmul(d, c->speed < 0 ? .1f : -.1f)); rotY(&c->o, w);
    }
    c->vel = vadd(c->vel, vmul(c->o.fwd, c->accel));
}
static void bounce(TfCar *c) {     /* 0x177A0 */
    if (c->normal.y > .99999f) c->vel.y *= -.3f; else c->vel = vsub(c->vel, vmul(c->normal, 1.3f*vdot(c->vel, c->normal)));
}
static TfVec turnAbout(TfVec v, TfVec a, float s, float k) { return vadd(vmix(v, k, vcross(a, v), s), vmul(a, vdot(a, v)*(1.f - k))); }
static void tumble(Traffic *t, TfCar *c) {     /* 0x18D73 から: 当てられて転がっている間。箱の8つの角と地面 */
    const float *h = tfHull[tfType[c->type].hull]; float cy = h[1]*.5f, pen = 0, y; TfVec mid = vadd(c->pos, vmul(c->o.up, cy)), sum = vv(0, 0, 0), v, j, n; int i, cnt = 0; uint32_t mask = 0;
    for (i = 0; i < 8; i++) {
        int top = !(i & 2); TfVec p = vv(i < 4 ? h[0] : -h[0], (top ? h[1] : 0) - cy, i & 1 ? h[3] : h[2]);
        if (top) { p.x *= .95f; p.z *= .8f; }
        p = toWorld(&c->o, p); if (p.y > 0 && c->normal.y > .999f) continue;
        p = vadd(p, mid); if (ground(t, c, p, 10.f, &y, &n) == -1 || p.y - y >= 0) continue;
        if (p.y - y < pen) pen = p.y - y;
        sum = vadd(sum, p); c->normal = n; mask |= 1u << (8 - i); cnt++;
    }
    if (cnt) {
        sum = vsub(vmul(sum, 1.f/(float)cnt), mid); c->pos.y -= pen;
        v = vadd(vcross(c->o.angVel, sum), c->vel); y = -vdot(v, c->normal);
        if (y > 0) {
            j = y > .01f ? vmul(v, .2f) : v; c->vel = vsub(c->vel, j);
            c->o.angVel = vadd(c->o.angVel, vcross(sum, vmul(v, -.33333331f/c->mass)));
            if (cnt > 2 || (cnt == 2 && c->cornerMask != mask)) c->o.angVel = vmul(c->o.angVel, .8f);
        }
    }
    c->cornerMask = mask; c->contacts = cnt;
}
static int onGround(Traffic *t, TfCar *c) {        /* 0x18BB0。0=落ちて消える */
    float w = sqrtf(vdot(c->o.angVel, c->o.angVel)), y; TfVec n; int a;
    if (w > 0) {
        TfVec ax = vmul(c->o.angVel, 1.f/w); float s = sinf(w), k = cosf(w);
        c->o.fwd = turnAbout(c->o.fwd, ax, s, k); c->o.up = turnAbout(c->o.up, ax, s, k);
    }
    a = ground(t, c, c->pos, 30.f, &y, &n);
    if (a != -1) {
        c->normal = n; c->groundY = y;
        if (c->type >= 19 && c->type <= 23) {      /* 0x17530: 長い車は前後の軸の平均 */
            float ax = tfType[c->type].axle;
            if (ground(t, c, vsub(c->pos, vmul(c->o.fwd, ax)), 10.f, &y, &n) != -1) { c->normal = n; c->groundY = y; }
            if (ground(t, c, vadd(c->pos, vmul(c->o.fwd, ax)), 10.f, &y, &n) != -1) { c->normal = vmix(c->normal, .5f, n, .5f); c->groundY = (c->groundY + y)*.5f; }
        }
        if (c->pos.y > c->groundY) { if (c->contacts > 0) c->contacts--; }
        else if (!(c->flags & TF_TUMBLE)) { c->pos.y = c->groundY; bounce(c); c->contacts = c->contacts + 3 > 5 ? 5 : c->contacts + 3; }
    } else if (c->pos.y < -35000.f) return 0;
    if (c->flags & TF_TUMBLE) tumble(t, c);
    return 1;
}
static void grip(TfCar *c) {       /* 0x171A0: 横すべり、ブレーキ、転がり抵抗 */
    TfVec l = toLocal(&c->o, c->vel), f = vv(0, 0, 0); float v2 = vdot(l, l), k = .015f, ax, lim;
    if (v2 <= 0) return;
    if (!(c->flags & TF_TILTED)) {
        if (v2 < .0001f) { f = l; l = vv(0, 0, 0); }
        else if (c->brake != 0) { if (c->brake*c->brake < v2) f = vmul(l, c->brake/sqrtf(v2)); else { f = l; l = vv(0, 0, 0); } }
        ax = fabsf(l.x); lim = c->mass < 5000.f ? .5f : 1.f;
        if (ax < lim) f.x += l.x*.9f; else { ax *= .4f; if (ax > .1f) ax = .1f; f.x += l.x > 0 ? ax : l.x < 0 ? -ax : 0; }
        c->o.angVel = vmul(c->o.angVel, .99f);
    } else {
        if (vdot(c->o.angVel, c->o.angVel) < 1e-6f && v2 < .16f) { f = l; l = vv(0, 0, 0); }
        k = .03f;
    }
    f.x += l.x*k; f.z += l.z*k; c->vel = vsub(c->vel, toWorld(&c->o, f));
}
static int sway(int a, int add, int lim) {
    a = (a + add) & 0xffff; a += angStep(a, 0, .1f);
    if (a < 0x8000) { if (a > lim) a = lim; } else if (a < 0x10000 - lim) a = 0x10000 - lim;
    return a;
}
static void settle(TfCar *c, TfVec dv) {       /* 0x17A60: 車体を地面の傾きへ寄せる。加減速による揺れ */
    TfVec n = toLocal(&c->o, c->normal); int p = (int)(atan2f(n.z, n.y) * -R2A), r = (int)(atan2f(n.x, n.y) * R2A);
    c->bob = (c->bob - 2.f*dv.y)*.85f; dv = toLocal(&c->o, dv);
    if (!(c->flags & TF_TUMBLE)) {
        if (c->contacts) { rotX(&c->o, angStep(p, 0, .35f)); rotZ(&c->o, angStep(r, 0, .35f)); }
        else if (p < 0x3000 || p > 0xd000) rotX(&c->o, 64);
    }
    c->swayRoll = sway(c->swayRoll, (int)(dv.x*.2f*R2A), 0x400); c->swayPitch = sway(c->swayPitch, (int)(dv.z*.05f*-R2A), 0x300);
}
static void status(Traffic *t, TfCar *c) {     /* 0x75A90 */
    TfVec d = vsub(t->center, c->pos); float w = vdot(c->o.angVel, c->o.angVel), r = t->radius + 30.f; const TfVec o = {0, 0, 0}; int sp;
    if (vdot(d, d) < r*r) c->flags |= TF_ALIVE | TF_DYNAMIC | TF_INHIT; else if (!(c->flags & TF_KEEP)) c->flags &= ~(TF_ALIVE | TF_DYNAMIC | TF_INHIT);
    if (c->hit.hit) c->contacts = 0;
    if (c->flags & TF_TUMBLE) {
        if (vdot(c->normal, c->o.up) > .99f) c->flags &= ~TF_TILTED; else c->flags |= TF_TILTED;
        if (w <= 1e-6f && c->contacts >= 3) {
            if (!(c->flags & TF_TILTED)) c->flags &= ~(TF_TUMBLE | TF_TILTED);
            c->o.angVel = c->hit.disp = c->vel = o; c->accel = c->speed = 0; w = 0;
        }
    } else if (w > 9e-6f) { c->flags |= TF_TUMBLE; c->contacts = 0; }
    sp = (int16_t)c->swayPitch;
    if (c->accel == 0 && fabsf(c->speed) < .002f && sp < 16 && sp > -16 && w <= 1e-6f && c->contacts >= 3 && fabsf(c->vel.y) < .1143333f) {
        c->flags &= ~TF_DYNAMIC; c->o.angVel = c->hit.disp = c->vel = o; c->hit.group = 2;     /* 止まっている間は物理を休む */
    } else { c->hit.group = 0; c->flags |= TF_DYNAMIC; }
}
static void pullOut(Traffic *t, TfCar *c) {        /* 0x77A90: 道端から走り出す */
    int m = c->flags & TF_LANE, i;
    if (m != TF_LANE_L && m != TF_LANE_R) {
        if (c->laneTimer) { c->laneTimer--; return; }
        c->flags = (c->flags & ~TF_LANE) | (t->line[c->line].flags & 0x4000 ? TF_LANE_R : TF_LANE_L); c->laneTimer = 270; return;
    }
    if (c->laneTimer > 150) { c->laneTimer--; return; }
    track(t, 2, 0, &c->line, &c->idx, c->pos); i = c->idx - 2;
    if (occupied(t, c->line, i < 0 ? 0 : i, 0, 8)) return;
    c->flags &= ~TF_PARKED; carReady(t, c);
}
static int moveCar(Traffic *t, TfCar *c) {     /* 0x77820、道端の車は 0x78020。0=消す */
    TfVec v0 = c->vel;
    status(t, c); if (!(c->flags & TF_ALIVE)) return 0;
    if (c->flags & TF_PARKED) pullOut(t, c); else if (!(c->flags & TF_TUMBLE)) drive(t, c);
    c->pos = c->hit.pos; c->vel = c->hit.disp;      /* 衝突処理が書き換えた値を受け取る */
    if (c->flags & TF_DYNAMIC) {
        c->vel.y -= .1143333f;
        if (!(c->flags & (TF_TUMBLE | TF_PARKED)) && c->contacts > 0) rollOn(c);
        c->pos = vadd(c->pos, c->vel);
        if (!onGround(t, c)) return 0;
        if (c->contacts > 0) grip(c);
        c->vel = vmul(c->vel, .9998f); settle(c, vsub(c->vel, v0));
    }
    c->speed = vdot(c->vel, c->o.fwd); c->wheel += c->speed*.2f; if (c->wheel > 6.2831853f) c->wheel -= 6.2831853f; else if (c->wheel < 0) c->wheel += 6.2831853f;
    c->hit.pos = c->pos; c->hit.disp = c->vel; c->o.near50 = 0;
    return 1;
}
static int moveTrailer(Traffic *t, TfCar *c) {     /* 0x4BA90: 連結点は牽引車の後方32、荷台の長さ100。当てられると横へ流れ、連結点に引き戻される */
    TfCar *a = &t->car[c->owner]; TfVec h, d, from = c->pos, n; float y;
    if (!(a->flags & TF_ALIVE) || a->type != 24) return 0;
    h = vadd(a->pos, toWorld(&a->o, vv(0, a->bob, -32.f))); c->flags = a->flags; c->brake = a->brake;
    c->pos = c->hit.pos; c->vel = c->hit.disp; c->vel.y -= .1143333f; c->pos = vadd(c->pos, c->vel);
    if (ground(t, c, c->pos, 30.f, &y, &n) != -1) { c->normal = n; c->groundY = y; if (y > c->pos.y) { c->pos.y = y; bounce(c); } }
    c->o.fwd = vnorm(vsub(h, c->pos)); c->o.up = vcross(c->o.fwd, vnorm(vcross(c->normal, c->o.fwd)));      /* 0x17E10 */
    d = vsub(c->o.fwd, a->o.fwd); if (vdot(d, d) > 1.f) c->o.fwd = vnorm(vadd(vnorm(d), a->o.fwd));          /* 60度より折れない */
    c->pos = vsub(h, vmul(c->o.fwd, 100.f)); d = vsub(c->pos, from); c->vel.x = d.x; c->vel.z = d.z;
    grip(c); c->vel = vmul(c->vel, .9998f); if (c->line) track(t, 2, 0, &c->line, &c->idx, c->pos);
    c->speed = vdot(c->vel, c->o.fwd); c->wheel = a->wheel;
    c->hit.pos = c->pos; c->hit.disp = c->vel; c->o.angVel = vv(0, 0, 0); c->o.near50 = 0; return 1;
}

void tfShow(TfCar *c, int type, int color, int variant, uint32_t flags) {
    float w = c->wheel; int32_t n = c->serial;
    if (type < 0 || type >= TF_TYPES) type = 0;
    memset(c, 0, sizeof *c); c->wheel = w; c->serial = n + 1; c->type = type; c->color = color; c->variant = variant < tfType[type].nVar ? variant : -1; c->mass = tfType[type].mass; c->owner = -1;
    c->flags = flags; c->normal = c->o.up = vv(0, 1, 0); c->o.fwd = vv(0, 0, 1); c->hit.type = tfType[type].hull; c->hit.o = &c->o;
}

/* ---- 入口 */
int tfInit(Traffic *t, const void *trf, size_t len, TfGround ground, void *user, uint32_t seed) {
    const TfHead *h = (const TfHead *)trf; const TfLine *l; int i, k; size_t need; uint32_t words = 0;
    memset(t, 0, sizeof *t);
    if (len < sizeof *h || memcmp(h->magic, "CTRF", 4) || h->size != len || h->city < 0 || h->city > 2 || h->lines < 2 || h->lines > TF_MAX_LINES || h->points < 1) return 0;
    need = (size_t)h->lines*sizeof(TfLine); if (h->lineOff & 3 || h->lineOff > len || need > len - h->lineOff) return 0;
    if (h->pointOff & 1 || h->pointOff > len || (size_t)h->points > (len - h->pointOff)/6) return 0;
    l = (const TfLine *)((const char *)trf + h->lineOff);
    for (i = 1; i < h->lines; i++) {
        if (l[i].n < 2 || l[i].first > (uint32_t)h->points || l[i].n > (uint32_t)h->points - l[i].first || l[i].occ != words || !l[i].link[0]) return 0;
        for (k = 0; k < 4; k++) if (l[i].link[k] >= h->lines) return 0;
        words += (l[i].n + 31u) >> 5; if (words > TF_MAX_OCC) return 0;
    }
    t->h = h; t->line = l; t->pt = (const int16_t *)((const char *)trf + h->pointOff); t->city = h->city; t->lines = h->lines; t->occWords = (int)words;
    t->ground = ground; t->user = user; t->seed = seed; t->radius = 1300.f; t->maxCars = TF_MAX;
    t->densMin = 3; t->dens = 3; t->densMax = 18; t->densPeriod = 900; t->ridePeriod = 300;      /* 既定の難易度3 */
    t->sigLeft = 780;
    for (i = 0; i < TF_MAX; i++) t->freeList[i] = (uint8_t)(TF_MAX - 1 - i);
    t->nFree = TF_MAX; return 1;
}
void tfSpawn(Traffic *t, const float pos[3], const float vel[3], int yaw) {
    int k; (void)vel;
    if (!t->frame) t->player = t->center = vv(pos[0], pos[1], pos[2]);
    memset(t->occ, 0, (size_t)t->occWords*4);
    for (k = 0; k < t->count; k++) {       /* 0x19D70 の先頭 */
        const TfCar *c = &t->car[t->order[k]]; int l = c->line, i = c->idx;
        if (c->flags & TF_PARKED) continue;
        mark(t, l, i); if (c->type >= 17) { i--; norm(t, &l, &i, 0); mark(t, l, i); }
    }
    if (!t->under) {                        /* 0x874FE, 0x8752E: 地下に居る間は、間隔も変わらず、車も出ない */
        if (++t->densStep > t->densPeriod) { t->densStep = 0; if (t->dens < t->densMax - 1) t->dens++; }       /* 0x86340 */
        if (t->riding) { if (++t->rideStep > t->ridePeriod) { t->rideStep = 0; t->rideAdd++; if (t->dens < t->densMax - 1) t->dens++; } }       /* 0x863F8: 客を乗せている間はもっと早く詰まり、降ろすと戻る */
        else { t->dens -= t->rideAdd; if (t->dens < t->densMin) t->dens = t->densMin; t->rideAdd = t->rideStep = 0; }
        if (!t->half || t->frame & 2) spawnAll(t);                        /* 0x87520: 条件 0x50190(2) は [2BB08C] & 2。[2BB08C] は 0x51170(0) が 2 を入れたきりで、いつも真 = 毎ステップ [確] */
    }
    t->frame++;
    t->player = vv(pos[0], pos[1], pos[2]); t->center = vv(pos[0] + 225.f*sinf(ang(yaw)), pos[1], pos[2] + 225.f*cosf(ang(yaw)));
}
void tfEase(Traffic *t, int n) {               /* 0x86300 */
    if (t->densStep <= 0) return;
    t->dens += n; if (t->dens > t->densMax - 1 || t->dens < t->densMin) t->dens = t->densMin;
    t->densStep = -180;
}
void tfMove(Traffic *t) {
    int k;
    signals(t);
    for (k = 0; k < t->count; ) {
        TfCar *c = &t->car[t->order[k]];
        if (c->owner >= 0 ? moveTrailer(t, c) : moveCar(t, c)) k++; else { c->flags &= ~TF_ALIVE; carFree(t, k); }
    }
}
void tfStep(Traffic *t, const float pos[3], const float vel[3], int yaw) { tfSpawn(t, pos, vel, yaw); tfMove(t); }

/* ---- 描画する部品(0x193A0)。モデル番号は trafcar.pak の dir.id: 上位8ビット=バンク(7, 70, 71, 72)、下位=バンク内の番号 */
static const struct { uint32_t near, far, shadow, wheel[4]; float at[7]; uint32_t var[9]; } tfMesh[TF_TYPES] = {
    {0x7000122,0x7000131,0x700012F, {0x7000125,0x7000126,0x7000132,0}, {6.5f,3,14.5f,3,-14.5f,0,0}, {0x7000137,0x7000138,0x7000139,0x700013A}},
    {0x7000122,0x7000131,0x700012F, {0x7000125,0x7000126,0x7000132,0}, {6.5f,3,14.5f,3,-14.5f,0,0}, {0x7000137,0x7000138,0x7000139,0x700013A}},
    {0x700013F,0x700014F,0x700014C, {0x7000142,0x7000143,0x7000150,0}, {7,3,15,3,-15,0,0}, {0x7000155,0x7000156,0x7000157,0x7000158}},
    {0x70000E5,0x70000F5,0x70000F2, {0x70000E8,0x70000E9,0x70000F6,0}, {6.3f,3,15,3,-15,0,0}, {0x70000FB,0x70000FC,0x70000FD,0x70000FE}},
    {0x700015D,0x700016D,0x700016A, {0x7000160,0x7000161,0x700016E,0}, {6.8f,3.5f,14.5f,3.5f,-14.5f,0,0}, {0x7000173,0x7000174,0x7000175,0x7000176}},
    {0x48000009,0x4800000D,0x700012F, {0x7000125,0x7000126,0x7000132,0}, {6.5f,3,14.5f,3,-14.5f,0,0}, {0x7000137,0x7000138,0x7000139}},
    {0x4800000E,0x48000012,0x700014C, {0x7000142,0x7000143,0x7000150,0}, {7,3,15,3,-15,0,0}, {0x7000155,0x7000156,0x7000157}},
    {0x48000004,0x48000008,0x70000F2, {0x70000E8,0x70000E9,0x70000F6,0}, {6.3f,3,15,3,-15,0,0}, {0x70000FB,0x70000FC,0x70000FD}},
    {0x48000013,0x48000017,0x700016A, {0x7000160,0x7000161,0x700016E,0}, {6.8f,3.5f,14.5f,3.5f,-14.5f,0,0}, {0x7000173,0x7000174,0x7000175}},
    {0x7000097,0x70000A7,0x70000A4, {0x700009A,0x700009B,0x70000A8,0}, {5.5f,2.7f,13.5f,2.7f,-13.5f,0,0}, {0}},
    {0x7000122,0x7000131,0x700012F, {0x7000125,0x7000126,0x7000132,0}, {6.5f,3,14.5f,3,-14.5f,0,0}, {0}},
    {0x700013F,0x700014F,0x700014C, {0x7000142,0x7000143,0x7000150,0}, {7,3,15,3,-15,0,0}, {0}},
    {0x70000E5,0x70000F5,0x70000F2, {0x70000E8,0x70000E9,0x70000F6,0}, {6.3f,3,15,3,-15,0,0}, {0}},
    {0x7000103,0x7000113,0x7000110, {0x7000106,0x7000107,0x7000114,0}, {6,3.2f,15,3.2f,-15,0,0}, {0}},
    {0x700015D,0x700016D,0x700016A, {0x7000160,0x7000161,0x700016E,0}, {6.8f,3.5f,14.5f,3.5f,-14.5f,0,0}, {0}},
    {0x7000057,0x7000070,0x7000064, {0x700005A,0x700005B,0x7000071,0}, {7,3,15.5f,3,-15.5f,0,0}, {0x700006C,0x700006D,0x700006B,0x7000069,0x700006A,0x7000068,0x7000065,0x7000067,0x7000066}},
    {0x70000B2,0x70000C1,0x70000BF, {0x70000B5,0x70000B6,0x70000C2,0}, {7.4f,3.7f,21.5f,3.7f,-21.5f,0,0}, {0}},
    {0x700007A,0x700008D,0x7000087, {0x700007D,0x700007E,0x700008E,0}, {7.5f,3.3f,24.5f,3.3f,-24.5f,0,0}, {0x7000088,0x7000089,0x700008A,0x700008B}},
    {0x70000CB,0x70000DB,0x70000D8, {0x70000CE,0x70000CF,0x70000DC,0}, {7,3,30,3,-30,0,0}, {0}},
    {0x46000000,0x46000007,0x46000005, {0x46000003,0x46000004,0x46000008,0}, {8.8f,5.4f,36,5.4f,-36,0,0}, {0x700017B,0x700017C,0x700017D,0x700017E,0x700017F}},
    {0x48000018,0x48000027,0x48000025, {0x4800001B,0x4800001C,0x48000028,0}, {9.4f,5.4f,33.3f,5.4f,-33.3f,0,0}, {0}},
    {0x4800002A,0x4800003A,0x48000037, {0x4800002D,0x4800002E,0x4800003B,0}, {10.5f,4.5f,28.2f,4.5f,-28.2f,0,0}, {0}},
    {0x47000012,0x47000022,0x47000020, {0x47000015,0x47000016,0x47000023,0}, {10.2f,5.4f,33.3f,5.4f,-33.3f,0,0}, {0}},
    {0x47000000,0x4700000F,0x4700000D, {0x47000003,0x47000004,0x47000010,0x47000010}, {9.4f,5.4f,42,5.4f,-42,5.4f,-24.7f}, {0}},
    {0x700002D,0x700003B,0x7000038, {0x700002E,0x700002F,0x700003C,0x700003C}, {12,5.5f,32,5.5f,-26,5.5f,-38}, {0}},
    {0x700001A,0x7000021,0x700001F, {0,0,0x700003C,0x700003C}, {0,0,0,5.5f,6,5.5f,-6}, {0}},
    {0x700002A,0x700002C,0x700001F, {0,0,0x700003C,0x700003C}, {0,0,0,5.5f,6,5.5f,-6}, {0}},
    {0x700004E,0x700004E,0x700004F, {0,0,0,0}, {0,0,0,0,0,0,0}, {0}},
    {0x700004B,0x700004B,0x700004C, {0,0,0,0}, {0,0,0,0,0,0,0}, {0}},
    {0x7000048,0x7000048,0x7000049, {0,0,0,0}, {0,0,0,0,0,0,0}, {0}},
    {0x7000051,0x7000051,0x7000052, {0,0,0,0}, {0,0,0,0,0,0,0}, {0}},
    {0x7000054,0x7000054,0x7000055, {0,0,0,0}, {0,0,0,0,0,0,0}, {0}},
    {0x46000017,0x46000017,0x70000BF, {0,0,0,0}, {0,0,0,0,0,0,0}, {0}},
    {0x46000018,0x46000018,0x7000055, {0,0,0,0}, {0,0,0,0,0,0,0}, {0}},
    {0x46000019,0x46000019,0x700016A, {0,0,0,0}, {0,0,0,0,0,0,0}, {0}}};
/* 灯(0x180F0、0x1962D): 記録の +80 の表。番号 = 方向指示 1 と 2、止まる時 4、夜 8 の和。列 0 は無し。27〜31 はトレーラーハウスの窓の明かりで、いつも同じ */
static const struct { uint16_t bank, id[16]; } tfLamps[] = {
    {0, {0}},
    {0x07, {0,0x13C,0x13E,0x13D,0x133,0x134,0x136,0x135,0x127,0x128,0x12A,0x129,0x12B,0x12C,0x12E,0x12D}},
    {0x07, {0,0x15A,0x15C,0x15B,0x151,0x152,0x154,0x153,0x144,0x145,0x147,0x146,0x148,0x149,0x14B,0x14A}},
    {0x07, {0,0x100,0x102,0x101,0xF7,0xF8,0xFA,0xF9,0xEA,0xEB,0xED,0xEC,0xEE,0xEF,0xF1,0xF0}},
    {0x07, {0,0x178,0x17A,0x179,0x16F,0x170,0x172,0x171,0x162,0x163,0x165,0x164,0x166,0x167,0x169,0x168}},
    {0x07, {0,0xAF,0xB1,0xB0,0xA9,0xAA,0xAC,0xAB,0x9C,0x9D,0x9F,0x9E,0xA0,0xA1,0xA3,0xA2}},
    {0x07, {0,0x11B,0x11D,0x11C,0x115,0x116,0x118,0x117,0x108,0x109,0x10B,0x10A,0x10C,0x10D,0x10F,0x10E}},
    {0x07, {0,0x77,0x79,0x78,0x72,0x73,0x75,0x74,0x5C,0x5D,0x5F,0x5E,0x60,0x61,0x63,0x62}},
    {0x07, {0,0xC8,0xCA,0xC9,0xC3,0xC4,0xC6,0xC5,0xB7,0xB8,0xBA,0xB9,0xBB,0xBC,0xBE,0xBD}},
    {0x07, {0,0x94,0x96,0x95,0x8F,0x90,0x92,0x91,0x7F,0x80,0x82,0x81,0x83,0x84,0x86,0x85}},
    {0x07, {0,0xE2,0xE4,0xE3,0xDD,0xDE,0xE0,0xDF,0xD0,0xD1,0xD3,0xD2,0xD4,0xD5,0xD7,0xD6}},
    {0x46, {0,0xE,0x10,0xF,0x9,0xA,0xC,0xB,0,0xE,0x10,0xF,0x9,0xA,0xC,0xB}},
    {0x48, {0,0x1E,0x20,0x1F,0x21,0x22,0x24,0x23,0x1D,0x1E,0x20,0x1F,0x21,0x22,0x24,0x23}},
    {0x48, {0,0x30,0x32,0x31,0x33,0x34,0x36,0x35,0x2F,0x30,0x32,0x31,0x33,0x34,0x36,0x35}},
    {0x47, {0,0x18,0x1A,0x19,0x1B,0x1D,0x1F,0x1C,0x17,0x18,0x1A,0x19,0x1B,0x1D,0x1F,0x1C}},
    {0x47, {0,0x6,0x8,0x7,0x9,0xA,0xC,0xB,0x5,0x6,0x8,0x7,0x9,0xA,0xC,0xB}},
    {0x07, {0,0x42,0x44,0x43,0x3D,0x3E,0x40,0x3F,0x30,0x31,0x33,0x32,0x34,0x35,0x37,0x36}},
    {0x07, {0,0x27,0x29,0x28,0x22,0x23,0x25,0x24,0x1B,0x1C,0x1E,0x1D,0x22,0x23,0x25,0x24}},
    {0x07, {0x50,0x50,0x50,0x50,0x50,0x50,0x50,0x50,0x50,0x50,0x50,0x50,0x50,0x50,0x50,0x50}},
    {0x07, {0x4D,0x4D,0x4D,0x4D,0x4D,0x4D,0x4D,0x4D,0x4D,0x4D,0x4D,0x4D,0x4D,0x4D,0x4D,0x4D}},
    {0x07, {0x4A,0x4A,0x4A,0x4A,0x4A,0x4A,0x4A,0x4A,0x4A,0x4A,0x4A,0x4A,0x4A,0x4A,0x4A,0x4A}},
    {0x07, {0x53,0x53,0x53,0x53,0x53,0x53,0x53,0x53,0x53,0x53,0x53,0x53,0x53,0x53,0x53,0x53}},
    {0x07, {0x56,0x56,0x56,0x56,0x56,0x56,0x56,0x56,0x56,0x56,0x56,0x56,0x56,0x56,0x56,0x56}}};
static const uint8_t tfLampRow[TF_TYPES] = { 0, 1, 2, 3, 4, 1, 2, 3, 4, 5, 1, 2, 3, 6, 4, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 17, 18, 19, 20, 21, 22, 0, 0, 0 };
/* 夜に遠くから見た前の灯の円の中心(記録の +6C)。右は x を負にした所 */
static const float tfFlare[TF_TYPES][3] = { {0,0,0}, {6,7,20}, {7.5f,6.5f,23}, {6,8,21}, {7,9,21}, {6,7,20}, {7.5f,6.5f,23}, {6,8,21}, {7,9,21}, {5.5f,6,18}, {6,7,20}, {7.5f,6.5f,23}, {6,8,21}, {7.2f,7.5f,19.5f}, {7,9,21}, {7,8.5f,18.5f}, {8,8.5f,26.5f}, {6.6f,7.4f,34}, {7.5f,6.5f,38}, {9.98f,9.15f,55.1f}, {9.2f,8.3f,55.1f}, {11.2f,10.8f,37.7f}, {10.95f,7.8f,54.9f}, {10.1f,9,71.5f}, {11.3f,10.2f,41.5f}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0} };
uint32_t tfLamp(const TfCar *c, uint32_t frame) {
    uint32_t f = c->flags, k = c->brake > .01f ? 4 : 0; int row = tfLampRow[c->type];
    if (frame & 16) k |= (f & (TF_BLINK1 | TF_LANE_L) ? 1 : 0) | (f & (TF_BLINK2 | TF_LANE_R) ? 2 : 0);
    if (f & TF_LIGHTS) k |= 8;
    k = tfLamps[row].id[k]; return k ? (uint32_t)tfLamps[row].bank << 24 | k : 0;
}
/* 0x181A2: 円の中心 out[2][3] と、大きさを返す(0 = 描かない)。f = カメラからの奥行き、cam = カメラの向き */
float tfFlares(const TfCar *c, float f, const float cam[3], const float m[4][3], float out[2][3]) {
    const float *a = tfFlare[c->type]; float s = -(cam[0]*m[2][0] + cam[1]*m[2][1] + cam[2]*m[2][2]); int i, k;
    if (!(c->flags & TF_LIGHTS) || a[2] == 0 || !(s > 0) || !(f > 150.f)) return 0;
    for (i = 0; i < 2; i++) for (k = 0; k < 3; k++) out[i][k] = m[3][k] + (i ? -a[0] : a[0])*m[0][k] + a[1]*m[1][k] + a[2]*m[2][k];
    s *= f*.003f; return s > 2.5f ? 2.5f : s;       /* 視野 60 度の時。0x21B834 = (視野 + 40) / 100 */
}
/* pak に残した車体色の枠。convert_traffic.py の palettes と同じ規則 */
int tfColorSlot(int type, int color) {
    if (color < 0 || type < 5) return 0;
    return 1 + color % (type <= 8 || type == 24 ? 2 : 3);     /* 0 = タクシーの色か色なし、1.. = それ以外の色。種類 18 は色が4枠の画像と3枠の画像を両方使うので、枠の数は描く側で見る */
}
static TfPart *part(TfPart *p, uint32_t id, const TfOrient *o, TfVec at, int slot) {
    TfVec r = vcross(o->up, o->fwd); p->id = id; p->slot = slot;
    p->m[0][0] = r.x; p->m[0][1] = r.y; p->m[0][2] = r.z; p->m[1][0] = o->up.x; p->m[1][1] = o->up.y; p->m[1][2] = o->up.z;
    p->m[2][0] = o->fwd.x; p->m[2][1] = o->fwd.y; p->m[2][2] = o->fwd.z; p->m[3][0] = at.x; p->m[3][1] = at.y; p->m[3][2] = at.z; return p + 1;
}
int tfParts(const TfCar *c, int far, TfPart out[TF_PARTS]) {
    TfPart *p = out; TfOrient b = c->o, w; TfVec at0; const float *a = tfMesh[c->type].at; const uint32_t *id = tfMesh[c->type].wheel; int slot = tfColorSlot(c->type, c->color), s = (int)((float)c->steer*1.4f), k;
    if (!(c->flags & TF_TUMBLE)) {      /* 影は地面に沿わせる。元の 0x18050 / 0x18620 は未移植。長い車の normal は2つの平均で長さが1より短いので、描画用にそろえる */
        TfOrient g = c->o; TfVec up = vnorm(c->normal), r = vnorm(vcross(up, g.fwd)); g.up = up; g.fwd = vcross(r, up); p = part(p, tfMesh[c->type].shadow, &g, vv(c->pos.x, c->groundY + .2f, c->pos.z), 0);
    }
    at0 = vadd(c->pos, vmul(b.up, c->bob));     /* 0x1944C */
    rotX(&b, c->swayPitch); rotZ(&b, c->swayRoll); p = part(p, far ? tfMesh[c->type].far : tfMesh[c->type].near, &b, at0, slot);
    if (c->variant >= 0) p = part(p, tfMesh[c->type].var[c->variant], &b, at0, 0);
    if (far) return (int)(p - out);     /* 遠い用のモデルには車輪が付いている */
    s = s < -0x2400 ? -0x2400 : s > 0x2400 ? 0x2400 : s;
    for (k = 0; k < 4; k++) if (id[k]) {
        TfVec at = k < 2 ? vv(k ? -a[0] : a[0], a[1], a[2]) : k == 2 ? vv(0, a[3], a[4]) : vv(0, a[5], a[6]);
        w = b; if (k < 2) rotY(&w, s);
        rotX(&w, (int)(c->wheel*R2A)); p = part(p, id[k], &w, vadd(at0, toWorld(&b, at)), 0);
    }
    return (int)(p - out);
}
