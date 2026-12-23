/* chars.c - see chars.h.  Addresses are those of default.xbe; rig and curves are described in docs/MOTION.md. */
#include "chars.h"
#include <math.h>
#include <string.h>
#define ANG (6.28318531f / 360.f)

/* ---------------------------------------------------------------- motions */
int ct_motions_open(ct_motions *s, const void *file, size_t size) {
    const ct_mot_header *h = (const ct_mot_header *)file; int i;
    if (size < sizeof *h || h->magic != 0x4F4D5443u || h->version != 1 || h->size > size || h->dir_offset > h->size || (h->dir_offset & 3) || h->count > (h->size - h->dir_offset) / sizeof(ct_motion)) return 0;
    s->base = (const uint8_t *)file; s->dir = (const ct_motion *)(const void *)(s->base + h->dir_offset); s->count = h->count;
    for (i = 0; i < s->count; i++) { const ct_motion *m = s->dir + i; if (m->offset > h->size || m->size > h->size - m->offset || (m->offset & 3) || !m->frames || (i && m->id <= m[-1].id)) return 0; }
    return 1;
}
const ct_motion *ct_motion_find(const ct_motions *s, uint32_t id) {
    int a = 0, b = s->count - 1;
    while (a <= b) { int m = (a + b) >> 1; uint32_t v = s->dir[m].id; if (v == id) return s->dir + m; if (v < id) a = m + 1; else b = m - 1; }
    return NULL;
}
static const float POW2[31] = { 1.f/65536, 1.f/32768, 1.f/16384, 1.f/8192, 1.f/4096, 1.f/2048, 1.f/1024, 1.f/512, 1.f/256, 1.f/128, 1.f/64, 1.f/32, 1.f/16, .125f, .25f, .5f, 1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384 };
int ct_motion_eval(const ct_motions *s, const ct_motion *m, float t, int max_ch, float *out) {
    const uint8_t *p = s->base + m->offset; int c, n = m->channels < max_ch ? m->channels : max_ch; float f = (float)m->frames, last = f - 1.f;
    if (!(t >= 0 && t < f)) { t = fmodf(t, f); if (!(t >= 0)) t += f; if (!(t >= 0 && t < f)) t = 0; }
    if (t > last) t = last;                                          /* between the last key and the wrap the game extrapolates by less than a frame; keys end here */
    for (c = 0; c < n; c++) {
        int k = p[0], e = p[1] >> 3; const int16_t *v = (const int16_t *)(const void *)(p + (k ? 4 : 2)); const uint8_t *key; int i;
        float vs = POW2[16 - e], a, d, t0, t1, x, h;
        if (!k) { out[c] = (float)v[0] * vs; p += 4; continue; }
        if (p[1] & 4) { const int8_t *q = (const int8_t *)(v + k + 1); key = (const uint8_t *)(q + 2 * k); }
        else key = (const uint8_t *)(v + k + 1 + 2 * k);
        for (i = 0; i < k - 1 && t > (float)key[i + 1]; i++) ;
        x = POW2[32 - p[2]];
        if (p[1] & 4) { const int8_t *q = (const int8_t *)(v + k + 1) + 2 * i; t0 = (float)q[0] * x; t1 = (float)q[1] * x; }
        else { const int16_t *q = v + k + 1 + 2 * i; t0 = (float)q[0] * x; t1 = (float)q[1] * x; }
        a = (float)v[i] * vs; d = (float)(v[i + 1] - v[i]) * vs; h = (float)(key[i + 1] - key[i]); x = (t - (float)key[i]) / h;
        out[c] = a + x * (t0 + x * (3.f * d - 2.f * t0 - t1 + x * (t0 + t1 - 2.f * d)));
        p = key + k + 1; p += (p - s->base) & 1;
    }
    return n;
}
void ct_motion_blend(float *a, const float *b, float w, int n, int rig) {
    int c;
    for (c = 0; c < n; c++) {
        int g = c / 3, pos = rig == CT_RIG_FK39 ? g == 0 : g == 0 || g == 4 || g == 5 || g == 7 || g == 8 || g == 11 || g == 12 || g == 14 || g == 15 || g > 16; float d = b[c] - a[c];
        if (!pos) { while (d > 180.f) d -= 360.f; while (d < -180.f) d += 360.f; }
        a[c] += d * w;
    }
}

