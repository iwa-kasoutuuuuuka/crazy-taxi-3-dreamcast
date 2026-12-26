/* pvrmodel.c - see pvrmodel.h */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include "pvrmodel.h"

pm_const pm_c = {
    .setup   = { 10, 16.75, 20 },   /* 16.75: fitted to the 30 places and 14 variants of the 13th set (docs/HWMODEL.md 3); 7 million triangles/s peak = 14.3 cycles (maker's figure) */
    .culled  = { 0, 7, 14 },        /* assumption */
    .tsp_tri = { 0, 4, 14 },        /* assumption */
    .tr_pass = { 1, 4, 1e9 },       /* 4: fitted to "256 translucent on one tile = 6.4 ms" (PVR_NOTES.md) */
    .miss    = { 8, 15.1, 32 },     /* fitted to "1024 texture shrunk to 1/16 = 23.5 ms" */
    .code_miss = { 1, 7.9, 14 },    /* 7.9: fitted to the same places */
    .tile    = { 20, 27, 40 },      /* 27: fitted to "empty picture = 3.15 ms" */
    .serial  = { 0, 0, 1 },         /* 0.5 until the 13th set: it stood for the waiting that only the tiles with cut-outs have */
    .pt_pass = { 4, 1e9, 1e9 },     /* every pass goes over all the cut-out triangles of the tile again; 4 until the 13th set */
    .pt_wait = { 0, 1, 1 },         /* fitted: "no cut-outs" saved 2.5 and 2.8 ms on the console, 0.5 and 0.4 in the model without it */
    .lines = 32, .codes = 64, .pt_ref = 128 };

typedef struct { float x, y, z, u, v; uint32_t c; } vtx;
typedef struct { uint32_t isp, tsp, tcw; int list, tex, slen, cl[4]; } poly;        /* cl: tiles left, top, right, bottom that it is entered in (user tile clip) */
int pm_bypass = 1;
pm_tile *pm_tl;
pm_acct *pm_ac; int pm_nac;      /* per header (see pvrmodel.h); NULL = off */
typedef struct { int v[3], p; float x0, x1, y0, y1; double A; uint8_t cull; } tri;
typedef struct { double x0, y0, zx, zy, z0, ux, uy, u0, vx, vy, v0; } plane;

