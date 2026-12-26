/* citydraw.c - city drawing for the Dreamcast.  Order of work: chunk sphere -> mesh sphere -> cluster (back face cone, then sphere) -> vertices. */
#include <kos.h>
#include <math.h>
#include <string.h>
#include "citydraw.h"
#include "light.h"
#include "nopixel.h"

#define NEAR_W   cd_hot.h.near_w
#define FABS(x) __builtin_fabsf(x)         /* one instruction; fabsf() is a call (viewer/fastmath.c) */
#define MAX_CHUNKS 1024
#define DETAIL     (2u << 3 | 2u)        /* both blend factors "other colour" = 2 * layer * picture: second textures (tools/look/convert_fix.py), neutral on average, so only drawn near by */
float cd_detail_far = 900.0f;                           /* viewer.c makes it shorter while the graphics chip is busy */
#define MAX_STRIP 128                   /* near-plane path only; longer strips are cut into overlapping pieces */

struct cd_hot cd_hot __attribute__((aligned(16384)));
int cd_cull = 3, cd_hide;
float cd_min_px = 0.5f, cd_near = 4.0f;

float cd_focal = 415.692f;
static float MARGIN_X = 524.60f;        /* |(320, FOCAL)|: sphere radius -> distance to the left/right planes in clip units */
static float MARGIN_Y = 480.00f;        /* |(240, FOCAL)| */
void cd_view_angle(float deg) {
    static float now = 60.0f;
    if(deg == now || !(deg >= 1.0f && deg <= 120.0f)) return;
    now = deg; cd_focal = 240.0f / tanf(deg * (3.1415927f / 360.0f));
    MARGIN_X = sqrtf(320.0f * 320.0f + cd_focal * cd_focal); MARGIN_Y = sqrtf(240.0f * 240.0f + cd_focal * cd_focal);
}

#define eye      cd_hot.h.eye
#define fwd      cd_hot.h.fwd
#define rgt      cd_hot.h.rgt
#define upv      cd_hot.h.upv
#define far_dist cd_hot.h.far
#define view_m   cd_hot.h.view
#define last_hdr cd_hot.h.last_hdr
#define lit      cd_hot.h.lit
#define odd      cd_hot.h.odd
static struct { const ctpk2_chunk_t *c; const ctpk_dir_t *d; } vis[MAX_CHUNKS];
static int nvis;
#define sum      cd_hot.h.sum
#define wet      cd_hot.h.wet
                                                        /* the colour of the vertices is added to the picture (1) or a + b - a * b (2) */                     /* the vertices of this mesh have a brightness instead of a colour; or many hues: the light is multiplied into every vertex */

#ifdef __sh__
#define PREF(p) __asm__ __volatile__("pref @%0" : : "r"(p))
#else
#define PREF(p) ((void)(p))
#endif

static inline float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
#ifdef __sh__
static inline __attribute__((always_inline)) float dot4(float a, float b, float c, float d, float e, float f, float g, float h) { return fipr(a, b, c, d, e, f, g, h); }
#else
static inline float dot4(float a, float b, float c, float d, float e, float f, float g, float h) { return a * e + b * f + c * g + d * h; }
#endif
#ifdef __sh__
static inline float pow2f(int e) { float f; __asm__("lds %1,fpul\n\tfsts fpul,%0" : "=f"(f) : "r"((uint32_t)(e + 127) << 23) : "fpul"); return f; }
#else
static inline float pow2f(int e) { union { uint32_t i; float f; } x; x.i = (uint32_t)(e + 127) << 23; return x.f; }
#endif

uint32_t cd_tcw(const ctpk_texture_t *t, pvr_ptr_t addr) { return t->tcw | ((((uint32_t)(uintptr_t)addr - t->reserved0) & 0x7fffff) >> 3); }
static const uint32_t *own_tcw;
static int own_paint;
void cd_textures(const uint32_t *t, int paint) { own_tcw = t; own_paint = paint; }
static const uint32_t (*swaps)[2];
static int nswap;
void cd_swap(const uint32_t (*pair)[2], int n) { swaps = pair; nswap = n; }
static __attribute__((noinline)) uint32_t live(uint32_t tcw) { for(int i = 0; i < nswap; i++) if(swaps[i][0] == tcw) return swaps[i][1]; return tcw; }
void cd_swap_chunk(void *chunk) {
    ctpk2_chunk_t *c = chunk;
    ctpk2_mesh_t *m = (ctpk2_mesh_t *)(c + 1);
    for(int i = 0; i < c->mesh_count; i++, m++) {
        int k = 0;
        while(k < nswap && swaps[k][0] != m->tcw) k++;
        if(k < nswap) m->flags |= CTPK2_SWAP; else m->flags &= ~CTPK2_SWAP;
    }
}

int cd_fix_chunk(void *chunk, uint32_t size, const ctpk_texture_t *tex, const pvr_ptr_t *addr) {
    ctpk2_chunk_t *c = chunk;
    if(c->magic != CTPK2_CHUNK_MAGIC || c->size != size) return 0;
    ctpk2_mesh_t *m = (ctpk2_mesh_t *)(c + 1);
    for(int i = 0; i < c->mesh_count; i++, m++)
        m->tcw = (m->flags & CTPK2_TEXTURED) ? cd_tcw(&tex[m->tcw], addr[m->tcw]) : 0;
    return 1;
}

void cd_light_chunk(void *chunk) {
    ctpk2_chunk_t *c = chunk;
    ctpk2_mesh_t *m = (ctpk2_mesh_t *)(c + 1);
    for(int i = 0; i < c->mesh_count; i++, m++) if((m->flags & (CTPK2_LIT | CTPK2_HUE)) == CTPK2_LIT) {
        const ctpk2_cluster_t *k = (const ctpk2_cluster_t *)((const uint8_t *)c + c->cluster_offset) + m->first_cluster;
        ctpk2_vertex_t *v = (ctpk2_vertex_t *)((uint8_t *)c + c->vertex_offset) + m->first_vertex;
        int n = 0;
        for(int j = 0; j < m->cluster_count; j++) n += k[j].vertex_count;
        uint32_t hue = li_convert(&v->argb, n, sizeof(*v));
        if(hue) { m->tri_ratio = hue >> 16; m->reserved = hue; m->flags |= CTPK2_HUE; }
    }
}

static float zones[CD_ZONES][4]; static uint32_t zone_bit = 0xFFFF;                 /* x, z, radius, height */
float *cd_zones(void) { memset(zones, 0, sizeof(zones)); return zones[0]; }

void cd_begin(const float e[3], const float f[3], const float r[3], const float u[3], float dist) {
    memcpy(eye, e, 12); memcpy(fwd, f, 12); memcpy(rgt, r, 12); memcpy(upv, u, 12);
    for(int c = 0; c < 3; c++) { view_m[c][0] = 320.0f * f[c] + FOCAL * r[c]; view_m[c][1] = 240.0f * f[c] - FOCAL * u[c]; view_m[c][2] = 0.0f; view_m[c][3] = f[c]; }
    view_m[3][0] = view_m[3][1] = view_m[3][2] = view_m[3][3] = 0.0f;
    far_dist = dist; nvis = 0;
    cd_hot.h.margin_x = MARGIN_X; cd_hot.h.margin_y = MARGIN_Y; cd_hot.h.focal = cd_focal; cd_hot.h.min_px = cd_min_px; cd_hot.h.near_w = cd_near; cd_hot.h.detail = cd_detail_far; cd_hot.h.cull = cd_cull;
    memset(&cd_stat, 0, sizeof(cd_stat));
    zone_bit = 0xFFFF;                                  /* outside of all zones: everything is drawn */
    float best = 1e18f;
    for(int i = 0; i < CD_ZONES && zones[0][2] > 0; i++) {
        float x = e[0] - zones[i][0], z = e[2] - zones[i][1], d = x * x + z * z;
        if(d < best) { best = d; zone_bit = d < zones[i][2] * zones[i][2] && e[1] < zones[i][3] ? 1u << i : 0xFFFF; }
    }
    cd_hot.h.zone = cd_hide ? 0 : zone_bit;
}

static float group[MAX_CHUNKS / 8][4]; static const ctpk_dir_t *group_dir; static int group_n;       /* centre, radius */
void cd_groups(const ctpk_dir_t *dir, int n) {
    group_dir = n <= MAX_CHUNKS ? dir : NULL; group_n = n;
    for(int i = 0; i < n && group_dir; i += 8) {
        float *g = group[i / 8]; int e = i + 8 < n ? i + 8 : n;
        for(int c = 0; c < 3; c++) {
            float lo = 1e30f, hi = -1e30f;
            for(int j = i; j < e; j++) { float a = dir[j].origin[c], r = dir[j].radius; if(a - r < lo) lo = a - r; if(a + r > hi) hi = a + r; }
            g[c] = (lo + hi) * 0.5f;
        }
        g[3] = 0;
        for(int j = i; j < e; j++) {
            float x = dir[j].origin[0] - g[0], y = dir[j].origin[1] - g[1], z = dir[j].origin[2] - g[2], d = sqrtf(x * x + y * y + z * z) + dir[j].radius;
            if(d > g[3]) g[3] = d;
        }
        g[3] = g[3] * 1.0001f + 1.0f;                   /* so that no chunk that would be found on its own is missed */
    }
}

void cd_collect(const ctpk_dir_t *dir, int n, const void *(*chunk)(int)) {
    static uint32_t key[MAX_CHUNKS];
    int k = 0;
    const float fx = FOCAL / MARGIN_X, cx = 320.0f / MARGIN_X, fy = FOCAL / MARGIN_Y, cy = 240.0f / MARGIN_Y;
    if(n > 65536) n = 65536;
    cd_stat.chunks = n;
    static matrix_t m __attribute__((aligned(32)));     /* to the right, up and ahead with one instruction; nobody has a matrix loaded yet */
    for(int c = 0; c < 3; c++) { m[c][0] = rgt[c] * fx; m[c][1] = upv[c] * fy; m[c][2] = 0; m[c][3] = fwd[c]; m[3][c] = 0; }
    m[3][2] = m[3][3] = 0;                              /* the distance ahead comes out as w: the PC build does not work out z */
    mat_load(&m);
    for(int i = 0; i < n; i++) {
        const ctpk_dir_t *d = &dir[i];
        if(!(i & 7) && dir == group_dir && n == group_n) {
            const float *g = group[i >> 3], r = g[3];
            float x = g[0] - eye[0], y = g[1] - eye[1], z = g[2] - eye[2], w = 1.0f;
            mat_trans_nodiv(x, y, z, w);
            if(w < NEAR_W - r || w - r > far_dist || FABS(x) - w * cx > r || FABS(y) - w * cy > r) { i += 7; continue; }
        }
        PREF(d + 2);
        float v[3] = { d->origin[0] - eye[0], d->origin[1] - eye[1], d->origin[2] - eye[2] }, r = d->radius;
        float x = v[0], y = v[1], z = v[2], w = 1.0f;
        mat_trans_nodiv(x, y, z, w);
        if(w < NEAR_W - r || w - r > far_dist) continue;
        if(FABS(x) - w * cx > r || FABS(y) - w * cy > r) continue;
        if(k >= MAX_CHUNKS || !chunk(i)) continue;
        float dx = fabsf(v[0]) - d->half[0], dz = fabsf(v[2]) - d->half[2];
        if(dx < 0) dx = 0;
        if(dz < 0) dz = 0;
        float q = dx + dz;                              /* only an order for the limit, so any distance measure will do */
        key[k++] = (uint32_t)(q < 65000.0f ? q : 65000.0f) << 16 | (uint32_t)i;
    }
    for(int gap = k > 40 ? 40 : k > 13 ? 13 : 4; gap; gap /= 3)            /* shell sort 40, 13, 4, 1 */
        for(int i = gap; i < k; i++) {
            uint32_t x = key[i];
            int j = i;
            for(; j >= gap && key[j - gap] > x; j -= gap) key[j] = key[j - gap];
            key[j] = x;
        }
    for(int i = 0; i < k; i++) { int c = key[i] & 0xffff; vis[i].d = &dir[c]; vis[i].c = chunk(c); }
    nvis = k;
}

void *cd_picked(int k) { return k < nvis ? (void *)vis[k].c : NULL; }

