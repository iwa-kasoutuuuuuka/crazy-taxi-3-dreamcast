/* cores.c - see cores.h.
 * A leaf card is in the pack three times: whole (cut-out), its middle (opaque; there the texture has hardly a clear texel) and the ring round the middle (cut-out).  The graphics chip goes over all the triangles of a
 * cut-out list again for every layer of leaves in a tile, and looks at nothing that lies behind an opaque face.  So near by middle + ring are drawn in place of the whole card, far away the card alone.
 * Very near the whole card again: there its clear texels are large enough to be missed.
 * And what lies wholly behind one of the large middles is not sent at all: that is certain for every eye, there is no table for it. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "pvs.h"
#include "cores.h"
#define CORE_FAR  1500.0f              /* farther away the ring saves next to nothing.  750 -> 1500: the bend of the course (2-I 4) 0.8 ms less for the chip, 1.1 ms more for the processor; 4000: neither better */
#define CORE_HOLES 150.0f               /* so near a clear texel in a middle would be seen as a closed hole (more than 7 pixels): the whole card is drawn */
#define CORE_NEAR 4.0f                  /* NEAR_W of citydraw.c: nearer parts of a face are not drawn and hide nothing */
#define CORE_MOST 6                    /* so many middles hide others */
#ifndef CORE_MIN
#define CORE_MIN  0.04f                 /* solid angle of the smallest of them; the picture has about 1.  -DCORE_MIN=1e9f: nothing is hidden, the picture must be the same */
#endif
#define CORE_CHUNKS 16
#define CORE_SEEN 700                   /* cards in the picture that are looked at for hiding; more of them are simply drawn */
#ifndef CORE_CLIP
#define CORE_CLIP 1                     /* large cut-outs are drawn only in the tiles where they can be seen (user tile clip, cores_clipped()).  -DCORE_CLIP=0: as before; the picture must be the same */
#endif
#ifndef CLIP_CARD
#define CLIP_CARD 50.0f                 /* pixels: radius of a cut-out that is worth it */
#endif
#ifndef CLIP_FACE
#define CLIP_FACE 5000.0f               /* smallest solid face of the ground that hides cut-outs */
#endif
#ifndef CLIP_MIN
#define CLIP_MIN  0.008f                /* and its solid angle */
#endif
#ifndef CLIP_MOST
#define CLIP_MOST 64                    /* faces and middles looked at in a picture */
#endif
#define CLIP_CARDS 256
#define CLIP_STRIPS 600
int cores_clip = CORE_CLIP;
typedef struct { float at[3], r; uint16_t core, full, ring, nv; uint8_t shown, state, pad[6]; } leaf_t;          /* ring 0: has no middle (the middle itself may be mesh 0); state 0 hidden, 1 whole, 2 middle and ring, 3 and 4: the same, but the whole card or the ring is drawn by cores_clipped(), if anything of it can be seen */
typedef struct { float n[3], d, mid[3], area, v[4][3]; uint16_t mesh, nv; } face_t;     /* solid face of the ground, in the world: triangle, or four corners in one plane */
static struct { void *data; leaf_t *l; int n, ring; uint32_t pattern; face_t *f; int nf; } cores[CORE_CHUNKS];
typedef struct { const ctpk2_mesh_t *m; const ctpk2_chunk_t *c; const ctpk_dir_t *d; int8_t box[2][4]; uint8_t n, nv; uint16_t at; } clip_t;     /* strip of nv vertices, the at-th vertex of the mesh is its first */
static clip_t clip[CLIP_STRIPS]; static int nclip;
static struct { float p[7][3]; int n; } wall[CLIP_MOST]; static int nwall;       /* solid faces before the camera: x to the right, y up, z ahead */
typedef struct { float n[3], d, side[7][3], much; int sides; } shade_t;
static shade_t shade[CORE_MOST];
static int nshade;

void cores_reset(void) { for(int i = 0; i < CORE_CHUNKS; i++) { free(cores[i].l); free(cores[i].f); } nclip = 0; memset(cores, 0, sizeof(cores)); }

static inline float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline void cross3(float o[3], const float a[3], const float b[3]) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static int unit3(float a[3]) { float l = dot3(a, a); if(l < 1e-6f) return 0; l = 1.0f / sqrtf(l); a[0] *= l; a[1] *= l; a[2] *= l; return 1; }

