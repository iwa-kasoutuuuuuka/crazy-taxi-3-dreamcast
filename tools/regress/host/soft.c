/* soft.c - software PVR2 for the regression pictures. Grown out of tools/look/look.c (same rules for textures, blending, sorting), with palettes,
 * linear textures and row spans. Not a timing model. Built without sanitizers. */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "soft.h"
void *__real_malloc(size_t); void __real_free(void *);           /* not counted as memory of the game */
#define W 640
#define H 480
typedef uint8_t u8; typedef uint32_t u32;
typedef struct { int w, h, n; u8 *l[12]; u32 tcw, sz; } tex_t;
static tex_t tc[4096]; static int ntc; static const u8 *vram; static const u32 *pal;
static u32 ex(u32 v, int b) { return (v * 255 + ((1u << b) - 1) / 2) / ((1u << b) - 1); }
static void un16(u32 v, int f, u8 *o) {
    if(f == 1) { o[0] = ex(v >> 11, 5); o[1] = ex(v >> 5 & 63, 6); o[2] = ex(v & 31, 5); o[3] = 255; }
    else if(f == 0) { o[0] = ex(v >> 10 & 31, 5); o[1] = ex(v >> 5 & 31, 5); o[2] = ex(v & 31, 5); o[3] = v >> 15 ? 255 : 0; }
    else { o[0] = ex(v >> 8 & 15, 4); o[1] = ex(v >> 4 & 15, 4); o[2] = ex(v & 15, 4); o[3] = ex(v >> 12, 4); }
}
static u32 tw(u32 x, u32 y, int w, int h) {
    int s = w < h ? w : h; u32 r = 0;
    for(int b = 0; (1 << b) < s; b++) r |= (y >> b & 1) << 2 * b | (x >> b & 1) << (2 * b + 1);
    return r + (x > y ? x : y) / s * s * s;
}
static const u8 *at(u32 a) { static const u8 none[8]; return a + 8 <= 8u << 20 ? vram + a : none; }
static void level(tex_t *t, int k) {                    /* decoded when first used */
    u32 tcw = t->tcw; int mip = tcw >> 31, vq = tcw >> 30 & 1, f = tcw >> 27 & 7, lin = f < 5 && (tcw >> 26 & 1), w = t->w >> k, h = t->h >> k; u32 b = (tcw & 0x1fffff) << 3; u8 *o = t->l[k] = __real_malloc((size_t)w * h * 4);
    int n3 = (w * w - 1) / 3;                            /* pixels of all smaller levels */
    for(int y = 0; y < h; y++) for(int x = 0; x < w; x++, o += 4) {
        if(f == 5 || f == 6) {
            u32 i = tw(x, y, w, h), c;
            if(f == 5) { u32 a = (mip ? 1 : 0) + ((mip ? n3 : 0) + i) / 2; c = *at(b + a) >> (i & 1) * 4 & 15; c += (tcw >> 21 & 63) << 4; }
            else { c = *at(b + (mip ? 3 + n3 : 0) + i); c += (tcw >> 25 & 3) << 8; }
            c = pal[c & 1023]; o[0] = c >> 16; o[1] = c >> 8; o[2] = c; o[3] = c >> 24; continue;
        }
        const u8 *q;
        if(vq) { int bw = w > 1 ? w / 2 : 1, bh = h > 1 ? h / 2 : 1; u32 p = 2048 + (mip ? w == 1 ? 0 : 1 + (w * w / 4 - 1) / 3 : 0); q = at(b + *at(b + p + (lin ? (u32)(y / 2 * bw + x / 2) : tw(x / 2, y / 2, bw, bh))) * 8 + ((x & 1) * 2 + (y & 1)) * 2); }
        else q = at(b + (mip ? 6 + 2 * n3 : 0) + (lin ? (u32)(y * w + x) : tw(x, y, w, h)) * 2);
        un16(q[0] | q[1] << 8, f, o);
    }
}
static tex_t *get(u32 tcw, u32 tsp) {
    u32 sz = tsp & 63; for(int i = 0; i < ntc; i++) if(tc[i].tcw == tcw && tc[i].sz == sz) return &tc[i];
    if(ntc == 4096) return NULL;
    tex_t *t = &tc[ntc++]; memset(t, 0, sizeof *t); t->tcw = tcw; t->sz = sz; t->w = 8 << (sz >> 3); t->h = tcw >> 31 ? t->w : 8 << (sz & 7); t->n = 1; if(tcw >> 31) while(t->w >> t->n) t->n++;
    return t;
}
static inline int wr(int x, int n, int m) { if(m == 2) return x < 0 ? 0 : x >= n ? n - 1 : x; if(m == 1) { x &= 2 * n - 1; return x < n ? x : 2 * n - 1 - x; } return x & (n - 1); }
static void bil(tex_t *t, int k, float u, float v, int mu, int mv, float *o) {
    if(!t->l[k]) level(t, k);
    int w = t->w >> k, h = t->h >> k; if(!(fabsf(u) < 1e5f)) u = 0; if(!(fabsf(v) < 1e5f)) v = 0;
    float x = u * w - .5f, y = v * h - .5f; int x0 = (int)floorf(x), y0 = (int)floorf(y); float a = x - x0, b = y - y0;
    int xa = wr(x0, w, mu), xb = wr(x0 + 1, w, mu), ya = wr(y0, h, mv) * w, yb = wr(y0 + 1, h, mv) * w; const u8 *l = t->l[k], *p = l + (ya + xa) * 4, *q = l + (ya + xb) * 4, *r = l + (yb + xa) * 4, *s = l + (yb + xb) * 4;
    for(int c = 0; c < 4; c++) o[c] = ((p[c] * (1 - a) + q[c] * a) * (1 - b) + (r[c] * (1 - a) + s[c] * a) * b) * (1 / 255.f);
}
typedef struct { float x, y, z, u, v, c[4], o[3]; } sv_t;
typedef struct { float z; u8 c[4]; int next; u8 src, dst; } frag_t;
static float zb[W * H]; static u8 col[W * H][4]; static int head[W * H]; enum { MAXFRAG = 8 << 20 }; static frag_t frag[MAXFRAG]; static int nfrag;
float *soft_z(void) { return zb; }                       /* 1/depth of the last picture */
u32 soft_fog[131];                                        /* fog table, 128 = density register, 129 = colour */
static int box[4];                                       /* first and last column, first and last row of pixels that the user tile clip lets through */
static struct { int off, fog, inten; float face[4]; tex_t *t; int env, mu, mv, use_a, always, cull, src, dst, tr; float ref, lodk; } S;
static inline float cl(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static void tri(const sv_t *a, const sv_t *b, const sv_t *c) {
    double ar = ((double)b->x - a->x) * ((double)c->y - a->y) - ((double)c->x - a->x) * ((double)b->y - a->y);
    if(ar == 0 || ar != ar || (S.cull == 1 && ar < 1 && ar > -1) || (S.cull == 3 && ar > 0) || (S.cull == 2 && ar < 0)) return;
    float fy0 = fminf(a->y, fminf(b->y, c->y)), fy1 = fmaxf(a->y, fmaxf(b->y, c->y)), fx0 = fminf(a->x, fminf(b->x, c->x)), fx1 = fmaxf(a->x, fmaxf(b->x, c->x));
    if(fx1 < 0 || fy1 < 0 || fx0 > W || fy0 > H) return;
    int y0 = fy0 < 0 ? 0 : (int)ceilf(fy0 - .5f), y1 = fy1 > H ? H - 1 : (int)floorf(fy1 - .5f); if(y1 > H - 1) y1 = H - 1;
    if(y0 < box[2]) y0 = box[2]; if(y1 > box[3]) y1 = box[3];
    double inv = 1 / ar, ax = a->x, ay = a->y, ex[3], ey[3], e0[3], gx[10], gy[10], g0[10]; int na = S.off ? 10 : 7;
    ex[1] = (c->y - ay) * inv; ey[1] = -(c->x - ax) * inv; ex[2] = -(b->y - ay) * inv; ey[2] = (b->x - ax) * inv;
    e0[1] = -ex[1] * ax - ey[1] * ay; e0[2] = -ex[2] * ax - ey[2] * ay; ex[0] = -ex[1] - ex[2]; ey[0] = -ey[1] - ey[2]; e0[0] = 1 - e0[1] - e0[2];
    const float *pa = &a->z, *pb = &b->z, *pc = &c->z;
    for(int i = 0; i < na; i++) { double qa = i ? (double)pa[i] * a->z : a->z, qb = i ? (double)pb[i] * b->z : b->z, qc = i ? (double)pc[i] * c->z : c->z; gx[i] = (qb - qa) * ex[1] + (qc - qa) * ex[2]; gy[i] = (qb - qa) * ey[1] + (qc - qa) * ey[2]; g0[i] = qa - gx[i] * ax - gy[i] * ay; }
    for(int y = y0; y <= y1; y++) {
        double py = y + .5, lo = 0, hi = W; int none = 0;
        for(int i = 0; i < 3; i++) { double e = e0[i] + ey[i] * py; if(ex[i] > 0) { double x = -e / ex[i]; if(x > lo) lo = x; } else if(ex[i] < 0) { double x = -e / ex[i]; if(x < hi) hi = x; } else if(e < 0 || (e == 0 && ey[i] <= 0)) none = 1; }
        if(none || lo > hi) continue;
        int x0 = (int)ceil(lo - .5), x1 = (int)ceil(hi - .5) - 1; if(x0 < 0) x0 = 0; if(x1 > W - 1) x1 = W - 1;
        if(x0 < box[0]) x0 = box[0]; if(x1 > box[1]) x1 = box[1];
        for(int x = x0; x <= x1; x++) {
            int k = y * W + x; double px = x + .5, q = g0[0] + gx[0] * px + gy[0] * py; if(!(q > 0)) continue;
            float z = (float)q; if(!S.always && z < zb[k]) continue;
            double w = 1 / q; float t[10], o[4], T[4];
            for(int i = 1; i < na; i++) t[i] = (float)((g0[i] + gx[i] * px + gy[i] * py) * w);
            for(int i = 0; i < 4; i++) o[i] = cl(t[3 + i]);
            if(!S.use_a) o[3] = 1;
            if(S.t) {
                float ux = (float)((gx[1] - t[1] * gx[0]) * w) * S.t->w, uy = (float)((gy[1] - t[1] * gy[0]) * w) * S.t->w, vx = (float)((gx[2] - t[2] * gx[0]) * w) * S.t->h, vy = (float)((gy[2] - t[2] * gy[0]) * w) * S.t->h;
                int l = 0; if(S.t->n > 1) { float r = fmaxf(ux * ux + vx * vx, uy * uy + vy * vy) * S.lodk * S.lodk; while(r > 2 && l < S.t->n - 1) { r *= .25f; l++; } }
                bil(S.t, l, t[1], t[2], S.mu, S.mv, T);
                if(S.env == 0) memcpy(o, T, 16); else if(S.env == 2) for(int i = 0; i < 3; i++) o[i] += (T[i] - o[i]) * T[3]; else { for(int i = 0; i < 3; i++) o[i] *= T[i]; o[3] = S.env == 1 ? T[3] : T[3] * o[3]; }
            }
            if(S.off) for(int i = 0; i < 3; i++) o[i] = cl(o[i] + t[7 + i]);       /* offset colour */
            if(S.ref > 0 && o[3] < S.ref) continue;
            if(S.fog) {                                  /* table fog: 1/w * scale -> exponent and 4 bits of mantissa, then between the two values of the entry */
                u32 den = soft_fog[128]; float g = z * (float)(den >> 8 & 255) / 128.f * ldexpf(1, (int8_t)(den & 255)); g = g < 1 ? 1 : g > 255.9999f ? 255.9999f : g;
                int e = 0; while(g >= 2) { g *= .5f; e++; }
                float m = (g - 1) * 16; int i = (int)m; u32 v = soft_fog[e * 16 + i]; float a = ((v >> 8 & 255) + ((float)(v & 255) - (float)(v >> 8 & 255)) * (m - i)) / 255.f;
                for(int j = 0; j < 3; j++) o[j] += ((soft_fog[129] >> (16 - 8 * j) & 255) / 255.f - o[j]) * a;
            }
            u8 *d;
            if(!S.tr) { zb[k] = z; d = col[k]; }
            else { if(nfrag >= MAXFRAG) return; frag_t *f = &frag[nfrag]; f->z = z; f->src = S.src; f->dst = S.dst; int *pp = &head[k]; while(*pp && frag[*pp].z <= z) pp = &frag[*pp].next; f->next = *pp; *pp = nfrag++; d = f->c; }
            for(int i = 0; i < 3; i++) d[i] = (u8)(o[i] * 255 + .5f);
            d[3] = S.tr ? (u8)(cl(o[3]) * 255 + .5f) : 255;
        }
    }
}
static float bf(int f, int i, const float *s, const float *d, int is_src) {
    switch(f) { case 0: return 0; case 1: return 1; case 2: return is_src ? d[i] : s[i]; case 3: return 1 - (is_src ? d[i] : s[i]); case 4: return s[3]; case 5: return 1 - s[3]; case 6: return d[3]; default: return 1 - d[3]; }
}
void soft_render(const u8 *ta, size_t tn, const u8 *vr, const u32 *pl, int pt_ref, const float bg[3], u8 *rgb) {
    int n = 0, skip = 1; sv_t v[2] = { { 0 } }; vram = vr; pal = pl; nfrag = 1; ntc = 0; memset(zb, 0, sizeof zb); memset(head, 0, sizeof head);
    for(int i = 0; i < W * H; i++) { for(int c = 0; c < 3; c++) col[i][c] = (u8)(cl(bg[c]) * 255 + .5f); col[i][3] = 255; }
    int clip[4] = { 0, W - 1, 0, H - 1 }; static const int all[4] = { 0, W - 1, 0, H - 1 }; memcpy(box, all, sizeof box);
    for(size_t o = 0; o + 32 <= tn; o += 32) {
        u32 w[8]; float f[8]; memcpy(w, ta + o, 32); memcpy(f, w, 32);
        if(w[0] >> 29 == 1) { clip[0] = (w[4] & 63) * 32; clip[1] = (w[6] & 63) * 32 + 31; clip[2] = (w[5] & 15) * 32; clip[3] = (w[7] & 15) * 32 + 31; }
        else if(w[0] >> 29 == 4) {
            if(w[0] >> 23 & 1) memcpy(box, (w[0] >> 16 & 3) == 2 ? clip : all, sizeof box);
            u32 list = w[0] >> 24 & 7, tsp = w[2], isp = w[1]; n = 0; skip = isp >> 29 == 0; S.t = w[0] & 8 ? get(w[3], tsp) : NULL;
            S.env = tsp >> 6 & 3; S.mu = tsp >> 16 & 1 ? 2 : tsp >> 18 & 1; S.mv = tsp >> 15 & 1 ? 2 : tsp >> 17 & 1; S.always = isp >> 29 == 7; S.cull = isp >> 27 & 3; S.use_a = tsp >> 20 & 1; S.src = tsp >> 29; S.dst = tsp >> 26 & 7; S.tr = list == 2;
            S.off = w[0] >> 2 & 1; S.fog = (tsp >> 22 & 3) == 0; S.inten = (w[0] >> 4 & 3) == 2; if(S.inten) { S.face[0] = f[5]; S.face[1] = f[6]; S.face[2] = f[7]; S.face[3] = f[4]; }
            S.lodk = (tsp >> 8 & 15) / 4.f; if(S.lodk <= 0) S.lodk = 1; S.ref = list == 4 ? pt_ref / 255.f : 0;
        } else if(w[0] >> 29 == 7) {
            sv_t p = { f[1], f[2], f[3], f[4], f[5], { (w[6] >> 16 & 255) / 255.f, (w[6] >> 8 & 255) / 255.f, (w[6] & 255) / 255.f, (w[6] >> 24) / 255.f } };
            if(S.off) for(int i = 0; i < 3; i++) p.o[i] = (w[7] >> (16 - 8 * i) & 255) / 255.f;
            if(S.inten) { for(int i = 0; i < 3; i++) p.c[i] = cl(cl(f[6]) * S.face[i]); p.c[3] = cl(S.face[3]); }
            if(n >= 2 && !skip) { if(n & 1) tri(&v[1], &v[0], &p); else tri(&v[0], &v[1], &p); }
            if(n >= 2) { v[0] = v[1]; v[1] = p; } else v[n] = p;
            n = w[0] >> 28 & 1 ? 0 : n + 1;
        }
    }
    for(int k = 0; k < W * H; k++) {
        float d[4]; for(int i = 0; i < 4; i++) d[i] = col[k][i] / 255.f;
        for(int f = head[k]; f; f = frag[f].next) if(frag[f].z >= zb[k]) {
            float s[4], o[4]; for(int i = 0; i < 4; i++) s[i] = frag[f].c[i] / 255.f;
            for(int i = 0; i < 4; i++) o[i] = cl(s[i] * bf(frag[f].src, i, s, d, 1) + d[i] * bf(frag[f].dst, i, s, d, 0));
            memcpy(d, o, 16);
        }
        for(int i = 0; i < 3; i++) rgb[k * 3 + i] = (u8)(d[i] * 255 + .5f);
    }
    for(int i = 0; i < ntc; i++) for(int l = 0; l < 12; l++) __real_free(tc[i].l[l]);
}