/* clip space: screen x = X / W, y = Y / W, W = distance along the view direction */
CD_NEAR void cd_matrix(const float rot[3][3], const float pos[3], float s) {        /* world = v * s * rot + pos (row vectors) */
#ifdef __sh__
    const float *r = rot[0], *p = pos, *e = eye;
    union { float f; uint32_t i; } k = { s };
    const void *v = &view_m;
    __asm__ __volatile__(                               /* four columns through the view matrix; the result is loaded by swapping the banks */
        "   fschg\n"
        "   fmov.d @%[v]+,xd0\n"
        "   fmov.d @%[v]+,xd2\n"
        "   fmov.d @%[v]+,xd4\n"
        "   fmov.d @%[v]+,xd6\n"
        "   fmov.d @%[v]+,xd8\n"
        "   fmov.d @%[v]+,xd10\n"
        "   fmov.d @%[v]+,xd12\n"
        "   fmov.d @%[v]+,xd14\n"
        "   fschg\n"
        "   lds    %[s],fpul\n"
        "   fsts   fpul,fr15\n"
        "   fmov.s @%[r]+,fr0\n"
        "   fmov.s @%[r]+,fr1\n"
        "   fmul   fr15,fr0\n"
        "   fmov.s @%[r]+,fr2\n"
        "   fmul   fr15,fr1\n"
        "   fmov.s @%[r]+,fr4\n"
        "   fmul   fr15,fr2\n"
        "   fmov.s @%[r]+,fr5\n"
        "   fmul   fr15,fr4\n"
        "   fmov.s @%[r]+,fr6\n"
        "   fmul   fr15,fr5\n"
        "   fmov.s @%[r]+,fr8\n"
        "   fmul   fr15,fr6\n"
        "   fmov.s @%[r]+,fr9\n"
        "   fmul   fr15,fr8\n"
        "   fmov.s @%[r]+,fr10\n"
        "   fmul   fr15,fr9\n"
        "   fldi0  fr3\n"
        "   fmul   fr15,fr10\n"
        "   fldi0  fr7\n"
        "   ftrv   xmtrx,fv0\n"
        "   fmov.s @%[e]+,fr15\n"
        "   fmov.s @%[p]+,fr12\n"
        "   fldi0  fr11\n"
        "   ftrv   xmtrx,fv4\n"
        "   fsub   fr15,fr12\n"
        "   fmov.s @%[e]+,fr15\n"
        "   fmov.s @%[p]+,fr13\n"
        "   ftrv   xmtrx,fv8\n"
        "   fsub   fr15,fr13\n"
        "   fmov.s @%[e]+,fr15\n"
        "   fmov.s @%[p]+,fr14\n"
        "   fsub   fr15,fr14\n"
        "   fldi0  fr15\n"
        "   ftrv   xmtrx,fv12\n"
        "   frchg\n"
        : [v] "+r"(v), [r] "+r"(r), [p] "+r"(p), [e] "+r"(e)
        : [s] "r"(k.i)
        : "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7", "fr8", "fr9", "fr10", "fr11", "fr12", "fr13", "fr14", "fr15", "fpul", "memory");
#else
    static matrix_t m __attribute__((aligned(32)));
    float o[3] = { pos[0] - eye[0], pos[1] - eye[1], pos[2] - eye[2] };
    for(int c = 0; c < 4; c++) {
        const float *a = c < 3 ? rot[c] : o;
        float k = c < 3 ? s : 1.0f;
        for(int i = 0; i < 4; i++) m[c][i] = (a[0] * view_m[0][i] + a[1] * view_m[1][i] + a[2] * view_m[2][i]) * k;
    }
    mat_load(&m);
#endif
}

static inline void put(uint32_t cmd, float x, float y, float z, float u, float v, uint32_t argb, uint32_t oargb) {
    pvr_vertex_t *o = (pvr_vertex_t *)pvr_dr_target(cd_dr);
    o->flags = cmd; o->x = x; o->y = y; o->z = z; o->u = u; o->v = v; o->argb = argb; o->oargb = oargb;
    pvr_dr_commit(o);
    cd_stat.sent++;
}
void cd_put(uint32_t cmd, float x, float y, float z, float u, float v, uint32_t argb) { put(cmd, x, y, z, u, v, argb, 0); last_hdr[0] = 0; }

CD_NEAR static __attribute__((noinline)) void header_own(int list, const ctpk2_mesh_t *m) {      /* own textures, a hue or an offset colour: things that move, some glass */
    static const uint8_t lists[3] = { 0, 4, 2 };        /* OP, PT, TR */
    uint32_t t = m->flags & CTPK2_TEXTURED, pcw = 0x808C0002u | (uint32_t)lists[list] << 24 | (t ? 8 : 0);
    uint32_t isp = 6u << 29 | (uint32_t)((m->flags & CTPK2_TWO_SIDED) ? 0 : cd_cull) << 27 | (t ? 1u << 25 : 0) | 1u << 23;
    uint32_t tcw = m->tcw;
    if(own_tcw && t) tcw = own_tcw[tcw + (!own_paint || !(m->flags & (CTPK2_PAINT | CTPK2_PAINT1)) ? 0 : (m->flags & CTPK2_PAINT) ? own_paint : own_paint - 1)];
    uint32_t hue = m->flags & CTPK2_HUE ? (uint32_t)m->tri_ratio << 16 | m->reserved : 0;
    sum = m->flags & CTPK2_SUM ? 1 + m->reserved : 0;
    if(sum) pcw |= 4, isp |= 1u << 24;                  /* offset colour */
    lit = hue != 0; odd = sum ? 2 : li_on && (m->flags & (CTPK2_LIT | CTPK2_HUE)) == CTPK2_LIT;
    if(last_hdr[0] == isp && last_hdr[1] == m->tsp && last_hdr[2] == tcw && last_hdr[3] == hue) return;
    last_hdr[0] = isp; last_hdr[1] = m->tsp; last_hdr[2] = tcw; last_hdr[3] = hue;
    uint32_t *h = (uint32_t *)pvr_dr_target(cd_dr);
    h[0] = pcw; h[1] = isp; h[2] = li_tsp(m->tsp); h[3] = !own_tcw && m->flags & CTPK2_SWAP ? live(tcw) : tcw;
    if(hue) { h[0] |= 0x20; li_face(h, hue, NULL); } else h[4] = h[5] = h[6] = h[7] = 0;
    pvr_dr_commit(h);
    cd_stat.sent++; cd_stat.headers++;
}
#if CORE_CLIP
static uint32_t boxed;                                  /* cd_draw_boxed(): 2 << 16 = only in the tiles of the last user tile clip */
#else
#define boxed 0u
#endif
/* the same for the meshes of the city: short, it runs for every mesh */
CD_NEAR static __attribute__((noinline)) void header(int list, const ctpk2_mesh_t *m) {
    uint32_t f = m->flags;
    if(own_tcw || f & (CTPK2_HUE | CTPK2_SUM)) { header_own(list, m); return; }
    uint32_t t = f & CTPK2_TEXTURED, isp = (6u << 29 | 1u << 23) + (t << 24) + (f & CTPK2_TWO_SIDED ? 0 : (uint32_t)cd_cull << 27), tsp = m->tsp, tcw = m->tcw;
    sum = lit = 0; odd = li_on && f & CTPK2_LIT;
    if(last_hdr[2] == tcw && last_hdr[1] == tsp && last_hdr[0] == isp && !last_hdr[3]) return;
    last_hdr[0] = isp; last_hdr[1] = tsp; last_hdr[2] = tcw; last_hdr[3] = 0;
    uint32_t *h = (uint32_t *)pvr_dr_target(cd_dr);
    h[0] = 0x808C0002u + (uint32_t)(list ? 6 - 2 * list : 0) * 0x1000000u + (t << 2) + boxed; h[1] = isp; h[2] = li_tsp(tsp); h[3] = f & CTPK2_SWAP ? live(tcw) : tcw; h[4] = h[5] = h[6] = h[7] = 0;
    pvr_dr_commit(h);
    cd_stat.sent++; cd_stat.headers++;
}

/* Pieces of one mesh, all in front of the near plane, 2 or more vertices each; the table ends with n = 0.  The loop works on two vertices at once: while one is divided and
 * stored, the next one is read and transformed, also across the end of a piece (22 cycles per vertex). */
typedef struct cd_run run_t;       /* n < 0: may touch the near plane, -n vertices for slow() */
#define MAX_RUNS CD_RUNS                    /* clusters of a mesh that are looked at in one go */
#define runs   cd_hot.h.run
#define nverts cd_hot.h.nverts        /* vertices in runs[] */
#define nears  cd_hot.h.nears         /* one of them may touch the near plane */
CD_NEAR static __attribute__((noinline)) void fast(const run_t *r, int total, float us, float vs, float zk) {
#ifdef __sh__
    uint32_t o = (uint32_t)pvr_dr_target(cd_dr);
    const ctpk2_vertex_t *p = r->v;
    int n = r->n - 1;
    const uint8_t *pp = (const uint8_t *)p + 64;        /* prefetch: two lines ahead */
    if(!(total & 1)) cd_dr ^= 32;                       /* cd_dr = queue of the last vertex */
    r++;
    register float f_us __asm__("fr8") = us, f_vs __asm__("fr9") = vs, f_zk __asm__("fr10") = zk;
    __asm__ __volatile__(
        "   mov.w  @%[p]+,r7\n"
        "   mov    #8,r0\n"
        "   mov.w  @%[p]+,r1\n"
        "   mov.w  @%[p]+,r2\n"
        "   mov.w  @%[p]+,r3\n"
        "   lds    r2,fpul\n"
        "   mov.w  @%[p]+,r4\n"
        "   float  fpul,fr2\n"
        "   mov.w  @%[p]+,r5\n"
        "   shll16 r3\n"
        "   mov.l  @%[p]+,r6\n"
        "   lds    r1,fpul\n"
        "   float  fpul,fr1\n"
        "   lds    r5,fpul\n"
        "   float  fpul,fr5\n"
        "   lds    r7,fpul\n"
        "   float  fpul,fr0\n"
        "   fldi1  fr3\n"
        "   ftrv   xmtrx,fv0\n"
        "   bra    1f\n"
        "   pref   @%[pp]\n"
        ".align 2\n"
        "2: mov.l  @(4,%[r]),%[n]\n"                    /* the next piece */
        "   mov.l  @%[r],%[p]\n"
        "   tst    %[n],%[n]\n"
        "   bt/s   3f\n"
        "   mov.l  @(8,%[r]),%[pp]\n"                   /* and the start of the one after it */
        "   add    #8,%[r]\n"
        "   pref   @%[pp]\n"
        "   mov    %[p],%[pp]\n"
        "   add    #48,%[pp]\n"
        ".align 2\n"
        "1: mov.w  @%[p]+,r7\n"
        "   lds    r4,fpul\n"
        "   add    #16,%[pp]\n"
        "   float  fpul,fr4\n"
        "   mov.w  @%[p]+,r1\n"
        "   fmul   fr9,fr5\n"
        "   mov.l  r6,@(24,%[o])\n"
        "   fmul   fr3,fr3\n"
        "   mov.w  @%[p]+,r2\n"
        "   mov.l  r3,@%[o]\n"
        "   add    #24,%[o]\n"
        "   fmul   fr8,fr4\n"
        "   mov.w  @%[p]+,r3\n"
        "   fsrra  fr3\n"
        "   lds    r2,fpul\n"
        "   float  fpul,fr2\n"
        "   mov.w  @%[p]+,r4\n"
        "   fmov.s fr5,@-%[o]\n"
        "   dt     %[n]\n"
        "   mov.w  @%[p]+,r5\n"
        "   shll16 r3\n"
        "   fmul   fr3,fr1\n"
        "   fmov.s fr4,@-%[o]\n"
        "   fmul   fr3,fr0\n"
        "   mov.l  @%[p]+,r6\n"
        "   lds    r1,fpul\n"
        "   add    #-4,%[o]\n"
        "   fmov.s fr1,@-%[o]\n"
        "   float  fpul,fr1\n"
        "   fmul   fr10,fr3\n"
        "   lds    r5,fpul\n"
        "   float  fpul,fr5\n"
        "   lds    r7,fpul\n"
        "   fmov.s fr0,@-%[o]\n"
        "   float  fpul,fr0\n"
        "   fmov.s fr3,@(r0,%[o])\n"
        "   add    #-4,%[o]\n"
        "   pref   @%[o]\n"
        "   xor    %[k],%[o]\n"
        "   fldi1  fr3\n"
        "   ftrv   xmtrx,fv0\n"
        "   bf/s   1b\n"
        "   pref   @%[pp]\n"
        "   bra    2b\n"
        "   nop\n"
        "3: lds    r4,fpul\n"
        "   float  fpul,fr4\n"
        "   mov.l  r6,@(24,%[o])\n"
        "   fmul   fr3,fr3\n"
        "   mov.l  r3,@%[o]\n"
        "   fmul   fr9,fr5\n"
        "   add    #24,%[o]\n"
        "   fmul   fr8,fr4\n"
        "   fsrra  fr3\n"
        "   fmov.s fr5,@-%[o]\n"
        "   fmov.s fr4,@-%[o]\n"
        "   fmul   fr3,fr1\n"
        "   fmul   fr3,fr0\n"
        "   add    #-4,%[o]\n"
        "   fmul   fr10,fr3\n"
        "   fmov.s fr1,@-%[o]\n"
        "   fmov.s fr0,@-%[o]\n"
        "   fmov.s fr3,@(r0,%[o])\n"
        "   add    #-4,%[o]\n"
        "   pref   @%[o]\n"
        : [p] "+r"(p), [n] "+r"(n), [o] "+r"(o), [pp] "+r"(pp), [r] "+r"(r)
        : [k] "r"(32), "f"(f_us), "f"(f_vs), "f"(f_zk)
        : "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fpul", "t", "memory");
#else
    (void)total;
    for(; r->n; r++) for(int n = r->n; n; n--) {
        const ctpk2_vertex_t *p = r->v + (r->n - n);
        float x = p->x, y = p->y, z = p->z, w = 1.0f;
        mat_trans_nodiv(x, y, z, w);
        float q = frsqrt(w * w);
        pvr_vertex_t *o = (pvr_vertex_t *)pvr_dr_target(cd_dr);
        o->flags = (uint32_t)p->cmd << 16; o->x = x * q; o->y = y * q; o->z = q * zk; o->u = p->u * us; o->v = p->v * vs; o->argb = p->argb; o->oargb = 0;
        pvr_dr_commit(o);
    }
#endif
}