/* ---------------------------------------------------------------- matrices */
void ct_mul(const ct_mtx a, const ct_mtx b, ct_mtx out) {
    ct_mtx r; int i, j;
    for (i = 0; i < 4; i++) for (j = 0; j < 3; j++) r[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + (i == 3 ? b[3][j] : 0.f);
    memcpy(out, r, sizeof r);
}
static void point(const float p[3], const ct_mtx m, float o[3]) { int j; for (j = 0; j < 3; j++) o[j] = p[0] * m[0][j] + p[1] * m[1][j] + p[2] * m[2][j] + m[3][j]; }
/* sine and cosine of an angle in degrees.  FSCA knows 65536 steps per turn; the rest e of the angle is put in with sin(a + e) = sin a + e cos a, so the error stays that of a float */
static inline void turn(float deg, float *sn, float *cs) {
#ifdef __sh__
    float x = deg * (65536.f / 360.f), e; int i = (int)x; register float s __asm__("fr2"), c __asm__("fr3");
    e = (x - (float)i) * 9.58737992e-5f;
    __asm__("lds %2,fpul\n\tfsca fpul,dr2" : "=f"(s), "=f"(c) : "r"(i) : "fpul");
    *sn = s + c * e; *cs = c - s * e;
#else
    *sn = sinf(deg * ANG); *cs = cosf(deg * ANG);
#endif
}
static void child(const float deg[3], const float at[3], const ct_mtx parent, ct_mtx out) {      /* Rx * Ry * Rz (0xA9110), then the joint, then the parent */
    float cx, sx, cy, sy, cz, sz; ct_mtx r;
    turn(deg[0], &sx, &cx); turn(deg[1], &sy, &cy); turn(deg[2], &sz, &cz);
    r[0][0] = cy * cz; r[0][1] = cy * sz; r[0][2] = -sy;
    r[1][0] = sx * sy * cz - cx * sz; r[1][1] = sx * sy * sz + cx * cz; r[1][2] = sx * cy;
    r[2][0] = cx * sy * cz + sx * sz; r[2][1] = cx * sy * sz - sx * cz; r[2][2] = cx * cy;
    r[3][0] = at[0]; r[3][1] = at[1]; r[3][2] = at[2]; ct_mul((const float (*)[3])r, parent, out);
}
static float side(float c) { float q = 1.f - c * c; return q > 0 ? sqrtf(q) : 0.f; }

/* 0x923A0: angles are +acos and -acos about Z, so only their cosine and sine are needed.  Out of reach: the game gets NaN -> angle 0 = straight */
void ct_ik2(const ct_mtx *parent, const float at[3], const float target[3], const float pole[3], float l1, float l2, ct_mtx upper, ct_mtx lower) {
    const float (*M)[3] = (const float (*)[3])*parent; float o[3], x[3], y[3], z[3], q[3], d2, d, c, s; int j;
    point(at, M, o);
    for (j = 0; j < 3; j++) { x[j] = target[j] - o[j]; q[j] = pole[j] - o[j]; }           /* parents are rotations, so the frame does not matter */
    d2 = x[0] * x[0] + x[1] * x[1] + x[2] * x[2]; d = sqrtf(d2); if (d < 1e-6f) { d = 1e-6f; }
    for (j = 0; j < 3; j++) x[j] /= d;
    z[0] = x[1] * q[2] - x[2] * q[1]; z[1] = x[2] * q[0] - x[0] * q[2]; z[2] = x[0] * q[1] - x[1] * q[0];
    s = z[0] * z[0] + z[1] * z[1] + z[2] * z[2]; if (s < 1e-12f) { z[0] = M[2][0]; z[1] = M[2][1]; z[2] = M[2][2]; s = 1; }
    s = 1.f / sqrtf(s); for (j = 0; j < 3; j++) z[j] *= s;
    y[0] = z[1] * x[2] - z[2] * x[1]; y[1] = z[2] * x[0] - z[0] * x[2]; y[2] = z[0] * x[1] - z[1] * x[0];
    c = (d2 + l1 * l1 - l2 * l2) / (2.f * l1 * d); s = 0; if (c >= -1.f && c <= 1.f) s = side(c); else c = 1;
    for (j = 0; j < 3; j++) { upper[0][j] = c * x[j] + s * y[j]; upper[1][j] = c * y[j] - s * x[j]; upper[2][j] = z[j]; upper[3][j] = o[j]; }
    c = (d2 - l1 * l1 - l2 * l2) / (2.f * l1 * l2); s = 0; if (c >= -1.f && c <= 1.f) s = -side(c); else c = 1;
    for (j = 0; j < 3; j++) { lower[0][j] = c * upper[0][j] + s * upper[1][j]; lower[1][j] = c * upper[1][j] - s * upper[0][j]; lower[2][j] = z[j]; lower[3][j] = o[j] + l1 * upper[0][j]; }
}

/* ---------------------------------------------------------------- pose */
static const float ZERO[3] = { 0, 0, 0 }, HEAD[3] = { 4.4849f, 0, 0 }, ARM[2][3] = { { 3.6611f, .0560f, -1.7876f }, { 3.6611f, .0560f, 1.7876f } }, LEG[2][3] = { { 1.1603f, .1486f, -1.1764f }, { 1.1603f, .1486f, 1.1764f } };
#define UPPER 2.508f
#define FORE  2.5145f
#define THIGH 4.0510f
#define SHIN  4.2466f
static const float P_FORE[3] = { UPPER, 0, 0 }, P_HAND[3] = { FORE, 0, 0 }, P_SHIN[3] = { THIGH, 0, 0 }, P_FOOT[3] = { SHIN, 0, 0 };
static const ct_mtx IDENT = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, 0 } };
#define C_(m) ((const float (*)[3])(m))
void ct_pose(const float *v, int n, int rig, const ct_mtx *root, ct_mtx M[CT_NODES]) {
    const float (*R)[3] = root ? C_(*root) : IDENT; int k;
    if (n < 30) { for (k = 0; k < CT_NODES; k++) memcpy(M[k], R, sizeof(ct_mtx)); return; }
    child(v + 3, v, R, M[0]); child(v + 6, ZERO, C_(M[0]), M[1]); child(v + 9, HEAD, C_(M[1]), M[2]);
    if (rig == CT_RIG_FK39) {
        for (k = 0; k < 2; k++) { child(v + 12 + 6 * k, ARM[k], C_(M[1]), M[3 + 3 * k]); child(v + 15 + 6 * k, P_FORE, C_(M[3 + 3 * k]), M[4 + 3 * k]); child(ZERO, P_HAND, C_(M[4 + 3 * k]), M[5 + 3 * k]); }
        if (n >= 39) child(v + 24, ZERO, C_(M[0]), M[9]);
        for (k = 0; k < 2 && n >= 39; k++) { child(v + 27 + 6 * k, LEG[k], C_(M[9]), M[10 + 3 * k]); child(v + 30 + 6 * k, P_SHIN, C_(M[10 + 3 * k]), M[11 + 3 * k]); child(ZERO, P_FOOT, C_(M[11 + 3 * k]), M[12 + 3 * k]); }
        return;
    }
    for (k = 0; k < 2; k++) {                                                              /* targets are in the figure frame: bring them through root */
        const float *q = v + 12 + 9 * k; float t[3], p[3]; int b = 3 + 3 * k; point(q + 3, R, t); point(q, R, p);
        ct_ik2((const ct_mtx *)&M[1], ARM[k], t, p, UPPER, FORE, M[b], M[b + 1]); child(q + 6, P_HAND, C_(M[b + 1]), M[b + 2]);
    }
    if (n < 51) return;
    child(v + 30, ZERO, C_(M[0]), M[9]);
    for (k = 0; k < 2; k++) {
        const float *q = v + 33 + 9 * k; float t[3], p[3]; int b = 10 + 3 * k; point(q + 3, R, t); point(q, R, p);
        ct_ik2((const ct_mtx *)&M[9], LEG[k], t, p, THIGH, SHIN, M[b], M[b + 1]); child(q + 6, P_FOOT, C_(M[b + 1]), M[b + 2]);
    }
}
void ct_hands(const float *ch, int n, uint8_t sel[2]) {                                    /* 0x93A0F: value 1..4 within 0.1, else shape 0 */
    int i, k; sel[0] = sel[1] = 0;
    if (n >= 57) for (i = 0; i < 2; i++) for (k = 1; k < 4; k++) if (fabsf(ch[53 + 3 * i] - (float)(k + 1)) < .1f) sel[i] = (uint8_t)k;
}

