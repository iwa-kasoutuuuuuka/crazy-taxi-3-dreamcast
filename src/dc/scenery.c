/* scenery.c - sky dome, sea and code-placed objects for the Dreamcast.  See scenery.h and docs/SCENERY.md */
#include <malloc.h>
#include <math.h>
#include <string.h>
#include "scenery.h"
#include "light.h"

#define NEAR_W   4.0f
#define GUARD    2000.0f            /* larger screen coordinates are clipped: keeps the PVR edge equations accurate */
#define BACK_Z   (1.0f / 64.0f)     /* the dome's 1/w is scaled down as a whole: behind everything, perspective unchanged */
#define SCN_VERTS 2048
#define TURN     9.58737992e-5f     /* 2 pi / 65536 */

typedef struct { float x, y, w; int code; } tv_t;       /* before the division; code: which planes the vertex is outside of */
typedef struct { float X, Y, w, u, v, c[4]; } cv_t;

static ctpk_dir_t *dir;
static ctpk_texture_t *tex;
static pvr_ptr_t *txaddr;
static scn_item_t *item;
static uint8_t **chunk;
static int nchunk, ntex, nitem;
static float draw_dist;

static matrix_t view;
static float eye[3], far_dist, plane[5][4];
static uint32_t frame;
static tv_t tv[SCN_VERTS] __attribute__((aligned(32)));
static int sent, cap;
static pvr_dr_state_t *drp;
int scenery_tris, scenery_dropped;

/* ---------------------------------------------------------------- loading */
typedef struct { file_t fd; const uint8_t *mem; size_t size; } src_t;

static int get(const src_t *s, uint32_t off, void *dst, size_t n) {
    if(s->mem) { if(off > s->size || n > s->size - off) return 0; memcpy(dst, s->mem + off, n); return 1; }
    for(int k = 0; k < 3; k++) if(fs_seek(s->fd, off, SEEK_SET) == (off_t)off && fs_read(s->fd, dst, n) == (ssize_t)n) return 1;
    return 0;
}

void scenery_free(void) {
    if(chunk) for(int i = 0; i < nchunk; i++) free(chunk[i]);
    if(txaddr) for(int i = 0; i < ntex; i++) if(txaddr[i]) pvr_mem_free(txaddr[i]);
    free(chunk); free(txaddr); free(dir); free(tex); free(item);
    chunk = NULL; txaddr = NULL; dir = NULL; tex = NULL; item = NULL;
    nchunk = ntex = nitem = 0;
}

static int load(const src_t *s) {
    ctpk_header_t h;
    uint8_t *buf = NULL;
    size_t big = 0;
    int ok = 0;
    scenery_free();
    if(!get(s, 0, &h, sizeof(h)) || h.magic != CTPK_MAGIC || h.version != CTPK_VERSION || !h.reserved[1] || h.reserved[1] > 256 || h.chunk_count > 256 || h.texture_count > 1024) return 0;
    nchunk = h.chunk_count; ntex = h.texture_count; nitem = h.reserved[1]; draw_dist = h.draw_distance;
    dir = memalign(32, nchunk * sizeof(*dir)); tex = memalign(32, ntex * sizeof(*tex) + 32); item = memalign(32, nitem * sizeof(*item));
    txaddr = calloc(ntex + 1, sizeof(*txaddr)); chunk = calloc(nchunk, sizeof(*chunk));
    if(!dir || !tex || !item || !txaddr || !chunk) goto end;
    if(!get(s, h.chunk_dir_offset, dir, nchunk * sizeof(*dir)) || !get(s, h.texture_dir_offset, tex, ntex * sizeof(*tex)) || !get(s, h.reserved[0], item, nitem * sizeof(*item))) goto end;
    for(int i = 0; i < ntex; i++) if(tex[i].size > big) big = tex[i].size;
    if(!(buf = memalign(32, big + 32))) goto end;
    for(int i = 0; i < ntex; i++) {
        if(!get(s, h.texture_data_offset + tex[i].offset, buf, tex[i].size) || !(txaddr[i] = pvr_mem_malloc((tex[i].size + 31) & ~31u))) goto end;
        pvr_txr_load(buf, txaddr[i], (tex[i].size + 31) & ~31u);     /* whole 32-byte blocks, or the end is not copied */
    }
    for(int i = 0; i < nchunk; i++) {
        if(!(chunk[i] = memalign(32, dir[i].size)) || !get(s, dir[i].offset, chunk[i], dir[i].size) || ((ctpk_chunk_t *)chunk[i])->magic != CTPK_CHUNK_MAGIC) goto end;
        const ctpk_mesh_t *m = (const ctpk_mesh_t *)((ctpk_chunk_t *)chunk[i] + 1);
        for(int j = 0; j < ((ctpk_chunk_t *)chunk[i])->mesh_count; j++) if(m[j].vertex_count > SCN_VERTS || (m[j].texture != CTPK_NO_TEXTURE && m[j].texture >= ntex)) goto end;
    }
    for(int i = 0; i < nitem; i++) if(item[i].chunk >= (uint32_t)nchunk) goto end;
    ok = 1;
end:
    free(buf);
    if(!ok) scenery_free();
    return ok;
}