/* fast() for a camera under water: the colours times li_wet.  Not with a brightness, li_face() does that.  4 of 10 vertices have another colour than the one before (3 cities, up to
 * 45 %), but 9 of 10 one that was made not long ago: a table of 128, place = (c ^ c >> 9) & 127.  Multiplied anew: 1 to 11 % */
static __attribute__((noinline)) void fast_wet(const run_t *r, int total, float us, float vs, float zk) {
#ifdef __sh__
    if(cd_hot.h.wet_k != li_wet) { cd_hot.h.wet_k = li_wet; memset(cd_hot.h.wet_tab, 0, sizeof(cd_hot.h.wet_tab)); }
    uint32_t o = (uint32_t)pvr_dr_target(cd_dr);
    const ctpk2_vertex_t *p = r->v;
    int n = r->n - 1;
    uint32_t c0 = li_wetc(p->argb);
    const uint8_t *pp = (const uint8_t *)p + 64;        /* prefetch: two lines ahead */
    if(!(total & 1)) cd_dr ^= 32;                       /* cd_dr = queue of the last vertex */
    r++;
    register float f_us __asm__("fr8") = us, f_vs __asm__("fr9") = vs, f_zk __asm__("fr10") = zk;
    register uint32_t col __asm__("r6") = c0, kk __asm__("r0") = (uint32_t)cd_hot.h.wet_tab;
    __asm__ __volatile__(
        "   lds    r0,mach\n"                          /* mulu.w leaves MACH alone */
        "   mov.w  @%[p]+,r7\n"
        "   mov    #8,r0\n"
        "   mov.w  @%[p]+,r1\n"
        "   mov.w  @%[p]+,r2\n"
        "   mov.w  @%[p]+,r3\n"
        "   lds    r2,fpul\n"
        "   mov.w  @%[p]+,r4\n"
        "   float  fpul,fr2\n"
        "   mov.w  @%[p]+,r5\n"
        "   shll16 r3\n"
        "   mov.l  @%[p]+,r14\n"                       /* the colour as it is in the pack; r6 = multiplied */
        "   lds    r1,fpul\n"
        "   float  fpul,fr1\n"
        "   lds    r5,fpul\n"
        "   float  fpul,fr5\n"
        "   lds    r7,fpul\n"
        "   float  fpul,fr0\n"
        "   fldi1  fr3\n"
        "   ftrv   xmtrx,fv0\n"
        "   bra    1f\n"
        "   pref   @%[pp]\n"
        ".align 2\n"
        "2: mov.l  @(4,%[r]),%[n]\n"                    /* the next piece */
        "   mov.l  @%[r],%[p]\n"
        "   tst    %[n],%[n]\n"
        "   bt/s   3f\n"
        "   mov.l  @(8,%[r]),%[pp]\n"                   /* and the start of the one after it */
        "   add    #8,%[r]\n"
        "   pref   @%[pp]\n"
        "   mov    %[p],%[pp]\n"
        "   add    #48,%[pp]\n"
        ".align 2\n"
        "1: mov.w  @%[p]+,r7\n"
        "   lds    r4,fpul\n"
        "   add    #16,%[pp]\n"
        "   float  fpul,fr4\n"
        "   mov.w  @%[p]+,r1\n"
        "   fmul   fr9,fr5\n"
        "   mov.l  r6,@(24,%[o])\n"
        "   fmul   fr3,fr3\n"
        "   mov.w  @%[p]+,r2\n"
        "   mov.l  r3,@%[o]\n"
        "   add    #24,%[o]\n"
        "   fmul   fr8,fr4\n"
        "   mov.w  @%[p]+,r3\n"
        "   fsrra  fr3\n"
        "   lds    r2,fpul\n"
        "   float  fpul,fr2\n"
        "   mov.w  @%[p]+,r4\n"
        "   fmov.s fr5,@-%[o]\n"
        "   mov.w  @%[p]+,r5\n"
        "   shll16 r3\n"
        "   fmul   fr3,fr1\n"
        "   fmov.s fr4,@-%[o]\n"
        "   fmul   fr3,fr0\n"
        "   lds    r1,fpul\n"
        "   add    #-4,%[o]\n"
        "   fmov.s fr1,@-%[o]\n"
        "   float  fpul,fr1\n"
        "   mov.l  @%[p]+,r2\n"
        "   fmul   fr10,fr3\n"
        "   lds    r5,fpul\n"
        "   float  fpul,fr5\n"
        "   cmp/eq r2,r14\n"
        "   lds    r7,fpul\n"
        "   fmov.s fr0,@-%[o]\n"
        "   bf     4f\n"                               /* another colour than the vertex before: 4 of 10 at most */
        "5: float  fpul,fr0\n"
        "   fmov.s fr3,@(r0,%[o])\n"
        "   add    #-4,%[o]\n"
        "   dt     %[n]\n"
        "   pref   @%[o]\n"
        "   xor    %[k],%[o]\n"
        "   fldi1  fr3\n"
        "   ftrv   xmtrx,fv0\n"
        "   bf/s   1b\n"
        "   pref   @%[pp]\n"
        "   bra    2b\n"
        "   nop\n"
        "3: lds    r4,fpul\n"
        "   float  fpul,fr4\n"
        "   mov.l  r6,@(24,%[o])\n"
        "   fmul   fr3,fr3\n"
        "   mov.l  r3,@%[o]\n"
        "   fmul   fr9,fr5\n"
        "   add    #24,%[o]\n"
        "   fmul   fr8,fr4\n"
        "   fsrra  fr3\n"
        "   fmov.s fr5,@-%[o]\n"
        "   fmov.s fr4,@-%[o]\n"
        "   fmul   fr3,fr1\n"
        "   fmul   fr3,fr0\n"
        "   add    #-4,%[o]\n"
        "   fmul   fr10,fr3\n"
        "   fmov.s fr1,@-%[o]\n"
        "   fmov.s fr0,@-%[o]\n"
        "   fmov.s fr3,@(r0,%[o])\n"
        "   add    #-4,%[o]\n"
        "   pref   @%[o]\n"
        "   bra    6f\n"
        "   nop\n"
        ".align 2\n"
        "4: mov    r2,r14\n"
        "   mov    r2,r0\n"
        "   shlr8  r0\n"
        "   sts    mach,r5\n"
        "   shlr   r0\n"
        "   xor    r2,r0\n"
        "   and    #127,r0\n"
        "   shll2  r0\n"
        "   add    r0,r0\n"
        "   add    r5,r0\n"
        "   mov.l  @r0,r1\n"
        "   cmp/eq r1,r2\n"
        "   bf/s   7f\n"
        "   mov.l  @(4,r0),r6\n"
        "   bra    5b\n"
        "   mov    #8,r0\n"
        "7: mov.l  r2,@r0\n"
        "   add    #-4,r5\n"
        "   mov.l  r0,@-r15\n"
        "   mov.l  @r5,r0\n"
        "   extu.b r2,r1\n"
        "   extu.b r0,r5\n"
        "   mulu.w r1,r5\n"
        "   shlr8  r2\n"
        "   shlr8  r0\n"
        "   extu.b r2,r1\n"
        "   extu.b r0,r5\n"
        "   sts    macl,r6\n"
        "   mulu.w r1,r5\n"
        "   shlr8  r2\n"
        "   shlr8  r0\n"
        "   extu.b r2,r1\n"
        "   shlr8  r6\n"
        "   sts    macl,r5\n"
        "   mulu.w r1,r0\n"
        "   shlr8  r2\n"
        "   shlr8  r5\n"
        "   shll8  r2\n"
        "   shll8  r5\n"
        "   or     r5,r6\n"
        "   sts    macl,r1\n"
        "   shlr8  r1\n"
        "   or     r1,r2\n"
        "   mov.l  @r15+,r1\n"
        "   shll16 r2\n"
        "   or     r2,r6\n"
        "   mov    #8,r0\n"
        "   bra    5b\n"
        "   mov.l  r6,@(4,r1)\n"
        "6:\n"
        : [p] "+r"(p), [n] "+r"(n), [o] "+r"(o), [pp] "+r"(pp), [r] "+r"(r), "+r"(col), "+r"(kk)
        : [k] "r"(32), "f"(f_us), "f"(f_vs), "f"(f_zk)
        : "r1", "r2", "r3", "r4", "r5", "r7", "r14", "mach", "macl", "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fpul", "t", "memory");
#else
    (void)total;
    for(; r->n; r++) for(int n = r->n; n; n--) {
        const ctpk2_vertex_t *p = r->v + (r->n - n);
        float x = p->x, y = p->y, z = p->z, w = 1.0f;
        mat_trans_nodiv(x, y, z, w);
        float q = frsqrt(w * w);
        pvr_vertex_t *o = (pvr_vertex_t *)pvr_dr_target(cd_dr);
        o->flags = (uint32_t)p->cmd << 16; o->x = x * q; o->y = y * q; o->z = q * zk; o->u = p->u * us; o->v = p->v * vs; o->argb = li_wetc(p->argb); o->oargb = 0;
        pvr_dr_commit(o);
    }
#endif
}

/* ---------------------------------------------------------------- version 1 */
void cd_ready_chunk(ctpk_chunk_t *c) {
    ctpk_vertex_t *v = (ctpk_vertex_t *)((uint8_t *)c + c->vertex_offset);
    if(c->magic != CTPK_CHUNK_MAGIC) return;
    for(uint32_t i = 0; i < c->vertex_count; i++, v++) {
        uint32_t q = v->rgb565, a = (uint32_t)v->alpha << 24 | (q & 0xf800) << 8 | (q & 0xe000) << 3 | (q & 0x7e0) << 5 | (q & 0x600) >> 1 | (q & 0x1f) << 3 | (q & 0x1c) >> 2;
        CTPK_ARGB(v) = a;
    }
    v -= c->vertex_count;
    ctpk_mesh_t *m = (ctpk_mesh_t *)(c + 1);
    for(int i = 0; i < c->mesh_count; i++, m++) m->reserved = m->flags & CTPK_MESH_LIT ? li_convert(&v[m->first_vertex].alpha, m->vertex_count, sizeof(*v)) : 0;
    c->magic = CTPK_READY_MAGIC;
}

