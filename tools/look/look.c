/* look.c - 見た目の点検。移植版の描画部(citydraw.c と scenery.c をそのまま使う)が出す TA の列をソフトウェアの PVR2 で描き、
 * 同じカメラで元データ(orig.py が作る .org)も描いて比べる。説明: docs/LOOK.md
 * usage: look PAK SKY ORG STATIONS OUT CITY first step [list of station numbers to save as pictures | all | -] */
#include <kos.h>
#include <sys/mman.h>
#include "citydraw.h"
#include "scenery.h"
#define W 640
#define H 480
#define NP (W * H)
typedef uint8_t u8; typedef uint32_t u32;

/* ------------------------------------------------------------ KOS stand-in */
uint8_t host_sq[32] __attribute__((aligned(32)));
static float mtx[4][4]; float (*host_m)[4] = mtx;
static u8 vram[8 << 20]; static size_t vtop;
static u8 ta[8 << 20]; static size_t tn;
file_t fs_open(const char *n, int f) { return open(n, f); }
void fs_close(file_t f) { close(f); }
off_t fs_seek(file_t f, off_t o, int w) { return lseek(f, o, w); }
ssize_t fs_read(file_t f, void *b, size_t n) { return read(f, b, n); }
pvr_ptr_t pvr_mem_malloc(size_t n) { n = (n + 31) & ~31u; if(vtop + n > sizeof(vram)) return NULL; vtop += n; return (void *)(uintptr_t)(0xa4000000u + vtop - n); }
void pvr_mem_free(pvr_ptr_t p) { (void)p; }
void pvr_txr_load(const void *s, pvr_ptr_t d, uint32_t n) { memcpy(vram + ((uintptr_t)d & 0x7fffff), s, n); }
void pvr_dr_commit(void *p) { if(tn + 32 <= sizeof(ta)) memcpy(ta + tn, p, 32); tn += 32; }

/* ------------------------------------------------------------ textures: levels[0] = largest, RGBA8 */
typedef struct { int w, h, n; u8 *l[12]; } tex_t;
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
static struct { u32 tcw, sz; tex_t t; } tcache[4096]; static int ntc;
static const tex_t *pvr_tex(u32 tcw, u32 tsp) {
    u32 sz = tsp & 63;
    for(int i = 0; i < ntc; i++) if(tcache[i].tcw == tcw && tcache[i].sz == sz) return &tcache[i].t;
    if(ntc == 4096) { puts("texture cache full"); exit(2); }
    tex_t *t = &tcache[ntc].t; tcache[ntc].tcw = tcw; tcache[ntc++].sz = sz;
    int w = 8 << (sz >> 3), h = 8 << (sz & 7), mip = tcw >> 31, vq = tcw >> 30 & 1, f = tcw >> 27 & 7;
    const u8 *b = vram + ((tcw & 0x1fffff) << 3), *end = vram + sizeof(vram);
    if(mip) h = w;
    t->w = w; t->h = h; t->n = 0;
    for(int k = 0; w >> k && h >> k; k++) {
        int lw = w >> k, lh = h >> k; u8 *o = t->l[t->n++] = malloc(lw * lh * 4);
        const u8 *p = b + (vq ? 2048 + (mip ? (lw == 1 ? 0 : 1 + (lw * lw / 4 - 1) / 3) : 0) : mip ? 6 + 2 * ((lw * lw - 1) / 3) : 0);
        for(int y = 0; y < lh; y++) for(int x = 0; x < lw; x++) {
            const u8 *q;
            if(vq) { int bw = lw > 1 ? lw / 2 : 1, bh = lh > 1 ? lh / 2 : 1; const u8 *i = p + tw(x / 2, y / 2, bw, bh); q = i < end ? b + *i * 8 + ((x & 1) * 2 + (y & 1)) * 2 : b; }
            else q = p + tw(x, y, lw, lh) * 2;
            un16(q + 1 < end ? q[0] | q[1] << 8 : 0, f, o + (y * lw + x) * 4);
        }
        if(!mip) break;
    }
    return t;
}
static inline int wrapi(int x, int n, int m) { if(m == 2) return x < 0 ? 0 : x >= n ? n - 1 : x; if(m == 1) { int p = ((x % (2 * n)) + 2 * n) % (2 * n); return p < n ? p : 2 * n - 1 - p; } x %= n; return x < 0 ? x + n : x; }
static void bil(const tex_t *t, int k, float u, float v, int mu, int mv, float *o) {
    int w = t->w >> k, h = t->h >> k; if(w < 1) w = 1; if(h < 1) h = 1;
    if(!(fabsf(u) < 1e6f)) u = 0; if(!(fabsf(v) < 1e6f)) v = 0;
    float x = u * w - .5f, y = v * h - .5f; int x0 = (int)floorf(x), y0 = (int)floorf(y); float a = x - x0, b = y - y0;
    int xa = wrapi(x0, w, mu), xb = wrapi(x0 + 1, w, mu), ya = wrapi(y0, h, mv), yb = wrapi(y0 + 1, h, mv); const u8 *l = t->l[k];
    const u8 *p = l + (ya * w + xa) * 4, *q = l + (ya * w + xb) * 4, *r = l + (yb * w + xa) * 4, *s = l + (yb * w + xb) * 4;
    for(int c = 0; c < 4; c++) o[c] = ((p[c] * (1 - a) + q[c] * a) * (1 - b) + (r[c] * (1 - a) + s[c] * a) * b) * (1 / 255.f);
}
/* rho = texels per pixel at level 0; tri = blend two levels (Xbox), else the nearest one (PVR2, bilinear) */
static void sample(const tex_t *t, float u, float v, int mu, int mv, float rho, int tri, float *o) {
    float l = rho > 1e-9f ? log2f(rho) : -9; if(l < 0) l = 0; if(l > t->n - 1) l = t->n - 1;
    if(!tri) { bil(t, (int)(l + .5f), u, v, mu, mv, o); return; }
    int k = (int)l; float f = l - k, p[4]; bil(t, k, u, v, mu, mv, o);
    if(f > .02f && k + 1 < t->n) { bil(t, k + 1, u, v, mu, mv, p); for(int c = 0; c < 4; c++) o[c] += (p[c] - o[c]) * f; }
}

