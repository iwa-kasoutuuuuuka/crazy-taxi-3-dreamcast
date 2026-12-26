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
#include "scenery.h"
#define CORE_FAR  1500.0f              /* farther away the ring saves next to nothing.  750 -> 1500: the bend of the course (2-I 4) 0.8 ms less for the chip, 1.1 ms more for the processor; 4000: neither better */
#define CORE_HOLES 150.0f               /* so near a clear texel in a middle would be seen as a closed hole (more than 7 pixels): the whole card is drawn */
#define CORE_NEAR 4.0f                  /* NEAR_W of citydraw.c: nearer parts of a face are not drawn and hide nothing */
#define CORE_MOST 6                    /* so many middles hide others */
#ifndef CORE_MIN
#define CORE_MIN  0.04f                 /* solid angle of the smallest of them; the picture has about 1.  -DCORE_MIN=1e9f: nothing is hidden, the picture must be the same */
#endif
#define CORE_CHUNKS 16
#define CORE_SEEN 700                   /* cards in the picture that are looked at for hiding; more of them are simply drawn */
#if CORE_CLIP
#define CLIP_ONLY(...) __VA_ARGS__
#else
#define CLIP_ONLY(...)
#endif
#ifndef CLIP_CARD
#define CLIP_CARD 25.0f                 /* pixels: radius of a cut-out that is worth it */
#endif
#ifndef CLIP_FACE
#define CLIP_FACE 5000.0f               /* smallest solid face of the ground that hides cut-outs */
#endif
#ifndef CLIP_MIN
#define CLIP_MIN  0.008f                /* and its solid angle */
#endif
#ifndef CLIP_MOST
#define CLIP_MOST 40                    /* faces and middles looked at in a picture */
#endif
#ifndef CLIP_CARDS
#define CLIP_CARDS 24                   /* so many cut-outs in a picture: 24 cost the processor about 4 ms */
#endif
#define CLIP_FULL 320.0f                /* pixels: a radius counts as no more than this */
#ifndef CLIP_LOAD
#define CLIP_LOAD 1.9e6f                /* sum of radius x radius of the large cut-outs of a picture that makes it worth the time: at the bottom of the valley at most 0.9e6, below 1.9e6 no fall comes near 16 ms */
#endif
#define CLIP_STRIPS 700
#define CLIP_BOXES 4                    /* for one strip */
#define CLIP_NEAR 320.0f                /* so near solid tiles are looked for */
#define CLIP_WORTH 3                    /* tiles: smallest box of them */
#define CLIP_OWN 48
#define CLIP_SOLID 128
#if CORE_CLIP
int cores_clip = 1;                     /* 0 = off while it runs */
#endif
typedef struct { float at[3], r; uint16_t core, full, ring, nv; uint8_t shown, state, pad[6]; } leaf_t;          /* ring 0: has no middle (the middle itself may be mesh 0); state 0 hidden, 1 whole, 2 middle and ring, 3 and 4: the same, but the whole card or the ring is drawn by cores_clipped(), if anything of it can be seen */
typedef struct { float n[3], d, mid[3], area, v[4][3]; uint16_t mesh, nv; } face_t;     /* solid face of the ground, in the world: triangle, or four corners in one plane */
static struct { void *data; leaf_t *l; int n, ring; uint32_t pattern; CLIP_ONLY(face_t *f; int nf;) } cores[CORE_CHUNKS];
typedef struct { const ctpk2_mesh_t *m; const ctpk2_chunk_t *c; const ctpk_dir_t *d; int8_t box[4]; uint8_t nv; uint16_t at; } clip_t;     /* strip of nv vertices, the at-th vertex of the mesh is its first */
#if CORE_CLIP
static clip_t clip[CLIP_STRIPS], solid[CLIP_SOLID]; static int nclip, nsolid;
#endif
#if CORE_CLIP
static uint16_t (*leafy)[128 + 1]; static uint32_t leafy_tcw;
#endif
#if CORE_CLIP
static struct { float p[7][3]; int n; } wall[CLIP_MOST]; static int nwall;       /* solid faces before the camera: x to the right, y up, z ahead */
#endif
typedef struct { float n[3], d, side[7][3], much; int sides; } shade_t;
static shade_t shade[CORE_MOST];
static int nshade;

void cores_reset(void) { for(int i = 0; i < CORE_CHUNKS; i++) { free(cores[i].l); } CLIP_ONLY(for(int i = 0; i < CORE_CHUNKS; i++) free(cores[i].f); nclip = nsolid = 0; scenery_box = NULL; free(leafy); leafy = NULL;) memset(cores, 0, sizeof(cores)); }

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
    CLIP_ONLY(const int had = nwall;) const int was = nshade, many = was && (m->cluster_count > 1 || k->vertex_count > 6); shade_t old[CORE_MOST]; if(many) memcpy(old, shade, was * sizeof(shade_t));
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
        if(core_depth(g, n, wide, high) < CORE_HOLES) { if(many) memcpy(shade, old, was * sizeof(shade_t)); nshade = was; CLIP_ONLY(nwall = had;) return 0; }
        shade_t t;
        for(int q = 0; q < 3; q++) { a[q] = h[1][q] - h[0][q]; b[q] = h[n - 1][q] - h[0][q]; }
        cross3(t.n, a, b);
        if(!unit3(t.n)) continue;
        for(int j = 1; j < n - 1; j++) { for(int q = 0; q < 3; q++) { a[q] = h[j][q] - h[0][q]; b[q] = h[j + 1][q] - h[0][q]; } cross3(x, a, b); area += fabsf(dot3(x, t.n)) * 0.5f; }
        t.d = dot3(h[0], t.n);
        if(t.d < 0) { t.d = -t.d; for(int q = 0; q < 3; q++) t.n[q] = -t.n[q]; }
        if(t.d < 1.0f) continue;                        /* seen edge on */
        float dd = dot3(mid, mid) + 1.0f; t.much = area * t.d / (dd * sqrtf(dd));