#ifdef __sh__
/* two vertices at once like fast(), 25 cycles each.  Bit 15 of the index, the last vertex of a strip, becomes bit 28 of the command.  UV: what is done to u and v after the factor */
#define INDEXED(UV) \
    { __asm__ __volatile__( \
        ".align 2\n" \
        "   mov.w  @%[ix]+,r7\n" \
        "   mov    r7,r3\n" \
        "   shll2  r7\n" \
        "   shll2  r7\n" \
        "   and    %[im],r7\n" \
        "   add    %[vb],r7\n" \
        "   mov.w  @r7+,r0\n" \
        "   and    %[eb],r3\n" \
        "   mov.w  @r7+,r1\n" \
        "   lds    r0,fpul\n" \
        "   mov.w  @r7+,r0\n" \
        "   float  fpul,fr0\n" \
        "   lds    r0,fpul\n" \
        "   float  fpul,fr2\n" \
        "   lds    r1,fpul\n" \
        "   float  fpul,fr1\n" \
        "   add    #2,r7\n" \
        "   fldi1  fr3\n" \
        "   mov.w  @r7+,r0\n" \
        "   ftrv   xmtrx,fv0\n" \
        "   mov.w  @r7+,r1\n" \
        "   lds    r0,fpul\n" \
        "   add    %[cv],r3\n" \
        "   mov.l  @r7,r6\n" \
        "   float  fpul,fr4\n" \
        "   lds    r1,fpul\n" \
        "   float  fpul,fr5\n" \
        "   mov.l  r6,@(24,%[o])\n" \
        "   mov.l  r3,@%[o]\n" \
        ".align 2\n" \
        "1: mov.w  @%[ix]+,r7\n" \
        "   fmul   fr3,fr3\n" \
        "   fmul   fr9,fr5\n" \
        "   add    #24,%[o]\n" \
        "   mov    r7,r3\n" \
        "   shll2  r7\n" \
        "   shll2  r7\n" \
        "   fsrra  fr3\n" \
        "   and    %[im],r7\n" \
        "   fmul   fr8,fr4\n" \
        "   add    %[vb],r7\n" \
        UV \
        "   fmov.s fr5,@-%[o]\n" \
        "   mov.w  @r7+,r0\n" \
        "   and    %[eb],r3\n" \
        "   fmul   fr3,fr1\n" \
        "   fmov.s fr4,@-%[o]\n" \
        "   mov.w  @r7+,r1\n" \
        "   fmul   fr3,fr0\n" \
        "   lds    r0,fpul\n" \
        "   add    #-12,%[o]\n" \
        "   mov.w  @r7+,r0\n" \
        "   fmul   fr10,fr3\n" \
        "   fmov.s fr0,@%[o]\n" \
        "   float  fpul,fr0\n" \
        "   lds    r0,fpul\n" \
        "   add    #4,%[o]\n" \
        "   float  fpul,fr2\n" \
        "   fmov.s fr1,@%[o]\n" \
        "   lds    r1,fpul\n" \
        "   add    #4,%[o]\n" \
        "   float  fpul,fr1\n" \
        "   fmov.s fr3,@%[o]\n" \
        "   add    #2,r7\n" \
        "   fldi1  fr3\n" \
        "   mov.w  @r7+,r0\n" \
        "   add    #-12,%[o]\n" \
        "   ftrv   xmtrx,fv0\n" \
        "   pref   @%[o]\n" \
        "   mov.w  @r7+,r1\n" \
        "   xor    %[k],%[o]\n" \
        "   lds    r0,fpul\n" \
        "   add    %[cv],r3\n" \
        "   mov.l  @r7,r6\n" \
        "   dt     %[n]\n" \
        "   float  fpul,fr4\n" \
        "   lds    r1,fpul\n" \
        "   float  fpul,fr5\n" \
        "   mov.l  r6,@(24,%[o])\n" \
        "   bf/s   1b\n" \
        "   mov.l  r3,@%[o]\n" \
        "   fmul   fr3,fr3\n" \
        "   fmul   fr9,fr5\n" \
        "   add    #24,%[o]\n" \
        "   fsrra  fr3\n" \
        "   fmul   fr8,fr4\n" \
        UV \
        "   fmov.s fr5,@-%[o]\n" \
        "   fmul   fr3,fr1\n" \
        "   fmov.s fr4,@-%[o]\n" \
        "   fmul   fr3,fr0\n" \
        "   add    #-12,%[o]\n" \
        "   fmul   fr10,fr3\n" \
        "   fmov.s fr0,@%[o]\n" \
        "   add    #4,%[o]\n" \
        "   fmov.s fr1,@%[o]\n" \
        "   add    #4,%[o]\n" \
        "   fmov.s fr3,@%[o]\n" \
        "   add    #-12,%[o]\n" \
        "   pref   @%[o]\n" \
        "   xor    %[k],%[o]\n" \
        : [ix] "+r"(ix), [n] "+r"(n), [o] "+r"(o) \
        : [vb] "r"(vb), [k] "r"(32), [im] "r"(CTPK_INDEX_MASK << 4), [eb] "r"(PVR_CMD_VERTEX_EOL - PVR_CMD_VERTEX), [cv] "r"(PVR_CMD_VERTEX), "f"(f_us), "f"(f_vs), "f"(f_zk), "f"(f_u0), "f"(f_v0) \
        : "r0", "r1", "r3", "r6", "r7", "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fpul", "t", "memory"); }
#endif
CD_NEAR void cd_indexed(const ctpk_vertex_t *vb, const uint16_t *ix, int n, float us, float vs, float zk, float u0, float v0) {
#ifdef __sh__
    if(n < 2) return;
    uint32_t o = (uint32_t)pvr_dr_target(cd_dr);
    cd_stat.sent += n;
    if(!(n & 1)) cd_dr ^= 32;                           /* cd_dr = queue of the last vertex */
    n--;
    register float f_u0 __asm__("fr6") = u0, f_v0 __asm__("fr7") = v0, f_us __asm__("fr8") = us, f_vs __asm__("fr9") = vs, f_zk __asm__("fr10") = zk;
    if(u0 == 0.0f && v0 == 0.0f) INDEXED("") else INDEXED("   fadd   fr7,fr5\n   fadd   fr6,fr4\n")
#else
    cd_stat.sent += n;
    for(; n; n--, ix++) {
        const ctpk_vertex_t *p = &vb[*ix & CTPK_INDEX_MASK];
        uint32_t c;
        float x = p->x, y = p->y, z = p->z, w = 1.0f;
        c = CTPK_ARGB(p);
        mat_trans_nodiv(x, y, z, w);
        float q = frsqrt(w * w);
        pvr_vertex_t *o = (pvr_vertex_t *)pvr_dr_target(cd_dr);
        o->flags = (*ix & CTPK_STRIP_END) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX; o->x = x * q; o->y = y * q; o->z = q * zk; o->u = p->u * us + u0; o->v = p->v * vs + v0; o->argb = c; o->oargb = 0;
        pvr_dr_commit(o);
    }
#endif
}

/* ---------------------------------------------------------------- small translucent things that show both sides: only the triangles that hold a pixel (nopixel.h). The glass dome of a far UFO of 1-G is 360 triangles on
 * 4 x 3 pixels, 14 of them are seen. All in front of the near plane, matrix loaded, header sent */
static struct { float t[3][5]; uint32_t c[3]; int n, open; } sp;           /* the last three corners; open: a strip has begun, its last corner is still to be sent */
static void sp_send(int k, int eol) { const float *t = sp.t[k]; put(eol ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, t[0], t[1], t[2], t[3], t[4], sp.c[k], 0); }
static __attribute__((noinline)) void sp_corner(float x, float y, float z, float u, float v, uint32_t c, int eol, float zk) {
    float w = 1.0f; mat_trans_nodiv(x, y, z, w);
    const float q = frsqrt(w * w); const int k = sp.n % 3, k1 = (sp.n + 2) % 3, k2 = (sp.n + 1) % 3;
    float *t = sp.t[k]; const int full = sp.n >= 2;
    const float nx = x * q, ny = y * q, keep[2] = { nx, ny };
    const int show = full && !no_pixel(sp.t[k2], sp.t[k1], keep);
    if(sp.open) { sp_send(k1, !show); if(!show) sp.open = 0; }
    else if(show) { sp_send(k2, 0); sp_send(k1, 0); sp.open = 1; }
    t[0] = nx; t[1] = ny; t[2] = q * zk; t[3] = u; t[4] = v; sp.c[k] = c; sp.n++;
    if(eol) { if(sp.open) sp_send(k, 1); sp.open = sp.n = 0; }
}
#define FEW_PX 40.0f                    /* worth it when the ball around it, radius r on the screen, is small for so many corners (r * r < 40 * n; shadows are flat) and in few tiles */
#define FEW_R  60.0f
static int small_there(float x, float y, float z, float r, int n) { float w = 1.0f; mat_trans_nodiv(x, y, z, w); r *= cd_focal; return w > cd_near && r < FEW_R * w && r * r < FEW_PX * (float)n * w * w; }
static __attribute__((noinline)) void few(const run_t *r, float us, float vs, float zk) {
    sp.n = sp.open = 0;
    for(; r->n; r++) for(int i = 0; i < r->n; i++) { const ctpk2_vertex_t *p = r->v + i; sp_corner(p->x, p->y, p->z, p->u * us, p->v * vs, p->argb, p->cmd >> 12 & 1, zk); }
}
int cd_indexed_few(const ctpk_vertex_t *vb, const uint16_t *ix, int n, float us, float vs, float zk, const int16_t at[3], float r) {
    if(!small_there(at[0], at[1], at[2], r, n)) return 0;
    sp.n = sp.open = 0;
    for(; n; n--, ix++) { const ctpk_vertex_t *p = &vb[*ix & CTPK_INDEX_MASK]; sp_corner(p->x, p->y, p->z, p->u * us, p->v * vs, CTPK_ARGB(p), *ix & CTPK_STRIP_END, zk); }
    return 1;
}

/* ---------------------------------------------------------------- near-plane path */
typedef struct { float X, Y, w, u, v; uint32_t c, out; } cv_t;             /* out: on which sides of the picture the vertex lies outside, see slow_strips(); BEHIND = not in front of the near plane */
#define BEHIND 16u
#define WIDE   32u                      /* far beside the picture; only with cd_guard */
#define GUARD  1000.0f
int cd_guard;

static uint32_t mixc(uint32_t a, uint32_t b, float t) {
    uint32_t r = 0;
    if(lit) { float x, y; memcpy(&x, &a, 4); memcpy(&y, &b, 4); x += (y - x) * t; memcpy(&r, &x, 4); return r; }
    int k = (int)(t * 256.0f);
    for(int s = 0; s < 32; s += 8) { int p = a >> s & 255, q = b >> s & 255; r |= (uint32_t)((p + ((q - p) * k >> 8)) & 255) << s; }
    return r;
}

static inline void put_cv(uint32_t cmd, const cv_t *p, float zk) { float q = frsqrt(p->w * p->w); 
    if(sum && wet) { put(cmd, p->X * q, p->Y * q, q * zk, p->u, p->v, li_wetc(sum > 1 ? p->c ^ 0xFFFFFF : p->c | 0xFFFFFF), li_wetc(p->c & 0xFFFFFF)); return; }
    if(sum) put(cmd, p->X * q, p->Y * q, q * zk, p->u, p->v, sum > 1 ? p->c ^ 0xFFFFFF : p->c | 0xFFFFFF, p->c & 0xFFFFFF);
    else put(cmd, p->X * q, p->Y * q, q * zk, p->u, p->v, p->c, 0);
}

/* a polygon in front of the near plane against x = -GUARD .. 640 + GUARD, y = -GUARD .. 480 + GUARD, then a strip */
static __attribute__((noinline)) void guard_cut(const cv_t *p, int n, float zk) {
    cv_t a[8], b[8], *in = a, *out = b;
    memcpy(a, p, n * sizeof(*p));
    for(int k = 0; k < 4 && n; k++) {
        #define SIDE(v) (k == 0 ? (v)->X + GUARD * (v)->w : k == 1 ? (640.0f + GUARD) * (v)->w - (v)->X : k == 2 ? (v)->Y + GUARD * (v)->w : (480.0f + GUARD) * (v)->w - (v)->Y)
        int m = 0;
        for(int i = 0; i < n; i++) {
            const cv_t *c = &in[i], *d = &in[i + 1 < n ? i + 1 : 0];
            float s = SIDE(c), t = SIDE(d);
            if(s >= 0) out[m++] = *c;
            if((s >= 0) != (t >= 0)) {
                float f = s / (s - t);
                cv_t *o = &out[m++];
                o->X = c->X + (d->X - c->X) * f; o->Y = c->Y + (d->Y - c->Y) * f; o->w = c->w + (d->w - c->w) * f;
                o->u = c->u + (d->u - c->u) * f; o->v = c->v + (d->v - c->v) * f; o->c = mixc(c->c, d->c, f); o->out = 0;
            }
        }
        #undef SIDE
        cv_t *h = in; in = out; out = h; n = m;
    }
    if(n < 3) return;
    for(int i = 0; i < n; i++) put_cv(i == n - 1 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, &in[i & 1 ? (i + 1) / 2 : i ? n - i / 2 : 0], zk);
}