static void core_list(int i, ctpk2_chunk_t *c, const ctpk_dir_t *d) {
    const ctpk2_mesh_t *m = (const ctpk2_mesh_t *)(c + 1);
    const ctpk2_cluster_t *k = (const ctpk2_cluster_t *)((const uint8_t *)c + c->cluster_offset);
    int first = 0, n = 0, all, q = 0;
    cores[i].pattern = 0;
    if(cores[i].l) { cores[i].data = c; return; }       /* the same chunk read again */
    while(first < c->op_count && !(m[first].flags & CTPK2_CORE)) first++;
    n = c->op_count - first; cores[i].n = 0;
    all = c->pt_count - n;                              /* the cut-out meshes without the rings: also those that have no middle can be hidden */
    if(n > 0 && !(cores[i].l = malloc(all * sizeof(leaf_t)))) {     /* whole cards only, also where the table lets everything be drawn; tried again with the next picture */
        ctpk2_mesh_t *w = (ctpk2_mesh_t *)(c + 1);
        for(int j = 0; j < n; j++) { w[first + j].flags |= CTPK2_ZONES; w[c->op_count + all + j].flags |= CTPK2_ZONES; }
        return;
    }
    cores[i].data = c;
    if(n <= 0) return;                                  /* no leaves in here */
    cores[i].n = all; cores[i].ring = c->op_count + all;
    for(int j = 0; j < all; j++) {
        leaf_t *l = &cores[i].l[j]; const ctpk2_mesh_t *f = &m[c->op_count + j];
        l->full = c->op_count + j; l->core = l->ring = 0; if(q < n && m[first + q].reserved == l->full) { l->core = first + q; l->ring = cores[i].ring + q++; } l->nv = 0; l->r = f->radius * d->scale;
        for(int a = 0; a < 3; a++) l->at[a] = d->origin[a] + f->center[a] * d->scale;
        for(int g = 0; g < f->cluster_count; g++) l->nv += k[f->first_cluster + g].vertex_count;
    }
}

/* how near is what the picture shows of a face with n corners (x to the right, y up, z ahead)?  1e9: nothing of it is in the picture */
static float core_depth(float p[6][3], int n, float wide, float high) {
    float buf[2][12][3], (*a)[3] = p, near = 1e9f; int at = 0;
    for(int side = 0; side < 5 && n; side++) {          /* cut off at the near plane and the four sides */
        float (*o)[3] = buf[at]; int k = 0; at ^= 1;
#define CORE_SIDE(q) (side == 0 ? q[2] - CORE_NEAR : side < 3 ? q[2] * wide + (side == 1 ? q[0] : -q[0]) : q[2] * high + (side == 3 ? q[1] : -q[1]))
        float u = CORE_SIDE(a[n - 1]);
        for(int j = 0, i = n - 1; j < n; i = j++) {
            float v = CORE_SIDE(a[j]);
            if((u < 0) != (v < 0)) { float t = u / (u - v); for(int q = 0; q < 3; q++) o[k][q] = a[i][q] + (a[j][q] - a[i][q]) * t; k++; }
            if(v >= 0) { o[k][0] = a[j][0]; o[k][1] = a[j][1]; o[k++][2] = a[j][2]; }
            u = v;
        }
        a = o; n = k;
    }
    for(int j = 0; j < n; j++) if(a[j][2] < near) near = a[j][2];
    return near;
}

