/* citydraw.c - city drawing for the Dreamcast.  Order of work: chunk sphere -> mesh sphere -> cluster (back face cone, then sphere) -> vertices. */
#include <kos.h>
#include <math.h>
#include <string.h>
#include "citydraw.h"
#include "light.h"

#define NEAR_W   4.0f
#define MAX_CHUNKS 1024
#define DETAIL     (2u << 3 | 2u)        /* both blend factors "other colour" = 2 * layer * picture: second textures (tools/look/convert_fix.py), neutral on average, so only drawn near by */
float cd_detail_far = 900.0f;                           /* viewer.c makes it shorter while the graphics chip is busy */
#define MAX_STRIP 128                   /* near-plane path only; longer strips are cut into overlapping pieces */

struct cd_hot cd_hot __attribute__((aligned(16384)));
int cd_cull = 3;
float cd_min_px = 0.5f;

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
#define last_hdr cd_hot.h.last_hdr
#define lit      cd_hot.h.lit
#define odd      cd_hot.h.odd
static struct { const ctpk2_chunk_t *c; const ctpk_dir_t *d; } vis[MAX_CHUNKS];
static int nvis;
#define sum      cd_hot.h.sum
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
static inline float pow2f(int e) { union { uint32_t i; float f; } x; x.i = (uint32_t)(e + 127) << 23; return x.f; }

uint32_t cd_tcw(const ctpk_texture_t *t, pvr_ptr_t addr) { return t->tcw | ((((uint32_t)(uintptr_t)addr - t->reserved0) & 0x7fffff) >> 3); }
static const uint32_t *own_tcw;
static int own_paint;
void cd_textures(const uint32_t *t, int paint) { own_tcw = t; own_paint = paint; }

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
    far_dist = dist; nvis = 0;
    memset(&cd_stat, 0, sizeof(cd_stat));
    zone_bit = 0xFFFF;                                  /* outside of all zones: everything is drawn */
    float best = 1e18f;
    for(int i = 0; i < CD_ZONES && zones[0][2] > 0; i++) {
        float x = e[0] - zones[i][0], z = e[2] - zones[i][1], d = x * x + z * z;
        if(d < best) { best = d; zone_bit = d < zones[i][2] * zones[i][2] && e[1] < zones[i][3] ? 1u << i : 0xFFFF; }
    }
}