static void clip_tri(const cv_t *const in[3], float zk) {
    cv_t o[4];
    int n = 0, f = (in[0]->w > NEAR_W) + (in[1]->w > NEAR_W) + (in[2]->w > NEAR_W);
    if(!f) return;
    if(f == 3 && cd_guard) { const cv_t q[3] = { *in[0], *in[1], *in[2] }; guard_cut(q, 3, zk); return; }
    if(f == 3) { put_cv(PVR_CMD_VERTEX, in[0], zk); put_cv(PVR_CMD_VERTEX, in[1], zk); put_cv(PVR_CMD_VERTEX_EOL, in[2], zk); return; }
    for(int i = 0; i < 3; i++) {
        const cv_t *a = in[i], *b = in[(i + 1) % 3];
        if(a->w > NEAR_W) o[n++] = *a;
        if((a->w > NEAR_W) != (b->w > NEAR_W)) {
            float t = (NEAR_W - a->w) / (b->w - a->w);
            o[n].X = a->X + (b->X - a->X) * t; o[n].Y = a->Y + (b->Y - a->Y) * t; o[n].w = NEAR_W;
            o[n].u = a->u + (b->u - a->u) * t; o[n].v = a->v + (b->v - a->v) * t; o[n++].c = mixc(a->c, b->c, t);
        }
    }
    if(n < 3) return;
    if(cd_guard) { guard_cut(o, n, zk); return; }
    static const uint8_t ord[2][4] = { { 0, 1, 2, 0 }, { 0, 1, 3, 2 } };       /* polygon -> strip */
    for(int i = 0; i < n; i++) put_cv(i == n - 1 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, &o[ord[n == 4][i]], zk);
}

int (*cd_more)(int cap);
static __attribute__((noinline)) int over(int n, int cap) { return !cd_more || cd_stat.sent + n > cd_more(cap); }      /* the limit is reached: also after asking? */

#ifdef CD_AS_CONSOLE                                     /* asm_test: slow() of the console gives a strip that is wholly in front to fast(), which does not look at the sides */
#define BESIDE(all, any) ((all) && ((any) & BEHIND || odd))
#else
#define BESIDE(all, any) (all)
#endif
/* one strip.  A triangle with all corners outside of the same side is not in the picture (this also holds for corners behind the eye); the others in front of the near plane stay strips */
static inline __attribute__((always_inline)) void piece(const cv_t *t, int n, uint32_t any, float zk, int cap, const uint32_t cut) {      /* cut: vertices with these marks are looked at one by one */
    if(cd_stat.sent + 4 * n > cap && over(4 * n, cap)) { cd_stat.dropped++; return; }
    if(!(any & cut)) { for(int i = 0; i < n; i++) put_cv(i == n - 1 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, &t[i], zk); return; }
    for(int i = 2; i < n; i++) {
        if(t[i - 2].out & t[i - 1].out & t[i].out & ~WIDE) continue;
        if((i & 1) || ((t[i - 2].out | t[i - 1].out | t[i].out) & cut)) {
            const cv_t *a[3] = { &t[i - 2 + (i & 1)], &t[i - 1 - (i & 1)], &t[i] };
            clip_tri(a, zk);
            continue;
        }
        int j = i;
        while(j + 1 < n && !(t[j + 1].out & cut) && !(t[j - 1].out & t[j].out & t[j + 1].out)) j++;
        for(int k = i - 2; k <= j; k++) put_cv(k == j ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, &t[k], zk);
        i = j;
    }
}

/* many of the strips are wholly beside the picture: texture place and colour are worked out for the others only */
static inline void dress(cv_t *t, const ctpk2_vertex_t *p, int n, float us, float vs) {
    const int tint = odd == 1;
    for(; n; n--, p++, t++) { t->u = p->u * us; t->v = p->v * vs; t->c = tint ? li_mul(p->argb) : wet && !sum ? li_wetc(p->argb) : p->argb; }
}
static inline __attribute__((always_inline)) void strips(const ctpk2_vertex_t *p, int n, float us, float vs, float zk, int cap, const int guard) {
    const uint32_t cut = guard ? BEHIND | WIDE : BEHIND;
    static cv_t t[MAX_STRIP];
    const ctpk2_vertex_t *from = p;                     /* t[0] */
    cv_t *q = t;
    uint32_t all = ~WIDE, any = 0;
    cd_stat.slow += n;
#ifdef __sh__
    if(!guard) while(n) {                               /* the same in assembler up to the end of a strip or of t[]: about 45 cycles per vertex instead of 65 */
        int left = t + MAX_STRIP - q, had, last;
        if(left > n) left = n;
        had = left;
        register float a __asm__("fr8") = 640.0f, b __asm__("fr9") = 480.0f, c __asm__("fr10") = NEAR_W, d __asm__("fr11") = 0.0f;
        __asm__ __volatile__(
            ".align 2\n"
            "1: mov.w  @%[p]+,r0\n"
            "   mov.w  @%[p]+,r1\n"
            "   lds    r0,fpul\n"
            "   mov.w  @%[p]+,r2\n"
            "   float  fpul,fr0\n"
            "   lds    r1,fpul\n"
            "   mov.w  @%[p]+,%[last]\n"
            "   float  fpul,fr1\n"
            "   lds    r2,fpul\n"
            "   fldi1  fr3\n"
            "   float  fpul,fr2\n"
            "   add    #8,%[p]\n"
            "   ftrv   xmtrx,fv0\n"
            "   and    %[eol],%[last]\n"
            "   add    #12,%[q]\n"
            "   dt     %[left]\n"
            "   movt   r3\n"                           /* the last one that is allowed */
            "   fmov   fr3,fr4\n"
            "   or     %[last],r3\n"
            "   fmul   fr8,fr4\n"
            "   fmov   fr3,fr5\n"
            "   fcmp/gt fr10,fr3\n"
            "   fmul   fr9,fr5\n"
            "   movt   r0\n"
            "   fmov.s fr3,@-%[q]\n"
            "   xor    #1,r0\n"                        /* 16: BEHIND */
            "   fcmp/gt fr5,fr1\n"
            "   fmov.s fr1,@-%[q]\n"
            "   rotcl  r0\n"                           /* 8 */
            "   fcmp/gt fr1,fr11\n"
            "   fmov.s fr0,@-%[q]\n"
            "   rotcl  r0\n"                           /* 4 */
            "   fcmp/gt fr4,fr0\n"
            "   rotcl  r0\n"                           /* 2 */
            "   fcmp/gt fr0,fr11\n"
            "   rotcl  r0\n"                           /* 1 */
            "   tst    r3,r3\n"
            "   mov.l  r0,@(24,%[q])\n"
            "   and    r0,%[all]\n"
            "   or     r0,%[any]\n"
            "   bt/s   1b\n"
            "   add    #28,%[q]\n"
            : [p] "+&r"(p), [q] "+&r"(q), [left] "+&r"(left), [all] "+&r"(all), [any] "+&r"(any), [last] "=&r"(last)
            : [eol] "r"(0x1000), "f"(a), "f"(b), "f"(c), "f"(d)
            : "r0", "r1", "r2", "r3", "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fpul", "t", "memory");
        n -= had - left;
        if(last) { if(!BESIDE(all, any)) { dress(t, from, q - t, us, vs); piece(t, q - t, any, zk, cap, cut); } q = t; from = p; all = ~WIDE; any = 0; }
        else if(q == t + MAX_STRIP) {
            if(!BESIDE(all, any)) { dress(t, from, MAX_STRIP, us, vs); piece(t, MAX_STRIP, any, zk, cap, cut); }
            t[0] = q[-2]; t[1] = q[-1]; q = t + 2; from = p - 2; all = t[0].out & t[1].out & ~WIDE; any = t[0].out | t[1].out;
        }
    }
    else
#endif
    for(; n; n--) {
        float x = p->x, y = p->y, z = p->z, w = 1.0f;
        const int last = p->cmd & 0x1000;
        p++;
        mat_trans_nodiv(x, y, z, w);
        uint32_t o = (x < 0.0f ? 1u : 0u) | (x > 640.0f * w ? 2u : 0u) | (y < 0.0f ? 4u : 0u) | (y > 480.0f * w ? 8u : 0u) | (w > NEAR_W ? 0u : BEHIND);
        if(guard && w > NEAR_W && (x < -GUARD * w || x > (640.0f + GUARD) * w || y < -GUARD * w || y > (480.0f + GUARD) * w)) o |= WIDE;
        q->X = x; q->Y = y; q->w = w; q->out = o; q++; all &= o; any |= o;
        if(last) { if(!BESIDE(all, any)) { dress(t, from, q - t, us, vs); piece(t, q - t, any, zk, cap, cut); } q = t; from = p; all = ~WIDE; any = 0; }
        else if(q == t + MAX_STRIP) {                   /* an even number of vertices keeps the winding */
            if(!BESIDE(all, any)) { dress(t, from, MAX_STRIP, us, vs); piece(t, MAX_STRIP, any, zk, cap, cut); }
            t[0] = q[-2]; t[1] = q[-1]; q = t + 2; from = p - 2; all = t[0].out & t[1].out & ~WIDE; any = t[0].out | t[1].out;
        }
    }
}

static __attribute__((noinline)) void slow_strips(const ctpk2_vertex_t *p, int n, float us, float vs, float zk, int cap) { strips(p, n, us, vs, zk, cap, 0); }
static __attribute__((noinline, cold)) void slow_strips_guard(const ctpk2_vertex_t *p, int n, float us, float vs, float zk, int cap) { strips(p, n, us, vs, zk, cap, 1); }

/* ---------------------------------------------------------------- culling */
enum { OUT = 0, CUT = 1, NEAR = 2, INSIDE = 4 };        /* CUT: crosses a side plane; NEAR: may cross the near plane */

/* c, radius: sphere in chunk units; the matrix must be loaded. The draw distance is applied to whole meshes, so that buildings do not appear in pieces. */
static inline int classify(const int16_t *c, uint16_t radius, float s, float small, float far) {
    float x = c[0], y = c[1], z = c[2], w = 1.0f;
    mat_trans_nodiv(x, y, z, w);
    float r = (int)radius * s, mx = r * cd_hot.h.margin_x, my = r * cd_hot.h.margin_y, xr = 640.0f * w - x, yr = 480.0f * w - y;
    if(x < -mx || xr < -mx || y < -my || yr < -my || w < NEAR_W - r || w - r > far || r * cd_hot.h.focal < small * w) return OUT;
    if(!(w - r > NEAR_W)) return NEAR;
    return x > mx && xr > mx && y > my && yr > my ? INSIDE : CUT;
}