/* the middles of one mesh among those that hide the most; returns 0 when one of them is so near that the clear texels in it would be seen: then the card is drawn whole */
static int core_shade(const ctpk2_chunk_t *c, const ctpk_dir_t *d, const ctpk2_mesh_t *m, const float eye[3], const float fwd[3], const float rgt[3], const float upv[3], float wide, float high) {
    const ctpk2_cluster_t *k = (const ctpk2_cluster_t *)((const uint8_t *)c + c->cluster_offset) + m->first_cluster;
    const ctpk2_vertex_t *v = (const ctpk2_vertex_t *)((const uint8_t *)c + c->vertex_offset) + m->first_vertex, *end = v;
    const int was = nshade, had = nwall, many = was && (m->cluster_count > 1 || k->vertex_count > 6); shade_t old[CORE_MOST]; if(many) memcpy(old, shade, was * sizeof(shade_t));
    for(int q = 0; q < m->cluster_count; q++) end += k[q].vertex_count;
    while(v < end) {
        static const uint8_t RIM6[6] = { 0, 1, 3, 5, 4, 2 }, RIM4[4] = { 0, 1, 3, 2 };
        int n = 1; while(v[n - 1].cmd != 0xF000) n++;
        const ctpk2_vertex_t *s = v; v += n;
        if(n != 6 && n != 4) continue;
        const uint8_t *rim = n == 6 ? RIM6 : RIM4; float h[6][3], g[6][3], mid[3] = { 0, 0, 0 }, area = 0, a[3], b[3], e[3], x[3]; int out[5] = { 0, 0, 0, 0, 0 };
        for(int j = 0; j < n; j++) {
            const ctpk2_vertex_t *p = &s[rim[j]];
            h[j][0] = d->origin[0] - eye[0] + p->x * d->scale; h[j][1] = d->origin[1] - eye[1] + p->y * d->scale; h[j][2] = d->origin[2] - eye[2] + p->z * d->scale;
            float z = dot3(h[j], fwd), r = dot3(h[j], rgt), u = dot3(h[j], upv);
            g[j][0] = r; g[j][1] = u; g[j][2] = z;
            out[0] += z < CORE_NEAR; out[1] += r > z * wide; out[2] += -r > z * wide; out[3] += u > z * high; out[4] += -u > z * high;
            for(int q = 0; q < 3; q++) mid[q] += h[j][q] / n;
        }
        if(out[0] == n || out[1] == n || out[2] == n || out[3] == n || out[4] == n) continue;
        if(core_depth(g, n, wide, high) < CORE_HOLES) { if(many) memcpy(shade, old, was * sizeof(shade_t)); nshade = was; nwall = had; return 0; }
        shade_t t;
        for(int q = 0; q < 3; q++) { a[q] = h[1][q] - h[0][q]; b[q] = h[n - 1][q] - h[0][q]; }
        cross3(t.n, a, b);
        if(!unit3(t.n)) continue;
        for(int j = 1; j < n - 1; j++) { for(int q = 0; q < 3; q++) { a[q] = h[j][q] - h[0][q]; b[q] = h[j + 1][q] - h[0][q]; } cross3(x, a, b); area += fabsf(dot3(x, t.n)) * 0.5f; }
        t.d = dot3(h[0], t.n);
        if(t.d < 0) { t.d = -t.d; for(int q = 0; q < 3; q++) t.n[q] = -t.n[q]; }
        if(t.d < 1.0f) continue;                        /* seen edge on */
        float dd = dot3(mid, mid) + 1.0f; t.much = area * t.d / (dd * sqrtf(dd));
        if(cores_clip && t.much > CLIP_MIN && nwall < CLIP_MOST) { memcpy(wall[nwall].p, g, n * 12); wall[nwall++].n = n; }
        if(t.much < CORE_MIN) continue;
        int at = nshade;
        while(at > 0 && shade[at - 1].much < t.much) at--;
        if(at >= CORE_MOST) continue;
        t.sides = 0;
        for(int j = 0; j < n; j++) {                    /* the planes through the eye and an edge, inwards */
            cross3(e, h[j], h[(j + 1) % n]);
            if(!unit3(e)) continue;
            float sg = dot3(e, mid) < 0 ? -1.0f : 1.0f; for(int q = 0; q < 3; q++) t.side[t.sides][q] = e[q] * sg;
            t.sides++;
        }
        if(out[0]) { for(int q = 0; q < 3; q++) e[q] = t.d * fwd[q] - CORE_NEAR * t.n[q]; if(!unit3(e)) continue; memcpy(t.side[t.sides++], e, 12); }     /* directions in which the face is farther than the near plane */
        if(nshade < CORE_MOST) nshade++;
        for(int j = nshade - 1; j > at; j--) shade[j] = shade[j - 1];
        shade[at] = t;
    }
    return 1;
}

/* ---- the tiles where a large cut-out can be seen.  hide[][] holds for every 16 x 16 pixels the 1/distance behind which nothing can be seen, because a solid face covers all of it */
#define CELL 16
#define CELL_W 40
#define CELL_H 30
#ifndef CT3_HOST
static
#endif
float hide[CELL_H][CELL_W];
static struct { float much; const face_t *f; } best[CLIP_MOST];

