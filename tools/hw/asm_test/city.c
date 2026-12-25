/* city.c - src/dc/render_opt/citydraw.c: the C branch, compiled here, against the assembly in the console program */
#define CD_AS_CONSOLE 1
#include "../../../src/dc/render_opt/citydraw.c"
#include "asm.h"
uint8_t host_sq[32]; float (*host_m)[4]; static float hm[4][4];
static uint32_t tw[1 << 19]; static int ntw;
void pvr_dr_commit(void *p) { memcpy(tw + ntw * 8, p, 32); ntw++; }
#define HOT_SIZE 0xf20
static uint32_t HOT;                                    /* cd_hot of the console: 32-bit pointers, so field by field */
enum { H_SENT = 0, H_DR = 0x28, H_EYE = 0x2c, H_FAR = 0x5c, H_HDR = 0x60, H_LIT = 0x70, H_MX = 0x7c, H_VIEW = 0xa0, H_SEEN = 0xe0, H_NV = 0x2e0, H_NEARS = 0x2e4, H_RUN = 0x2e8 };
#define KA (FREE + 0x1000)
#define VA (FREE + 0x40000)
#define EA (FREE + 0x100)
#define RA (FREE + 0x200)
static uint32_t f_[12]; enum { FAST, FASTC, SCAN, EDGE, EDGEC, PICK, SLOW, MATRIX, INDEXED, DRAW };
static const char *const NAME[] = { "_fast", "_fast.constprop.0", "_scan", "_scan_edge", "_scan_edge_c", "_pick", "_slow", "_cd_matrix", "_cd_indexed", "_cd_draw_chunk" };
static double dm[4][4];                                 /* the matrix in double, from the same floats */