/* a piece that may touch the near plane: strips wholly in front of it go through fast(), those wholly behind it are left out, only the others are worked on */
CD_NEAR static __attribute__((noinline)) void slow(const ctpk2_vertex_t *p, int n, float us, float vs, float zk, int cap) {
#ifdef __sh__
    if(!odd) {
        run_t r[2];
        const ctpk2_vertex_t *from = p, *q = p, *end = p + n;
        float wx, wy, wz, w1;                           /* the row of the matrix that gives W */
        __asm__("frchg\n\tflds fr3,fpul\n\tfrchg\n\tfsts fpul,%0" : "=f"(wx) : : "fpul");
        __asm__("frchg\n\tflds fr7,fpul\n\tfrchg\n\tfsts fpul,%0" : "=f"(wy) : : "fpul");
        __asm__("frchg\n\tflds fr11,fpul\n\tfrchg\n\tfsts fpul,%0" : "=f"(wz) : : "fpul");
        __asm__("frchg\n\tflds fr15,fpul\n\tfrchg\n\tfsts fpul,%0" : "=f"(w1) : : "fpul");
        while(q < end) {
            const ctpk2_vertex_t *s = q;
            int front = 0, left = end - q;
            register float a __asm__("fr4") = wx, b __asm__("fr5") = wy, c __asm__("fr6") = wz, d __asm__("fr7") = w1, lim __asm__("fr8") = NEAR_W;      /* anew every time: fast() uses these registers */
            __asm__ __volatile__(                       /* to the end of the strip: how many have W > NEAR_W */
                ".align 2\n"
                "1: mov.w  @%[q]+,r0\n"
                "   mov.w  @%[q]+,r1\n"
                "   lds    r0,fpul\n"
                "   mov.w  @%[q]+,r2\n"
                "   float  fpul,fr0\n"
                "   lds    r1,fpul\n"
                "   mov.w  @%[q]+,r3\n"
                "   float  fpul,fr1\n"
                "   lds    r2,fpul\n"
                "   fldi1  fr3\n"
                "   float  fpul,fr2\n"
                "   add    #8,%[q]\n"
                "   swap.b r3,r0\n"
                "   fipr   fv4,fv0\n"
                "   and    #16,r0\n"
                "   dt     %[left]\n"
                "   bt/s   2f\n"
                "   mov    #0,r1\n"
                "   fcmp/gt fr8,fr3\n"
                "   addc   r1,%[front]\n"
                "   tst    r0,r0\n"
                "   bt     1b\n"
                "   bra    3f\n"
                "   nop\n"
                "2: fcmp/gt fr8,fr3\n"
                "   addc   r1,%[front]\n"
                "3:\n"
                : [q] "+r"(q), [front] "+r"(front), [left] "+r"(left)
                : "f"(a), "f"(b), "f"(c), "f"(d), "f"(lim)
                : "r0", "r1", "r2", "r3", "fr0", "fr1", "fr2", "fr3", "fpul", "t", "memory");
            int k = q - s;
            if(front == k) continue;                    /* the piece in front grows */
            if(s - from >= 2 && (cd_stat.sent + (s - from) + 8 <= cap || !over(s - from + 8, cap))) { r[0].v = from; r[0].n = s - from; r[1].v = from; r[1].n = 0; cd_stat.sent += s - from; (wet ? fast_wet : fast)(r, s - from, us, vs, zk); }
            from = q;
            if(front) slow_strips(s, k, us, vs, zk, cap);
        }
        if(end - from >= 2 && (cd_stat.sent + (end - from) + 8 <= cap || !over(end - from + 8, cap))) { r[0].v = from; r[0].n = end - from; r[1].v = from; r[1].n = 0; cd_stat.sent += end - from; (wet ? fast_wet : fast)(r, end - from, us, vs, zk); }
        return;
    }
#endif
    slow_strips(p, n, us, vs, zk, cap);
}

/* Which clusters of a mesh are to be sent: pieces -> runs[], neighbours joined.  Returns the end of the table; nverts = vertices in it.
 * Hidden when all triangles face away: with v = eye - centre, d = n.v + offset < 0 and d + spread * |v| < 0 (squared).  About 30 cycles per cluster */
CD_NEAR static __attribute__((noinline)) run_t *scan(const ctpk2_cluster_t *k, int nc, const ctpk2_vertex_t *v, const float e[3]) {
#ifdef __sh__
    run_t *out = runs;
    const ctpk2_vertex_t *from = v;
    int cnt = 0, all = 0;
    register float ex __asm__("fr8") = e[0], ey __asm__("fr9") = e[1], ez __asm__("fr10") = e[2], m __asm__("fr11") = -127.0f, c __asm__("fr12") = 127.0f / 255.0f;
    __asm__ __volatile__(
        "   fmov   fr11,fr3\n"
        "   mov.w  @%[k]+,r0\n"
        "   fldi0  fr13\n"
        "   mov.w  @%[k]+,r1\n"
        ".align 2\n"
        "1: lds    r0,fpul\n"
        "   mov.w  @%[k]+,r2\n"
        "   float  fpul,fr0\n"
        "   lds    r1,fpul\n"
        "   add    #2,%[k]\n"
        "   mov.l  @%[k]+,r3\n"
        "   float  fpul,fr1\n"
        "   lds    r2,fpul\n"
        "   fsub   fr8,fr0\n"
        "   mov.l  @%[k]+,r7\n"
        "   float  fpul,fr2\n"
        "   exts.b r3,r0\n"
        "   fsub   fr9,fr1\n"
        "   lds    r0,fpul\n"
        "   shlr8  r3\n"
        "   exts.b r3,r1\n"
        "   float  fpul,fr4\n"
        "   lds    r1,fpul\n"
        "   shlr8  r3\n"
        "   exts.b r3,r2\n"
        "   float  fpul,fr5\n"
        "   lds    r2,fpul\n"
        "   extu.w r7,r1\n"
        "   shlr16 r7\n"
        "   float  fpul,fr6\n"
        "   lds    r1,fpul\n"
        "   shlr8  r3\n"
        "   fsub   fr10,fr2\n"
        "   mov    %[k],r2\n"
        "   float  fpul,fr7\n"
        "   add    #16,r2\n"
        "   pref   @r2\n"
        "   mov    r7,r2\n"
        "   shll2  r2\n"
        "   mov.w  @%[k]+,r0\n"                         /* of the next one; harmless behind the last */
        "   fipr   fv0,fv4\n"
        "   shll2  r2\n"
        "   mov.w  @%[k]+,r1\n"
        "   add    r2,%[v]\n"
        "   dt     %[nc]\n"
        "   fcmp/gt fr13,fr7\n"                         /* fr7 = -d */
        "   bt     4f\n"
        "2: tst    %[nc],%[nc]\n"
        "   bf/s   1b\n"
        "   add    r7,%[cnt]\n"
        "   bra    6f\n"
        "   nop\n"
        ".align 2\n"
        "4: lds    r3,fpul\n"                           /* faces away from the centre: look closer */
        "   fldi0  fr3\n"
        "   float  fpul,fr4\n"
        "   fipr   fv0,fv0\n"
        "   fmul   fr12,fr4\n"
        "   fmul   fr7,fr7\n"
        "   fmul   fr4,fr4\n"
        "   fmul   fr3,fr4\n"
        "   fmov   fr11,fr3\n"
        "   fcmp/gt fr4,fr7\n"
        "   bf     2b\n"
        "   tst    %[cnt],%[cnt]\n"                     /* hidden: the piece ends here */
        "   bt/s   5f\n"
        "   mov.l  %[from],@%[out]\n"
        "   mov.l  %[cnt],@(4,%[out])\n"
        "   add    %[cnt],%[all]\n"
        "   mov    #0,%[cnt]\n"
        "   add    #8,%[out]\n"
        "5: tst    %[nc],%[nc]\n"
        "   bf/s   1b\n"
        "   mov    %[v],%[from]\n"
        "6:\n"
        : [k] "+r"(k), [nc] "+r"(nc), [v] "+r"(v), [from] "+r"(from), [cnt] "+r"(cnt), [all] "+r"(all), [out] "+r"(out)
        : "f"(ex), "f"(ey), "f"(ez), "f"(m), "f"(c)
        : "r0", "r1", "r2", "r3", "r7", "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7", "fr13", "fpul", "t", "memory");
    if(cnt) { out->v = from; out->n = cnt; out++; }
    nverts = all + cnt; nears = 0;
    return out;
#else
    run_t *o = runs;
    const ctpk2_vertex_t *last = NULL;
    nverts = nears = 0;
    for(; nc; nc--, k++) {
        const ctpk2_vertex_t *p = v;
        float x = k->center[0] - e[0], y = k->center[1] - e[1], z = k->center[2] - e[2], d = dot4(x, y, z, -127.0f, k->n[0], k->n[1], k->n[2], k->offset), t = k->spread * (127.0f / 255.0f);
        v += k->vertex_count;
        if(d > 0.0f && d * d > t * t * dot4(x, y, z, 0.0f, x, y, z, 0.0f)) continue;
        if(p == last) o[-1].n += k->vertex_count; else { o->v = p; o->n = k->vertex_count; o++; }
        nverts += k->vertex_count; last = v;
    }
    return o;
#endif
}

/* The same for a mesh that is not wholly on the screen: every cluster against its edges, too.  join = 0: one piece per cluster */
static __attribute__((noinline)) run_t *scan_edge_c(const ctpk2_cluster_t *k, int nc, const ctpk2_vertex_t *v, const float e[3], float s, int join) {
    const float ex = e[0], ey = e[1], ez = e[2], mx = cd_hot.h.margin_x * s, my = cd_hot.h.margin_y * s, big = cd_hot.h.min_px > 0 ? s * cd_hot.h.focal / cd_hot.h.min_px : 1e30f;
    const ctpk2_vertex_t *last = NULL;
    run_t *o = runs;
    int nv = 0, near = 0, back = cd_hot.h.cull == 3;
    for(; nc; nc--, k++) {
        const ctpk2_vertex_t *p = v;
        int n = k->vertex_count;
        float x = k->center[0], y = k->center[1], z = k->center[2], w = 1.0f, r = k->radius;
        PREF(k + 2);
        v += n;
        if(back) {
            float dx = x - ex, dy = y - ey, dz = z - ez, d = dot4(dx, dy, dz, -127.0f, k->n[0], k->n[1], k->n[2], k->offset);
            if(d > 0.0f) { float t = k->spread * (127.0f / 255.0f); if(d * d > t * t * dot4(dx, dy, dz, 0.0f, dx, dy, dz, 0.0f)) continue; }
        }
        mat_trans_nodiv(x, y, z, w);
        float ax = 320.0f * w, ay = 240.0f * w;
        if(FABS(x - ax) > ax + r * mx || FABS(y - ay) > ay + r * my || w > r * big) continue;
        r *= s;
        if(w - r > NEAR_W) {
            nv += n;
            if(join && p == last) o[-1].n += n; else { o->v = p; o->n = n; o++; }
            last = v;
        }
        else if(w + r >= NEAR_W) { nv += n; o->v = p; o->n = -n; o++; last = NULL; near = 1; }
    }
    nverts = nv; nears = near;
    return o;
}