/* all solid faces of a chunk that are no middles: once */
static void clip_faces(int i, const ctpk2_chunk_t *c, const ctpk_dir_t *d) {
    const ctpk2_mesh_t *m = (const ctpk2_mesh_t *)(c + 1); const ctpk2_cluster_t *k = (const ctpk2_cluster_t *)((const uint8_t *)c + c->cluster_offset);
    if(cores[i].f) return;
    cores[i].nf = 0;
    for(int pass = 0; pass < 2; pass++) {                /* count, then write */
        int n = 0;
        for(int j = 0; j < c->op_count && !(m[j].flags & CTPK2_CORE); j++) {
            const ctpk2_vertex_t *v = (const ctpk2_vertex_t *)((const uint8_t *)c + c->vertex_offset) + m[j].first_vertex, *end = v;
            if(m[j].flags & CTPK2_TWO_SIDED) continue;
            for(int g = 0; g < m[j].cluster_count; g++) end += k[m[j].first_cluster + g].vertex_count;
            for(; v < end; v++) {
                const ctpk2_vertex_t *s = v; int t = 0;
                while(v->cmd != 0xF000) v++;
                for(; s + t + 2 <= v; t++) {
                    const uint8_t o[4] = { t & 1, !(t & 1), 2, 3 }; float a[3], b[3], len; face_t f;
                    for(int e = 0; e < 4 && s + t + o[e] <= v; e++) { const ctpk2_vertex_t *p = &s[t + o[e]]; f.v[e][0] = d->origin[0] + p->x * d->scale; f.v[e][1] = d->origin[1] + p->y * d->scale; f.v[e][2] = d->origin[2] + p->z * d->scale; }
                    for(int e = 0; e < 3; e++) { a[e] = f.v[1][e] - f.v[0][e]; b[e] = f.v[2][e] - f.v[0][e]; }
                    cross3(f.n, a, b); len = sqrtf(dot3(f.n, f.n));
                    if(len < 1.0f) continue;
                    for(int e = 0; e < 3; e++) f.n[e] /= len;
                    f.area = len * 0.5f; f.d = dot3(f.n, f.v[0]); f.nv = 3; f.mesh = j;
                    if(s + t + 3 <= v && fabsf(dot3(f.n, f.v[3]) - f.d) < 0.02f) {      /* the next triangle lies in the same plane: one face with four corners, if they bulge outwards */
                        float q[4][3]; int ok = 1; const uint8_t rim[2][4] = { { 0, 1, 3, 2 }, { 1, 0, 3, 2 } }; const uint8_t *r = rim[t & 1];
                        /* corners in the order of the strip: 0 1 3 2 */
                        for(int e = 0; e < 4; e++) memcpy(q[e], f.v[r[e]], 12);
                        float sg = 0;
                        for(int e = 0; e < 4 && ok; e++) { for(int x = 0; x < 3; x++) { a[x] = q[(e + 1) & 3][x] - q[e][x]; b[x] = q[(e + 2) & 3][x] - q[(e + 1) & 3][x]; } float x[3]; cross3(x, a, b); float y = dot3(x, f.n); if(fabsf(y) < 1.0f || (sg && (y > 0) != (sg > 0))) ok = 0; sg = y; }
                        if(ok) { for(int x = 0; x < 3; x++) { a[x] = q[2][x] - q[0][x]; b[x] = q[3][x] - q[1][x]; } float x[3]; cross3(x, a, b); f.area = 0.5f * fabsf(dot3(x, f.n)); f.nv = 4; memcpy(f.v, q, sizeof(q)); t++; }
                    }
                    if(f.area < CLIP_FACE) continue;
                    for(int x = 0; x < 3; x++) { f.mid[x] = 0; for(int e = 0; e < f.nv; e++) f.mid[x] += f.v[e][x] / f.nv; }
                    if(pass) cores[i].f[n] = f;
                    n++;
                }
            }
        }
        if(!pass && (!n || !(cores[i].f = malloc(n * sizeof(face_t))))) return;
        cores[i].nf = n;
    }
}

static int mesh_verts(const ctpk2_chunk_t *c, const ctpk2_mesh_t *m) { const ctpk2_cluster_t *k = (const ctpk2_cluster_t *)((const uint8_t *)c + c->cluster_offset) + m->first_cluster; int n = 0; for(int g = 0; g < m->cluster_count; g++) n += k[g].vertex_count; return n; }
/* p without what lies nearer than the near plane; a face that bulges outwards gets one corner more at most, any other half as many again */
static int clip_near(float (*p)[3], int n) {
    float q[24][3]; int k = 0, any = 0;
    for(int j = 0; j < n; j++) any |= p[j][2] < CORE_NEAR;
    if(!any) return n;
    for(int j = 0, i = n - 1; j < n; i = j++) {
        const float u = p[i][2] - CORE_NEAR, v = p[j][2] - CORE_NEAR;
        if((u < 0) != (v < 0)) { const float t = u / (u - v); q[k][0] = p[i][0] + (p[j][0] - p[i][0]) * t; q[k][1] = p[i][1] + (p[j][1] - p[i][1]) * t; q[k++][2] = CORE_NEAR; }
        if(v >= 0) memcpy(q[k++], p[j], 12);
    }
    memcpy(p, q, k * 12); return k;
}
static inline void clip_look(float o[3], const float w[3], const float fwd[3], const float rgt[3], const float upv[3]) { o[0] = dot3(w, rgt); o[1] = dot3(w, upv); o[2] = dot3(w, fwd); }

/* corners on the screen -> x, y, 1/z, and how 1/z changes along x and y.  0 = seen edge on */
static int clip_plane(float (*s)[3], int n, float g[3]) {
    float most = 0; int at = 0;
    for(int j = 1; j + 1 < n; j++) { float a = fabsf((s[j][0] - s[0][0]) * (s[j + 1][1] - s[0][1]) - (s[j][1] - s[0][1]) * (s[j + 1][0] - s[0][0])); if(a > most) { most = a; at = j; } }
    if(most < 16.0f) return 0;
    const float *a = s[0], *b = s[at], *c = s[at + 1], x1 = b[0] - a[0], y1 = b[1] - a[1], x2 = c[0] - a[0], y2 = c[1] - a[1], q1 = b[2] - a[2], q2 = c[2] - a[2], k = 1.0f / (x1 * y2 - x2 * y1);
    g[0] = (q1 * y2 - q2 * y1) * k; g[1] = (q2 * x1 - q1 * x2) * k; g[2] = a[2] - g[0] * a[0] - g[1] * a[1];
    return 1;
}
static inline void clip_screen(float (*s)[3], float (*p)[3], int n) { for(int j = 0; j < n; j++) { const float q = 1.0f / p[j][2]; s[j][0] = 320.0f + p[j][0] * q * cd_focal; s[j][1] = 240.0f - p[j][1] * q * cd_focal; s[j][2] = q; } }