int scenery_load_mem(const void *image, size_t size) { src_t s = { FILEHND_INVALID, image, size }; return load(&s); }

int scenery_load_file(const char *fn) {
    src_t s = { fs_open(fn, O_RDONLY), NULL, 0 };
    if(s.fd == FILEHND_INVALID) return 0;
    int ok = load(&s);
    fs_close(s.fd);
    return ok;
}

/* ---------------------------------------------------------------- per frame */
void scenery_begin(const matrix_t v, const float e[3], uint32_t f, float fd) {
    memcpy(view, v, sizeof(view));
    memcpy(eye, e, sizeof(eye));
    frame = f; far_dist = fd > 0 ? fd : draw_dist; scenery_tris = scenery_dropped = 0;
    for(int c = 0; c < 4; c++) {                        /* inside: plane . (p, 1) >= 0 */
        float X = view[c][0], Y = view[c][1], w = view[c][3];
        plane[0][c] = X; plane[1][c] = 640.0f * w - X; plane[2][c] = Y; plane[3][c] = 480.0f * w - Y; plane[4][c] = w;
    }
    plane[4][3] -= NEAR_W;
    for(int i = 0; i < 5; i++) {
        float *p = plane[i], k = frsqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2] + 1e-20f);
        for(int c = 0; c < 4; c++) p[c] *= k;
    }
}

static int visible(const float *c, float r, int back) {
    for(int i = 0; i < 5; i++) if(plane[i][0] * c[0] + plane[i][1] * c[1] + plane[i][2] * c[2] + plane[i][3] < -r) return 0;
    return back || plane[4][0] * c[0] + plane[4][1] * c[1] + plane[4][2] * c[2] + plane[4][3] - r <= far_dist;
}

/* world = p * m (rows: images of the axes, then the origin) */
typedef float place_t[4][3];
static void spin(place_t m, int a, int b, float angle) {   /* m = R * m, axis a turns towards axis b */
    float s = fsin(angle), c = fcos(angle);
    for(int k = 0; k < 3; k++) { float p = m[a][k], q = m[b][k]; m[a][k] = c * p + s * q; m[b][k] = c * q - s * p; }
}
static float wrapped(float speed, float start) { return (float)(((uint32_t)(int32_t)speed * frame + (uint32_t)(int32_t)start) & 0xffff) * TURN; }

static void place(const scn_item_t *it, place_t m) {
    memset(m, 0, sizeof(place_t));
    m[0][0] = m[1][1] = m[2][2] = 1.0f;
    for(int k = 0; k < 3; k++) m[3][k] = it->pos[k];
    if(it->flags & SCN_FOLLOW) { m[3][0] += eye[0]; m[3][2] += eye[2]; }
    if(it->flags & (SCN_LAMP_BASE | SCN_LAMP_HEAD)) spin(m, 2, 0, (fsin(wrapped(100, 0)) * 75.0f + 165.0f) * 0.01745329f);
    else if(it->roty != 0 || it->angle != 0) spin(m, 2, 0, wrapped(it->roty, it->angle));
    if(it->flags & SCN_LAMP_HEAD) { m[3][1] += 8.5f; spin(m, 1, 2, (fsin(wrapped(150, 0)) * 30.0f + 70.0f) * 0.01745329f); }
    if(it->rotz != 0) spin(m, 0, 1, wrapped(it->rotz, 0));
    for(int r = 0; r < 3; r++) for(int k = 0; k < 3; k++) m[r][k] *= it->scale[r];
}