void cd_collect(const ctpk_dir_t *dir, int n, const void *(*chunk)(int)) {
    static uint32_t key[MAX_CHUNKS];
    int k = 0;
    const float fx = FOCAL / MARGIN_X, cx = 320.0f / MARGIN_X, fy = FOCAL / MARGIN_Y, cy = 240.0f / MARGIN_Y;
    if(n > 65536) n = 65536;
    cd_stat.chunks = n;
    for(int i = 0; i < n; i++) {
        const ctpk_dir_t *d = &dir[i];
        PREF(d + 2);
        float v[3] = { d->origin[0] - eye[0], d->origin[1] - eye[1], d->origin[2] - eye[2] }, r = d->radius;
        float z = dot3(v, fwd);
        if(z < NEAR_W - r || z - r > far_dist) continue;
        if(fabsf(dot3(v, rgt)) * fx - z * cx > r || fabsf(dot3(v, upv)) * fy - z * cy > r) continue;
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

/* clip space: screen x = X / W, y = Y / W, W = distance along the view direction */
static void load_matrix(const float (*rot)[3], const float *pos, float s) {
    static matrix_t m __attribute__((aligned(32)));
    float o[3] = { pos[0] - eye[0], pos[1] - eye[1], pos[2] - eye[2] };
    for(int c = 0; c < 4; c++) {
        float r, u, f;
        if(c < 3 && !rot) { r = rgt[c] * s; u = upv[c] * s; f = fwd[c] * s; }
        else { const float *a = c < 3 ? rot[c] : o; float k = c < 3 ? s : 1.0f; r = dot3(rgt, a) * k; u = dot3(upv, a) * k; f = dot3(fwd, a) * k; }
        m[c][0] = 320.0f * f + FOCAL * r;
        m[c][1] = 240.0f * f - FOCAL * u;
        m[c][2] = 0.0f;
        m[c][3] = f;
    }
    mat_load(&m);
}

static inline void put(uint32_t cmd, float x, float y, float z, float u, float v, uint32_t argb, uint32_t oargb) {
    pvr_vertex_t *o = (pvr_vertex_t *)pvr_dr_target(cd_dr);
    o->flags = cmd; o->x = x; o->y = y; o->z = z; o->u = u; o->v = v; o->argb = argb; o->oargb = oargb;
    pvr_dr_commit(o);
    cd_stat.sent++;
}
void cd_put(uint32_t cmd, float x, float y, float z, float u, float v, uint32_t argb) { put(cmd, x, y, z, u, v, argb, 0); last_hdr[0] = 0; }

static void header(int list, const ctpk2_mesh_t *m) {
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
    h[0] = pcw; h[1] = isp; h[2] = li_tsp(m->tsp); h[3] = tcw;
    if(hue) { h[0] |= 0x20; li_face(h, hue, NULL); } else h[4] = h[5] = h[6] = h[7] = 0;
    pvr_dr_commit(h);
    cd_stat.sent++; cd_stat.headers++;
}

/* n >= 2 vertices, all in front of the near plane.  The loop works on two vertices at once: while one is divided and stored, the next one is read and transformed
 * (23 cycles per vertex, 36 when one follows the other; order found by tools/hw/sched.py, same arithmetic). */
static inline void fast(const ctpk2_vertex_t *p, int n, float us, float vs, float zk) {
#ifdef __sh__
    uint32_t o = (uint32_t)pvr_dr_target(cd_dr);
    const uint8_t *pp = (const uint8_t *)p + 48;        /* prefetch: the line after the next */
    if(!(n & 1)) cd_dr ^= 32;                           /* cd_dr = queue of the last vertex */
    n--;
    register float f_us __asm__("fr8") = us, f_vs __asm__("fr9") = vs, f_zk __asm__("fr10") = zk;
    __asm__ __volatile__(
        ".align 2\n"
        "   mov.w  @%[p]+,r0\n"
        "   mov.w  @%[p]+,r1\n"
        "   lds    r0,fpul\n"
        "   mov.w  @%[p]+,r2\n"
        "   float  fpul,fr0\n"
        "   lds    r2,fpul\n"
        "   float  fpul,fr2\n"
        "   lds    r1,fpul\n"
        "   mov.w  @%[p]+,r3\n"
        "   float  fpul,fr1\n"
        "   mov.w  @%[p]+,r4\n"
        "   fldi1  fr3\n"
        "   ftrv   xmtrx,fv0\n"
        "   mov.w  @%[p]+,r5\n"
        "   shll16 r3\n"
        "   lds    r5,fpul\n"
        "   float  fpul,fr5\n"
        "   lds    r4,fpul\n"
        "   float  fpul,fr4\n"
        "   mov.l  @%[p]+,r6\n"
        "   fmul   fr3,fr3\n"
        "   pref   @%[pp]\n"
        "   fmul   fr9,fr5\n"
        "   mov.l  r6,@(24,%[o])\n"
        "   fmul   fr8,fr4\n"
        "   mov.l  r3,@%[o]\n"
        "   fsrra  fr3\n"
        "   add    #24,%[o]\n"
        "   fmov.s fr5,@-%[o]\n"
        ".align 2\n"
        "1: mov.w  @%[p]+,r0\n"
        "   add    #16,%[pp]\n"
        "   fmov.s fr4,@-%[o]\n"
        "   dt     %[n]\n"
        "   fmul   fr3,fr0\n"
        "   mov.w  @%[p]+,r1\n"
        "   lds    r0,fpul\n"
        "   fmul   fr3,fr1\n"
        "   mov.w  @%[p]+,r2\n"
        "   add    #-12,%[o]\n"
        "   fmov.s fr0,@%[o]\n"
        "   float  fpul,fr0\n"
        "   lds    r2,fpul\n"
        "   add    #4,%[o]\n"
        "   float  fpul,fr2\n"
        "   lds    r1,fpul\n"
        "   mov.w  @%[p]+,r3\n"
        "   fmul   fr10,fr3\n"
        "   fmov.s fr1,@%[o]\n"
        "   float  fpul,fr1\n"
        "   add    #4,%[o]\n"
        "   mov.w  @%[p]+,r4\n"
        "   fmov.s fr3,@%[o]\n"
        "   add    #-12,%[o]\n"
        "   fldi1  fr3\n"
        "   ftrv   xmtrx,fv0\n"
        "   mov.w  @%[p]+,r5\n"
        "   shll16 r3\n"
        "   pref   @%[o]\n"
        "   xor    %[k],%[o]\n"
        "   lds    r5,fpul\n"
        "   float  fpul,fr5\n"
        "   lds    r4,fpul\n"
        "   float  fpul,fr4\n"
        "   mov.l  @%[p]+,r6\n"
        "   fmul   fr3,fr3\n"
        "   pref   @%[pp]\n"
        "   fmul   fr9,fr5\n"
        "   mov.l  r6,@(24,%[o])\n"
        "   fmul   fr8,fr4\n"
        "   mov.l  r3,@%[o]\n"
        "   fsrra  fr3\n"
        "   add    #24,%[o]\n"
        "   bf/s   1b\n"
        "   fmov.s fr5,@-%[o]\n"
        "   add    #16,%[pp]\n"
        "   fmov.s fr4,@-%[o]\n"
        "   fmul   fr3,fr0\n"
        "   fmul   fr3,fr1\n"
        "   add    #-12,%[o]\n"
        "   fmov.s fr0,@%[o]\n"
        "   add    #4,%[o]\n"
        "   fmul   fr10,fr3\n"
        "   fmov.s fr1,@%[o]\n"
        "   add    #4,%[o]\n"
        "   fmov.s fr3,@%[o]\n"
        "   add    #-12,%[o]\n"
        "   pref   @%[o]\n"
        "   xor    %[k],%[o]\n"
        : [p] "+r"(p), [n] "+r"(n), [o] "+r"(o), [pp] "+r"(pp)
        : [k] "r"(32), "f"(f_us), "f"(f_vs), "f"(f_zk)
        : "r0", "r1", "r2", "r3", "r4", "r5", "r6", "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fpul", "t", "memory");
#else
    for(; n; n--, p++) {
        float x = p->x, y = p->y, z = p->z, w = 1.0f;
        mat_trans_nodiv(x, y, z, w);
        float q = frsqrt(w * w);
        pvr_vertex_t *o = (pvr_vertex_t *)pvr_dr_target(cd_dr);
        o->flags = (uint32_t)p->cmd << 16; o->x = x * q; o->y = y * q; o->z = q * zk; o->u = p->u * us; o->v = p->v * vs; o->argb = p->argb; o->oargb = 0;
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
        memcpy(&v->alpha, &a, 4);
    }
    v -= c->vertex_count;
    ctpk_mesh_t *m = (ctpk_mesh_t *)(c + 1);
    for(int i = 0; i < c->mesh_count; i++, m++) m->reserved = m->flags & CTPK_MESH_LIT ? li_convert(&v[m->first_vertex].alpha, m->vertex_count, sizeof(*v)) : 0;
    c->magic = CTPK_READY_MAGIC;
}

void cd_indexed(const ctpk_vertex_t *vb, const uint16_t *ix, int n, float us, float vs, float zk) {
#ifdef __sh__
    if(n < 2) return;
    uint32_t o = (uint32_t)pvr_dr_target(cd_dr);
    cd_stat.sent += n;
    if(!(n & 1)) cd_dr ^= 32;                           /* cd_dr = queue of the last vertex */
    n--;
    register float f_us __asm__("fr8") = us, f_vs __asm__("fr9") = vs, f_zk __asm__("fr10") = zk;
    __asm__ __volatile__(                               /* two vertices at once like fast(), 25 cycles each.  Bit 15 of the index, the last vertex of a strip, becomes bit 28 of the command */
        ".align 2\n"
        "   mov.w  @%[ix]+,r7\n"
        "   mov    r7,r3\n"
        "   shll2  r7\n"
        "   shll2  r7\n"
        "   and    %[im],r7\n"
        "   add    %[vb],r7\n"
        "   mov.w  @r7+,r0\n"
        "   and    %[eb],r3\n"
        "   mov.w  @r7+,r1\n"
        "   lds    r0,fpul\n"
        "   mov.w  @r7+,r0\n"
        "   float  fpul,fr0\n"
        "   lds    r0,fpul\n"
        "   float  fpul,fr2\n"
        "   lds    r1,fpul\n"
        "   float  fpul,fr1\n"
        "   add    #2,r7\n"
        "   fldi1  fr3\n"
        "   mov.w  @r7+,r0\n"
        "   ftrv   xmtrx,fv0\n"
        "   mov.w  @r7+,r1\n"
        "   lds    r0,fpul\n"
        "   add    %[cv],r3\n"
        "   mov.l  @r7,r6\n"
        "   float  fpul,fr4\n"
        "   lds    r1,fpul\n"
        "   float  fpul,fr5\n"
        "   mov.l  r6,@(24,%[o])\n"
        "   mov.l  r3,@%[o]\n"
        ".align 2\n"
        "1: mov.w  @%[ix]+,r7\n"
        "   fmul   fr3,fr3\n"
        "   fmul   fr9,fr5\n"
        "   add    #24,%[o]\n"
        "   mov    r7,r3\n"
        "   shll2  r7\n"
        "   shll2  r7\n"
        "   fsrra  fr3\n"
        "   and    %[im],r7\n"
        "   fmul   fr8,fr4\n"
        "   add    %[vb],r7\n"
        "   fmov.s fr5,@-%[o]\n"
        "   mov.w  @r7+,r0\n"
        "   and    %[eb],r3\n"
        "   fmul   fr3,fr1\n"
        "   fmov.s fr4,@-%[o]\n"
        "   mov.w  @r7+,r1\n"
        "   fmul   fr3,fr0\n"
        "   lds    r0,fpul\n"
        "   add    #-12,%[o]\n"
        "   mov.w  @r7+,r0\n"
        "   fmul   fr10,fr3\n"
        "   fmov.s fr0,@%[o]\n"
        "   float  fpul,fr0\n"
        "   lds    r0,fpul\n"
        "   add    #4,%[o]\n"
        "   float  fpul,fr2\n"
        "   fmov.s fr1,@%[o]\n"
        "   lds    r1,fpul\n"
        "   add    #4,%[o]\n"
        "   float  fpul,fr1\n"
        "   fmov.s fr3,@%[o]\n"
        "   add    #2,r7\n"
        "   fldi1  fr3\n"
        "   mov.w  @r7+,r0\n"
        "   add    #-12,%[o]\n"
        "   ftrv   xmtrx,fv0\n"
        "   pref   @%[o]\n"
        "   mov.w  @r7+,r1\n"
        "   xor    %[k],%[o]\n"
        "   lds    r0,fpul\n"
        "   add    %[cv],r3\n"
        "   mov.l  @r7,r6\n"
        "   dt     %[n]\n"
        "   float  fpul,fr4\n"
        "   lds    r1,fpul\n"
        "   float  fpul,fr5\n"
        "   mov.l  r6,@(24,%[o])\n"
        "   bf/s   1b\n"
        "   mov.l  r3,@%[o]\n"
        "   fmul   fr3,fr3\n"
        "   fmul   fr9,fr5\n"
        "   add    #24,%[o]\n"
        "   fsrra  fr3\n"
        "   fmul   fr8,fr4\n"
        "   fmov.s fr5,@-%[o]\n"
        "   fmul   fr3,fr1\n"
        "   fmov.s fr4,@-%[o]\n"
        "   fmul   fr3,fr0\n"
        "   add    #-12,%[o]\n"
        "   fmul   fr10,fr3\n"
        "   fmov.s fr0,@%[o]\n"
        "   add    #4,%[o]\n"
        "   fmov.s fr1,@%[o]\n"
        "   add    #4,%[o]\n"
        "   fmov.s fr3,@%[o]\n"
        "   add    #-12,%[o]\n"
        "   pref   @%[o]\n"
        "   xor    %[k],%[o]\n"
        : [ix] "+r"(ix), [n] "+r"(n), [o] "+r"(o)
        : [vb] "r"(vb), [k] "r"(32), [im] "r"(CTPK_INDEX_MASK << 4), [eb] "r"(PVR_CMD_VERTEX_EOL - PVR_CMD_VERTEX), [cv] "r"(PVR_CMD_VERTEX), "f"(f_us), "f"(f_vs), "f"(f_zk)
        : "r0", "r1", "r3", "r6", "r7", "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fpul", "t", "memory");
#else
    cd_stat.sent += n;
    for(; n; n--, ix++) {
        const ctpk_vertex_t *p = &vb[*ix & CTPK_INDEX_MASK];
        uint32_t c;
        float x = p->x, y = p->y, z = p->z, w = 1.0f;
        memcpy(&c, &p->alpha, 4);
        mat_trans_nodiv(x, y, z, w);
        float q = frsqrt(w * w);
        pvr_vertex_t *o = (pvr_vertex_t *)pvr_dr_target(cd_dr);
        o->flags = (*ix & CTPK_STRIP_END) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX; o->x = x * q; o->y = y * q; o->z = q * zk; o->u = p->u * us; o->v = p->v * vs; o->argb = c; o->oargb = 0;
        pvr_dr_commit(o);
    }
#endif
}

/* ---------------------------------------------------------------- near-plane path */
typedef struct { float X, Y, w, u, v; uint32_t c; } cv_t;

static uint32_t mixc(uint32_t a, uint32_t b, float t) {
    uint32_t r = 0;
    if(lit) { float x, y; memcpy(&x, &a, 4); memcpy(&y, &b, 4); x += (y - x) * t; memcpy(&r, &x, 4); return r; }
    int k = (int)(t * 256.0f);
    for(int s = 0; s < 32; s += 8) { int p = a >> s & 255, q = b >> s & 255; r |= (uint32_t)((p + ((q - p) * k >> 8)) & 255) << s; }
    return r;
}

static inline void put_cv(uint32_t cmd, const cv_t *p, float zk) { float q = frsqrt(p->w * p->w); 
    if(sum) put(cmd, p->X * q, p->Y * q, q * zk, p->u, p->v, sum > 1 ? p->c ^ 0xFFFFFF : p->c | 0xFFFFFF, p->c & 0xFFFFFF);
    else put(cmd, p->X * q, p->Y * q, q * zk, p->u, p->v, p->c, 0);
}

static void clip_tri(const cv_t *const in[3], float zk) {
    cv_t o[4];
    int n = 0;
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
    static const uint8_t ord[2][4] = { { 0, 1, 2, 0 }, { 0, 1, 3, 2 } };       /* polygon -> strip */
    for(int i = 0; i < n; i++) put_cv(i == n - 1 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, &o[ord[n == 4][i]], zk);
}

static void piece(const cv_t *t, int n, int near, float zk, int cap) {
    if(near == n) return;
    if(cd_stat.sent + 4 * n > cap) { cd_stat.dropped++; return; }
    if(!near) { for(int i = 0; i < n; i++) put_cv(i == n - 1 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, &t[i], zk); return; }
    for(int i = 2; i < n; i++) {
        const cv_t *a[3] = { &t[i - 2 + (i & 1)], &t[i - 1 - (i & 1)], &t[i] };
        clip_tri(a, zk);
    }
}

static void slow(const ctpk2_vertex_t *p, int n, float us, float vs, float zk, int cap) {
    static cv_t t[MAX_STRIP];
    int k = 0, near = 0;
    cd_stat.slow += n;
    for(; n; n--, p++) {
        float x = p->x, y = p->y, z = p->z, w = 1.0f;
        mat_trans_nodiv(x, y, z, w);
        t[k].X = x; t[k].Y = y; t[k].w = w; t[k].u = p->u * us; t[k].v = p->v * vs; t[k].c = odd == 1 ? li_mul(p->argb) : p->argb;
        near += !(w > NEAR_W); k++;
        if(p->cmd & 0x1000) { piece(t, k, near, zk, cap); k = near = 0; }
        else if(k == MAX_STRIP) {                       /* an even number of vertices keeps the winding */
            piece(t, k, near, zk, cap);
            t[0] = t[k - 2]; t[1] = t[k - 1]; k = 2; near = !(t[0].w > NEAR_W) + !(t[1].w > NEAR_W);
        }
    }
}

/* ---------------------------------------------------------------- culling */
enum { OUT = 0, CUT = 1, NEAR = 2, INSIDE = 4 };        /* CUT: crosses a side plane; NEAR: may cross the near plane */

/* c, radius: sphere in chunk units; the matrix must be loaded. The draw distance is applied to whole meshes, so that buildings do not appear in pieces. */
static inline int classify(const int16_t *c, uint16_t radius, float s, float small, float far) {
    float x = c[0], y = c[1], z = c[2], w = 1.0f;
    mat_trans_nodiv(x, y, z, w);
    float r = (int)radius * s, mx = r * MARGIN_X, my = r * MARGIN_Y, xr = 640.0f * w - x, yr = 480.0f * w - y;
    if(x < -mx || xr < -mx || y < -my || yr < -my || w < NEAR_W - r || w - r > far || r * FOCAL < small * w) return OUT;
    if(!(w - r > NEAR_W)) return NEAR;
    return x > mx && xr > mx && y > my && yr > my ? INSIDE : CUT;
}

static void draw_chunk(const ctpk2_chunk_t *c, int list, const float e[3], float s, int cap) {
    const ctpk2_mesh_t *m = (const ctpk2_mesh_t *)(c + 1), *end;
    const ctpk2_cluster_t *cl0 = (const ctpk2_cluster_t *)((const uint8_t *)c + c->cluster_offset);
    const ctpk2_vertex_t *vb = (const ctpk2_vertex_t *)((const uint8_t *)c + c->vertex_offset);
    const float small = cd_min_px, ex = e[0], ey = e[1], ez = e[2];
    const ctpk2_vertex_t *run = NULL;                   /* neighbouring clusters are sent as one piece */
    int back = cd_cull == 3, ntest = 0, ndrawn = 0, nmesh = 0, nin = 0, ntri = 0, nrun = 0, sent = cd_stat.sent;      /* counted here: cd_stat could share a cache line's place with the vertices */
    m += list == 0 ? 0 : list == 1 ? c->op_count : c->op_count + c->pt_count;
    end = m + (list == 0 ? c->op_count : list == 1 ? c->pt_count : c->tr_count);
    nmesh = end - m;
    for(; m < end; m++) {
        PREF(m + 2);
        int f = classify(m->center, m->radius, s, small, (m->tsp >> 26) == DETAIL && far_dist > cd_detail_far ? (cd_detail_far < 0 ? -1e6f : cd_detail_far) : far_dist), sent0 = 0, first = 1;
        if(f == OUT || ((m->flags & CTPK2_ZONES) && !(m->reserved & zone_bit))) continue;       /* zones: others hide it from here */
        const ctpk2_cluster_t *k = cl0 + m->first_cluster, *kend = k + m->cluster_count;
        const ctpk2_vertex_t *v = vb + m->first_vertex, *next;
        float us = pow2f(m->u_exp), vs = pow2f(m->v_exp), zk = 1.0f + (int)m->z_bias * 0.0004f;
        PREF(k);
        nin++; ntest += kend - k;
        for(; k < kend; k++, v = next) {
            int n = k->vertex_count, g = f;
            next = v + n;
            PREF(k + 2);
            if(back && k->spread != 255) {
                float dx = ex - k->center[0], dy = ey - k->center[1], dz = ez - k->center[2];
                float d = dot4(dx, dy, dz, 127.0f, k->n[0], k->n[1], k->n[2], k->offset);
                if(d < 0.0f) {                          /* faces away from the centre: look closer.  d + spread * |v| < 0, squared */
                    float t = k->spread * (127.0f / 255.0f);
                    if(d * d > t * t * dot4(dx, dy, dz, 0.0f, dx, dy, dz, 0.0f)) continue;
                }
            }
            if(f != INSIDE && !(g = classify(k->center, k->radius, s, small, 1e9f))) continue;
            if(sent + n + 8 > cap) { cd_stat.dropped++; continue; }
            ndrawn++;
            if(g != NEAR && run && run + nrun == v) { nrun += n; sent += n; continue; }
            PREF(v); PREF(v + 2);
            if(run) { fast(run, nrun, us, vs, zk); run = NULL; }
            if(first) { cd_stat.sent = sent; header(list, m); sent0 = sent = cd_stat.sent; first = 0; }
            if(g == NEAR || odd) { cd_stat.sent = sent; slow(v, n, us, vs, zk, cap); sent = cd_stat.sent; }
            else { run = v; nrun = n; sent += n; }
        }
        if(run) { fast(run, nrun, us, vs, zk); run = NULL; }
        if(!first) ntri += (int)(((uint32_t)(sent - sent0) * (lit ? 0xa000u : m->tri_ratio)) >> 16);
    }
    cd_stat.sent = sent; cd_stat.tris += ntri; cd_stat.meshes += nmesh; cd_stat.meshes_in += nin; cd_stat.clusters += ntest; cd_stat.drawn += ndrawn;
}

void cd_draw_chunk(const void *chunk, int list, const float rot[3][3], const float pos[3], float scale, int cap) {
    float o[3] = { eye[0] - pos[0], eye[1] - pos[1], eye[2] - pos[2] }, k = 1.0f / scale, e[3] = { dot3(o, rot[0]) * k, dot3(o, rot[1]) * k, dot3(o, rot[2]) * k };
    load_matrix(rot, pos, scale);
    last_hdr[0] = 0;
    draw_chunk(chunk, list, e, scale, cap);
    last_hdr[0] = 0;
}

void cd_draw_city(int list, int cap) {
    last_hdr[0] = 0;
    for(int i = 0; i < nvis; i++) {
        const ctpk2_chunk_t *c = vis[i].c;
        const ctpk_dir_t *d = vis[i].d;
        if(i + 1 < nvis) PREF(vis[i + 1].c);
        if(!(list == 0 ? c->op_count : list == 1 ? c->pt_count : c->tr_count)) continue;
        float k = 1.0f / d->scale, e[3] = { (eye[0] - d->origin[0]) * k, (eye[1] - d->origin[1]) * k, (eye[2] - d->origin[2]) * k };
        load_matrix(NULL, d->origin, d->scale);
        draw_chunk(c, list, e, d->scale, cap);
    }
    last_hdr[0] = 0;
}