/* a solid face with corners that bulge outwards: the squares that it covers wholly */
static void clip_wall(float (*p)[3], int n) {
    float s[8][3], g[3], e[8][3], top = 1e9f, low = -1e9f, turn = 0;
    if((n = clip_near(p, n)) < 3) return;
    clip_screen(s, p, n);
    if(!clip_plane(s, n, g)) return;
    for(int j = 0; j < n; j++) { const float *a = s[j], *b = s[j + 1 < n ? j + 1 : 0]; turn += a[0] * b[1] - a[1] * b[0]; if(a[1] < top) top = a[1]; if(a[1] > low) low = a[1]; }
    for(int j = 0; j < n; j++) {                        /* e.x * x + e.y * y + e.z >= 0 inside, already for the corner of a square that lies farthest outside */
        const float *a = s[j], *b = s[j + 1 < n ? j + 1 : 0], k = turn > 0 ? 1.0f : -1.0f, ex = (a[1] - b[1]) * k, ey = (b[0] - a[0]) * k;
        e[j][0] = ex; e[j][1] = ey; e[j][2] = -(ex * a[0] + ey * a[1]) + (ex < 0 ? ex * CELL : 0) + (ey < 0 ? ey * CELL : 0) - 0.05f * (fabsf(ex) + fabsf(ey));
    }
    const int y0 = top <= 0 ? 0 : (int)(top / CELL), y1 = low >= 480.0f ? CELL_H : (int)(low / CELL);
    const float far = (g[0] < 0 ? g[0] * CELL : 0) + (g[1] < 0 ? g[1] * CELL : 0) + g[2];
    for(int y = y0; y < y1; y++) {
        float lo = 0, hi = 640.0f - CELL; const float py = y * CELL;
        for(int j = 0; j < n; j++) { const float c = e[j][1] * py + e[j][2]; if(e[j][0] > 1e-4f) { const float x = -c / e[j][0]; if(x > lo) lo = x; } else if(e[j][0] < -1e-4f) { const float x = -c / e[j][0]; if(x < hi) hi = x; } else if(c < 0) hi = -1.0f; }
        if(lo > hi) continue;
        const int x0 = (int)(lo * (1.0f / CELL) + 0.9999f), x1 = (int)(hi * (1.0f / CELL)); float q = far + g[0] * (x0 * CELL) + g[1] * py; const float dq = g[0] * CELL;
        for(int x = x0; x <= x1; x++, q += dq) if(q > hide[y][x]) hide[y][x] = q;
    }
}

/* p: a polygon in one plane, its corners in order round it (it may have dents). left[], right[]: the tiles of every row where it can be seen, widened */
static void clip_rows(float (*p)[3], int n, float zk, int8_t *left, int8_t *right) {
    float s[24][3], g[3], lo[CELL_H], hi[CELL_H], top = 1e9f, low = -1e9f, near = 0;
    if((n = clip_near(p, n)) < 3) return;
    clip_screen(s, p, n);
    int flat = clip_plane(s, n, g);
    for(int j = 0; j < n; j++) { if(s[j][1] < top) top = s[j][1]; if(s[j][1] > low) low = s[j][1]; if(s[j][2] > near) near = s[j][2]; }
    for(int j = 0; j < n && flat; j++) flat = s[j][2] < (g[0] * s[j][0] + g[1] * s[j][1] + g[2]) * 1.0003f;
    if(low < 0 || top > 480.0f) return;
    const int y0 = top <= 1.0f ? 0 : (int)((top - 1.0f) * (1.0f / CELL)), y1 = low >= 478.0f ? CELL_H - 1 : (int)((low + 1.0f) * (1.0f / CELL));
    for(int y = y0; y <= y1; y++) { lo[y] = 1e9f; hi[y] = -1e9f; }
    for(int j = 0; j < n; j++) {                        /* every edge: how far left and right in the rows that it crosses, with a pixel to spare */
        const float *a = s[j], *b = s[j + 1 < n ? j + 1 : 0]; if(a[1] > b[1]) { const float *t = a; a = b; b = t; }
        const float dy = b[1] - a[1], dx = dy > 0.01f ? (b[0] - a[0]) / dy : 0;
        int r = a[1] <= 1.0f ? 0 : (int)((a[1] - 1.0f) * (1.0f / CELL)); const int e = b[1] >= 478.0f ? CELL_H - 1 : (int)((b[1] + 1.0f) * (1.0f / CELL));
        if(b[1] < -1.0f || r > y1) continue;
        for(; r <= e; r++) {
            float t0 = r * CELL - 1.0f, t1 = t0 + CELL + 2.0f, x0, x1;
            x0 = t0 <= a[1] || dy <= 0.01f ? a[0] : a[0] + dx * (t0 - a[1]); x1 = t1 >= b[1] || dy <= 0.01f ? b[0] : a[0] + dx * (t1 - a[1]);
            if(x0 > x1) { const float t = x0; x0 = x1; x1 = t; }
            if(x0 < lo[r]) lo[r] = x0;
            if(x1 > hi[r]) hi[r] = x1;
        }
    }
    near *= zk;
    if(!flat) { g[0] = g[1] = 0; g[2] = near; } else { g[2] = (g[2] + (g[0] > 0 ? g[0] * CELL : 0) + (g[1] > 0 ? g[1] * CELL : 0)) * zk; g[0] *= CELL * zk; g[1] *= CELL * zk; }       /* the nearest corner of square 0, 0; the step from square to square */
    for(int y = y0; y <= y1; y++) {
        if(hi[y] < -1.0f || lo[y] > 641.0f || lo[y] > hi[y]) continue;
        int x0 = lo[y] <= 1.0f ? 0 : (int)((lo[y] - 1.0f) * (1.0f / CELL)), x1 = hi[y] >= 638.0f ? CELL_W - 1 : (int)((hi[y] + 1.0f) * (1.0f / CELL)); const int k = y >> 1;
        /* from both ends inwards, as long as something solid lies before it */
        const float *h = hide[y], q = g[2] + g[1] * y;
        while(x0 <= x1 && (h[x0] > near || h[x0] > q + g[0] * x0)) x0++;
        while(x0 <= x1 && (h[x1] > near || h[x1] > q + g[0] * x1)) x1--;
        if(x0 > x1) continue;
        if(x0 >> 1 < left[k]) left[k] = x0 >> 1;
        if(x1 >> 1 > right[k]) right[k] = x1 >> 1;
    }
}