/* ---------------------------------------------------------------- polygons */
static inline uint32_t argb(const ctpk_vertex_t *v) {
    uint32_t c = v->rgb565;
    return (uint32_t)v->alpha << 24 | (c & 0xf800) << 8 | (c & 0xe000) << 3 | (c & 0x7e0) << 5 | (c & 0x600) >> 1 | (c & 0x1f) << 3 | (c & 0x1c) >> 2;
}

static inline void put(uint32_t flags, float x, float y, float z, float u, float v, uint32_t col) {
    pvr_vertex_t *o = pvr_dr_target(*drp);
    o->flags = flags; o->x = x; o->y = y; o->z = z; o->u = u; o->v = v; o->argb = col; o->oargb = 0;
    pvr_dr_commit(o);
    sent++;
}

static void header(const ctpk_mesh_t *m, int back) {
    static const uint32_t lists[3] = { 0, 4, 2 };       /* OP, PT, TR */
    uint32_t *h = (uint32_t *)pvr_dr_target(*drp), h3 = 0;
    int t = m->texture != CTPK_NO_TEXTURE;
    uint32_t tsp = (uint32_t)m->src_blend << 29 | (uint32_t)m->dst_blend << 26 | 2u << 22 | (uint32_t)(m->uv_mode & 15) << 15 | (uint32_t)m->tex_env << 6;
    if(m->list != CTPK_LIST_OP) tsp |= 1u << 20;
    if(t) {
        const ctpk_texture_t *x = &tex[m->texture];
        tsp |= 1u << 13 | (uint32_t)(x->mip_adjust & 15) << 8 | (uint32_t)(__builtin_ctz(x->width) - 3) << 3 | (uint32_t)(__builtin_ctz(x->height) - 3);
        h3 = x->tcw | (((uint32_t)txaddr[m->texture] & 0x7fffff) >> 3);
    }
    h[0] = 0x80840000u | lists[m->list] << 24 | (t ? 8 : 0) | 2;
    /* the opaque dome ignores the depth: KOS's background plane lies at 1/w = 0.0001, in front of everything beyond 10000 units */
    h[1] = (back && m->list == CTPK_LIST_OP ? 7u : 6u) << 29 | ((m->flags & CTPK_MESH_TWO_SIDED) ? 0u : 3u) << 27 | (t ? 1u << 25 : 0) | 1u << 23;
    h[2] = back ? tsp : li_tsp(tsp); h[3] = h3;
    h[4] = h[5] = h[6] = h[7] = 0;
    pvr_dr_commit(h);
    sent++;
}

static float side(const cv_t *p, int k) {
    switch(k) {
        case 0:  return p->w - NEAR_W;
        case 1:  return p->X + GUARD * p->w;
        case 2:  return GUARD * p->w - p->X;
        case 3:  return p->Y + GUARD * p->w;
        default: return GUARD * p->w - p->Y;
    }
}

