/* clips.c - part of cores.c.  Large cut-outs of Crazy X 2-I are drawn only in the tiles where they can be seen, with the user tile clip of the graphics chip: the chip goes over all the cut-out triangles of a tile once for every
 * layer of leaves in it, whether they can be seen or not.  docs/GPU.md, chapter 19 */
/* ---- the tiles where a large cut-out can be seen.  hide[][] holds for every 16 x 16 pixels the 1/distance behind which nothing can be seen, because a solid face covers all of it */
#ifndef CELL
#define CELL 32                         /* pixels: 32 = the tiles themselves; 16 finds 3 % more and costs the processor twice as much */
#endif
#define CELL_W (640 / CELL)
#define CELL_H (480 / CELL)
#define CELL_N (32 / CELL)              /* cells along the side of a tile */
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
    const float at = cd_near;                           /* as citydraw.c cuts */
    float q[24][3]; int k = 0, any = 0;
    for(int j = 0; j < n; j++) any |= p[j][2] < at;
    if(!any) return n;
    for(int j = 0, i = n - 1; j < n; i = j++) {
        const float u = p[i][2] - at, v = p[j][2] - at;
        if((u < 0) != (v < 0)) { const float t = u / (u - v); q[k][0] = p[i][0] + (p[j][0] - p[i][0]) * t; q[k][1] = p[i][1] + (p[j][1] - p[i][1]) * t; q[k++][2] = at; }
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

/* n corners on the screen that bulge outwards -> lines e: x * e[0] + y * e[1] + e[2] >= 0 for the upper left corner of every square of c pixels that lies wholly inside, in pixels within the edges; first and last row of such squares */
static void clip_lines(float (*s)[3], int n, float c, float in, float (*e)[3], int *y0, int *y1) {
    float top = 1e9f, low = -1e9f, turn = 0;
    for(int j = 0; j < n; j++) { const float *a = s[j], *b = s[j + 1 < n ? j + 1 : 0]; turn += a[0] * b[1] - a[1] * b[0]; if(a[1] < top) top = a[1]; if(a[1] > low) low = a[1]; }
    for(int j = 0; j < n; j++) {
        const float *a = s[j], *b = s[j + 1 < n ? j + 1 : 0], k = turn > 0 ? 1.0f : -1.0f, ex = (a[1] - b[1]) * k, ey = (b[0] - a[0]) * k;
        e[j][0] = ex; e[j][1] = ey; e[j][2] = -(ex * a[0] + ey * a[1]) + (ex < 0 ? ex * c : 0) + (ey < 0 ? ey * c : 0) - (0.05f + in) * (fabsf(ex) + fabsf(ey));
    }
    *y0 = top <= 0 ? 0 : (int)(top / c); *y1 = low >= 480.0f ? (int)(480.0f / c) - 1 : (int)(low / c) - 1;
}
/* the squares from *x0 to *x1 in the row that begins at py; 0 = none */
static inline int clip_span(float (*e)[3], int n, float c, float py, int *x0, int *x1) {
    float lo = 0, hi = 640.0f - c;
    for(int j = 0; j < n; j++) { const float k = e[j][1] * py + e[j][2]; if(e[j][0] > 1e-4f) { const float x = -k / e[j][0]; if(x > lo) lo = x; } else if(e[j][0] < -1e-4f) { const float x = -k / e[j][0]; if(x < hi) hi = x; } else if(k < 0) return 0; }
    if(lo > hi) return 0;
    *x0 = (int)(lo * (1.0f / c) + 0.9999f); *x1 = (int)(hi * (1.0f / c)); return *x0 <= *x1;
}
/* a solid face with corners that bulge outwards: the squares that it covers wholly */
static void clip_wall(float (*p)[3], int n) {
    float s[8][3], g[3], e[8][3]; int y0, y1, x0, x1;
    if((n = clip_near(p, n)) < 3) return;
    clip_screen(s, p, n);
    if(!clip_plane(s, n, g)) return;
    clip_lines(s, n, CELL, 0, e, &y0, &y1);
    const float far = (g[0] < 0 ? g[0] * CELL : 0) + (g[1] < 0 ? g[1] * CELL : 0) + g[2], dq = g[0] * CELL;
    for(int y = y0; y <= y1; y++) if(clip_span(e, n, CELL, y * CELL, &x0, &x1)) {
        float q = far + dq * x0 + g[1] * (y * CELL);
        for(int x = x0; x <= x1; x++, q += dq) if(q > hide[y][x]) hide[y][x] = q;
    }
}

/* ---- the solid tiles of a near card.  So near the eye a texel is many pixels large, and there are tiles in which every pixel of the card is solid.  In those tiles the same strip is drawn in the opaque list, and nowhere else
 * in the picture; the cut-out list gets the rest of it.  The pixels are the same, but nothing behind them has to be looked at any more */
#define LEAF 128                        /* the picture of the leaves: 128 x 128, 1555 VQ with small levels */
                                        /* leafy[y][x]: texels that are not solid above and to the left of this one */
typedef struct { const ctpk2_vertex_t *v; uint32_t row[15]; } own_t;
static own_t own[CLIP_OWN]; static int nown;                /* tiles of a strip that are in the opaque list, a bit for every column */

void cores_texture(const ctpk_texture_t *t, const uint8_t *data, uint32_t tcw) {        /* once for every picture of a course that is loaded */
    if(!cores_clip || leafy || t->format != 0 || !t->vq || !t->mipmapped || t->width != LEAF || t->height != LEAF || t->size + t->reserved0 < 2048 + 0x556 + LEAF * LEAF / 4 || !(leafy = malloc(sizeof(uint16_t) * (LEAF + 1) * (LEAF + 1)))) return;
    data -= t->reserved0; leafy_tcw = tcw;              /* unused beginning of the table of blocks: not in the file */
    memset(leafy[0], 0, sizeof(leafy[0]));
    for(int y = 0; y < LEAF; y++) {
        int n = 0; leafy[y + 1][0] = 0;
        for(int x = 0; x < LEAF; x++) {
            uint32_t k = 0; for(int b = 0; b < 6; b++) k |= (y >> (b + 1) & 1) << (2 * b) | (x >> (b + 1) & 1) << (2 * b + 1);
            const uint32_t at = data[2048 + 0x556 + k] * 8u + ((x & 1) * 2 + (y & 1)) * 2;
            n += at < t->reserved0 || !(data[at + 1] >> 7);
            leafy[y + 1][x + 1] = leafy[y][x + 1] + n;
        }
    }
}

/* the largest box of ones in m[], taken out of it; returns its tiles */
static int clip_largest(uint32_t m[15], int8_t box[4]) {
    int best_ = 0;
    for(int y = 0; y < 15; y++) {
        uint32_t k = m[y];
        for(int h = 1; k && y + h <= 15; h++) {
            if(__builtin_popcount(k) * (15 - y) > best_) {
                uint32_t r = k; int w = 0, at = 0; while(r) { at = __builtin_ctz(r); r &= r << 1; w++; }      /* longest run: at is its last column */
                if(w * h > best_) { best_ = w * h; box[0] = at - w + 1; box[1] = y; box[2] = at; box[3] = y + h - 1; }
            } else break;
            if(y + h < 15) k &= m[y + h];
        }
    }
    if(best_) for(int y = box[1]; y <= box[3]; y++) m[y] &= ~((2u << box[2]) - (1u << box[0]));
    return best_;
}

/* p: the n corners round the strip v before the camera, c: its normal, c * p = t */
static void clip_solid(const ctpk2_vertex_t *v, int n, const ctpk2_chunk_t *ch, const ctpk_dir_t *d, const ctpk2_mesh_t *m, const ctpk2_vertex_t *first, float (*p)[3], const float c[3], float t, float off) {
    float q[24][3], s[24][3], e[24][3], uv[16][2], a[2][3], b[2], near = 1e9f, most = 0; int k, at = 1, y0, y1, x0, x1, any = 0;
    if(fabsf(t) < 2.0f || nown == CLIP_OWN || nsolid + 4 > CLIP_SOLID) return;
    for(int j = 0; j < n; j++) if(p[j][2] < near) near = p[j][2];
    if(near > CLIP_NEAR) return;
    memcpy(q, p, n * 12);
    if((k = clip_near(q, n)) < 3) return;
    clip_screen(s, q, k); clip_lines(s, k, 32.0f, off * cd_focal / (near > cd_near ? near : cd_near), e, &y0, &y1);
    if(y0 > y1) return;
    /* texel = a * p + b */
    const float us = LEAF * ldexpf(1.0f, m->u_exp), vs = LEAF * ldexpf(1.0f, m->v_exp); float e1[3], e2[3], x[3], y[3];
    for(int j = 0; j < n; j++) { const ctpk2_vertex_t *w = &v[j < (n + 1) / 2 ? 2 * j : 2 * (n - 1 - j) + 1]; uv[j][0] = w->u * us; uv[j][1] = w->v * vs; }
    for(int j = 1; j + 1 < n; j++) { for(int i = 0; i < 3; i++) { e1[i] = p[j][i] - p[0][i]; e2[i] = p[j + 1][i] - p[0][i]; } cross3(x, e1, e2); const float r = fabsf(dot3(x, c)); if(r > most) { most = r; at = j; } }
    if(most < 4.0f) return;
    for(int i = 0; i < 3; i++) { e1[i] = p[at][i] - p[0][i]; e2[i] = p[at + 1][i] - p[0][i]; }
    cross3(x, e2, c); cross3(y, c, e1); most = 1.0f / dot3(e1, x);
    for(int i = 0; i < 2; i++) { const float d1 = (uv[at][i] - uv[0][i]) * most, d2 = (uv[at + 1][i] - uv[0][i]) * most; for(int j = 0; j < 3; j++) a[i][j] = d1 * x[j] + d2 * y[j]; b[i] = uv[0][i] - dot3(a[i], p[0]); }
    for(int j = 0; j < n; j++) for(int i = 0; i < 2; i++) if(fabsf(dot3(a[i], p[j]) + b[i] - uv[j][i]) > 0.12f) return;       /* the picture is bent */
    /* 1/z, u/z, v/z at x, y on the screen */
    const float f = 1.0f / cd_focal, r = 1.0f / t; float g[3][3];
#define CLIP_LINE(o, A, B, C) { o[0] = (A) * f; o[1] = -(B) * f; o[2] = (C) - 320.0f * o[0] - 240.0f * o[1]; }
    CLIP_LINE(g[0], c[0] * r, c[1] * r, c[2] * r)
    for(int i = 0; i < 2; i++) CLIP_LINE(g[i + 1], a[i][0] + b[i] * c[0] * r, a[i][1] + b[i] * c[1] * r, a[i][2] + b[i] * c[2] * r)
    uint32_t in[15]; memset(in, 0, sizeof(in));
    const float more = (g[0][0] > 0 ? g[0][0] * 32.0f : 0) + (g[0][1] > 0 ? g[0][1] * 32.0f : 0);
    for(int ty = y0; ty <= y1; ty++) if(clip_span(e, k, 32.0f, ty * 32.0f, &x0, &x1)) {
        float w[21][4]; const float ya = ty * 32.0f, yb = ya + 32.0f;
        for(int i = x0; i <= x1 + 1; i++) {
            const float px = i * 32.0f, za = 1.0f / (g[0][0] * px + g[0][1] * ya + g[0][2]), zb = 1.0f / (g[0][0] * px + g[0][1] * yb + g[0][2]);
            const float ua = (g[1][0] * px + g[1][1] * ya + g[1][2]) * za, ub = (g[1][0] * px + g[1][1] * yb + g[1][2]) * zb, va = (g[2][0] * px + g[2][1] * ya + g[2][2]) * za, vb = (g[2][0] * px + g[2][1] * yb + g[2][2]) * zb;
            w[i][0] = ua < ub ? ua : ub; w[i][1] = ua < ub ? ub : ua; w[i][2] = va < vb ? va : vb; w[i][3] = va < vb ? vb : va;
        }
        for(int i = x0; i <= x1; i++) {
            const float u0 = w[i][0] < w[i + 1][0] ? w[i][0] : w[i + 1][0], u1 = w[i][1] > w[i + 1][1] ? w[i][1] : w[i + 1][1], v0 = w[i][2] < w[i + 1][2] ? w[i][2] : w[i + 1][2], v1 = w[i][3] > w[i + 1][3] ? w[i][3] : w[i + 1][3];
            if(!(u0 > 2.0f && v0 > 2.0f && u1 < LEAF - 2.0f && v1 < LEAF - 2.0f && u1 - u0 < 20.0f && v1 - v0 < 20.0f)) continue;      /* inside of the picture, and no small level */
            const int ua = (int)(u0 - 0.75f), ub = (int)(u1 + 1.75f), va = (int)(v0 - 0.75f), vb = (int)(v1 + 1.75f);        /* the four texels round every place, with a quarter to spare */
            if(leafy[vb][ub] - leafy[va][ub] - leafy[vb][ua] + leafy[va][ua]) continue;
            const float *h = &hide[ty * CELL_N][i * CELL_N], z = (g[0][0] * (i * 32) + g[0][1] * ya + g[0][2] + more) * 1.0005f;
            if(h[0] > z && (CELL_N == 1 || (h[1] > z && h[CELL_W] > z && h[CELL_W + 1] > z))) continue;
            in[ty] |= 1u << i; any++;
        }
    }
    if(any < CLIP_WORTH) return;
    own_t *o = &own[nown]; memset(o->row, 0, sizeof(o->row)); o->v = v;
    const int had = nsolid;
    for(int i = 0; i < 4; i++) {
        clip_t *w = &solid[nsolid];
        if(clip_largest(in, w->box) < CLIP_WORTH) break;
        w->m = m; w->c = ch; w->d = d; w->at = v - first; w->nv = n; nsolid++;
        const float sure = 1.0f - (off + 0.01f) / fabsf(t);
        const float dx = g[0][0] * CELL, z = g[0][2] + (g[0][0] < 0 ? dx : 0) + (g[0][1] < 0 ? g[0][1] * CELL : 0);
        for(int ty = w->box[1]; ty <= w->box[3]; ty++) o->row[ty] |= (2u << w->box[2]) - (1u << w->box[0]);
        for(int y = w->box[1] * CELL_N; y < (w->box[3] + 1) * CELL_N; y++) for(int i = w->box[0] * CELL_N; i < (w->box[2] + 1) * CELL_N; i++) { const float h = (z + dx * i + g[0][1] * (y * CELL)) * sure; if(h > hide[y][i]) hide[y][i] = h; }
    }
    nown += nsolid > had;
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
        int x0 = lo[y] <= 1.0f ? 0 : (int)((lo[y] - 1.0f) * (1.0f / CELL)), x1 = hi[y] >= 638.0f ? CELL_W - 1 : (int)((hi[y] + 1.0f) * (1.0f / CELL)); const int k = y / CELL_N;
        /* from both ends inwards, as long as something solid lies before it */
        const float *h = hide[y], q = g[2] + g[1] * y;
        while(x0 <= x1 && (h[x0] > near || h[x0] > q + g[0] * x0)) x0++;
        while(x0 <= x1 && (h[x1] > near || h[x1] > q + g[0] * x1)) x1--;
        if(x0 > x1) continue;
        if(x0 / CELL_N < left[k]) left[k] = x0 / CELL_N;
        if(x1 / CELL_N > right[k]) right[k] = x1 / CELL_N;
    }
}