/* the tiles where one strip of a cut-out can be seen: one box, or two when that saves enough.  Returns their number */
static int clip_boxes(const ctpk2_vertex_t *v, int n, float zk, const ctpk_dir_t *d, const float eye[3], const float fwd[3], const float rgt[3], const float upv[3], int8_t box[2][4]) {
    const float o[3] = { d->origin[0] - eye[0], d->origin[1] - eye[1], d->origin[2] - eye[2] };
    int8_t left[15], right[15];
    memset(left, 99, sizeof(left)); memset(right, -1, sizeof(right));
#define CLIP_AT(o_, q) { const float w_[3] = { o[0] + (q)->x * d->scale, o[1] + (q)->y * d->scale, o[2] + (q)->z * d->scale }; clip_look(o_, w_, fwd, rgt, upv); }
    float w[2][3], p[24][3], c[3] = { 0, 0, 0 }, r[3], t; int even = n <= 16, k = 0;
    if(even) {
        for(int j = 0; j < n; j++) CLIP_AT(p[j], &v[j < (n + 1) / 2 ? 2 * j : 2 * (n - 1 - j) + 1]);        /* round the strip: up on one side, down on the other */
        for(int j = 0, i = n - 1; j < n; i = j++) { c[0] += (p[i][1] - p[j][1]) * (p[i][2] + p[j][2]); c[1] += (p[i][2] - p[j][2]) * (p[i][0] + p[j][0]); c[2] += (p[i][0] - p[j][0]) * (p[i][1] + p[j][1]); }
        even = unit3(c);
        t = dot3(c, p[0]);
        for(int j = 1; j < n && even; j++) even = fabsf(dot3(c, p[j]) - t) < 0.2f;
    }
    if(even) clip_rows(p, n, zk, left, right);
    else for(int j = 0; j < n; j++) {                   /* a wall with folds: triangle by triangle */
        CLIP_AT(r, &v[j]);
        if(k >= 2) { memcpy(p[0], w[0], 12); memcpy(p[1], w[1], 12); memcpy(p[2], r, 12); clip_rows(p, 3, zk, left, right); memcpy(w[0], w[1], 12); memcpy(w[1], r, 12); } else memcpy(w[k++], r, 12);
    }
    int8_t up[15][2], a = 99, b = -1; int y0 = 0, y1 = 14, cut = -1;
    while(y0 < 15 && right[y0] < 0) y0++;
    if(y0 == 15) return 0;
    while(right[y1] < 0) y1--;
    for(int y = y0; y <= y1; y++) { if(left[y] < a) a = left[y]; if(right[y] > b) b = right[y]; up[y][0] = a; up[y][1] = b; }
    box[0][0] = a; box[0][1] = y0; box[0][2] = b; box[0][3] = y1;
    const int all = (b - a + 1) * (y1 - y0 + 1); int most = all / 4 > 6 ? all / 4 : 6, la = 99, lb = -1, ba = 0, bb = 0;       /* a second box sends the card twice */
    for(int y = y1; y > y0; y--) {                      /* cut above row y */
        if(left[y] < la) la = left[y];
        if(right[y] > lb) lb = right[y];
        const int save = all - (lb < 0 ? 0 : (lb - la + 1) * (y1 - y + 1)) - (up[y - 1][1] - up[y - 1][0] + 1) * (y - y0);
        if(save > most) { most = save; cut = y; ba = la; bb = lb; }
    }
    if(cut < 0) return 1;
    box[0][0] = up[cut - 1][0]; box[0][2] = up[cut - 1][1]; box[0][3] = cut - 1;
    box[1][0] = ba; box[1][1] = cut; box[1][2] = bb; box[1][3] = y1;
    return 2;
}