static uint32_t rd32(const uint8_t *p) { uint32_t x; memcpy(&x, p, 4); return x; }
static uint32_t twid(uint32_t x, uint32_t y) { uint32_t r = 0; for(int i = 0; i < 10; i++) r |= (y >> i & 1) << (2 * i) | (x >> i & 1) << (2 * i + 1); return r; }
static uint32_t tw[1024][2]; static int twok;
static uint32_t texel_index(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {    /* twiddled, rectangles = row of squares */
    uint32_t m = w < h ? w : h;
    uint32_t q = tw[x & (m - 1)][1] | tw[y & (m - 1)][0];
    return q + (w > h ? (x / m) * m * m : h > w ? (y / m) * m * m : 0);
}
static const uint32_t MVQ[11] = { 0, 1, 2, 6, 0x16, 0x56, 0x156, 0x556, 0x1556, 0x5556, 0x15556 };
static const uint32_t M16[11] = { 3, 4, 8, 0x18, 0x58, 0x158, 0x558, 0x1558, 0x5558, 0x15558, 0x55558 };

static uint32_t tline[1024], cline[1024]; static uint64_t tstamp[1024], cstamp[1024], stamp;      /* 64 bits: with 32 the order was lost after 1,400 pictures, and pictures seemed to take up to 21 ms */
static int look(uint32_t *l, uint64_t *s, int n, uint32_t key) {
    int o = 0;
    for(int i = 0; i < n; i++) { if(l[i] == key) { s[i] = ++stamp; return 1; } if(s[i] < s[o]) o = i; }
    l[o] = key; s[o] = ++stamp; return 0;
}
typedef struct { long miss, code; } tstat;
/* one bilinear sample: cache traffic, returns alpha 0..255 of the nearest texel */
static int sample(const poly *p, const uint8_t *vram, double u, double v, double texels, tstat *st, pm_result *r) {
    uint32_t w = 8u << (p->tsp >> 3 & 7), h = 8u << (p->tsp & 7), ad = (p->tcw & 0x1fffff) << 3, off = 0;
    int vq = p->tcw >> 30 & 1, mip = p->tcw >> 31, fmt = p->tcw >> 27 & 7, rows = p->tcw >> 26 & 1 && !vq, lvl = 0;
    if(fmt >= 5) rows = 0;
    if(mip) {
        double t = texels; int top = 31 - __builtin_clz(w);
        while(t > 1.42 && lvl < top) { t *= 0.5; lvl++; }
        off = vq ? MVQ[top - lvl] : M16[top - lvl] * 2; w >>= lvl; h >>= lvl; if(!h) h = 1; r->px_mip++;
    } else r->min_pix[texels < 1.01 ? 0 : texels < 2 ? 1 : texels < 4 ? 2 : 3]++;
    r->px_fmt[vq ? 0 : rows ? 2 : 1]++;
    double fu = u * w - 0.5, fv = v * h - 0.5;
    int filter = p->tsp >> 13 & 3, a = 255;
    int x = (int)floor(fu), y = (int)floor(fv), nx = (int)floor(fu + 0.5), ny = (int)floor(fv + 0.5);
    if(filter >= 2) r->px_trilinear++;
    for(int k = 0; k < (filter ? 4 : 1); k++) {
        int tx = filter ? x + (k & 1) : nx, ty = filter ? y + (k >> 1) : ny;
        if(p->tsp >> 16 & 1) tx = tx < 0 ? 0 : tx >= (int)w ? (int)w - 1 : tx;
        if(p->tsp >> 15 & 1) ty = ty < 0 ? 0 : ty >= (int)h ? (int)h - 1 : ty;
        tx &= w - 1; ty &= h - 1;
        uint32_t t, val = 0;
        if(vq) {
            uint32_t b = ad + 2048 + off + (w > 1 && h > 1 ? texel_index(tx >> 1, ty >> 1, w >> 1, h >> 1) : 0), q = vram[b & 0x7fffff];
            if(!look(tline, tstamp, pm_c.lines, b >> 5)) st->miss++;
            if(!look(cline, cstamp, pm_c.codes, (ad + q * 8) >> 3)) st->code++;
            t = ad + q * 8 + ((ty & 1) + (tx & 1) * 2) * 2;
        } else {
            if(fmt == 5) t = ad + texel_index(tx, ty, w, h) / 2; else if(fmt == 6) t = ad + texel_index(tx, ty, w, h);
            else t = ad + off + (rows ? ty * w + tx : texel_index(tx, ty, w, h)) * 2;
            if(!look(tline, tstamp, pm_c.lines, t >> 5)) st->miss++;
        }
        if(tx == (nx & (int)(w - 1)) && ty == (ny & (int)(h - 1))) { val = vram[t & 0x7fffff] | vram[(t + 1) & 0x7fffff] << 8; a = fmt == 0 ? (val >> 15) * 255 : fmt == 2 ? (val >> 12) * 17 : 255; }
    }
    return a;
}

static vtx *V; static poly *P; static tri *T; static int nV, nP, nT, cV, cP, cT;
#define GROW(a, n, c) do { if(n >= c) { c = c ? c * 2 : 4096; a = realloc(a, c * sizeof(*a)); } } while(0)
typedef struct { int *t; int n, c; } bin;
static bin B[3][PM_TILES];
typedef struct { float z; int t; } frag;
#define MAXF 512

static int bycmp(const void *a, const void *b) { float x = ((const frag *)a)->z, y = ((const frag *)b)->z; return x < y ? 1 : x > y ? -1 : ((const frag *)b)->t - ((const frag *)a)->t; }

static void mkplane(const tri *t, plane *q) {
    const vtx *a = &V[t->v[0]], *b = &V[t->v[1]], *c = &V[t->v[2]];
    double x1 = b->x - a->x, y1 = b->y - a->y, x2 = c->x - a->x, y2 = c->y - a->y, k = 1.0 / (x1 * y2 - x2 * y1);
#define PL(f, d0, dx, dy) { double p0 = (f(a)), p1 = (f(b)) - p0, p2 = (f(c)) - p0; q->d0 = p0; q->dx = (p1 * y2 - p2 * y1) * k; q->dy = (p2 * x1 - p1 * x2) * k; }
#define FZ(p_) ((double)(p_)->z)
#define FU(p_) ((double)(p_)->u * (p_)->z)
#define FV(p_) ((double)(p_)->v * (p_)->z)
    q->x0 = a->x; q->y0 = a->y; PL(FZ, z0, zx, zy) PL(FU, u0, ux, uy) PL(FV, v0, vx, vy)
}
static double uvat(const plane *q, double x, double y, double *u, double *v, double w, double h) {      /* returns texels per pixel (larger axis) */
    double dx = x - q->x0, dy = y - q->y0, z = q->z0 + q->zx * dx + q->zy * dy, i = 1.0 / (z > 1e-12 ? z : 1e-12);
    *u = (q->u0 + q->ux * dx + q->uy * dy) * i; *v = (q->v0 + q->vx * dx + q->vy * dy) * i;
    double ax = (q->ux - *u * q->zx) * i * w, ay = (q->vx - *v * q->zx) * i * h, bx = (q->uy - *u * q->zy) * i * w, by = (q->vy - *v * q->zy) * i * h;
    double a = sqrt(ax * ax + ay * ay), b = sqrt(bx * bx + by * by);
    return a > b ? a : b;
}
static inline int inside(const tri *t, double x, double y) {
    double s = t->A > 0 ? 1 : -1;
    for(int e = 0; e < 3; e++) {
        const vtx *a = &V[t->v[e]], *b = &V[t->v[(e + 1) % 3]];
        double d = s * (((double)b->x - a->x) * (y - a->y) - ((double)b->y - a->y) * (x - a->x));
        if(d < 0 || (d == 0 && !(s * (b->y - a->y) < 0 || (b->y == a->y && s * (b->x - a->x) > 0)))) return 0;
    }
    return 1;
}

int pm_run(const uint8_t *ta, size_t n, const uint8_t *vram, pm_result *r, pm_maps *maps) {
    static const int LI[8] = { 0, 3, 2, 3, 1, 3, 3, 3 };         /* list type -> OP, PT, TR */
    static const int OPB[3] = { 32, 16, 16 };
    if(!twok) { twok = 1; for(int i = 0; i < 1024; i++) { tw[i][0] = twid(0, i); tw[i][1] = twid(i, 0); } }
    memset(r, 0, sizeof(*r)); if(maps) memset(maps, 0, sizeof(*maps));
    nV = nP = nT = 0; for(int l = 0; l < 3; l++) for(int i = 0; i < PM_TILES; i++) B[l][i].n = 0;
    static int ptr[3][PM_TILES]; memset(ptr, 0, sizeof(ptr));
    int st = 0, cur = -1, dead = 1;      /* start of the strip, current polygon */
    r->ta_bytes = n; int clip[4] = { 0, 0, 19, 14 };
    for(size_t o = 0; o + 32 <= n; o += 32) {
        const uint8_t *q = ta + o; uint32_t w = rd32(q);
        if(w >> 29 == 1) { for(int i = 0; i < 4; i++) clip[i] = rd32(q + 16 + 4 * i) & 63; }     /* user tile clip: holds until the next one */
        else if(w >> 29 == 4) {
            GROW(P, nP, cP); poly *p = &P[nP]; p->isp = rd32(q + 4); p->tsp = rd32(q + 8); p->tcw = rd32(q + 12); p->list = LI[w >> 24 & 7]; p->tex = w >> 3 & 1;
            static const int SL[4] = { 1, 2, 4, 6 }; static int keep = 2; if(w >> 23 & 1) keep = SL[w >> 18 & 3]; p->slen = keep;
            static const int ALL[4] = { 0, 0, 19, 14 }; static int in; if(w >> 23 & 1) in = (w >> 16 & 3) == 2; memcpy(p->cl, in ? clip : ALL, sizeof(p->cl));
            dead = p->list > 2; cur = nP++; if(pm_ac && cur < PM_ACCT) { pm_acct *A_ = &pm_ac[cur]; memset(A_, 0, sizeof(*A_)); A_->isp = p->isp; A_->tsp = p->tsp; A_->tcw = p->tcw; A_->list = p->list; A_->tex = p->tex; pm_nac = cur + 1; } st = nV; r->nhead++;
        } else if(w >> 29 == 7 && !dead) {
            GROW(V, nV, cV); vtx *v = &V[nV++]; memcpy(&v->x, q + 4, 20); v->c = rd32(q + 24); r->nvert++;
            if(!(w >> 28 & 1)) continue;
            int k = nV - st - 2, L = P[cur].slen; st = st;
            if(k > 0) {
                r->strips++;
                int per = P[cur].tex ? 24 : 16;
                for(int g = 0; g < k; g += L) {             /* pieces of L triangles, as the TA stores them */
                    int m = k - g < L ? k - g : L; float X0 = 1e9, X1 = -1e9, Y0 = 1e9, Y1 = -1e9; static uint8_t seen[PM_TILES]; int touched[PM_TILES], nt = 0;
                    for(int i = g; i < g + m; i++) {
                        GROW(T, nT, cT); tri *t = &T[nT]; int a = st + i;
                        t->v[0] = a + (i & 1); t->v[1] = a + !(i & 1); t->v[2] = a + 2; t->p = cur;
                        const vtx *A = &V[a], *Bb = &V[a + 1], *C = &V[a + 2]; const vtx *p0 = &V[t->v[0]], *p1 = &V[t->v[1]];
                        t->A = ((double)p1->x - p0->x) * ((double)C->y - p0->y) - ((double)p1->y - p0->y) * ((double)C->x - p0->x);
                        t->x0 = fminf(A->x, fminf(Bb->x, C->x)); t->x1 = fmaxf(A->x, fmaxf(Bb->x, C->x)); t->y0 = fminf(A->y, fminf(Bb->y, C->y)); t->y1 = fmaxf(A->y, fmaxf(Bb->y, C->y));
                        int md = P[cur].isp >> 27 & 3; t->cull = md == 2 ? t->A <= 0 : md == 3 ? t->A >= 0 : md == 1 ? fabs(t->A) < 1 : t->A == 0;
                        r->tris++; r->tri_list[P[cur].list]++; if(t->cull) r->tris_cull++;
                        if(t->x1 < 0 || t->x0 >= PM_W || t->y1 < 0 || t->y0 >= PM_H) { r->tris_off++; nT++; continue; }
                        int a0 = t->x0 < 0 ? 0 : (int)t->x0 >> 5, a1 = t->x1 >= PM_W ? 19 : (int)t->x1 >> 5, b0 = t->y0 < 0 ? 0 : (int)t->y0 >> 5, b1 = t->y1 >= PM_H ? 14 : (int)t->y1 >> 5;
                        { const int *cl = P[cur].cl; if(a0 < cl[0]) a0 = cl[0]; if(b0 < cl[1]) b0 = cl[1]; if(a1 > cl[2]) a1 = cl[2]; if(b1 > cl[3]) b1 = cl[3]; }
                        for(int y = b0; y <= b1; y++) for(int x = a0; x <= a1; x++) {
                            bin *z = &B[P[cur].list][y * 20 + x]; GROW(z->t, z->n, z->c); z->t[z->n++] = nT;
                            if(!seen[y * 20 + x]) { seen[y * 20 + x] = 1; touched[nt++] = y * 20 + x; }
                        }
                        nT++;
                    }
                    (void)X0; (void)X1; (void)Y0; (void)Y1;
                    for(int i = 0; i < nt; i++) { seen[touched[i]] = 0; ptr[P[cur].list][touched[i]]++; }
                    if(nt) r->param_bytes += 12 + (m + 2) * per;        /* off-screen pieces are not stored */
                }
            }
            st = nV;
        }
    }
    for(int l = 0; l < 3; l++) for(int i = 0; i < PM_TILES; i++) {
        int c = ptr[l][i]; if(c > r->opb_max[l]) r->opb_max[l] = c; if(l == 2 && B[l][i].n > r->tr_tile_max) r->tr_tile_max = B[l][i].n;
        int blocks = (c + 1 + OPB[l] - 2) / (OPB[l] - 1);        /* each block ends with a link or the end mark */
        if(blocks > 1) { r->opb_tiles[l]++; r->opb_extra += (blocks - 1) * OPB[l] * 4; }
    }
    static plane *PLN; static int cPL; static uint8_t *hasp; if(nT >= cPL) { cPL = nT + 4096; PLN = realloc(PLN, cPL * sizeof(plane)); hasp = realloc(hasp, cPL); } memset(hasp, 0, nT + 1);
#define PLANE(t) (hasp[t] ? &PLN[t] : (mkplane(&T[t], &PLN[t]), hasp[t] = 1, &PLN[t]))
    static frag F[1024][MAXF]; static int nf[1024];
    double prev_tsp[PM_CASES] = { 0 }, tot[PM_CASES] = { 0 }, busy_i[PM_CASES] = { 0 }, busy_t[PM_CASES] = { 0 };   /* busy: when the ISP / the TSP is ready with the tiles so far */
    for(int tx = 0; tx < 20; tx++) for(int ty = 0; ty < 15; ty++) {         /* KallistiOS orders the tiles by columns */
        int id = ty * 20 + tx, X = tx * 32, Y = ty * 32;
        float z[1024]; int tag[1024]; double ispc[3] = { 0, 0, 0 }, tspc[3] = { 0, 0, 0 }, ispl[3][PM_CASES] = { { 0 } }; tstat s = { 0, 0 }; int vis[3] = { 0, 0, 0 };
        for(int i = 0; i < 1024; i++) { z[i] = 0; tag[i] = -1; }
        int passes[3] = { 1, 1, 1 }; pm_tile *tl = pm_tl ? &pm_tl[tx * 15 + ty] : NULL; if(tl) memset(tl, 0, sizeof(*tl));
        for(int l = 0; l < 3; l++) {
            bin *b = &B[l][id]; static int mark[1]; (void)mark;
            if(l) memset(nf, 0, sizeof(nf));
            for(int i = 0; i < b->n; i++) {
                const tri *t = &T[b->t[i]];
                if(t->cull) { r->cull_tile++; if(tl) tl->cull[l]++; for(int c = 0; c < PM_CASES; c++) ispl[l][c] += pm_c.culled[c]; continue; }
                int y0 = t->y0 < Y ? 0 : (int)t->y0 - Y, y1 = t->y1 >= Y + 32 ? 31 : (int)t->y1 - Y, x0 = t->x0 < X ? 0 : (int)t->x0 - X, x1 = t->x1 >= X + 32 ? 31 : (int)t->x1 - X;
                r->tri_tile[l]++; if(tl) tl->rows[l][y1 - y0 + 1]++;
                for(int c = 0; c < PM_CASES; c++) ispl[l][c] += y1 - y0 + 1 > pm_c.setup[c] ? y1 - y0 + 1 : pm_c.setup[c];
                if(pm_ac && t->p < PM_ACCT) { pm_ac[t->p].tmp += y1 - y0 + 1 > pm_c.setup[PM_MID] ? y1 - y0 + 1 : pm_c.setup[PM_MID]; pm_ac[t->p].tt++; }
                const plane *q = PLANE(b->t[i]);
                for(int y = y0; y <= y1; y++) for(int x = x0; x <= x1; x++) {
                    double px = X + x + 0.5, py = Y + y + 0.5;
                    if(!inside(t, px, py)) continue;
                    float d = q->z0 + q->zx * (px - q->x0) + q->zy * (py - q->y0); int k = y * 32 + x;
                    if(!l) { r->px_op_layers++; if(maps && maps->opl[Y + y][X + x] < 255) maps->opl[Y + y][X + x]++; if(d >= z[k]) { z[k] = d; tag[k] = b->t[i]; } }
                    else if(d >= z[k] && nf[k] < MAXF) { if(pm_ac && t->p < PM_ACCT) pm_ac[t->p].frag++; F[k][nf[k]].z = d; F[k][nf[k]++].t = b->t[i]; }
                }
            }
            /* shading of this list; pixels are taken triangle by triangle in the order of the first pixel */
            static int seen[1024]; int ns = 0; memset(seen, 0, sizeof(seen));
#define SEEN(t) { int j = 0; for(; j < ns && seen[j] != (t); j++) ; if(j == ns && ns < 1024) { seen[ns++] = (t); vis[l]++; } }
            static uint8_t stop[1024]; int npass = 1;
            if(l && pm_bypass) { memset(stop, 0, sizeof(stop)); for(int k = 0; k < 1024; k++) { if(nf[k] > npass) npass = nf[k]; if(nf[k] > 1) qsort(F[k], nf[k], sizeof(frag), bycmp); if(l == 2) for(int i = 0; i < nf[k] / 2; i++) { frag q_ = F[k][i]; F[k][i] = F[k][nf[k] - 1 - i]; F[k][nf[k] - 1 - i] = q_; } } }
            for(int ps = 0; ps < npass; ps++)
            for(int k = 0; k < 1024; k++) {
                double px = X + (k & 31) + 0.5, py = Y + (k >> 5) + 0.5, u, v;
                long m0 = s.miss, c0 = s.code; double cy = 0;
#define TEX(t, a) { const poly *p = &P[T[t].p]; if(p->tex) { const plane *q = PLANE(t); long m_ = s.miss, c_ = s.code; double k_ = uvat(q, px, py, &u, &v, 8 << (p->tsp >> 3 & 7), 8 << (p->tsp & 7)); a = sample(p, vram, u, v, k_, &s, r); if(pm_ac && T[t].p < PM_ACCT) { pm_acct *A_ = &pm_ac[T[t].p]; A_->px++; A_->miss += s.miss - m_; A_->code += s.code - c_; if(a < 8) A_->px0++; if(a >= 248) A_->px1++; } } else { a = 255; r->px_fmt[3]++; if(pm_ac && T[t].p < PM_ACCT) pm_ac[T[t].p].px++; } }
                if(!l) { cy = 1; if(tag[k] >= 0) { int a; r->px_op++; TEX(tag[k], a); (void)a; SEEN(tag[k]); } else r->px_bg++; }
                else if(l && pm_bypass) {
                    if(ps >= nf[k] || stop[k]) continue;
                    int a; cy = 1; TEX(F[k][ps].t, a); SEEN(F[k][ps].t);
                    if(l == 1) { r->px_pt++; if(ps + 1 > passes[1]) passes[1] = ps + 1; if(a >= pm_c.pt_ref) { z[k] = F[k][ps].z; stop[k] = 1; } }
                    else { r->px_tr++; if(ps + 1 > passes[2]) passes[2] = ps + 1; if(ps == 3) r->tr_full++; }
                }
                else if(nf[k]) {
                    if(l == 1) {
                        qsort(F[k], nf[k], sizeof(frag), bycmp); int i, a = 0;
                        for(i = 0; i < nf[k]; i++) { r->px_pt++; cy += 1; TEX(F[k][i].t, a); SEEN(F[k][i].t); if(a >= pm_c.pt_ref) { z[k] = F[k][i].z; i++; break; } }
                        if(i > passes[1]) passes[1] = i;
                    } else {
                        for(int i = 0; i < nf[k]; i++) { int a; cy += 1; TEX(F[k][i].t, a); (void)a; SEEN(F[k][i].t); }
                        r->px_tr += nf[k]; if(nf[k] > passes[2]) passes[2] = nf[k]; if(nf[k] >= 4) r->tr_full++;
                    }
                }
                tspc[l] += cy;
                if(tl) { tl->miss[l] += s.miss - m0; tl->code[l] += s.code - c0; }
                if(maps) { maps->shade[Y + (k >> 5)][X + (k & 31)] += cy + (s.miss - m0) * pm_c.miss[PM_MID] + (s.code - c0) * pm_c.code_miss[PM_MID]; if(l) { int q = maps->layers[Y + (k >> 5)][X + (k & 31)] + (int)cy; maps->layers[Y + (k >> 5)][X + (k & 31)] = q > 255 ? 255 : q; } }
            }
        }
        (void)ispc;
        if(tl) for(int l = 0; l < 3; l++) { tl->pass[l] = passes[l]; tl->vis[l] = vis[l]; tl->px[l] = tspc[l]; }
        if(pm_ac) { for(int l = 0; l < 3; l++) { double k = !l ? 1 : l == 1 ? (passes[1] < pm_c.pt_pass[PM_MID] ? passes[1] : pm_c.pt_pass[PM_MID]) : passes[l] < pm_c.tr_pass[PM_MID] ? passes[l] : pm_c.tr_pass[PM_MID]; for(int i = 0; i < B[l][id].n; i++) { int p = T[B[l][id].t[i]].p; if(p < PM_ACCT) { pm_ac[p].isp_cy += pm_ac[p].tmp * k; pm_ac[p].tmp = 0; } } } }
        if(passes[1] > r->max_pt) r->max_pt = passes[1]; if(passes[2] > r->max_tr) r->max_tr = passes[2];
        r->miss += s.miss; r->code += s.code;
        for(int c = 0; c < PM_CASES; c++) {
            double k1 = passes[1] < pm_c.pt_pass[c] ? passes[1] : pm_c.pt_pass[c], k2 = passes[2] < pm_c.tr_pass[c] ? passes[2] : pm_c.tr_pass[c];
            double isp = ispl[0][c] + ispl[1][c] * k1 + ispl[2][c] * k2, te = s.miss * pm_c.miss[c] + s.code * pm_c.code_miss[c];
            double t0 = tspc[0] + vis[0] * pm_c.tsp_tri[c], t1 = tspc[1] + vis[1] * pm_c.tsp_tri[c], t2 = tspc[2] + vis[2] * pm_c.tsp_tri[c], tsp = t0 + t1 + t2 + te;
            /* The ISP works one tile ahead of the TSP.  With cut-outs in the list it cannot: it must know which texels are clear, so it waits for the solid faces to be shaded, then goes pass by pass with the TSP */
            const double k = pm_c.serial[c], a = busy_i[c] + pm_c.tile[c] + ispl[0][c]; int cut = 0;
            for(int i = 0; i < B[1][id].n && !cut; i++) cut = !T[B[1][id].t[i]].cull;
            if(cut && pm_c.pt_wait[c]) { busy_i[c] = (a > busy_t[c] ? a : busy_t[c]) + t0 + te + ispl[1][c] * k1 + t1 + ispl[2][c] * k2; busy_t[c] = busy_i[c] + t2; }
            else { double i_ = a + ispl[1][c] * k1 + ispl[2][c] * k2; busy_i[c] = i_ > busy_t[c] ? i_ : busy_t[c]; busy_t[c] = busy_i[c] + tsp; }
            tot[c] += isp + tsp + pm_c.tile[c]; prev_tsp[c] = tsp;
            double *pp = r->part[c]; pp[0] += pm_c.tile[c]; pp[1] += ispl[0][c]; pp[2] += ispl[1][c] * k1; pp[3] += ispl[2][c] * k2; pp[4] += t0; pp[5] += t1; pp[6] += t2; pp[7] += te;
            if(maps) { maps->tile[c][ty][tx] = isp * k + (isp > tsp ? isp : tsp) * (1 - k) + tsp * k; if(c == PM_MID) { maps->isp[ty][tx] = isp; maps->tsp[ty][tx] = tsp; } }
        }
    }
    for(int c = 0; c < PM_CASES; c++) { r->ms[c] = (busy_t[c] * (1 - pm_c.serial[c]) + tot[c] * pm_c.serial[c]) / 1e5; for(int i = 0; i < 8; i++) r->part[c][i] /= 1e5; }
    return 0;
}