/* the corners round a strip before the camera; 0 = they do not lie in one plane c * p = t, 1 = not quite and it is cut off before the eye (then the outline is not that of the corners), 2 = they do; wide: how far they are beside it */
static int clip_round(const ctpk2_vertex_t *v, int n, const ctpk_dir_t *d, const float o[3], const float fwd[3], const float rgt[3], const float upv[3], float (*p)[3], float c[3], float *t, float *wide) {
#define CLIP_AT(o_, q) { const float w_[3] = { o[0] + (q)->x * d->scale, o[1] + (q)->y * d->scale, o[2] + (q)->z * d->scale }; clip_look(o_, w_, fwd, rgt, upv); }
    if(n > 16) return 0;
    for(int j = 0; j < n; j++) CLIP_AT(p[j], &v[j < (n + 1) / 2 ? 2 * j : 2 * (n - 1 - j) + 1]);        /* up on one side of the strip, down on the other */
    c[0] = c[1] = c[2] = 0;
    for(int j = 0, i = n - 1; j < n; i = j++) { c[0] += (p[i][1] - p[j][1]) * (p[i][2] + p[j][2]); c[1] += (p[i][2] - p[j][2]) * (p[i][0] + p[j][0]); c[2] += (p[i][0] - p[j][0]) * (p[i][1] + p[j][1]); }
    if(!unit3(c)) return 0;
    *t = dot3(c, p[0]);
    float off = 0; int cut = p[0][2] < cd_near;
    for(int j = 1; j < n; j++) { const float e = fabsf(dot3(c, p[j]) - *t); if(e > off) off = e; cut |= p[j][2] < cd_near; }
    *wide = off; return off > 0.2f ? 0 : cut && off > 0.01f ? 1 : 2;       /* before the eye 0.2 is 30 pixels */
}