/* hide[][] for this picture: the largest solid faces, and the middles that core_shade() has noted in wall[] */
static void clip_hide(const float eye[3], const float fwd[3], const float rgt[3], const float upv[3], const ctpk_dir_t *dir, int n, void *(*chunk)(int)) {
    int k = 0;
    memset(hide, 0, sizeof(hide));
    for(int i = 0; i < n; i++) {
        const ctpk2_chunk_t *c = chunk(i); const ctpk2_mesh_t *m; int in = 0;
        for(int j = 0; c && cd_picked(j) && !in; j++) in = cd_picked(j) == c;
        if(!in) continue;
        clip_faces(i, c, &dir[i]); m = (const ctpk2_mesh_t *)(c + 1);
        for(const face_t *f = cores[i].f, *e = f + cores[i].nf; f < e; f++) {
            const float d = dot3(f->n, eye) - f->d;
            if(d < 1.0f || m[f->mesh].flags & CTPK2_ZONES) continue;        /* seen from behind the chip leaves it out */
            const float w[3] = { f->mid[0] - eye[0], f->mid[1] - eye[1], f->mid[2] - eye[2] }, dd = dot3(w, w) + 1.0f, much = f->area * d / (dd * sqrtf(dd));
            if(much < CLIP_MIN || (dot3(w, fwd) < 0 && dd > 2.0f * f->area)) continue;
            if(k < CLIP_MOST) { best[k].much = much; best[k++].f = f; continue; }
            int low = 0; for(int j = 1; j < k; j++) if(best[j].much < best[low].much) low = j;
            if(much > best[low].much) { best[low].much = much; best[low].f = f; }
        }
    }
    for(int j = 0; j < k; j++) {
        float p[5][3]; const face_t *f = best[j].f;
        for(int q = 0; q < f->nv; q++) { const float w[3] = { f->v[q][0] - eye[0], f->v[q][1] - eye[1], f->v[q][2] - eye[2] }; clip_look(p[q], w, fwd, rgt, upv); }
        clip_wall(p, f->nv);
    }
    for(int j = 0; j < nwall; j++) clip_wall(wall[j].p, wall[j].n);
}

/* in the cut-out list, after the rest of the stage: the large cards, each only in its tiles.  A tile is given the triangles of a card or not, inside of a tile nothing is cut: every pixel stays as it was */
void cores_clipped(int cap) {
    for(int i = 0; i < nclip; i++) { const clip_t *k = &clip[i]; for(int j = 0; j < k->n; j++) cd_draw_boxed(k->c, k->d, k->m, k->at, k->nv, k->box[j], cap); }
}

static int core_hidden(const leaf_t *l, const float w[3], const ctpk2_chunk_t *c, const ctpk_dir_t *d, const float eye[3]) {
    for(int i = 0; i < nshade; i++) {
        const shade_t *t = &shade[i]; float s = dot3(w, t->n) - t->d, low = s; int j;
        if(s < 1.0f) continue;
        for(j = 0; j < t->sides; j++) { float q = dot3(w, t->side[j]); if(q < 0) break; if(q < low) low = q; }
        if(j < t->sides) continue;
        if(low > l->r + 1.0f) return 1;
        const ctpk2_mesh_t *m = (const ctpk2_mesh_t *)(c + 1) + l->full; const ctpk2_vertex_t *v = (const ctpk2_vertex_t *)((const uint8_t *)c + c->vertex_offset) + m->first_vertex; int k;
        const float o[3] = { d->origin[0] - eye[0], d->origin[1] - eye[1], d->origin[2] - eye[2] };
        for(k = 0; k < l->nv; k++) {
            const float p[3] = { o[0] + v[k].x * d->scale, o[1] + v[k].y * d->scale, o[2] + v[k].z * d->scale };
            if(dot3(p, t->n) < t->d + 1.0f) break;
            for(j = 0; j < t->sides && dot3(p, t->side[j]) >= 0; j++) ;
            if(j < t->sides) break;
        }
        if(k == l->nv) return 1;
    }
    return 0;
}

static inline void core_mark(leaf_t *l, ctpk2_mesh_t *m, int s) {
    if(s == l->state) return;
    l->state = s;
    if(s == 1) m[l->full].flags &= ~CTPK2_ZONES; else m[l->full].flags |= CTPK2_ZONES;
    if(!l->ring) return;
    if(s == 2 || s == 4) m[l->core].flags &= ~CTPK2_ZONES; else m[l->core].flags |= CTPK2_ZONES;
    if(s == 2) m[l->ring].flags &= ~CTPK2_ZONES; else m[l->ring].flags |= CTPK2_ZONES;
}