static void clip_tri(const cv_t *tri, float zk) {
    cv_t buf[2][9], *a = buf[0], *b = buf[1];
    int n = 3;
    memcpy(a, tri, 3 * sizeof(cv_t));
    for(int k = 0; k < 5 && n >= 3; k++) {
        int o = 0;
        for(int i = 0; i < n; i++) {
            const cv_t *p = &a[i], *q = &a[i + 1 < n ? i + 1 : 0];
            float d = side(p, k), e = side(q, k);
            if(d >= 0) b[o++] = *p;
            if((d >= 0) != (e >= 0)) {
                const float *s = (const float *)p, *r = (const float *)q;
                float t = d / (d - e), *w = (float *)&b[o++];
                for(int j = 0; j < 9; j++) w[j] = s[j] + (r[j] - s[j]) * t;
            }
        }
        cv_t *t = a; a = b; b = t;
        n = o;
    }
    if(n < 3) return;
    if(sent + n > cap) { scenery_dropped++; return; }
    for(int i = 0; i < n; i++) {                        /* convex polygon -> strip 0 1 n-1 2 n-2 ... */
        const cv_t *p = &a[i == 0 ? 0 : (i & 1) ? (i + 1) / 2 : n - i / 2];
        float q = 1.0f / p->w;
        uint32_t c = 0;
        for(int j = 0; j < 4; j++) { int x = (int)(p->c[j] + 0.5f); c = c << 8 | (uint32_t)(x < 0 ? 0 : x > 255 ? 255 : x); }
        put(i == n - 1 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, p->X * q, p->Y * q, q * zk, p->u, p->v, c);
    }
}

enum { LEFT = 1, RIGHT = 2, ABOVE = 4, BELOW = 8, BEHIND = 16, CLIP = 32 };     /* CLIP: in front, but outside the guard band */
static void mesh(const ctpk_chunk_t *c, const ctpk_mesh_t *m, int back, float u0, float v0) {
    const ctpk_vertex_t *vb = (const ctpk_vertex_t *)((const uint8_t *)c + c->vertex_offset) + m->first_vertex;
    const uint16_t *ix = (const uint16_t *)((const uint8_t *)c + c->index_offset) + m->first_index, *end = ix + m->index_count, *e;
    float us = m->u_scale, vs = m->v_scale, zk = back ? BACK_Z : 1.0f + m->z_bias * 0.0004f;
    int n = m->vertex_count, all = 63, one = !(m->flags & CTPK_MESH_TWO_SIDED);
    if(sent + m->index_count + 1 > cap) { scenery_dropped++; return; }
    for(int i = 0; i < n; i++) {
        register float x __asm__("fr12") = vb[i].x, y __asm__("fr13") = vb[i].y, z __asm__("fr14") = vb[i].z, w __asm__("fr15") = 1.0f;
        int k = 0;
        mat_trans_nodiv(x, y, z, w);
        tv[i].x = x; tv[i].y = y; tv[i].w = w;
        if(x < 0) k = LEFT;
        if(y < 0) k |= ABOVE;
        if(x > 640.0f * w) k |= RIGHT;
        if(y > 480.0f * w) k |= BELOW;
        if(!(w > NEAR_W)) k |= BEHIND;
        else if(k) { float g = GUARD * w; if(fabsf(x) > g || fabsf(y) > g) k |= CLIP; }
        tv[i].code = k; all &= k;
    }
    if(all) return;
    header(m, back);
    scenery_tris += m->triangle_count;
    for(; ix < end; ix = e) {                           /* strip by strip: outside on one side - nothing; no clipping needed - as it is; else triangle by triangle */
        int any = 0, k = 63;
        for(e = ix; ; ) { int q = tv[*e & CTPK_INDEX_MASK].code; any |= q; k &= q; if(*e++ & CTPK_STRIP_END || e >= end) break; }
        if(k) continue;
        if(!(any & (BEHIND | CLIP))) {
            for(; ix < e; ix++) {
                const ctpk_vertex_t *v = &vb[*ix & CTPK_INDEX_MASK];
                const tv_t *t = &tv[*ix & CTPK_INDEX_MASK];
                float q = frsqrt(t->w * t->w);
                put(ix == e - 1 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, t->x * q, t->y * q, q * zk, v->u * us + u0, v->v * vs + v0, argb(v));
            }
            continue;
        }
        for(int s = 3; ix + s <= e; s++) {
            cv_t t[3];
            int j0 = ix[s - 3] & CTPK_INDEX_MASK, j1 = ix[s - 2] & CTPK_INDEX_MASK, j[3];
            j[0] = (s & 1) ? j0 : j1; j[1] = (s & 1) ? j1 : j0; j[2] = ix[s - 1] & CTPK_INDEX_MASK;
            const tv_t *a = &tv[j[0]], *b = &tv[j[1]], *d = &tv[j[2]];
            if(a->code & b->code & d->code) continue;
            if(one) {                                   /* volume of the three rays: its sign tells front from back, also with corners behind the camera. Clearly back faces need no clipping */
                float p1 = a->x * (b->y * d->w - b->w * d->y), p2 = a->y * (b->w * d->x - b->x * d->w), p3 = a->w * (b->x * d->y - b->y * d->x), sum = p1 + p2 + p3;
                if(sum > (fabsf(p1) + fabsf(p2) + fabsf(p3)) * 1e-4f) continue;
            }
            for(int i = 0; i < 3; i++) {
                cv_t *p = &t[i];
                const ctpk_vertex_t *v = &vb[j[i]];
                uint32_t col = argb(v);
                p->X = tv[j[i]].x; p->Y = tv[j[i]].y; p->w = tv[j[i]].w; p->u = v->u * us + u0; p->v = v->v * vs + v0;
                for(int q = 0; q < 4; q++) p->c[q] = (float)(col >> (24 - 8 * q) & 255);
            }
            clip_tri(t, zk);
        }
    }
}