#ifdef __sh__
CD_NEAR static __attribute__((noinline)) run_t *scan_edge(const ctpk2_cluster_t *k, int nc, const ctpk2_vertex_t *v, const float e[3], float s, int join) {
    if(!join || cd_hot.h.cull != 3) return scan_edge_c(k, nc, v, e, s, join);
    const float tab[7] = { 320.0f, 240.0f, cd_hot.h.margin_x * s, cd_hot.h.margin_y * s, cd_hot.h.min_px > 0 ? s * cd_hot.h.focal / cd_hot.h.min_px : 1e30f, s, NEAR_W };
    run_t *out = runs;
    const ctpk2_vertex_t *from = v;
    int cnt = 0, all = 0, rad, near = 0;
    register float ex __asm__("fr8") = e[0], ey __asm__("fr9") = e[1], ez __asm__("fr10") = e[2], m __asm__("fr11") = -127.0f, c __asm__("fr12") = 127.0f / 255.0f;
    __asm__ __volatile__(                               /* as scan(), but a cluster that is not hidden has to pass the test at 2 as well */
        "   fmov   fr11,fr3\n"
        "   mov.w  @%[k]+,r0\n"
        "   fldi0  fr13\n"
        "   mov.w  @%[k]+,r1\n"
        ".align 2\n"
        "1: lds    r0,fpul\n"
        "   mov.w  @%[k]+,r2\n"
        "   float  fpul,fr0\n"
        "   lds    r1,fpul\n"
        "   mov.w  @%[k]+,%[rad]\n"
        "   mov.l  @%[k]+,r3\n"
        "   float  fpul,fr1\n"
        "   lds    r2,fpul\n"
        "   fsub   fr8,fr0\n"
        "   mov.l  @%[k]+,r7\n"
        "   float  fpul,fr2\n"
        "   exts.b r3,r0\n"
        "   fsub   fr9,fr1\n"
        "   lds    r0,fpul\n"
        "   shlr8  r3\n"
        "   exts.b r3,r1\n"
        "   float  fpul,fr4\n"
        "   lds    r1,fpul\n"
        "   shlr8  r3\n"
        "   exts.b r3,r2\n"
        "   float  fpul,fr5\n"
        "   lds    r2,fpul\n"
        "   extu.w r7,r1\n"
        "   shlr16 r7\n"
        "   float  fpul,fr6\n"
        "   lds    r1,fpul\n"
        "   shlr8  r3\n"
        "   fsub   fr10,fr2\n"
        "   mov    %[k],r2\n"
        "   float  fpul,fr7\n"
        "   add    #16,r2\n"
        "   pref   @r2\n"
        "   mov    r7,r2\n"
        "   shll2  r2\n"
        "   mov.w  @%[k]+,r0\n"                         /* of the next one; harmless behind the last */
        "   fipr   fv0,fv4\n"
        "   shll2  r2\n"
        "   mov.w  @%[k]+,r1\n"
        "   add    r2,%[v]\n"
        "   dt     %[nc]\n"
        "   fcmp/gt fr13,fr7\n"                         /* fr7 = -d */
        "   bt     4f\n"
        "2: fldi0  fr3\n"                                /* M * (centre - eye) = M * centre, because M * eye = 0 */
        "   extu.w %[rad],%[rad]\n"
        "   ftrv   xmtrx,fv0\n"
        "   lds    %[rad],fpul\n"
        "   mov    %[tab],r3\n"
        "   fmov.s @r3+,fr4\n"                         /* 320 */
        "   fmov.s @r3+,fr5\n"                         /* 240 */
        "   fmov.s @r3+,fr6\n"                         /* mx */
        "   float  fpul,fr7\n"
        "   fmov.s @r3+,fr2\n"                         /* my */
        "   fmul   fr3,fr4\n"
        "   fmul   fr3,fr5\n"
        "   fmul   fr7,fr6\n"
        "   fmul   fr7,fr2\n"
        "   fsub   fr4,fr0\n"
        "   fsub   fr5,fr1\n"
        "   fadd   fr6,fr4\n"
        "   fmov.s @r3+,fr6\n"                         /* big */
        "   fadd   fr2,fr5\n"
        "   fabs   fr0\n"
        "   fmul   fr7,fr6\n"
        "   fabs   fr1\n"
        "   fcmp/gt fr4,fr0\n"
        "   fmov.s @r3+,fr2\n"                         /* s */
        "   bt     8f\n"
        "   fcmp/gt fr5,fr1\n"
        "   fmul   fr2,fr7\n"
        "   bt     8f\n"
        "   fcmp/gt fr6,fr3\n"
        "   fmov   fr3,fr5\n"
        "   bt     8f\n"
        "   fsub   fr7,fr5\n"
        "   fmov.s @r3+,fr6\n"                         /* NEAR_W */
        "   fcmp/gt fr6,fr5\n"
        "   bf     9f\n"
        "   fmov   fr11,fr3\n"
        "7: tst    %[nc],%[nc]\n"
        "   bf/s   1b\n"
        "   add    r7,%[cnt]\n"
        "   bra    6f\n"
        "   nop\n"
        ".align 2\n"
        "4: lds    r3,fpul\n"                           /* faces away from the centre: look closer */
        "   fldi0  fr3\n"
        "   float  fpul,fr4\n"
        "   fipr   fv0,fv0\n"
        "   fmul   fr12,fr4\n"
        "   fmul   fr7,fr7\n"
        "   fmul   fr4,fr4\n"
        "   fmul   fr3,fr4\n"
        "   fmov   fr11,fr3\n"
        "   fcmp/gt fr4,fr7\n"
        "   bf     2b\n"
        "8: fmov   fr11,fr3\n"
        "   tst    %[cnt],%[cnt]\n"                     /* hidden: the piece ends here */
        "   bt/s   5f\n"
        "   mov.l  %[from],@%[out]\n"
        "   mov.l  %[cnt],@(4,%[out])\n"
        "   add    %[cnt],%[all]\n"
        "   mov    #0,%[cnt]\n"
        "   add    #8,%[out]\n"
        "5: tst    %[nc],%[nc]\n"
        "   bf/s   1b\n"
        "   mov    %[v],%[from]\n"
        "   bra    6f\n"
        "   nop\n"
        ".align 2\n"
        "9: fadd   fr7,fr3\n"                            /* near the eye */
        "   fcmp/gt fr3,fr6\n"
        "   bt     8b\n"
        "   fmov   fr11,fr3\n"
        "   tst    %[cnt],%[cnt]\n"
        "   bt/s   3f\n"
        "   mov.l  %[from],@%[out]\n"
        "   mov.l  %[cnt],@(4,%[out])\n"
        "   add    %[cnt],%[all]\n"
        "   mov    #0,%[cnt]\n"
        "   add    #8,%[out]\n"
        "3: add    r7,%[all]\n"
        "   mov    r7,r2\n"
        "   mov    %[v],r3\n"
        "   shll2  r2\n"
        "   shll2  r2\n"
        "   sub    r2,r3\n"
        "   mov.l  r3,@%[out]\n"
        "   neg    r7,r7\n"
        "   mov.l  r7,@(4,%[out])\n"
        "   add    #8,%[out]\n"
        "   mov.l  r7,%[near]\n"
        "   tst    %[nc],%[nc]\n"
        "   bf/s   1b\n"
        "   mov    %[v],%[from]\n"
        "6:\n"
        : [k] "+r"(k), [nc] "+r"(nc), [v] "+r"(v), [from] "+r"(from), [cnt] "+r"(cnt), [all] "+r"(all), [out] "+r"(out), [rad] "=&r"(rad), [near] "+m"(near)
        : [tab] "r"(tab), "f"(ex), "f"(ey), "f"(ez), "f"(m), "f"(c)
        : "r0", "r1", "r2", "r3", "r7", "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7", "fr13", "fpul", "t", "memory");
    if(cnt) { out->v = from; out->n = cnt; out++; }
    nverts = all + cnt; nears = near;
    return out;
}
#else
#define scan_edge scan_edge_c
#endif

/* the meshes that are to be looked at: on the screen (INSIDE or not) and not hidden by a zone */
#define MAX_SEEN CD_SEEN
#define seen     cd_hot.h.seen
#ifndef __sh__
CD_NEAR static __attribute__((noinline)) int pick(const ctpk2_mesh_t *m, int n, float s) {
    const float mx = cd_hot.h.margin_x * s, my = cd_hot.h.margin_y * s, big = cd_hot.h.min_px > 0 ? s * cd_hot.h.focal / cd_hot.h.min_px : 1e30f, far = far_dist, detail = far > cd_hot.h.detail ? (cd_hot.h.detail < 0 ? -1e6f : cd_hot.h.detail) : far;
    const uint32_t zone = cd_hot.h.zone;
    int k = 0, cull = cd_hot.h.cull == 3;
    for(; n; n--, m++) {
        float x = m->center[0], y = m->center[1], z = m->center[2], w = 1.0f, r = m->radius;
        PREF(m + 2);
        mat_trans_nodiv(x, y, z, w);
        float ax = 320.0f * w, ay = 240.0f * w, rx = r * mx, ry = r * my, q = w - r * s;
        x = FABS(x - ax); y = FABS(y - ay);
        if(x > ax + rx || y > ay + ry || w > r * big || w + r * s < NEAR_W || q > ((m->tsp >> 26) == DETAIL ? detail : far)) continue;
        if((m->flags & CTPK2_ZONES) && !(m->reserved & zone)) continue;
        seen[k].m = m; seen[k++].in = q > NEAR_W && x < ax - rx && y < ay - ry && cull;
    }
    return k;
}
#else
CD_NEAR static __attribute__((noinline)) int pick(const ctpk2_mesh_t *m, int n, float s) {        /* about 45 cycles per mesh */
    const float far = far_dist, detail = far > cd_hot.h.detail ? (cd_hot.h.detail < 0 ? -1e6f : cd_hot.h.detail) : far;
    const uint32_t zone = cd_hot.h.zone;
    int cull = cd_hot.h.cull == 3;
    __typeof__(&seen[0]) out = seen;
    register float a __asm__("fr8") = 320.0f, b __asm__("fr9") = 240.0f, c __asm__("fr10") = cd_hot.h.margin_x * s, d __asm__("fr11") = cd_hot.h.margin_y * s, e __asm__("fr12") = s, f __asm__("fr13") = NEAR_W, g __asm__("fr14") = cd_hot.h.min_px > 0 ? s * cd_hot.h.focal / cd_hot.h.min_px : 1e30f, h __asm__("fr15") = far;
    __asm__ __volatile__(
        ".align 2\n"
        "1: mov.w  @%[m]+,r0\n"
        "   mov.w  @%[m]+,r1\n"
        "   lds    r0,fpul\n"
        "   mov.w  @%[m]+,r2\n"
        "   float  fpul,fr0\n"
        "   lds    r1,fpul\n"
        "   mov.w  @%[m]+,r3\n"
        "   float  fpul,fr1\n"
        "   lds    r2,fpul\n"
        "   add    #24,%[m]\n"
        "   extu.w r3,r3\n"
        "   float  fpul,fr2\n"
        "   lds    r3,fpul\n"
        "   mov    %[m],r1\n"
        "   float  fpul,fr4\n"
        "   add    #32,r1\n"
        "   fldi1  fr3\n"
        "   ftrv   xmtrx,fv0\n"
        "   pref   @r1\n"
        "   fmov   fr4,fr5\n"
        "   fmov   fr4,fr6\n"
        "   fmov   fr4,fr7\n"
        "   fmul   fr10,fr5\n"                         /* r * mx */
        "   fmul   fr11,fr6\n"                         /* r * my */
        "   fmov   fr3,fr2\n"
        "   fmul   fr14,fr7\n"                         /* r * big */
        "   fmul   fr8,fr2\n"                          /* 320 w */
        "   dt     %[n]\n"
        "   fmul   fr12,fr4\n"                         /* r * s */
        "   mov    #0,r3\n"
        "   fsub   fr2,fr0\n"
        "   fcmp/gt fr7,fr3\n"
        "   fmov   fr2,fr7\n"
        "   fadd   fr5,fr7\n"
        "   fabs   fr0\n"
        "   bt     9f\n"
        "   fcmp/gt fr7,fr0\n"
        "   fsub   fr5,fr2\n"                          /* 320 w - r * mx */
        "   bt     9f\n"
        "   fmov   fr3,fr5\n"
        "   fmul   fr9,fr5\n"                          /* 240 w */
        "   fmov   fr3,fr7\n"
        "   fsub   fr4,fr3\n"                          /* w - r */
        "   fsub   fr5,fr1\n"
        "   fadd   fr4,fr7\n"                          /* w + r */
        "   fmov   fr5,fr4\n"
        "   fadd   fr6,fr4\n"
        "   fabs   fr1\n"
        "   fcmp/gt fr7,fr13\n"
        "   bt     9f\n"
        "   fcmp/gt fr4,fr1\n"
        "   bt     9f\n"
        "   fcmp/gt fr15,fr3\n"
        "   mov    %[m],r1\n"
        "   bt     9f\n"
        "   add    #-32,r1\n"
        "   fsub   fr6,fr5\n"                          /* 240 w - r * my */
        "   mov.l  @(8,r1),r0\n"
        "   fcmp/gt fr0,fr2\n"                         /* inside: 320 w - r * mx > |x| .. */
        "   shlr16 r0\n"
        "   shlr8  r0\n"
        "   bf/s   2f\n"
        "   shlr2  r0\n"
        "   fcmp/gt fr1,fr5\n"
        "   bf     2f\n"
        "   fcmp/gt fr13,fr3\n"
        "   bf     2f\n"
        "   mov    %[cull],r3\n"
        "2: cmp/eq #18,r0\n"                           /* DETAIL */
        "   bt     5f\n"
        "3: mov.l  @(20,r1),r0\n"                      /* u_exp, v_exp, flags, z_bias */
        "   swap.w r0,r0\n"
        "   tst    #64,r0\n"                           /* CTPK2_ZONES */
        "   bf     6f\n"
        "4: mov.l  r1,@%[out]\n"
        "   mov.l  r3,@(4,%[out])\n"
        "   add    #8,%[out]\n"
        "9: tst    %[n],%[n]\n"
        "   bf     1b\n"
        "   bra    8f\n"
        "   nop\n"
        "5: mov.l  %[detail],r2\n"
        "   lds    r2,fpul\n"
        "   fsts   fpul,fr7\n"
        "   fcmp/gt fr7,fr3\n"
        "   bf     3b\n"
        "   bra    9b\n"
        "   nop\n"
        "6: mov.w  @(30,r1),r0\n"
        "   mov.l  %[zone],r2\n"
        "   tst    r2,r0\n"
        "   bf     4b\n"
        "   bra    9b\n"
        "   nop\n"
        "8:\n"
        : [m] "+r"(m), [n] "+r"(n), [out] "+r"(out)
        : [cull] "r"(cull), [zone] "m"(zone), [detail] "m"(detail), "f"(a), "f"(b), "f"(c), "f"(d), "f"(e), "f"(f), "f"(g), "f"(h)
        : "r0", "r1", "r2", "r3", "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7", "fpul", "t", "memory");
    return out - seen;
}
#endif