/* ---------------------------------------------------------------- figures */
typedef char ct_assert_figure[sizeof(ct_figure) == 80 ? 1 : -1]; typedef char ct_assert_motion[sizeof(ct_motion) == 16 ? 1 : -1]; typedef char ct_assert_head[sizeof(ct_mot_header) == 32 ? 1 : -1];
const ct_figure *ct_figure_find(const void *map, size_t size, const char *name) {
    const ct_map_header *h = (const ct_map_header *)map; const ct_figure *f = (const ct_figure *)(const void *)((const uint8_t *)map + sizeof *h); uint32_t i;
    if (size < sizeof *h || h->magic != 0x48435443u || h->version != 1 || h->record_size != sizeof *f || h->count > (size - sizeof *h) / sizeof *f) return NULL;
    for (i = 0; i < h->count; i++) if (!strncmp(f[i].name, name, 8)) return f + i;
    return NULL;
}
int ct_char_open(ct_char *c, const ct_figure *f, const void *pak, size_t size) {
    const ctpk_header_t *h = (const ctpk_header_t *)pak; int i, k, n = 0, miss = 0;
    if (size < sizeof *h || h->magic != CTPK_MAGIC || h->version != CTPK_VERSION || h->file_size > size || h->chunk_dir_offset > size || h->chunk_count > (size - h->chunk_dir_offset) / sizeof(ctpk_dir_t)) return 0;
    c->f = f; c->pak = (const uint8_t *)pak; c->dir = (const ctpk_dir_t *)(const void *)(c->pak + h->chunk_dir_offset);
    for (k = 0; k < (int)h->chunk_count; k++) if (c->dir[k].offset > size || c->dir[k].size > size - c->dir[k].offset) return 0;
    for (i = 0; i < CT_NODES + 8; i++) {
        uint16_t o = i < CT_NODES ? f->node[i] : f->hand[i - CT_NODES]; int16_t r = -1;
        if (o != CT_NO_PART) { for (k = 0; k < (int)h->chunk_count; k++) if (c->dir[k].object_index == o) { r = (int16_t)k; break; } if (r < 0) miss++; else n++; }
        if (i < CT_NODES) c->node[i] = r; else c->hand[i - CT_NODES] = r;
    }
    return miss ? -miss : n;
}
int ct_char_parts(const ct_char *c, const ct_mtx node[CT_NODES], const uint8_t sel[2], uint32_t mask, ct_part out[CT_NODES]) {
    int i, n = 0;
    for (i = 0; i < CT_NODES; i++) {
        int k = c->node[i];
        if (k < 0 && (i == 5 || i == 8)) k = c->hand[(i == 8 ? 4 : 0) + (sel ? sel[i == 8] & 3 : 0)];
        if (k < 0 || !(mask >> i & 1)) continue;
        out[n].dir = c->dir + k; out[n].chunk = (const ctpk_chunk_t *)(const void *)(c->pak + c->dir[k].offset); out[n++].node = &node[i];
    }
    return n;
}
#ifdef __sh__
__attribute__((section(".text.hot.draw")))      /* CD_NEAR of citydraw.h */
#endif
void ct_part_matrix(const ct_part *p, ct_mtx out) {
    const float (*N)[3] = C_(*p->node); float s = p->dir->scale, t[3]; int i, j;
    point(p->dir->origin, N, t);
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) out[i][j] = N[i][j] * s;
    for (j = 0; j < 3; j++) out[3][j] = t[j];
}