int scenery_draw(int list, pvr_dr_state_t *dr, int max_verts) {
    static matrix_t mv __attribute__((aligned(32)));
    float sway = fsin(wrapped(70, 0));            /* the original adds 1, a whole tile */
    drp = dr; sent = 0; cap = max_verts;
    for(int i = 0; i < nitem; i++) {
        const scn_item_t *it = &item[i];
        const ctpk_dir_t *d = &dir[it->chunk];
        const ctpk_chunk_t *c = (const ctpk_chunk_t *)chunk[it->chunk];
        const ctpk_mesh_t *m = (const ctpk_mesh_t *)(c + 1);
        int back = it->flags & SCN_BACK, loaded = 0;
        place_t pl;
        if(!(list == CTPK_LIST_OP ? c->op_count : list == CTPK_LIST_PT ? c->pt_count : c->tr_count)) continue;
        if(it->dist > 0) { float x = eye[0] - it->pos[0], z = eye[2] - it->pos[2]; if(x * x + z * z > it->dist * it->dist) continue; }
        place(it, pl);
        float big = it->scale[0] > it->scale[1] ? it->scale[0] : it->scale[1], u = 0, v = 0;
        if(it->scale[2] > big) big = it->scale[2];
        if(it->flags & SCN_JITTER) u = (float)((frame / 2 % 30 * 73 + 29) % 97) / 97.0f;
        else {
            uint32_t f = frame % 7200;                  /* every scroll repeats after 60 frames */
            u = it->du * f + it->su * sway; v = it->dv * f + it->sv * sway;
            u -= (int)u; v -= (int)v;
        }
        for(int j = 0; j < c->mesh_count; j++, m++) {
            float o[3], p[3];
            if(m->list != list) continue;
            for(int k = 0; k < 3; k++) o[k] = d->origin[k] + m->center[k] * d->scale;
            for(int k = 0; k < 3; k++) p[k] = o[0] * pl[0][k] + o[1] * pl[1][k] + o[2] * pl[2][k] + pl[3][k];
            if(!visible(p, m->radius * d->scale * big, back)) continue;
            if(!loaded) {
                loaded = 1;
                for(int r = 0; r < 4; r++) {
                    float a[4] = { r == 0, r == 1, r == 2, 0 }, w[4];
                    if(r < 3) for(int k = 0; k < 3; k++) w[k] = pl[r][k] * d->scale;
                    else { for(int k = 0; k < 3; k++) a[k] = d->origin[k]; for(int k = 0; k < 3; k++) w[k] = a[0] * pl[0][k] + a[1] * pl[1][k] + a[2] * pl[2][k] + pl[3][k]; }
                    w[3] = r == 3;
                    for(int k = 0; k < 4; k++) mv[r][k] = w[0] * view[0][k] + w[1] * view[1][k] + w[2] * view[2][k] + w[3] * view[3][k];
                }
                mat_load(&mv);
            }
            mesh(c, m, back, u, v);
        }
    }
    return sent;
}