/* one mesh in every detail: vertices that may touch the near plane, colours that are worked out one by one, a list that is nearly full */
typedef struct { const ctpk2_cluster_t *cl; const ctpk2_vertex_t *vb; const float *e; float s; int list, cap; } job_t;
static __attribute__((noinline)) void mesh_careful(const job_t *j, const ctpk2_mesh_t *q, int in, run_t *known) {     /* known: end of the pieces when they are already in runs[] */
    const ctpk2_cluster_t *k = j->cl + q->first_cluster;
    const ctpk2_vertex_t *v = j->vb + q->first_vertex;
    float us = pow2f(q->u_exp), vs = pow2f(q->v_exp), zk = 1.0f + (int)q->z_bias * 0.0004f;
    int start = 0, first = 1;
    for(int nc = q->cluster_count, part; nc; nc -= part, k += part) {
        part = nc > MAX_RUNS ? MAX_RUNS : nc;
        run_t *end = known ? known : in ? scan(k, part, v, j->e) : scan_edge(k, part, v, j->e, j->s, 1);
        int tight = cd_stat.sent + nverts + 9 > j->cap;
        if(tight) end = scan_edge(k, part, v, j->e, j->s, 0);       /* maybe not enough room for everything: one cluster after the other */
        end->v = v; end->n = 0;
        for(run_t *r = runs, *z; r < end; r = z) {
            int n = 0, one = r->n < 0 ? -r->n : r->n;
            z = r + 1;
            if(tight && cd_stat.sent + one + 8 > j->cap && over(one + 8, j->cap)) { cd_stat.dropped++; continue; }
            if(first) { header(j->list, q); start = cd_stat.sent; first = 0; wet = li_wet && !lit && LI_WETS(q->tsp); }
            if(cd_guard) { slow_strips_guard(r->v, one, us, vs, zk, j->cap); continue; }
            if(r->n < 0 || odd) { slow(r->v, one, us, vs, zk, j->cap); continue; }
            if(tight) n = one; else for(z = r; z->n > 0; z++) n += z->n;
            if(cd_stat.sent + n + 8 > j->cap && over(n + 8, j->cap)) { cd_stat.dropped++; continue; }      /* slow() makes up to 4 vertices of a cut triangle: more than nverts said */
            run_t keep = *z;
            z->n = 0; (wet ? fast_wet : fast)(r, n, us, vs, zk); *z = keep; cd_stat.sent += n;
        }
        if(part < nc) for(int i = 0; i < part; i++) v += k[i].vertex_count;
    }
    if(!first) cd_stat.tris += (int)(((uint32_t)(cd_stat.sent - start) * (lit ? 0xa000u : q->tri_ratio)) >> 16);
}

static __attribute__((noinline, cold)) void draw_chunk_guard(const ctpk2_chunk_t *c, int list, const float e[3], float s, int cap) {        /* cd_guard: every mesh through mesh_careful() */
    const ctpk2_mesh_t *m = (const ctpk2_mesh_t *)(c + 1) + (list == 0 ? 0 : list == 1 ? c->op_count : c->op_count + c->pt_count);
    const job_t j = { (const ctpk2_cluster_t *)((const uint8_t *)c + c->cluster_offset), (const ctpk2_vertex_t *)((const uint8_t *)c + c->vertex_offset), e, s, list, cap };
    int left = list == 0 ? c->op_count : list == 1 ? c->pt_count : c->tr_count;
    cd_stat.meshes += left;
    while(left) {
        int batch = left > MAX_SEEN ? MAX_SEEN : left, n = pick(m, batch, s);
        m += batch; left -= batch; cd_stat.meshes_in += n;
        for(int i = 0; i < n; i++) mesh_careful(&j, seen[i].m, seen[i].in, NULL);
    }
}
CD_NEAR static void draw_chunk(const ctpk2_chunk_t *c, int list, const float e[3], float s, int cap) {
    const ctpk2_mesh_t *m = (const ctpk2_mesh_t *)(c + 1);
    const job_t j = { (const ctpk2_cluster_t *)((const uint8_t *)c + c->cluster_offset), (const ctpk2_vertex_t *)((const uint8_t *)c + c->vertex_offset), e, s, list, cap };
    int left = list == 0 ? c->op_count : list == 1 ? c->pt_count : c->tr_count;
    const uint32_t special = CTPK2_HUE | CTPK2_SUM | CTPK2_SWAP | (li_on ? CTPK2_LIT : 0);        /* flags of the meshes that go through header() */
    const uint32_t pcw = 0x808C0002u + (uint32_t)(list ? 6 - 2 * list : 0) * 0x1000000u, isp1 = (6u << 29 | 1u << 23) + ((uint32_t)cd_cull << 27);
    const int own = own_tcw != NULL, under = li_wet != 0;
    m += list == 0 ? 0 : list == 1 ? c->op_count : c->op_count + c->pt_count;
    cd_stat.meshes += left;
    while(left) {
        int batch = left > MAX_SEEN ? MAX_SEEN : left, n = pick(m, batch, s);
        m += batch; left -= batch; cd_stat.meshes_in += n;
        for(__typeof__(&seen[0]) t = seen; n; n--, t++) {
            const ctpk2_mesh_t *q = t->m;
            int nc = q->cluster_count;
            run_t *end = NULL;
            if(__builtin_expect(nc <= MAX_RUNS, 1)) {
                const ctpk2_cluster_t *k = j.cl + q->first_cluster;
                const ctpk2_vertex_t *v = j.vb + q->first_vertex;
                end = t->in ? scan(k, nc, v, e) : scan_edge(k, nc, v, e, s, 1);
                int nv = nverts;
                if(end == runs) continue;
                if(__builtin_expect(!nears && cd_stat.sent + nv + 9 <= cap, 1)) {
                    uint32_t f = q->flags;
                    if(__builtin_expect(list == 2 && f & CTPK2_TWO_SIDED && !under, 0) && small_there(q->center[0], q->center[1], q->center[2], q->radius * s, nv)) {
                        header(list, q);
                        if(!odd) { end->v = v; end->n = 0; few(runs, pow2f(q->u_exp), pow2f(q->v_exp), 1.0f + (int)q->z_bias * 0.0004f); continue; }
                    }
                    if(__builtin_expect(!own && !(f & special), 1)) {           /* nearly every mesh of the city: header() written out, what stays the same for all of them is worked out above */
                        uint32_t t = f & CTPK2_TEXTURED, isp = isp1 + (t << 24), tsp = q->tsp, tcw = q->tcw;
                        if(__builtin_expect(f & CTPK2_TWO_SIDED, 0)) isp &= ~(3u << 27);
                        if(last_hdr[2] != tcw || last_hdr[1] != tsp || last_hdr[0] != isp || last_hdr[3]) {
                            uint32_t *h = (uint32_t *)pvr_dr_target(cd_dr);
                            last_hdr[0] = isp; last_hdr[1] = tsp; last_hdr[2] = tcw; last_hdr[3] = 0;
                            h[0] = pcw + (t << 2); h[1] = isp; h[2] = li_tsp(tsp); h[3] = tcw; h[4] = h[5] = h[6] = h[7] = 0;
                            pvr_dr_commit(h);
                            cd_stat.sent++; cd_stat.headers++;
                        }
                        end->v = v; end->n = 0;
                        cd_stat.sent += nv; cd_stat.tris += (int)(((uint32_t)nv * q->tri_ratio) >> 16);
                        (under && LI_WETS(q->tsp) ? fast_wet : fast)(runs, nv, pow2f(q->u_exp), pow2f(q->v_exp), q->z_bias ? 1.0f + (int)q->z_bias * 0.0004f : 1.0f);
                        continue;
                    }
                    header(list, q);
                    if(__builtin_expect(!odd, 1)) {
                        end->v = v; end->n = 0;
                        cd_stat.sent += nv; cd_stat.tris += (int)(((uint32_t)nv * (lit ? 0xa000u : q->tri_ratio)) >> 16);
                        (under && !lit && LI_WETS(q->tsp) ? fast_wet : fast)(runs, nv, pow2f(q->u_exp), pow2f(q->v_exp), q->z_bias ? 1.0f + (int)q->z_bias * 0.0004f : 1.0f);
                        continue;
                    }
                }
            }
            mesh_careful(&j, q, t->in, end);
        }
    }
}

CD_NEAR void cd_draw_chunk(const void *chunk, int list, const float rot[3][3], const float pos[3], float scale, int cap) {
    const ctpk2_chunk_t *c = chunk;
    if(!(list == 0 ? c->op_count : list == 1 ? c->pt_count : c->tr_count)) { last_hdr[0] = 0; return; }
    float o[3] = { eye[0] - pos[0], eye[1] - pos[1], eye[2] - pos[2] }, k = 1.0f / scale, e[3] = { dot3(o, rot[0]) * k, dot3(o, rot[1]) * k, dot3(o, rot[2]) * k };
    cd_matrix(rot, pos, scale);
    last_hdr[0] = 0;
    if(cd_guard) draw_chunk_guard(chunk, list, e, scale, cap); else draw_chunk(chunk, list, e, scale, cap);
    last_hdr[0] = 0;
}

CD_NEAR void cd_draw_city(int list, int cap) {
    static const float same[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    last_hdr[0] = 0;
    for(int i = 0; i < nvis; i++) {
        const ctpk2_chunk_t *c = vis[i].c;
        const ctpk_dir_t *d = vis[i].d;
        if(i + 1 < nvis) PREF(vis[i + 1].c);
        if(!(list == 0 ? c->op_count : list == 1 ? c->pt_count : c->tr_count)) continue;
        float k = 1.0f / d->scale, e[3] = { (eye[0] - d->origin[0]) * k, (eye[1] - d->origin[1]) * k, (eye[2] - d->origin[2]) * k };
        cd_matrix(same, d->origin, d->scale);
        if(cd_stat.sent + 2000 > cap && cd_more) cap = cd_more(cap);
        if(cd_guard) draw_chunk_guard(c, list, e, d->scale, cap); else draw_chunk(c, list, e, d->scale, cap);
    }
    last_hdr[0] = 0;
}

#if CORE_CLIP
/* The area is a parameter of its own (32 bytes, word 0 = type 1, words 4 to 7 = first column, first row, last column, last row, in tiles of 32 pixels, all four belong to it) and holds until the next one; bits 17, 16 of
 * a header say whether it counts (2 = inside), and only together with bit 23.  All other headers of the game have 0 there.  A header follows every area, also when the mesh is the same: nobody has to know whether the chip needs it */
void cd_draw_boxed(const void *chunk, const ctpk_dir_t *d, const ctpk2_mesh_t *m, int at, int nv, const int8_t box[4], int list, int cap) {
    static const float same[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    const ctpk2_chunk_t *c = chunk;
    const float k = 1.0f / d->scale, e[3] = { (eye[0] - d->origin[0]) * k, (eye[1] - d->origin[1]) * k, (eye[2] - d->origin[2]) * k };
    ctpk2_cluster_t one = { { m->center[0], m->center[1], m->center[2] }, m->radius, { 0, 0, 0 }, 255, 0, nv };      /* seen from both sides */
    ctpk2_mesh_t part = *m; part.first_vertex += at; part.first_cluster = 0; part.cluster_count = 1; if(!list) part.tsp &= ~(1u << 20);
    const job_t j = { &one, (const ctpk2_vertex_t *)((const uint8_t *)c + c->vertex_offset), e, d->scale, list, cap };
    if(cd_stat.sent + 2 > cap && over(2, cap)) { cd_stat.dropped++; return; }
    cd_matrix(same, d->origin, d->scale);
    uint32_t *h = (uint32_t *)pvr_dr_target(cd_dr);
    h[0] = PVR_CMD_USERCLIP | (list ? 4u << 24 : 0); h[1] = h[2] = h[3] = 0; h[4] = box[0]; h[5] = box[1]; h[6] = box[2]; h[7] = box[3];
    pvr_dr_commit(h);
    cd_stat.sent++;
    boxed = 2u << 16; last_hdr[0] = 0;
    mesh_careful(&j, &part, 0, NULL);
    boxed = 0; last_hdr[0] = 0;
}
#endif