/* box round the ones of m[] in rows y0..y1, columns of k; returns its tiles */
static int clip_bound(const uint32_t m[15], int y0, int y1, uint32_t k, int8_t box[4]) {
    uint32_t all = 0; int a = 99, b = 0;
    for(int y = y0; y <= y1; y++) if(m[y] & k) { all |= m[y] & k; if(a > y) a = y; b = y; }
    if(!all) return 0;
    box[0] = __builtin_ctz(all); box[1] = a; box[2] = 31 - __builtin_clz(all); box[3] = b; return (box[2] - box[0] + 1) * (b - a + 1);
}
/* m[] in up to CLIP_BOXES boxes: the one that is cut in two is always the one where that saves most */
static int clip_split(const uint32_t m[15], int8_t box[CLIP_BOXES][4]) {
    int n = 1;
    if(!clip_bound(m, 0, 14, ~0u, box[0])) return 0;
    while(n < CLIP_BOXES) {
        int most = 5, at = -1; int8_t a[4], b[4], pa[4], pb[4];
        for(int i = 0; i < n; i++) {
            const int8_t *q = box[i]; const int all = (q[2] - q[0] + 1) * (q[3] - q[1] + 1); const uint32_t k = (2u << q[2]) - (1u << q[0]);
            if(all <= most) continue;
            for(int y = q[1]; y < q[3]; y++) { const int save = all - clip_bound(m, q[1], y, k, a) - clip_bound(m, y + 1, q[3], k, b); if(save > most) { most = save; at = i; memcpy(pa, a, 4); memcpy(pb, b, 4); } }
            for(int x = q[0]; x < q[2]; x++) { const uint32_t l = (2u << x) - 1; const int save = all - clip_bound(m, q[1], q[3], k & l, a) - clip_bound(m, q[1], q[3], k & ~l, b); if(save > most) { most = save; at = i; memcpy(pa, a, 4); memcpy(pb, b, 4); } }
        }
        if(at < 0) break;
        memcpy(box[at], pa, 4); memcpy(box[n++], pb, 4);
    }
    return n;
}