void cores_frame(const float eye[3], const float fwd[3], const float rgt[3], const float upv[3], const ctpk_dir_t *dir, int n, void *(*chunk)(int)) {
    static struct { float w[3]; leaf_t *l; uint8_t i, near; } seen[CORE_SEEN];
    const float wide = 320.0f / cd_focal, high = 240.0f / cd_focal, sx = sqrtf(1.0f + wide * wide), sy = sqrtf(1.0f + high * high);
    int k = 0;
    static struct { leaf_t *l; uint8_t i, s; } big[CLIP_CARDS]; int nb = 0;
    nclip = nwall = 0;
    if(n > CORE_CHUNKS) return;
    nshade = 0;
    for(int i = 0; i < n; i++) {
        ctpk2_chunk_t *c = chunk(i);
        int in = 0;
        for(int j = 0; c && cd_picked(j) && !in; j++) in = cd_picked(j) == c;           /* only what cd_collect() has found: the others are not drawn and keep their marks */
        if(!in) continue;
        if(cores[i].data != c) core_list(i, c, &dir[i]);
        if(!cores[i].n) continue;
        ctpk2_mesh_t *m = (ctpk2_mesh_t *)(c + 1), *mark = &m[cores[i].ring];
        leaf_t *l = cores[i].l, *e = l + cores[i].n;
        if(cores[i].pattern != c->magic || mark->tri_ratio != 1) {          /* the table has set its marks anew, or the chunk is fresh from the disc */
            cores[i].pattern = c->magic; mark->tri_ratio = 1;
            for(leaf_t *q = l; q < e; q++) { q->shown = pvs_drawn(i, c, q->full); q->state = 1; if(c->magic == 1) { q->state = 9; core_mark(q, m, 1); } }      /* whole cards; where everything is drawn pvs_chunk() has turned on the middles and rings too */
        }
        for(; l < e; l++) {
            __builtin_prefetch(l + 2);
            if(!l->shown) continue;
            const float w[3] = { l->at[0] - eye[0], l->at[1] - eye[1], l->at[2] - eye[2] }; float z = dot3(w, fwd), r = l->r;
            if(z < -r) continue;                        /* not in the picture: citydraw.c leaves it out, whatever its marks */
            if(fabsf(dot3(w, rgt)) - z * wide > (r + 1.0f) * sx || fabsf(dot3(w, upv)) - z * high > (r + 1.0f) * sy) continue;
            int near = l->ring && dot3(w, w) < CORE_FAR * CORE_FAR;
            if(near) near = core_shade(c, &dir[i], &m[l->core], eye, fwd, rgt, upv, wide, high);
            if(k == CORE_SEEN) { core_mark(l, m, near ? 2 : 1); continue; }
            seen[k].w[0] = w[0]; seen[k].w[1] = w[1]; seen[k].w[2] = w[2]; seen[k].l = l; seen[k].i = i; seen[k++].near = near;
        }
    }
    for(int j = 0; j < k; j++) {
        leaf_t *l = seen[j].l; int i = seen[j].i;
        const int s = nshade && core_hidden(l, seen[j].w, cores[i].data, &dir[i], eye) ? 0 : seen[j].near ? 2 : 1;
        if(s && cores_clip && nb < CLIP_CARDS && l->r * cd_focal > CLIP_CARD * dot3(seen[j].w, fwd)) { big[nb].l = l; big[nb].i = i; big[nb++].s = s; continue; }
        core_mark(l, (ctpk2_mesh_t *)((ctpk2_chunk_t *)cores[i].data + 1), s);
    }
    if(!nb) return;
    clip_hide(eye, fwd, rgt, upv, dir, n, chunk);
    for(int j = 0; j < nb; j++) {
        leaf_t *l = big[j].l; const int i = big[j].i, s = big[j].s; const ctpk2_chunk_t *c = cores[i].data; ctpk2_mesh_t *m = (ctpk2_mesh_t *)(c + 1); const ctpk2_mesh_t *f = &m[s == 2 ? l->ring : l->full];
        const ctpk2_vertex_t *first = (const ctpk2_vertex_t *)((const uint8_t *)c + c->vertex_offset) + f->first_vertex, *v = first, *end = v + (s == 2 ? mesh_verts(c, f) : l->nv); const float zk = (1.0f + f->z_bias * 0.0004f) * 1.0005f; const int was = nclip;
        while(v < end) {
            int n = 1; while(v + n < end && v[n - 1].cmd != 0xF000) n++;
            if(nclip == CLIP_STRIPS || n > 255) { nclip = -1; break; }
            clip_t *k = &clip[nclip]; k->n = clip_boxes(v, n, zk, &dir[i], eye, fwd, rgt, upv, k->box);
            if(k->n) { k->m = f; k->c = c; k->d = &dir[i]; k->at = v - first; k->nv = n; nclip++; }
            v += n;
        }
        if(nclip < 0) { nclip = was; core_mark(l, m, s); continue; }      /* no room: the usual way */
        core_mark(l, m, nclip > was || s == 2 ? s + 2 : 0);      /* the middle stays also when nothing is seen of the ring: hide[][] may rely on it */
    }
}