#if CORE_CLIP
        if(cores_clip && t.much > CLIP_MIN && nwall < CLIP_MOST) { memcpy(wall[nwall].p, g, n * 12); wall[nwall++].n = n; }
#endif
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

#if CORE_CLIP
#include "clips.c"
#endif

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
#if CORE_CLIP
    if(s == 2 || s == 4) m[l->core].flags &= ~CTPK2_ZONES; else m[l->core].flags |= CTPK2_ZONES;
    if(s == 2) m[l->ring].flags &= ~CTPK2_ZONES; else m[l->ring].flags |= CTPK2_ZONES;
#else
    if(s == 2) { m[l->core].flags &= ~CTPK2_ZONES; m[l->ring].flags &= ~CTPK2_ZONES; } else { m[l->core].flags |= CTPK2_ZONES; m[l->ring].flags |= CTPK2_ZONES; }
#endif
}

void cores_frame(const float eye[3], const float fwd[3], const float rgt[3], const float upv[3], const ctpk_dir_t *dir, int n, void *(*chunk)(int)) {
    static struct { float w[3]; leaf_t *l; uint8_t i, near; } seen[CORE_SEEN];
    const float wide = 320.0f / cd_focal, high = 240.0f / cd_focal, sx = sqrtf(1.0f + wide * wide), sy = sqrtf(1.0f + high * high);
    int k = 0;
#if CORE_CLIP
    static struct { leaf_t *l; float px, z; uint8_t i, s; } big[CLIP_CARDS]; int nb = 0; float load = 0;
#endif
    CLIP_ONLY(nclip = nwall = nsolid = nown = 0; scenery_box = NULL;)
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
            for(leaf_t *q = l; q < e; q++) { q->shown = pvs_drawn(i, c, q->full); q->state = 1; if(c->magic == 1) { q->state = CORE_CLIP ? 9 : 3; core_mark(q, m, 1); } }      /* whole cards; where everything is drawn pvs_chunk() has turned on the middles and rings too */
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
#if CORE_CLIP
        const float z = dot3(seen[j].w, fwd), px = z * CLIP_FULL > l->r * cd_focal ? l->r * cd_focal / z : CLIP_FULL;
        if(s && cores_clip && px > CLIP_CARD) {         /* the largest ones, as many as the processor has time for */
            int at = 0; load += px * px;
            if(nb < CLIP_CARDS) at = nb++;
            else {
                for(int q = 1; q < nb; q++) if(big[q].px < big[at].px) at = q;
                if(px > big[at].px) core_mark(big[at].l, (ctpk2_mesh_t *)((ctpk2_chunk_t *)cores[big[at].i].data + 1), big[at].s); else at = -1;
            }
            if(at >= 0) { big[at].l = l; big[at].px = px; big[at].z = z - l->r; big[at].i = i; big[at].s = s; continue; }
        }
#endif
        core_mark(l, (ctpk2_mesh_t *)((ctpk2_chunk_t *)cores[i].data + 1), s);
    }
#if CORE_CLIP
    if(load < CLIP_LOAD) { for(int j = 0; j < nb; j++) core_mark(big[j].l, (ctpk2_mesh_t *)((ctpk2_chunk_t *)cores[big[j].i].data + 1), big[j].s); return; }      /* the regular course: nothing to gain, and no time for it */
    clip_hide(eye, fwd, rgt, upv, dir, n, chunk);
    for(int j = 0; j < nb && leafy; j++) if(big[j].s == 1 && big[j].z < CLIP_NEAR) { const int i = big[j].i; const ctpk2_chunk_t *c = cores[i].data; const ctpk2_mesh_t *f = (const ctpk2_mesh_t *)(c + 1) + big[j].l->full; if(f->tcw == leafy_tcw) clip_mesh(c, &dir[i], f, big[j].l->nv, eye, fwd, rgt, upv, 0); }
    for(int j = 0; j < nb; j++) {
        leaf_t *l = big[j].l; const int i = big[j].i, s = big[j].s; const ctpk2_chunk_t *c = cores[i].data; ctpk2_mesh_t *m = (ctpk2_mesh_t *)(c + 1); const ctpk2_mesh_t *f = &m[s == 2 ? l->ring : l->full];
        const int some = clip_mesh(c, &dir[i], f, s == 2 ? mesh_verts(c, f) : l->nv, eye, fwd, rgt, upv, 1);
        core_mark(l, m, some < 0 ? s : some || s == 2 ? s + 2 : 0);      /* the middle stays also when nothing is seen of the ring: hide[][] may rely on it */
    }
    scenery_box = clip_sheet;
#endif
}