/* the tiles where one strip of a cut-out can be seen, as boxes.  Returns their number */
static int clip_boxes(const ctpk2_vertex_t *v, int n, float zk, const ctpk_dir_t *d, const float o[3], const float fwd[3], const float rgt[3], const float upv[3], int8_t box[CLIP_BOXES][4]) {
    int8_t left[15], right[15]; float w[2][3], p[24][3], c[3], r[3], t, off; int k = 0;
    memset(left, 99, sizeof(left)); memset(right, -1, sizeof(right));
    if(clip_round(v, n, d, o, fwd, rgt, upv, p, c, &t, &off) == 2) clip_rows(p, n, zk, left, right);
    else for(int j = 0; j < n; j++) {                   /* a wall with folds: triangle by triangle */
        CLIP_AT(r, &v[j]);
        if(k >= 2) { memcpy(p[0], w[0], 12); memcpy(p[1], w[1], 12); memcpy(p[2], r, 12); clip_rows(p, 3, zk, left, right); memcpy(w[0], w[1], 12); memcpy(w[1], r, 12); } else memcpy(w[k++], r, 12);
    }
    for(int j = 0; j < nown; j++) if(own[j].v == v) {
        uint32_t m[15]; for(int y = 0; y < 15; y++) m[y] = right[y] < left[y] ? 0 : ((2u << right[y]) - (1u << left[y])) & ~own[j].row[y];
        return clip_split(m, box);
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

/* scenery_box: the ground below the course is one sheet of a cut-out picture */
static int clip_sheet(const float *v, const uint16_t *ix, int n, float zk, int8_t box[CLIP_BOXES][4]) {
    int8_t left[15], right[15]; uint32_t m[15]; const float f = 1.0f / cd_focal;
    memset(left, 99, sizeof(left)); memset(right, -1, sizeof(right));
    for(int i = 0, s = 0; i < n; i++) {
        if(i - s >= 2) {
            float p[8][3];
            for(int j = 0; j < 3; j++) { const float *q = v + 4 * (ix[i - j] & CTPK_INDEX_MASK); p[j][0] = (q[0] - 320.0f * q[2]) * f; p[j][1] = (240.0f * q[2] - q[1]) * f; p[j][2] = q[2]; }
            clip_rows(p, 3, zk * 1.0005f, left, right);
        }
        if(ix[i] & CTPK_STRIP_END) s = i + 1;
    }
    for(int y = 0; y < 15; y++) m[y] = right[y] < left[y] ? 0 : (2u << right[y]) - (1u << left[y]);
    return clip_split(m, box);
}

/* the strips of a mesh; what: 0 = the solid tiles of near cards, 1 = the boxes of what is left for the cut-out list, which gives 0 when nothing of the mesh can be seen and -1 when there is no more room */
static int clip_mesh(const ctpk2_chunk_t *c, const ctpk_dir_t *d, const ctpk2_mesh_t *m, int nv, const float eye[3], const float fwd[3], const float rgt[3], const float upv[3], int what) {
    const ctpk2_vertex_t *first = (const ctpk2_vertex_t *)((const uint8_t *)c + c->vertex_offset) + m->first_vertex, *v = first, *end = v + nv;
    const float zk = (1.0f + m->z_bias * 0.0004f) * 1.0005f, o[3] = { d->origin[0] - eye[0], d->origin[1] - eye[1], d->origin[2] - eye[2] }; const int was = nclip;
    for(int n; v < end; v += n) {
        n = 1; while(v + n < end && v[n - 1].cmd != 0xF000) n++;
        if(!what) { float p[24][3], a[3], t, off; if(clip_round(v, n, d, o, fwd, rgt, upv, p, a, &t, &off)) clip_solid(v, n, c, d, m, first, p, a, t, off); continue; }
        int8_t box[CLIP_BOXES][4];
        if(nclip + CLIP_BOXES > CLIP_STRIPS || n > 255) { nclip = was; return -1; }
        for(int j = clip_boxes(v, n, zk, d, o, fwd, rgt, upv, box) - 1; j >= 0; j--) { clip_t *k = &clip[nclip++]; k->m = m; k->c = c; k->d = d; k->at = v - first; k->nv = n; memcpy(k->box, box[j], 4); }
    }
    return nclip > was;
}

/* behind cd_draw_city(): the large cards, each only in its tiles.  A tile is given the triangles of a card or not, inside of a tile nothing is cut: every pixel stays as it was */
void cores_clipped(int list, int cap) {
    const clip_t *k = list ? clip : solid;
    for(int n = list ? nclip : nsolid; n > 0; n--, k++) cd_draw_boxed(k->c, k->d, k->m, k->at, k->nv, k->box, list, cap);
}