static void push(void) {
    uint8_t *h = at(HOT); memset(h, 0, HOT_SIZE); memcpy(h, &cd_stat, 40); W32(HOT + H_DR) = rn() & 32; memcpy(h + H_EYE, eye, 48); memcpy(h + H_FAR, &far_dist, 4); memcpy(h + H_HDR, last_hdr, 16);
    int32_t q[3] = { lit, odd, sum }; memcpy(h + H_LIT, q, 12); memcpy(h + H_MX, &cd_hot.h.margin_x, 20); int32_t c = cd_hot.h.cull; memcpy(h + 0x90, &c, 4); memcpy(h + 0x94, &cd_hot.h.zone, 4); memcpy(h + 0x98, &cd_hot.h.near_w, 4); memcpy(h + H_VIEW, view_m, 64);
    writes(HOT, HOT_SIZE);
}
static void mat(void) { memcpy(xf_in, hm, 64); for(int i = 0; i < 16; i++) dm[i / 4][i % 4] = hm[i / 4][i % 4]; }
static void basis(float yaw, float pitch, float f[3], float r[3], float u[3]) {      /* rgt = fwd x up */
    float sy = sinf(yaw), cy = cosf(yaw), sp = sinf(pitch), cp = cosf(pitch); f[0] = sy * cp; f[1] = sp; f[2] = cy * cp; u[0] = -sy * sp; u[1] = cp; u[2] = -cy * sp;
    r[0] = f[1] * u[2] - f[2] * u[1]; r[1] = f[2] * u[0] - f[0] * u[2]; r[2] = f[0] * u[1] - f[1] * u[0];
}
static void camera(const float e[3], float yaw, float pitch, float far) { float f[3], r[3], u[3]; basis(yaw, pitch, f, r, u); cd_begin(e, f, r, u, far); }
static const float ONE[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
static float g_e[3], g_s;                               /* eye in chunk units, scale */
/* any placement; exact: whole numbers, so that points can lie exactly on the near plane */
static void place(int exact) {
    float e[3], p[3], m[3][3]; static const float SC[4] = { 1, .5f, .25f, .125f }; host_m = hm; cd_cull = 3; cd_min_px = rn() % 4 ? .5f : 0; cd_detail_far = rn() % 4 ? 900.0f : -1.0f; cd_near = exact || rn() % 2 ? 4.0f : rf(.3f, 4); cd_view_angle(rn() % 3 ? 60.0f : rf(10, 110));
    for(int i = 0; i < 3; i++) { e[i] = exact ? ri(-200, 200) : rf(-9000, 9000); p[i] = exact ? ri(-200, 200) : e[i] + rf(-2500, 2500); }
    if(rn() % 16 == 0) e[ri(0, 2)] = -0.0f; if(rn() % 16 == 0) { fi_t d; d.i = 0x80000001u + rn() % 0x7fffff; e[ri(0, 2)] = d.f; }
    g_s = exact ? SC[rn() & 3] : rf(.01f, 1.0f); memcpy(m, ONE, 36);
    if(exact) { static const float F[4][3] = { { 0, 0, 1 }, { 1, 0, 0 }, { 0, 0, -1 }, { -1, 0, 0 } }; const float *f = F[rn() & 3]; float r[3] = { -f[2], 0, f[0] }, u[3] = { 0, 1, 0 }; cd_begin(e, f, r, u, ri(100, 3000)); }
    else { camera(e, rf(-3.2f, 3.2f), rf(-1.5f, 1.5f), rn() & 1 ? 1e9f : rf(300, 4000)); if(rn() & 1) anyrot(m); }
    cd_matrix(m, p, g_s); mat(); float o[3] = { eye[0] - p[0], eye[1] - p[1], eye[2] - p[2] }, k = 1.0f / g_s; for(int i = 0; i < 3; i++) g_e[i] = dot3(o, m[i]) * k;
    cd_hot.h.zone = rn() % 3 ? 0xffff : 1u << (rn() & 15);
}

/* ---- cd_matrix */
static void t_matrix(int n) {
    for(int i = 0; i < n; i++) {
        float m[3][3], p[3], s; place(0); anyrot(m); if(i % 7 == 0) for(int k = 0; k < 9; k++) m[k / 3][k % 3] = rf(-3, 3); s = i % 5 == 0 ? 1.0f : rf(.001f, 4);
        for(int k = 0; k < 3; k++) p[k] = eye[k] + (i % 9 == 0 ? 0 : rf(-1e4f, 1e4f)); if(i % 11 == 0) p[0] = -0.0f;
        cd_matrix((const float (*)[3])m, p, s); memcpy(at(RA), m, 36); memcpy(at(EA), p, 12); push(); reads(RA, 36); reads(EA, 12); r_in[4] = RA; r_in[5] = EA; farg(0, s); if(!go("cd_matrix", f_[MATRIX], 0, 0)) continue;
        for(int c = 0; c < 4; c++) for(int j = 0; j < 4; j++) {
            const float *a = c < 3 ? m[c] : p; double big = 0, v = 0, k = c < 3 ? s : 1; for(int q = 0; q < 3; q++) { double t = (c < 3 ? a[q] : (double)p[q] - eye[q]) * view_m[q][j] * k; v += t; big = fmax(big, fabs(t) + (c < 3 ? 0 : fabs(view_m[q][j] * eye[q]) * .06)); }
            float g = xf_out[c * 4 + j].f; double er = fabs(g - v) / (big * TOL + 1e-30); worst("cd_matrix", er); if(!(er <= 1)) bad("cd_matrix", "element %d %d: %g, not %g", c, j, g, v);
            if(j == 2 && g != 0) bad("cd_matrix", "third column is not 0"); if(fabs(hm[c][j] - v) > big * TOL + 1e-30) bad("cd_matrix", "C version off");
        }
        ok("cd_matrix", 1, 0);
    }
}

/* ---- vertices */
static ctpk2_vertex_t V2[70000];
static void t_vertex(const char *who, const uint32_t *g, const int16_t xyz[3], uint32_t cmd, uint32_t argb, float u, float v, float zk) {
    double c[4], big[4]; for(int j = 0; j < 4; j++) { c[j] = dm[3][j]; big[j] = fabs(dm[3][j]); for(int q = 0; q < 3; q++) { double t = xyz[q] * dm[q][j]; c[j] += t; big[j] = fmax(big[j], fabs(t)); } }
    fi_t a, b; a.f = u; b.f = v; if(g[0] != cmd || g[6] != argb || (g[4] != a.i && !(fabsf(u) < 1e-37f)) || (g[5] != b.i && !(fabsf(v) < 1e-37f))) { bad(who, "command %08x %08x  uv %08x %08x / %08x %08x  colour %08x %08x", g[0], cmd, g[4], a.i, g[5], b.i, g[6], argb); return; }
    double w = fabs(c[3]); if(w < big[3] * 1e-4 || w < 1e-15) return; float o[3]; memcpy(o, g + 1, 12);
    double ew = big[3] / w * TOL + TOL; for(int j = 0; j < 2; j++) { double want = c[j] / w, tol = big[j] / w * TOL + fabs(want) * ew, er = fabs(o[j] - want) / (tol + 1e-30); worst(who, er); if(!(er <= 2)) { bad(who, "%c is %.9g, not %.9g (W %g)", "xy"[j], o[j], want, c[3]); return; } }
    double er = fabs(o[2] - zk / w) / (zk / w * ew); worst(who, er); if(!(er <= 2)) bad(who, "z is %.9g, not %.9g", o[2], zk / w);
}
static void rvert(ctpk2_vertex_t *v, int n) { for(int i = 0; i < n; i++) { uint32_t x[4] = { rn(), rn(), rn(), rn() }; memcpy(v + i, x, 16); if(rn() % 8 == 0) v[i].x = -32768; if(rn() % 8 == 0) v[i].y = 32767; if(rn() % 8 == 0) v[i].z = 0; v[i].cmd = rn() % 5 ? 0xE000 : 0xF000; } }
static void t_fast(int n) {
    for(int i = 0; i < n; i++) {
        place(rn() % 4 == 0); int np = i % 3 == 0 ? 1 : ri(1, 12), total = 0, off = 4 * (rn() & 3); struct { uint32_t v, n; } r[16]; struct { const ctpk2_vertex_t *v; int n; } t[16]; rvert(V2, 600);
        for(int k = 0; k < np; k++) { int c = i < 200 ? 2 + i % 9 : ri(2, 40), a = ri(0, 550); r[k].v = VA + off + a * 16; r[k].n = c; t[k].v = V2 + a; t[k].n = c; total += c; }
        /* the end of the table: v = where to read ahead */ r[np].v = VA; r[np].n = 0; memcpy(at(VA + off), V2, 600 * 16);
        float us = pow2f(ri(-12, 2)), vs = pow2f(ri(-12, 2)), zk = 1.0f + ri(0, 16) * .0004f;
        for(int v = 0; v < 2; v++) {
            const char *who = v ? "fast.constprop" : "fast"; if(!f_[v ? FASTC : FAST]) continue; push(); uint32_t dr = W32(HOT + H_DR), ra = v ? HOT + H_RUN : RA; memcpy(at(ra), r, 8 * (np + 1)); if(!v) reads(RA, 8 * (np + 1)); reads(VA + off, 600 * 16);
            if(v) r_in[4] = total; else r_in[4] = RA, r_in[5] = total; farg(0, us); farg(1, vs); farg(2, zk); if(!go(who, f_[v ? FASTC : FAST], 0, 1)) continue;
            if(nshot != total) { bad(who, "%d vertices, not %d", nshot, total); continue; }
            uint32_t d2 = W32(HOT + H_DR); if(d2 != (dr ^ (total & 1 ? 32 : 0)) || d2 != last_queue) bad(who, "wrong store queue at the end");
            const uint32_t *g = shot; for(int k = 0; k < np; k++) for(int q = 0; q < t[k].n; q++, g += 8) { const ctpk2_vertex_t *p = t[k].v + q; int16_t xyz[3] = { p->x, p->y, p->z }; t_vertex(who, g, xyz, (uint32_t)p->cmd << 16, p->argb, p->u * us, p->v * vs, zk); }
            ok(who, total, 0);
        }
    }
}
static void t_indexed(int n) {
    static ctpk_vertex_t vb[700]; static uint16_t ix[512];
    for(int i = 0; i < n; i++) {
        place(rn() % 4 == 0); int c = i < 40 ? i / 2 : ri(2, 300), nv = ri(3, 600), off = 4 * (rn() & 3), oi = 2 * (rn() & 1); for(int k = 0; k < nv; k++) { uint32_t x[4] = { rn(), rn(), rn(), rn() }; memcpy(vb + k, x, 16); }
        for(int k = 0; k < c; k++) ix[k] = ri(0, nv - 1) | (rn() % 4 ? 0 : 0x8000); memcpy(at(VA + off), vb, nv * 16); memcpy(at(KA + oi), ix, c * 2);
        float us = pow2f(ri(-12, 2)), vs = pow2f(ri(-12, 2)), zk = 1.0f + ri(0, 16) * .0004f, u0 = i % 4 == 0 ? rf(-1, 1) : 0, v0 = i % 4 < 2 ? rf(-1, 1) : 0; if(i % 8 == 3) u0 = -0.0f;
        cd_stat.sent = ri(0, 100); push(); uint32_t dr = W32(HOT + H_DR); reads(VA + off, nv * 16); reads(KA + oi, c * 2); r_in[4] = VA + off; r_in[5] = KA + oi; r_in[6] = c; farg(0, us); farg(1, vs); farg(2, zk); farg(3, u0); farg(4, v0);
        if(!go("cd_indexed", f_[INDEXED], 0, 1)) continue; int want = c < 2 ? 0 : c;       /* fewer than two: nothing is drawn (the C version would send one) */
        if(nshot != want || (int)W32(HOT) != cd_stat.sent + want) { bad("cd_indexed", "%d vertices, counted %d, not %d", nshot, W32(HOT) - cd_stat.sent, want); continue; }
        if(want) { uint32_t d2 = W32(HOT + H_DR); if(d2 != (dr ^ (c & 1 ? 32 : 0)) || d2 != last_queue) bad("cd_indexed", "wrong store queue at the end"); }
        const uint32_t *g = shot; for(int k = 0; k < want; k++, g += 8) { const ctpk_vertex_t *p = vb + (ix[k] & CTPK_INDEX_MASK); int16_t xyz[3] = { p->x, p->y, p->z }; t_vertex("cd_indexed", g, xyz, ix[k] & 0x8000 ? 0xf0000000u : 0xe0000000u, CTPK_ARGB(p), p->u * us + u0, p->v * vs + v0, zk); }
        ok("cd_indexed", want, 0);
    }
}

/* ---- clusters */
static uint8_t cls[2][300]; static double marg[300];
static double rel(double a, double b, double size) { return fabs(a - b) / (size + 1e-300); }
static void margins(const ctpk2_cluster_t *k, int nc, const float e[3], float s, int edge) {      /* how near is the nearest decision of every cluster */
    const double mx = cd_hot.h.margin_x * (double)s, my = cd_hot.h.margin_y * (double)s, big = cd_hot.h.min_px > 0 ? s * (double)cd_hot.h.focal / cd_hot.h.min_px : 1e30;
    for(int i = 0; i < nc; i++, k++) {
        double v[3], d = -127.0 * k->offset, A = 127.0 * k->offset, l = 0, t = k->spread * (127.0 / 255.0); for(int j = 0; j < 3; j++) { v[j] = (double)k->center[j] - e[j]; double q = v[j] * k->n[j]; d += q; A = fmax(A, fabs(q)); l += v[j] * v[j]; }
        l = t * sqrt(l); marg[i] = rel(d, l, fmax(fmax(A, l), fabs(d))); if(!edge) continue;
        double c[4], S[4]; for(int j = 0; j < 4; j++) { c[j] = dm[3][j]; S[j] = fabs(dm[3][j]); for(int q = 0; q < 3; q++) { double x = k->center[q] * dm[q][j]; c[j] += x; S[j] = fmax(S[j], fabs(x)); } }
        double r = k->radius, w = c[3], ax = 320 * w, ay = 240 * w, sx = S[0] + 320 * S[3] + r * mx, sy = S[1] + 240 * S[3] + r * my;
        marg[i] = fmin(marg[i], fmin(rel(fabs(c[0] - ax), ax + r * mx, sx), rel(fabs(c[1] - ay), ay + r * my, sy))); marg[i] = fmin(marg[i], fmin(rel(w, r * big, S[3] + fabs(r * big)), fmin(rel(w - r * s, NEAR_W, S[3] + r * s), rel(w + r * s, NEAR_W, S[3] + r * s))));
    }
}
/* table -> what became of every cluster; checks that it is the table the C version would write for that */
static int classes(const char *who, const ctpk2_cluster_t *k, int nc, const int (*r)[2], int nr, int nv, int near, int join, uint8_t *o) {
    int a = 0, q = 0, all = 0, nn = 0; memset(o, 0, nc);
    for(int i = 0; i < nr; i++) {
        while(q < nc && a < r[i][0]) a += k[q++].vertex_count;
        int left = r[i][1] < 0 ? -r[i][1] : r[i][1], c0 = q; if(q == nc || a != r[i][0] || !left) { bad(who, "entry %d does not begin at a cluster", i); return 0; }
        if(join && i && r[i][1] > 0 && r[i - 1][1] > 0 && r[i - 1][0] + r[i - 1][1] == a) { bad(who, "neighbours are not joined"); return 0; }
        all += left; while(q < nc && left > 0) { left -= k[q].vertex_count; a += k[q].vertex_count; o[q++] = r[i][1] < 0 ? 2 : 1; } if(left || (r[i][1] < 0 && q != c0 + 1)) { bad(who, "entry %d does not end at a cluster", i); return 0; } if(r[i][1] < 0) nn = 1;
    }
    if(all != nv) { bad(who, "%d vertices counted, not %d", nv, all); return 0; } if(!near != !nn) { bad(who, "nears wrong"); return 0; } return 1;
}
static int soft_here;
static void one_scan(const char *who, const ctpk2_cluster_t *k, int nc, const float e[3], float s, int edge, int exact) {
    const int join = !edge || (edge == 1 && cd_hot.h.cull == 3) || rn() % 2;      /* edge = 2: the C version as the console has it */
    const ctpk2_vertex_t *vh = (const ctpk2_vertex_t *)(uintptr_t)0x100000000ull; static int r[300][2]; int off = 4 * (rn() & 3), odds = 0; if(nc < 1 || nc > MAX_RUNS) return;
    memcpy(at(KA + off), k, nc * 16); memcpy(at(EA), e, 12); push(); W32(HOT + H_NEARS) = rn(); W32(HOT + H_NV) = rn(); reads(KA + off, nc * 16); reads(EA, 12); r_in[4] = KA + off; r_in[5] = nc; r_in[6] = VA; r_in[7] = EA; stk_in[0] = join; if(edge) farg(0, s);
    if(!go(who, f_[edge > 1 ? EDGEC : edge ? EDGE : SCAN], 0, 1)) return;
    int n = (int)(r_out[0] - HOT - H_RUN) / 8; if(n < 0 || n > nc) { bad(who, "table of %d", n); return; } for(int i = 0; i < n; i++) { r[i][0] = (int)(W32(HOT + H_RUN + i * 8) - VA) / 16; r[i][1] = (int)W32(HOT + H_RUN + i * 8 + 4); }
    if(!classes(who, k, nc, (const int (*)[2])r, n, W32(HOT + H_NV), W32(HOT + H_NEARS), join, cls[0])) return;
    run_t *end = edge ? scan_edge(k, nc, vh, e, s, join) : scan(k, nc, vh, e); n = end - runs; for(int i = 0; i < n; i++) { r[i][0] = runs[i].v - vh; r[i][1] = runs[i].n; }
    if(!classes(who, k, nc, (const int (*)[2])r, n, nverts, nears, join, cls[1])) return;
    if(memcmp(cls[0], cls[1], nc)) { margins(k, nc, e, s, edge); for(int i = 0; i < nc; i++) if(cls[0][i] != cls[1][i]) { if(marg[i] > TOL || (exact && noise == 0 && cls[0][i] + cls[1][i] == 3)) bad(who, "cluster %d of %d: %d, C says %d (margin %.2g)", i, nc, cls[0][i], cls[1][i], marg[i]); else odds++; } }
    soft_here += odds; ok(who, nc, odds);
}
static void rcluster(ctpk2_cluster_t *k, int n, int exact) {
    for(int i = 0; i < n; i++, k++) {
        for(int j = 0; j < 3; j++) { k->center[j] = exact ? ri(-400, 400) : rn() % 3 ? ri(-3000, 3000) + (int)fmaxf(-29000, fminf(29000, g_e[j])) : (int16_t)rn(); k->n[j] = ri(-128, 127); if(rn() % 6 == 0) k->n[j] = 0; }
        k->radius = exact ? ri(0, 100) : rn() % 8 ? ri(0, 2500) : rn(); k->spread = rn() % 4 ? ri(0, 120) : rn() & 1 ? 0 : 255; k->offset = rn() % 3 ? ri(0, 200) : rn(); k->vertex_count = rn() % 9 ? ri(3, 60) : ri(1, 1200);
        if(rn() % 5 == 0) { k->n[0] = k->n[1] = k->n[2] = 0; k->spread = 255; k->offset = 0; }
    }
}
static void t_scan(int n) {
    static ctpk2_cluster_t k[256];
    for(int i = 0; i < n; i++) {
        int exact = i % 3 == 0; place(exact); int nc = i < 60 ? 1 + i / 6 : i % 50 == 0 ? 256 : ri(1, 40); rcluster(k, nc, exact); if(i % 25 == 7) cd_hot.h.cull = i & 2;
        if(exact) for(int q = 0; q < nc; q++) if(rn() & 1) {      /* onto the near plane, touching it from the front, from behind */
            int a = fabs(dm[0][3]) > 0 ? 0 : 2, want = rn() % 3; double w = NEAR_W + (want == 0 ? 0 : want == 1 ? k[q].radius : -(int)k[q].radius) * (double)g_s, c = (w - dm[3][3]) / dm[a][3]; if(c == floor(c) && fabs(c) < 32000) k[q].center[a] = (int16_t)c; }
        if(i % 97 == 5) { static const float W[6] = { 1e15f, -1e15f, 1e-40f, -0.0f, 65536, 1e8f }; g_e[ri(0, 2)] = W[rn() % 6]; one_scan("scan", k, nc, g_e, g_s, 0, 0); continue; }      /* numbers no picture has */
        one_scan("scan", k, nc, g_e, g_s, 0, exact); one_scan("scan_edge", k, nc, g_e, g_s, 1, exact); if(f_[EDGEC] && i % 5 == 0) one_scan("scan_edge_c", k, nc, g_e, g_s, 2, exact);
    }
}

/* ---- meshes */
static void one_pick(const ctpk2_mesh_t *m, int n, float s, int exact) {
    int off = 4 * (rn() & 3), odds = 0; static uint8_t a[2][CD_SEEN]; if(n < 1 || n > MAX_SEEN) return; memcpy(at(KA + off), m, n * 32); push(); reads(KA + off, n * 32); r_in[4] = KA + off; r_in[5] = n; farg(0, s); if(!go("pick", f_[PICK], 0, 1)) return;
    memset(a, 0, sizeof(a)); int c = r_out[0], last = -1; if(c < 0 || c > n) { bad("pick", "%d of %d", c, n); return; }
    for(int i = 0; i < c; i++) { int q = (int)(W32(HOT + H_SEEN + i * 8) - KA - off) / 32, in = W32(HOT + H_SEEN + i * 8 + 4); if(q <= last || q >= n || (in != 0 && in != 1)) { bad("pick", "table"); return; } last = q; a[0][q] = 1 + in; }
    c = pick(m, n, s); for(int i = 0; i < c; i++) a[1][seen[i].m - m] = 1 + !!seen[i].in;
    for(int i = 0; i < n; i++) if(a[0][i] != a[1][i]) {
        double x[4], S[4], r = m[i].radius, mx = (double)cd_hot.h.margin_x * s, my = (double)cd_hot.h.margin_y * s, big = cd_hot.h.min_px > 0 ? (double)s * cd_hot.h.focal / cd_hot.h.min_px : 1e30; for(int j = 0; j < 4; j++) { x[j] = dm[3][j]; S[j] = fabs(x[j]); for(int q = 0; q < 3; q++) { double t = m[i].center[q] * dm[q][j]; x[j] += t; S[j] = fmax(S[j], fabs(t)); } }
        double w = x[3], ax = 320 * w, ay = 240 * w, dx = fabs(x[0] - ax), dy = fabs(x[1] - ay), sx = S[0] + 320 * S[3] + r * mx, sy = S[1] + 240 * S[3] + r * my, sw = S[3] + r * s, g = fmin(rel(dx, ax + r * mx, sx), rel(dy, ay + r * my, sy)); g = fmin(g, fmin(rel(dx, ax - r * mx, sx), rel(dy, ay - r * my, sy)));
        g = fmin(g, fmin(rel(w, r * big, S[3] + r * big), fmin(rel(w + r * s, NEAR_W, sw), rel(w - r * s, NEAR_W, sw)))); g = fmin(g, fmin(rel(w - r * s, far_dist, sw), rel(w - r * s, cd_hot.h.detail, sw)));
        if(g > TOL) bad("pick", "mesh %d of %d: %d, C says %d (margin %.2g)", i, n, a[0][i], a[1][i], g); else odds++; }
    (void)exact; soft_here += odds; ok("pick", n, odds);
}
static void t_pick(int n) {
    static ctpk2_mesh_t m[64];
    for(int i = 0; i < n; i++) {
        int exact = i % 3 == 0; place(exact); if(i % 10 == 0) cd_hot.h.cull = 0; int c = i < 40 ? 1 + i / 8 : ri(1, 64);
        for(int k = 0; k < c; k++) { uint32_t x[8]; for(int j = 0; j < 8; j++) x[j] = rn(); memcpy(m + k, x, 32); for(int j = 0; j < 3; j++) m[k].center[j] = exact ? ri(-400, 400) : ri(-4000, 4000) + (int)fmaxf(-28000, fminf(28000, g_e[j])); m[k].radius = exact ? ri(0, 200) : ri(0, 5000); m[k].tsp = rn() % 3 ? rn() : (uint32_t)DETAIL << 26 | (rn() & 0x3ffffff);
            if(exact && rn() & 1) { int a = fabs(dm[0][3]) > 0 ? 0 : 2; double w = NEAR_W + (rn() & 1 ? 1 : -1) * (int)m[k].radius * (double)g_s, q = (w - dm[3][3]) / dm[a][3]; if(q == floor(q) && fabs(q) < 32000) m[k].center[a] = (int16_t)q; } }
        one_pick(m, c, g_s, exact);
    }
}

/* How far the C version itself moves when every number of the matrix is wrong by 2^-22 of itself: at a cut edge, where a difference of two distances divides, much further than the error put in */
static float *sens; static long n_sens;
/* ---- streams: header, vertices, .. ; the word behind the colour counts only when the header asks for it */
static int same(const char *who, int nt, int quiet, double loose) {
    if(nshot != nt) { if(!quiet) bad(who, "%d entries, C sends %d", nshot, nt); return 0; } int offs = 0;
    for(int i = 0; i < nt; i++) {
        const uint32_t *g = shot + i * 8, *t = tw + i * 8; int head = (t[0] >> 29) == 4; if(head) offs = t[0] >> 2 & 1;
        for(int j = 0; j < 8; j++) { if(g[j] == t[j]) continue; if(!head && j == 7 && !offs) continue;
            if(!head && j >= 1 && j <= 5) { float a, b, w; memcpy(&a, g + j, 4); memcpy(&b, t + j, 4); memcpy(&w, t + 3, 4); double tol = (noise > 0 ? loose : 1) * (j < 3 ? .02 + fabs(b) * 1e-5 : j == 3 ? 1e-5 * fabs(b) : 1e-4 + 1e-4 * fabs(b)); if(sens) tol += 8 * sens[i * 8 + j]; if(j < 3 && !quiet) { double er = fabs(a - b) / tol; worst(who, er); } if(fabs(a - b) <= tol) continue; }
            if(head && j >= 4 && t[0] & 0x20) { float a, b; memcpy(&a, g + j, 4); memcpy(&b, t + j, 4); if(fabsf(a - b) <= 1e-6f) continue; }       /* colour of the polygon */
            if(!head && j >= 6) { int d = 0; for(int q = 0; q < 32; q += 8) { int x = (int)(g[j] >> q & 255) - (int)(t[j] >> q & 255); if(abs(x) > d) d = abs(x); } float a, b; memcpy(&a, g + j, 4); memcpy(&b, t + j, 4); if(sens && d <= 1 + 8 * sens[i * 8 + j]) continue; if(d <= 1 || fabsf(a - b) < 1e-3f) continue; }      /* colour at a cut edge */
            if(!quiet) bad(who, "entry %d of %d word %d: %08x, C %08x", i, nt, j, g[j], t[j]); return 0; }
    }
    return 1;
}
/* the table inside slow_strips(): found among its constants */
static void slow_table(void) {
    static uint32_t t; uint32_t f = symb("_slow_strips", NEAREST_TO); if(!t) for(uint32_t a = f; a < f + sym_size(f); a += 4) { uint32_t q = W32(a & ~3u); if(q > 0x8c100000u && q < 0x8d000000u && sym_size(q) == MAX_STRIP * sizeof(cv_t)) t = q; }
    if(t) writes(t, MAX_STRIP * sizeof(cv_t)); else bad("slow", "table of slow_strips() not found");
}
/* not the same in noise mode: is it within 8 times of what C does by itself?  again(q): C once more with other small errors */
static int moved(const char *who, void (*again)(void)) {
    static float se[sizeof(tw) / 4]; static uint32_t t0[sizeof(tw) / 4]; int n0 = ntw; memcpy(t0, tw, n0 * 32); memset(se, 0, n0 * 32);
    for(int q = 0; q < 32; q++) { ntw = 0; cd_stat.sent = 0; again(); if(ntw != n0) continue;
        for(int j = 0; j < n0 * 8; j++) if(j % 8) { float d = 0; if(j % 8 < 6) { float a, b; memcpy(&a, tw + j, 4); memcpy(&b, t0 + j, 4); d = fabsf(a - b); } else for(int k = 0; k < 32; k += 8) d = fmaxf(d, abs((int)(tw[j] >> k & 255) - (int)(t0[j] >> k & 255))); se[j] = fmaxf(se[j], d); } }
    memcpy(tw, t0, n0 * 32); ntw = n0; sens = se; int o = same(who, ntw, 0, 20); sens = NULL; n_sens++; return o;
}
static struct { int c, l; float us, vs, zk, h[16]; const void *k; float m[3][3], p[3], s; } ag;
#define EPS (1 + rf(-1, 1) * 2.4e-7f)
static void again_slow(void) { for(int j = 0; j < 16; j++) ((float *)hm)[j] = ag.h[j] * EPS; slow(V2, ag.c, ag.us, ag.vs, ag.zk, 1 << 20); }
static void again_draw(void) { float m[3][3], p[3]; for(int j = 0; j < 9; j++) m[0][j] = ag.m[0][j] * EPS; for(int j = 0; j < 3; j++) p[j] = eye[j] + (ag.p[j] - eye[j]) * EPS; cd_draw_chunk(ag.k, ag.l, (const float (*)[3])m, p, ag.s, 1 << 20); }
/* strips across the near plane */
static void t_slow(int n) {
    for(int i = 0; i < n; i++) {
        int exact = i % 3 == 0, c = 0, ns = ri(1, 12), off = 4 * (rn() & 3); place(exact); for(int k = 0; k < ns; k++) { int l = i < 60 ? 3 + i % 3 : ri(3, rn() % 8 ? 12 : 128); rvert(V2 + c, l); int where = rn() % 4;
            for(int q = 0; q < l; q++) { ctpk2_vertex_t *p = V2 + c + q; int16_t *x = &p->x; for(int j = 0; j < 3; j++) { x[j] = exact ? ri(-100, 100) : ri(-300, 300) + (int)fmaxf(-30000, fminf(30000, g_e[j])); } p->u = ri(-2000, 2000); p->v = ri(-2000, 2000);
                int a = 0; for(int j = 1; j < 3; j++) if(fabs(dm[j][3]) > fabs(dm[a][3])) a = j; double w = 0; for(int j = 0; j < 4; j++) if(j != a) w += (j < 3 ? x[j] : 1) * dm[j][3];
                double t = where == 0 ? rf(5, 500) : where == 1 ? rf(-500, 3) : where == 2 && exact ? NEAR_W : rf(-100, 100), z = (t - w) / dm[a][3]; if(fabs(z) < 32700) x[a] = (int16_t)lrint(z); p->cmd = q == l - 1 ? 0xF000 : 0xE000; }
            c += l; }
        int border = 0; for(int k = 0; k < c; k++) { double w = dm[3][3], S = fabs(w); int16_t *x = &V2[k].x; for(int j = 0; j < 3; j++) { w += x[j] * dm[j][3]; S = fmax(S, fabs(x[j] * dm[j][3])); } double g = rel(w, NEAR_W, S); if(g < TOL && (g > 0 || noise > 0)) border = 1; }
        memcpy(at(VA + off), V2, c * 16); float us = 1 / 256.f, vs = 1 / 512.f, zk = 1; int cap = i % 5 ? 1 << 20 : ri(10, 200); li_wet = wet = 0; lit = i % 7 == 1; odd = i % 7 == 2 ? 2 : 0; sum = i % 7 == 2 ? 1 + i % 2 : 0; li_on = 0;
        if(lit) for(int k = 0; k < c; k++) { float f = rf(0, 1); memcpy(&V2[k].argb, &f, 4); } memcpy(at(VA + off), V2, c * 16);
        cd_stat.sent = 0; push(); reads(VA + off, c * 16); slow_table(); r_in[4] = VA + off; r_in[5] = c; r_in[6] = cap; farg(0, us); farg(1, vs); farg(2, zk);
        if(!go("slow", f_[SLOW], 0, 1)) { lit = odd = sum = 0; continue; }
        if((int)W32(HOT) != nshot || nshot > cap) bad("slow", "counted %d, shot %d, limit %d", W32(HOT), nshot, cap);
        ntw = 0; cd_stat.sent = 0; slow(V2, c, us, vs, zk, 1 << 20); int ok_ = 1; if(cap > 100000) { if(sum) for(int k = 0; k < nshot; k++) if(k < ntw && shot[k * 8 + 7] != tw[k * 8 + 7] && noise == 0 && abs((int)(shot[k * 8 + 7] & 255) - (int)(tw[k * 8 + 7] & 255)) > 1) bad("slow", "offset colour"); ok_ = same("slow", ntw, noise > 0 || border, 20);
            if(!ok_ && noise > 0 && !border) { ag.c = c; ag.us = us; ag.vs = vs; ag.zk = zk; memcpy(ag.h, hm, 64); ok_ = moved("slow", again_slow); memcpy(hm, ag.h, 64); } }
        ok("slow", c, !ok_); lit = odd = sum = 0;
    }
}

/* ---- whole chunks of the real packs */
static struct { const uint8_t *f; const ctpk_header_t *h; const ctpk_dir_t *d; } pk;
static int popen_(const char *n) { size_t z; if(pk.f) free((void *)pk.f); pk.f = slurp(n, &z); pk.h = (const void *)pk.f; pk.d = (const void *)(pk.f + pk.h->chunk_dir_offset); if(pk.h->version != 2) { printf("%s is not version 2\n", n); return 0; } return pk.h->chunk_count; }
static uint8_t cbuf[1 << 20] __attribute__((aligned(64))); static uint32_t CA = FREE + 0x200000; static long n_chunk, n_soft, n_mesh, small, zero, longest;
static uint32_t own[1 << 16];
static void one_chunk(int id, const float m[3][3], const float p[3], const float e_[3], int moving, int light) {
    const ctpk_dir_t *d = &pk.d[id]; if(d->size > sizeof(cbuf)) { bad("cd_draw_chunk", "chunk too large"); return; } memcpy(cbuf, pk.f + d->offset, d->size); ctpk2_chunk_t *c = (ctpk2_chunk_t *)cbuf; static pvr_ptr_t ad[1 << 16];
    const ctpk_texture_t *tx = (const void *)(pk.f + pk.h->texture_dir_offset); for(uint32_t i = 0; i < pk.h->texture_count; i++) ad[i] = (pvr_ptr_t)(uintptr_t)(0xa4100000u + i * 2048), own[i] = i * 77; if(!cd_fix_chunk(cbuf, d->size, tx, ad)) { bad("cd_draw_chunk", "chunk %d of the pack is damaged", id); return; }
    li_on = light; li_tint[0] = light ? .7f : 1; li_tint[1] = light ? .6f : 1; li_tint[2] = light ? .5f : 1; if(moving) cd_light_chunk(cbuf);
    const ctpk2_mesh_t *me = (const ctpk2_mesh_t *)(c + 1); const ctpk2_cluster_t *cl = (const ctpk2_cluster_t *)(cbuf + c->cluster_offset); const ctpk2_vertex_t *vx = (const ctpk2_vertex_t *)(cbuf + c->vertex_offset);
    for(int i = 0; i < c->mesh_count; i++) { if(!me[i].cluster_count) zero++; for(int k = 0; k < me[i].cluster_count; k++) if(cl[me[i].first_cluster + k].vertex_count < 3) small++; } int run_ = 0; for(uint32_t i = 0; i < c->vertex_count; i++) { run_++; if(run_ > longest) longest = run_; if(vx[i].cmd & 0x1000) run_ = 0; }
    cd_matrix(m, p, d->scale); mat(); g_s = d->scale; soft_here = 0;
    { int w = 0; for(int l = 0; l < 3; l++) { int nm = l == 0 ? c->op_count : l == 1 ? c->pt_count : c->tr_count; for(int i = 0; i < nm; i += 64) one_pick(me + w + i, nm - i > 64 ? 64 : nm - i, g_s, 0); w += nm; }
        for(int i = 0; i < c->mesh_count; i++) for(int k = 0; k < me[i].cluster_count; k += MAX_RUNS) { int nc = me[i].cluster_count - k; if(nc > MAX_RUNS) nc = MAX_RUNS; one_scan("scan (city)", cl + me[i].first_cluster + k, nc, e_, g_s, 0, 0); one_scan("scan_edge (city)", cl + me[i].first_cluster + k, nc, e_, g_s, 1, 0); } n_mesh += c->mesh_count; }
    memcpy(at(CA), cbuf, d->size); W32(symb("_li_on", NULL)) = li_on; li_wet = rn() % 2 ? rn() & 0xffffff | 1 : 0; W32(symb("_li_wet", NULL)) = li_wet; memcpy(at(symb("_li_tint", NULL)), li_tint, 12); W32(symb("_cd_cull", NULL)) = cd_cull;
    for(int l = 0; l < 3; l++) {
        if(!(l == 0 ? c->op_count : l == 1 ? c->pt_count : c->tr_count)) continue; int cap = rn() % 6 ? 1 << 20 : ri(50, 900); cd_stat.sent = 0; memset(&cd_stat, 0, sizeof(cd_stat)); push(); memcpy(at(RA), m, 36); memcpy(at(EA), p, 12); reads(RA, 36); reads(EA, 12); reads(CA, d->size); slow_table();
        r_in[4] = CA; r_in[5] = l; r_in[6] = RA; r_in[7] = EA; stk_in[0] = cap; farg(0, d->scale); for(int j = 0; j < 4; j++) W32(HOT + H_HDR + j * 4) = c->mesh_count ? ((const uint32_t *)&W32(CA + 32))[j] : 1; if(!go("cd_draw_chunk", f_[DRAW], 0, 0)) continue; if(W32(HOT + H_HDR)) bad("cd_draw_chunk", "last_hdr is not cleared");
        ntw = 0; cd_draw_chunk(c, l, m, p, d->scale, cap); int32_t *st = at(HOT); if(st[0] != nshot || nshot > cap) bad("cd_draw_chunk", "counted %d, shot %d, limit %d", st[0], nshot, cap);
        int tight = cap < 100000 && (cd_stat.dropped || st[1]), soft = 0, un = soft_here || tight || longest > MAX_STRIP; if(!same("cd_draw_chunk", ntw, un || noise > 0, 20)) {
            if(un || noise == 0) soft = 1; else if(cap < 100000) soft = 1; else { ag.k = c; ag.l = l; memcpy(ag.m, m, 36); memcpy(ag.p, p, 12); ag.s = d->scale; if(!moved("cd_draw_chunk", again_draw)) soft = 1; cd_matrix(m, p, d->scale); } } ok("cd_draw_chunk", 1, soft); n_chunk++; n_soft += soft;
    }
    li_on = 0;
}
static void t_real(int n) {
    static const char *const P[3] = { "ac.pak", "lv.pak", "sa.pak" }; host_m = hm;
    for(int c = 0; c < 3; c++) {
        int k = popen_(P[c]); n_chunk = n_soft = n_mesh = longest = 0;
        for(int i = 0; i < n; i++) {
            const ctpk_dir_t *o = &pk.d[rn() % (uint32_t)k]; float e[3] = { o->origin[0] + rf(-1, 1) * o->half[0], o->origin[1] + rf(2, 60), o->origin[2] + rf(-1, 1) * o->half[2] }; cd_view_angle(rn() % 4 ? 60.0f : rf(20, 90)); cd_cull = 3; cd_min_px = .5f; cd_detail_far = 900; camera(e, rf(-3.2f, 3.2f), rf(-.3f, .1f), 3000);
            int done = 0; for(int q = rn() % 7; q < k && done < 12; q += 1 + rn() % 5) { const ctpk_dir_t *d = &pk.d[q]; float v[3] = { d->origin[0] - eye[0], d->origin[1] - eye[1], d->origin[2] - eye[2] }, z = dot3(v, fwd); if(z < NEAR_W - d->radius || z > d->radius + 1500 || fabsf(dot3(v, rgt)) > z + d->radius) continue;
                float g[3]; for(int j = 0; j < 3; j++) g[j] = (eye[j] - d->origin[j]) * (1.0f / d->scale); done++; one_chunk(q, ONE, d->origin, g, 0, 0); }
        }
        if(noise == 0) printf("%s: %ld lists drawn, %ld differ because of a borderline decision, %ld meshes; clusters under 3 vertices %ld, meshes without clusters %ld, longest strip %ld\n", P[c], n_chunk, n_soft, n_mesh, small, zero, longest);
    }
    static const char *const M[3] = { "car.pak", "car00.pak", "trafcar.pak" };
    for(int c = 0; c < 3; c++) {
        char b[600]; snprintf(b, 600, "%s/%s", data_dir, M[c]); FILE *f = fopen(b, "rb"); if(!f) continue; fclose(f); int k = popen_(M[c]); n_chunk = n_soft = longest = 0;
        for(int i = 0; i < n * 5 && k; i++) { int q = rn() % (uint32_t)k; const ctpk_dir_t *d = &pk.d[q]; float e[3] = { rf(-9000, 9000), rf(0, 300), rf(-9000, 9000) }, m[3][3], p[3], o[3], g[3]; anyrot(m); cd_view_angle(60); cd_cull = rn() % 5 ? 3 : 0; camera(e, rf(-3.2f, 3.2f), rf(-.3f, .1f), 3000);
            float z = rn() % 4 ? rf(10, 400) : rf(-d->radius, d->radius + 5), x = rf(-.8f, .8f) * z; for(int j = 0; j < 3; j++) p[j] = e[j] + fwd[j] * z + rgt[j] * x, o[j] = e[j] - p[j]; for(int j = 0; j < 3; j++) g[j] = dot3(o, m[j]) * (1.0f / d->scale); one_chunk(q, (const float (*)[3])m, p, g, 1, i & 1); }
        cd_cull = 3; if(noise == 0) printf("%s: %ld lists drawn, %ld with a borderline decision, longest strip %ld\n", M[c], n_chunk, n_soft, longest);
    }
}

void test_city(double s) {
    HOT = symb("_cd_hot", NULL); for(int i = 0; i < 10; i++) { f_[i] = symb(NAME[i], NEAREST_TO); if(!f_[i]) printf("%s is not in this program\n", NAME[i]); else cover(f_[i], 0, NAME[i] + 1); }
    if(!HOT || HOT & 16383 || sym_size(HOT) < HOT_SIZE) { bad("cd_hot", "its layout changed: city.c"); return; }
    t_matrix(3000 * s); t_fast(3000 * s); t_indexed(3000 * s); t_scan(12000 * s); t_pick(6000 * s); t_slow(4000 * s); t_real(100 * s);
}
/* scan_edge() takes centre - eye through the matrix, the C version centre and place: the same only if the rows of the rotation have length 1 and stand square to each other.  The
 * rows of a tram's shadow on a slope were shorter (rail_glue.h).  Here: how often the result then differs, seen from places all around objects of the size of a shadow */
void test_skew(void) {
    static const float L[5] = { 1, .9998f, .98f, .95f, .9f }; host_m = hm; if(!f_[EDGE]) return; printf("\nrows shorter than 1: clusters judged differently by scan_edge() and the C version, of those near the edge of the picture\n");
    for(int q = 0; q < 5; q++) {
        long n = 0, d = 0; double err = 0; for(int i = 0; i < 20000; i++) {
            float m[3][3], e[3] = { rf(-9000, 9000), rf(0, 300), rf(-9000, 9000) }, p[3], o[3], g[3]; ctpk2_cluster_t k = { { 0 }, 0, { 0, 0, 0 }, 255, 0, 10 }; anyrot(m); for(int j = 0; j < 3; j++) m[0][j] *= L[q], m[2][j] *= L[q]; cd_view_angle(60); cd_cull = 3; cd_min_px = .5f; camera(e, rf(-3.2f, 3.2f), rf(-.3f, .1f), 3000);
            float z = rf(5, 400), x = rf(-1, 1) * z; g_s = .01f; for(int j = 0; j < 3; j++) p[j] = e[j] + fwd[j] * z + rgt[j] * x, o[j] = e[j] - p[j]; for(int j = 0; j < 3; j++) g[j] = dot3(o, m[j]) * (1 / g_s), k.center[j] = ri(-2000, 2000); k.radius = 3000;
            cd_matrix(m, p, g_s); mat(); double w = 0; for(int j = 0; j < 3; j++) w += g[j] * dm[j][3]; w += dm[3][3]; err = fmax(err, fabs(w)); memcpy(at(KA), &k, 16); memcpy(at(EA), g, 12); push(); reads(KA, 16); reads(EA, 12); r_in[4] = KA; r_in[5] = 1; r_in[6] = VA; r_in[7] = EA; stk_in[0] = 1; farg(0, g_s); if(!go("scan_edge (short rows)", f_[EDGE], 0, 1)) continue;
            int a = r_out[0] == HOT + H_RUN ? 0 : (int)W32(HOT + H_RUN + 4) < 0 ? 2 : 1; run_t *end = scan_edge_c(&k, 1, (const ctpk2_vertex_t *)V2, g, g_s, 1); int c = end == runs ? 0 : runs[0].n < 0 ? 2 : 1; n++; d += a != c; }
        printf("  length %.4f: %ld of %ld, distance wrong by up to %.2f\n", L[q], d, n, err); }
}