/* ------------------------------------------------------------ rasteriser shared by both pictures */
typedef struct { float x, y, z, u, v, u1, v1, c[4]; } sv_t;        /* z = 1/w for the attributes */
typedef struct {
    const tex_t *t0, *t1; int mu, mv, mu1, mv1, env, opc, opa, op1c, op1a, use_a, tri, always, cull, src, dst, id; float ref, zk, za, lodk;
} st_t;                                                             /* za: absolute depth bias; env: PVR2 texture environment, -1 = Xbox stages opc.. */
typedef struct { float z; u8 c[4]; int id; int next; u8 src, dst; } frag_t;
typedef struct { float z[NP]; u8 c[NP][4]; int id[NP]; int head[NP]; int top[NP]; float fz[NP]; } img_t;
static frag_t *frag; static int nfrag; enum { MAXFRAG = 24 << 20 };
static float fogc[3], fogd;                                         /* original only: exp2 fog */
static int fog_on;
static void clear(img_t *m) { memset(m, 0, sizeof(*m)); nfrag = 1; for(int i = 0; i < NP; i++) { m->id[i] = m->top[i] = -1; m->c[i][0] = 115; m->c[i][1] = 153; m->c[i][2] = 217; m->c[i][3] = 255; } }
static inline float cl(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static void op_x(int op, const float *t, const float *c, float *o) {    /* colour operations of the original (table 0x20CCC8 and 0xAABCF) */
    for(int i = 0; i < 3; i++) o[i] = cl(op == 0 ? t[i] : op == 1 ? c[i] : op == 3 ? t[i] + c[i] : op == 4 ? t[i] + c[i] - t[i] * c[i] : op == 5 ? t[i] - c[i] : op == 6 ? c[i] + (t[i] - c[i]) * t[3] : op == 0x10 ? t[i] + c[i] * (1 - t[3]) : t[i] * c[i]);
}
static void tri(img_t *m, const st_t *s, int tr, const sv_t *a, const sv_t *b, const sv_t *c) {
    double ar = ((double)b->x - a->x) * ((double)c->y - a->y) - ((double)c->x - a->x) * ((double)b->y - a->y);
    if(ar == 0 || ar != ar) return;
    if(s->cull == 3 && ar > 0) return;                               /* set by main: sign of a front face */
    float fx0 = fminf(a->x, fminf(b->x, c->x)), fx1 = fmaxf(a->x, fmaxf(b->x, c->x)), fy0 = fminf(a->y, fminf(b->y, c->y)), fy1 = fmaxf(a->y, fmaxf(b->y, c->y));
    if(fx1 < 0 || fy1 < 0 || fx0 > W || fy0 > H) return;
    int x0 = fx0 < 0 ? 0 : (int)ceilf(fx0 - .5f), x1 = fx1 > W ? W - 1 : (int)floorf(fx1 - .5f), y0 = fy0 < 0 ? 0 : (int)ceilf(fy0 - .5f), y1 = fy1 > H ? H - 1 : (int)floorf(fy1 - .5f);
    if(x1 > W - 1) x1 = W - 1; if(y1 > H - 1) y1 = H - 1;
    double inv = 1 / ar, ax = a->x, ay = a->y;
    double wbx = (c->y - ay) * inv, wby = -(c->x - ax) * inv, wcx = -(b->y - ay) * inv, wcy = (b->x - ax) * inv;    /* barycentrics of b and c */
    const float *pa = &a->z, *pb = &b->z, *pc = &c->z; double gx[9], gy[9], g0[9];
    for(int i = 0; i < 9; i++) {
        double qa = i ? (double)pa[i] * a->z : a->z, qb = i ? (double)pb[i] * b->z : b->z, qc = i ? (double)pc[i] * c->z : c->z;
        gx[i] = (qb - qa) * wbx + (qc - qa) * wcx; gy[i] = (qb - qa) * wby + (qc - qa) * wcy; g0[i] = qa - gx[i] * ax - gy[i] * ay;
    }
    double e0[3], ex_[3], ey[3]; ex_[1] = wbx; ey[1] = wby; e0[1] = -wbx * ax - wby * ay; ex_[2] = wcx; ey[2] = wcy; e0[2] = -wcx * ax - wcy * ay; ex_[0] = -wbx - wcx; ey[0] = -wby - wcy; e0[0] = 1 - e0[1] - e0[2];
    float W0 = s->t0 ? s->t0->w : 0, H0 = s->t0 ? s->t0->h : 0, W1 = s->t1 ? s->t1->w : 0, H1 = s->t1 ? s->t1->h : 0;
    for(int y = y0; y <= y1; y++) for(int x = x0; x <= x1; x++) {
        double px = x + .5, py = y + .5; int in = 1;
        for(int i = 0; i < 3; i++) { double e = e0[i] + ex_[i] * px + ey[i] * py; if(e < 0 || (e == 0 && !(ex_[i] > 0 || (ex_[i] == 0 && ey[i] > 0)))) { in = 0; break; } }
        if(!in) continue;
        int k = y * W + x; double q = g0[0] + gx[0] * px + gy[0] * py; if(q <= 0) continue;
        float z = (float)(q * s->zk) + s->za;
        if(!s->always && z < m->z[k]) continue;
        double w = 1 / q; float t[9], o[4], T[4], c4[4];
        for(int i = 1; i < 9; i++) t[i] = (float)((g0[i] + gx[i] * px + gy[i] * py) * w);
        for(int i = 0; i < 4; i++) c4[i] = cl(t[5 + i]);
        memcpy(o, c4, 16);
        if(s->t0) {
            float ux = (float)((gx[1] - t[1] * gx[0]) * w) * W0, uy = (float)((gy[1] - t[1] * gy[0]) * w) * W0, vx = (float)((gx[2] - t[2] * gx[0]) * w) * H0, vy = (float)((gy[2] - t[2] * gy[0]) * w) * H0;
            float r = sqrtf(fmaxf(ux * ux + vx * vx, uy * uy + vy * vy)) * s->lodk; sample(s->t0, t[1], t[2], s->mu, s->mv, r, s->tri, T);
            if(s->env >= 0) {
                if(s->env == 0) memcpy(o, T, 16);
                else if(s->env == 2) { for(int i = 0; i < 3; i++) o[i] = c4[i] + (T[i] - c4[i]) * T[3]; }
                else { for(int i = 0; i < 3; i++) o[i] = T[i] * c4[i]; o[3] = s->env == 1 ? T[3] : T[3] * c4[3]; }
            }
            else { op_x(s->opc, T, c4, o); o[3] = s->opa == 0 ? T[3] : s->opa == 1 ? c4[3] : T[3] * c4[3]; }
        }
        if(s->t1) {
            float ux = (float)((gx[3] - t[3] * gx[0]) * w) * W1, uy = (float)((gy[3] - t[3] * gy[0]) * w) * W1, vx = (float)((gx[4] - t[4] * gx[0]) * w) * H1, vy = (float)((gy[4] - t[4] * gy[0]) * w) * H1, p[4];
            sample(s->t1, t[3], t[4], s->mu1, s->mv1, sqrtf(fmaxf(ux * ux + vx * vx, uy * uy + vy * vy)), 1, T); memcpy(p, o, 16); op_x(s->op1c, T, p, o); o[3] = s->op1a == 0 ? T[3] : s->op1a == 1 ? p[3] : T[3] * p[3];
        }
        if(s->ref > 0 && o[3] < s->ref) continue;
        if(fog_on && !s->always) { float f = expf(-fogd * (float)w); for(int i = 0; i < 3; i++) o[i] = fogc[i] + (o[i] - fogc[i]) * f; }
        u8 *d; if(!tr) { m->z[k] = z; m->id[k] = s->id; m->fz[k] = (float)w; d = m->c[k]; }
        else {
            if(o[3] < .004f && s->src == 4) continue;
            if(nfrag >= MAXFRAG) { puts("fragments full"); return; }
            frag_t *f = &frag[nfrag]; f->z = z; f->id = s->id; f->src = s->src; f->dst = s->dst; int *pp = &m->head[k]; while(*pp && frag[*pp].z <= z) pp = &frag[*pp].next; f->next = *pp; *pp = nfrag++; d = f->c;   /* list: far first; equal depth: later is nearer */
        }
        for(int i = 0; i < 3; i++) d[i] = (u8)(o[i] * 255 + .5f);
        d[3] = tr || s->use_a ? (u8)(cl(o[3]) * 255 + .5f) : 255;
    }
}
static float bf(int f, int i, const float *s, const float *d, int is_src) {    /* PVR2 numbering; 2/3 = the other colour */
    switch(f) { case 0: return 0; case 1: return 1; case 2: return is_src ? d[i] : s[i]; case 3: return 1 - (is_src ? d[i] : s[i]); case 4: return s[3]; case 5: return 1 - s[3]; case 6: return d[3]; default: return 1 - d[3]; }
}
static void resolve(img_t *m) {
    for(int k = 0; k < NP; k++) {
        m->top[k] = m->id[k];
        if(!m->head[k]) continue;
        float d[4]; for(int i = 0; i < 4; i++) d[i] = m->c[k][i] / 255.f;
        for(int f = m->head[k]; f; f = frag[f].next) {
            if(frag[f].z < m->z[k]) continue;
            float s[4], o[4]; for(int i = 0; i < 4; i++) s[i] = frag[f].c[i] / 255.f;
            for(int i = 0; i < 4; i++) o[i] = cl(s[i] * bf(frag[f].src, i, s, d, 1) + d[i] * bf(frag[f].dst, i, s, d, 0));
            if(fabsf(o[0] - d[0]) + fabsf(o[1] - d[1]) + fabsf(o[2] - d[2]) > .15f) m->top[k] = frag[f].id;
            memcpy(d, o, 16);
        }
        for(int i = 0; i < 3; i++) m->c[k][i] = (u8)(d[i] * 255 + .5f);
    }
}

/* ------------------------------------------------------------ the port: TA stream -> picture */
static int ref_pt = 128;
static void draw_ta(img_t *m) {
    st_t s; int list = 0, n = 0, id = 0; sv_t v[3]; memset(&s, 0, sizeof(s));
    clear(m); fog_on = 0;
    for(size_t o = 0; o + 32 <= tn; o += 32) {
        const u32 *w = (const u32 *)(ta + o); const float *f = (const float *)w;
        if(w[0] >> 29 == 4) {
            list = w[0] >> 24 & 7; n = 0; id++; u32 isp = w[1], tsp = w[2]; memset(&s, 0, sizeof(s));
            s.t0 = w[0] & 8 ? pvr_tex(w[3], tsp) : NULL; s.env = tsp >> 6 & 3; s.mu = tsp >> 16 & 1 ? 2 : tsp >> 18 & 1; s.mv = tsp >> 15 & 1 ? 2 : tsp >> 17 & 1;
            s.always = isp >> 29 == 7; s.cull = isp >> 27 & 3; s.use_a = tsp >> 20 & 1; s.src = tsp >> 29; s.dst = tsp >> 26 & 7; s.zk = 1; s.lodk = (tsp >> 8 & 15) / 4.f; if(s.lodk <= 0) s.lodk = 1; s.ref = list == 4 ? ref_pt / 255.f : 0; s.id = id;
        }
        else if(w[0] >> 29 == 7) {
            sv_t p = { f[1], f[2], f[3], f[4], f[5], 0, 0, { (w[6] >> 16 & 255) / 255.f, (w[6] >> 8 & 255) / 255.f, (w[6] & 255) / 255.f, s.use_a || list != 0 ? (w[6] >> 24) / 255.f : 1 } };
            if(n >= 2) { sv_t q = p; if(n & 1) tri(m, &s, list == 2, &v[1], &v[0], &q); else tri(m, &s, list == 2, &v[0], &v[1], &q); }
            if(n >= 2) { v[0] = v[1]; v[1] = p; } else v[n] = p;
            n = w[0] >> 28 & 1 ? 0 : n + 1;
        }
    }
    resolve(m);
}

/* ------------------------------------------------------------ the original */
typedef struct { float p[3], uv[4], n[3]; u8 pc[4], am[4], di[4]; } ov_t;                                      /* pc: colour with the port's lighting rule */
typedef struct { int32_t tex, tex1, opc, opa, op1c, op1a, mu, mv, mu1, mv1, flags, src, dst, ref, zb, obj, mesh, first, count, port; float c[3], r, em[3], oc[3], or_, dist; } om_t;
enum { F_BLEND = 1, F_TWO = 2, F_LIT = 4, F_BACK = 8, F_FOLLOW = 16, F_CITY = 32, F_NOZ = 64 };
typedef struct { int32_t w, h, n; u32 off; } ot_t;
static ov_t *ov; static om_t *om; static tex_t *otx; static int nom, no_t;
typedef struct { float eye[3], fwd[3], up[3], amb[3], dif[3], dir[3], fogc[3], fogd, far; int32_t kind; } stn_t;
static float eye[3], fwd[3], rgt[3], upv[3];
static inline float dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void draw_org(img_t *m, const stn_t *st, int truth) {
    clear(m); fog_on = truth && st->fogd > 0; memcpy(fogc, st->fogc, 12); fogd = st->fogd;
    for(int pass = 0; pass < 3; pass++) for(int i = 0; i < nom; i++) {
        const om_t *o = &om[i]; int back = o->flags & F_BACK ? 1 : 0, bl = o->flags & F_BLEND ? 1 : 0;
        if(pass != (back ? 0 : bl ? 2 : 1)) continue;
        float d[3], ofs[3] = { 0, 0, 0 }; if(o->flags & F_FOLLOW) { ofs[0] = eye[0]; ofs[2] = eye[2]; }
        for(int k = 0; k < 3; k++) d[k] = o->oc[k] + ofs[k] - eye[k];
        if(o->flags & F_CITY && dot(d, d) > (st->far + o->or_) * (st->far + o->or_)) continue;
        if(o->dist > 0 && d[0] * d[0] + d[2] * d[2] > o->dist * o->dist) continue;
        for(int k = 0; k < 3; k++) d[k] = o->c[k] + ofs[k] - eye[k];
        float w = dot(d, fwd), x = fabsf(dot(d, rgt)), y = fabsf(dot(d, upv));
        if(w < 4 - o->r || x * .7924f - w * .61f > o->r || y * .8661f - w * .5f > o->r) continue;
        st_t s; memset(&s, 0, sizeof(s)); s.t0 = o->tex >= 0 ? &otx[o->tex] : NULL; s.t1 = o->tex1 >= 0 && o->tex >= 0 ? &otx[o->tex1] : NULL; s.env = -1; s.opc = o->opc; s.opa = o->opa; s.op1c = o->op1c; s.op1a = o->op1a; s.mu = o->mu; s.mv = o->mv; s.mu1 = o->mu1; s.mv1 = o->mv1;
        s.tri = 1; s.lodk = 1; s.cull = o->flags & F_TWO ? 0 : 3; s.ref = bl ? o->ref / 255.f : 0; s.zk = 1; s.za = back ? 0 : o->zb * 7e-7f; s.zk = back ? 1 / 64.f : 1; s.src = o->src; s.dst = o->dst; s.id = i;
        int opq = bl && s.src == 4 && s.dst == 5 && s.ref > .4f && !truth && o->port != 2;                      /* the port draws it as punch-through: not a sorting question */
        for(int j = 0; j < o->count; j += 3) {
            const ov_t *p = &ov[o->first + j]; struct { sv_t s; float w; } q[3], c[4]; int n = 0, in = 0;
            for(int k = 0; k < 3; k++) {
                float e[3] = { p[k].p[0] + ofs[0] - eye[0], p[k].p[1] + ofs[1] - eye[1], p[k].p[2] + ofs[2] - eye[2] }; q[k].w = dot(e, fwd); q[k].s.x = 320 * q[k].w + 415.692f * dot(e, rgt); q[k].s.y = 240 * q[k].w - 415.692f * dot(e, upv); in += q[k].w > 4;
                memcpy(&q[k].s.u, p[k].uv, 16);
                if(!truth || !(o->flags & F_LIT)) for(int h = 0; h < 4; h++) q[k].s.c[h] = (truth ? p[k].am[h] : p[k].pc[h]) / 255.f;
                else { float l = -dot(p[k].n, st->dir); if(l < 0) l = 0; for(int h = 0; h < 3; h++) q[k].s.c[h] = cl(o->em[h] + p[k].am[h] / 255.f * st->amb[h] + p[k].di[h] / 255.f * st->dif[h] * l); q[k].s.c[3] = p[k].di[3] / 255.f; }
            }
            if(!in) continue;
            if(in == 3) { memcpy(c, q, sizeof(q)); n = 3; }
            else for(int k = 0; k < 3; k++) {
                int l = (k + 1) % 3; if(q[k].w > 4) c[n++] = q[k];
                if((q[k].w > 4) != (q[l].w > 4)) { float t = (4 - q[k].w) / (q[l].w - q[k].w), *A = (float *)&q[k], *B = (float *)&q[l], *C = (float *)&c[n++]; for(int h = 0; h < 12; h++) C[h] = A[h] + (B[h] - A[h]) * t; }
            }
            for(int k = 0; k < n; k++) { float iw = 1 / c[k].w; c[k].s.x *= iw; c[k].s.y *= iw; c[k].s.z = iw; }
            for(int k = 2; k < n; k++) tri(m, &s, bl && !opq, &c[0].s, &c[k - 1].s, &c[k].s);
        }
    }
    resolve(m); fog_on = 0;
}

/* ------------------------------------------------------------ comparison */
enum { C_OK, C_FAR, C_MISS, C_EXTRA, C_COL, C_N };
typedef struct { int32_t pix, miss, far, extra, col, views, worst, worst_view; float d[3], b[3], o2[3]; } acc_t;
static acc_t *acc;
static float env_d(const img_t *a, const img_t *b, int x, int y) {      /* how far a's pixel lies outside the 3x3 range of b */
    int lo[3] = { 255, 255, 255 }, hi[3] = { 0, 0, 0 }, r = 0; const u8 *p = a->c[y * W + x];
    for(int j = -1; j < 2; j++) for(int i = -1; i < 2; i++) { int X = x + i, Y = y + j; if(X < 0 || Y < 0 || X >= W || Y >= H) continue; const u8 *q = b->c[Y * W + X]; for(int c = 0; c < 3; c++) { if(q[c] < lo[c]) lo[c] = q[c]; if(q[c] > hi[c]) hi[c] = q[c]; } }
    for(int c = 0; c < 3; c++) { int e = p[c] < lo[c] ? lo[c] - p[c] : p[c] > hi[c] ? p[c] - hi[c] : 0; if(e > r) r = e; }
    return r;
}
static float zmax3(const img_t *a, int x, int y) { float r = 0; for(int j = -1; j < 2; j++) for(int i = -1; i < 2; i++) { int X = x + i, Y = y + j; if(X >= 0 && Y >= 0 && X < W && Y < H && a->z[Y * W + X] > r) r = a->z[Y * W + X]; } return r; }
static void save(const char *dir, const char *city, int n, const char *tag, const img_t *m) {
    char b[512]; snprintf(b, 512, "%s/%s_%04d_%s.ppm", dir, city, n, tag); FILE *f = fopen(b, "wb"); fprintf(f, "P6 %d %d 255\n", W, H); for(int i = 0; i < NP; i++) fwrite(m->c[i], 1, 3, f); fclose(f);
}
static void *slurp(const char *n, size_t *sz) { int f = open(n, O_RDONLY); if(f < 0) { printf("no %s\n", n); exit(2); } *sz = lseek(f, 0, 2); lseek(f, 0, 0); u8 *p = memalign(64, *sz + 64); for(size_t o = 0; o < *sz;) { ssize_t r = read(f, p + o, *sz - o); if(r <= 0) exit(2); o += r; } close(f); return p; }

/* ------------------------------------------------------------ chunks: what viewer.c holds in memory when nothing is pending */
static const void *held[2048]; static u8 *pak; static const ctpk_dir_t *dir; static const void *get_chunk(int i) { return held[i]; }
static int resident(const ctpk_header_t *h, float far, int budget) {
    static float d[2048]; int k = 0, left = 0; static int ix[2048];
    for(u32 i = 0; i < h->chunk_count; i++) { float x = fabsf(eye[0] - dir[i].origin[0]) - dir[i].half[0], z = fabsf(eye[2] - dir[i].origin[2]) - dir[i].half[2]; if(x < 0) x = 0; if(z < 0) z = 0; d[i] = sqrtf(x * x + z * z); held[i] = NULL; if(d[i] < far) { int j = k++; while(j && d[ix[j - 1]] > d[i]) { ix[j] = ix[j - 1]; j--; } ix[j] = i; } }
    for(int j = 0; j < k; j++) { if((budget -= (int)dir[ix[j]].size) < 0) { left = k - j; break; } held[ix[j]] = pak + dir[ix[j]].offset; }
    return left;
}
int main(int ac, char **av) {
    if(ac < 9) return 2;
    size_t sz, ns; pak = slurp(av[1], &sz); const ctpk_header_t *h = (const ctpk_header_t *)pak; dir = (const ctpk_dir_t *)(pak + h->chunk_dir_offset); const ctpk_texture_t *tx = (const ctpk_texture_t *)(pak + h->texture_dir_offset); ref_pt = h->pt_alpha_ref;
    pvr_ptr_t *ad = calloc(h->texture_count + 1, sizeof(*ad));
    for(u32 i = 0; i < h->texture_count; i++) { if(!(ad[i] = pvr_mem_malloc(tx[i].size))) { puts("VRAM"); return 2; } pvr_txr_load(pak + h->texture_data_offset + tx[i].offset, ad[i], tx[i].size); }
    for(u32 i = 0; i < h->chunk_count; i++) if(!cd_fix_chunk(pak + dir[i].offset, dir[i].size, tx, ad)) { puts("chunk"); return 2; }
    if(!scenery_load_file(av[2])) puts("NO SKY FILE");
    size_t os; u8 *ob = slurp(av[3], &os); int32_t *oh = (int32_t *)ob; no_t = oh[1]; nom = oh[2]; om = (om_t *)(ob + 32); ot_t *ot = (ot_t *)(om + nom); ov = (ov_t *)(ob + oh[4]); u8 *td = ob + oh[5]; if(oh[6] != sizeof(om_t) || oh[7] != sizeof(ov_t)) { puts("record size"); return 2; }
    otx = calloc(no_t, sizeof(tex_t)); for(int i = 0; i < no_t; i++) { otx[i].w = ot[i].w; otx[i].h = ot[i].h; otx[i].n = ot[i].n; u32 o = ot[i].off; for(int k = 0; k < ot[i].n; k++) { otx[i].l[k] = td + o; int a = ot[i].w >> k, b = ot[i].h >> k; o += (a ? a : 1) * (b ? b : 1) * 4; } }
    const stn_t *st = slurp(av[4], &ns); int nst = ns / sizeof(stn_t), first = atoi(av[7]), step = atoi(av[8]); const char *out = av[5], *city = av[6], *pics = ac > 9 ? av[9] : "-";
    float lvfar = getenv("PORT_FAR_CAP") ? atof(getenv("PORT_FAR_CAP")) : 0; int only = strcmp(pics, "-") && strcmp(pics, "all"); u8 *want = calloc(nst + 1, 1); if(only) for(char *p = strdup(pics), *q = strtok(p, ","); q; q = strtok(NULL, ",")) if(atoi(q) < nst) want[atoi(q)] = 1;
    float portfar = getenv("PORT_FAR") ? atof(getenv("PORT_FAR")) : h->draw_distance; int budget = getenv("PORT_RAM") ? atoi(getenv("PORT_RAM")) : 4 << 20;
    frag = malloc(sizeof(frag_t) * (size_t)MAXFRAG); img_t *P = malloc(sizeof(img_t)), *A = malloc(sizeof(img_t)), *B = malloc(sizeof(img_t)); acc = calloc(nom, sizeof(acc_t)); int *seen = calloc(nom, sizeof(int)), *bad = calloc(nom, sizeof(int));
    char fn[512]; snprintf(fn, 512, "%s/%s_%d.csv", out, city, first); FILE *csv = fopen(fn, "w");
    for(int n = first; n < nst; n += step) {
        if(only && !want[n]) continue;
        const stn_t *s = &st[n]; memcpy(eye, s->eye, 12); memcpy(fwd, s->fwd, 12);
        float l = 1 / sqrtf(dot(fwd, fwd)); for(int k = 0; k < 3; k++) fwd[k] *= l;
        rgt[0] = fwd[1] * s->up[2] - fwd[2] * s->up[1]; rgt[1] = fwd[2] * s->up[0] - fwd[0] * s->up[2]; rgt[2] = fwd[0] * s->up[1] - fwd[1] * s->up[0]; l = 1 / sqrtf(dot(rgt, rgt)); for(int k = 0; k < 3; k++) rgt[k] *= l;
        upv[0] = rgt[1] * fwd[2] - rgt[2] * fwd[1]; upv[1] = rgt[2] * fwd[0] - rgt[0] * fwd[2]; upv[2] = rgt[0] * fwd[1] - rgt[1] * fwd[0];
        if(lvfar) portfar = s->far < lvfar ? s->far : lvfar;
        int left = resident(h, portfar, budget); tn = 0;
        cd_begin(eye, fwd, rgt, upv, portfar); cd_collect(dir, h->chunk_count, get_chunk);
        matrix_t vm; for(int c = 0; c < 4; c++) { float r = c < 3 ? rgt[c] : -dot(rgt, eye), u = c < 3 ? upv[c] : -dot(upv, eye), f = c < 3 ? fwd[c] : -dot(fwd, eye); vm[c][0] = 320 * f + 415.692f * r; vm[c][1] = 240 * f - 415.692f * u; vm[c][2] = 0; vm[c][3] = f; }
        scenery_begin(vm, eye, 0, 0); pvr_dr_state_t dr = 0; int cap[3] = { 32000, 36000, 38000 }, cnt[3];
        for(int k = 0; k < 3; k++) { cd_stat.sent += scenery_draw(k, &dr, cap[k] - cd_stat.sent); cd_draw_city(k, cap[k]); cnt[k] = cd_stat.sent; }
        draw_ta(P); draw_org(A, s, 0); draw_org(B, s, 1);
        img_t *G = getenv("REF_ORG") ? B : A;          /* compare with the true light instead of the port's rule */
        int cc[C_N] = { 0 }; double sd = 0, bp = 0, bo = 0, sc = 0; memset(bad, 0, nom * sizeof(int));
        for(int y = 0; y < H; y++) for(int x = 0; x < W; x++) {
            int k = y * W + x, id = A->top[k], c = C_OK; float e = (env_d(P, G, x, y) + env_d(G, P, x, y)) / 2; sd += e;
            for(int j = 0; j < 3; j++) { bp += P->c[k][j]; bo += B->c[k][j]; sc += abs(P->c[k][j] - B->c[k][j]); }
            if(e > 16) {
                float zp = zmax3(P, x, y), zo = A->z[k], za = zmax3(A, x, y), z1 = P->z[k];
                if(zo > 0 && A->id[k] >= 0 && !(om[A->id[k]].flags & F_BACK) && zp < zo * .96f) { id = A->id[k]; c = om[id].flags & F_CITY && A->fz[k] > portfar * .93f ? C_FAR : C_MISS; }
                else if(z1 > za * 1.04f) c = C_EXTRA; else if(e > 32) c = C_COL;
            }
            cc[c]++; if(id < 0) continue;
            acc_t *a = &acc[id]; a->pix++; if(seen[id] != n + 1) { seen[id] = n + 1; a->views++; }
            if(c == C_MISS) a->miss++; else if(c == C_FAR) a->far++; else if(c == C_EXTRA) a->extra++; else if(c == C_COL) a->col++;
            if(c) bad[id]++;
            for(int j = 0; j < 3; j++) { a->d[j] += P->c[k][j] - A->c[k][j]; a->b[j] += P->c[k][j] - B->c[k][j]; a->o2[j] += B->c[k][j]; }
        }
        int wi = -1; for(int i = 0; i < nom; i++) if(bad[i]) { if(bad[i] > acc[i].worst) { acc[i].worst = bad[i]; acc[i].worst_view = n; } if(wi < 0 || bad[i] > bad[wi]) wi = i; }
        fprintf(csv, "%d,%d,%.1f,%.1f,%.1f,%.3f,%.3f,%.3f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n", n, s->kind, eye[0], eye[1], eye[2], fwd[0], fwd[1], fwd[2], cc[1], cc[2], cc[3], cc[4], (int)(sd / NP * 100), (int)(bp / NP / 3), (int)(bo / NP / 3), (int)(sc / NP / 3), cnt[2], cd_stat.dropped + scenery_dropped, left, wi < 0 ? -1 : om[wi].obj, wi < 0 ? -1 : om[wi].mesh, wi < 0 ? 0 : bad[wi]); fflush(csv);
        if(want[n] || !strcmp(pics, "all")) { save(out, city, n, "port", P); save(out, city, n, "geo", A); save(out, city, n, "org", B); }
    }
    fclose(csv); snprintf(fn, 512, "%s/%s_%d.acc", out, city, first); FILE *f = fopen(fn, "wb"); fwrite(acc, sizeof(acc_t), nom, f); fclose(f);
    return 0;
}