/* ---------------------------------------------------------------- in the car */
static const float SEAT_D[CT_CARS][3] = {                                                  /* 0x8D1FE.. */
    { 4.36f, 0, -2.766399f }, { 4.36f, 0, -.355799f }, { 4.36f, 1.21f, 1.5054f }, { 4.36f, 0, -.2674f }, { 4.36f, 0, -1.138f }, { 4.36f, 0, -1.138f }, { 4.36f, 0, -1.138f }, { 4.36f, 1.21f, -2.396f },
    { 4.36f, 0, -1.136f }, { 4.36f, 0, -.246f }, { 4.36f, 0, -1.796f }, { 4.36f, 1.21f, .604f }, { 0, 0, -.2085f }, { 0, 0, -20.f }, { 0, 0, 8.5f } };
static const float SEAT_P[CT_CARS][3] = {                                                  /* 0x1B4E48: height, rear z, front z */
    { 0.f, -11.6064f, -2.7664f },
    { 0.f, -9.1958f, -0.3558f },
    { 1.21f, -7.3346f, 1.5054f },
    { 0.f, -9.1074f, -0.2674f },
    { 0.f, -9.978f, -1.138f },
    { 0.f, -9.978f, -1.138f },
    { 0.f, -9.978f, -1.138f },
    { 1.21f, -11.236f, -2.396f },
    { 0.f, -9.976f, -1.136f },
    { 0.f, -9.086f, -0.246f },
    { 0.f, -10.636f, -1.796f },
    { 1.21f, -8.236f, 0.604f },
    { 0.f, -17.52f, -8.68f },
    { 0.f, -3.24f, 5.6f },
    { 0.f, -17.52f, -8.68f }
};
static void turned(float x, float y, float z, ct_mtx m) { memset(m, 0, sizeof(ct_mtx)); m[0][0] = m[2][2] = -1.f; m[1][1] = 1.f; m[3][0] = x; m[3][1] = y; m[3][2] = z; }
void ct_driver_seat(int car, int driver, ct_mtx out) {                                     /* 0x8D4A0: half turn about Y, then the seat; driver 11 sits 0.5 lower (0x8C790) */
    if (car < 0 || car >= CT_CARS) car = 0;
    turned(SEAT_D[car][0], SEAT_D[car][1] - (driver == 11 && car < 12 ? .5f : 0.f), SEAT_D[car][2], out);
}
void ct_passenger_seat(int car, int seat, ct_mtx out) {
    static const float X[6] = { 0, -5.f, 5.f, -4.f, -3.f, 3.f };
    if (car < 0 || car >= CT_CARS) car = 0;
    if (seat < 0 || seat > 5) seat = 0;
    turned(X[seat], SEAT_P[car][0], SEAT_P[car][seat == 3 ? 2 : 1], out); if (car == 13) { out[0][0] = out[2][2] = 1.f; }      /* 0x977F4 */
}
float ct_steer_time(int steer, int reverse) {                                              /* 0x8CB30, 0x8CB80 */
    float t = reverse ? 30.f - (float)steer * .0068934f : 20.f - (float)steer * .0045956f, hi = reverse ? 58.9f : 38.9f;
    return t > hi ? hi : t < .1f ? .1f : t;
}
