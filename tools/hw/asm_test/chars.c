/* chars.c - turn() inside child() of src/dc/chars.c, and fastmath.c */
#include "../../../src/dc/chars.c"
#include "asm.h"
void test_chars(double sc) {
    uint32_t f = symb("_child", "_ct_mul"), a = FREE, q = symb("_sqrtf", NULL), b = symb("_fabsf", NULL), q2 = symb("___ieee754_sqrtf", NULL), fl = symb("_floorf", NULL); if(!f || !q || !b || !q2 || !fl) { bad("child (chars)", "not in this program"); return; } cover(f, 0, "child (chars)"); cover(q, 0, "sqrtf"); cover(b, 0, "fabsf"); cover(q2, 0, "__ieee754_sqrtf"); cover(fl, 0, "floorf");
    for(int i = 0; i < (int)(20000 * sc); i++) {
        float d[3], p[3]; ct_mtx m, o; int big = i % 40 == 0; for(int j = 0; j < 3; j++) { d[j] = i % 5 == 0 ? 45.0f * ri(-16, 16) : big ? rf(-1e5f, 1e5f) : rf(-720, 720); if(rn() % 30 == 0) d[j] = -0.0f; if(rn() % 60 == 0) d[j] = 1e-39f; p[j] = rf(-30, 30); } anyrot(m); for(int j = 0; j < 3; j++) m[3][j] = rf(-100, 100); if(i % 11 == 0) d[0] = 359.99999f;
        memcpy(at(a), d, 12); memcpy(at(a + 256), p, 12); memcpy(at(a + 512), m, 48); reads(a, 12); reads(a + 256, 12); reads(a + 512, 48); writes(a + 1024, 48); r_in[4] = a; r_in[5] = a + 256; r_in[6] = a + 512; r_in[7] = a + 1024; if(!go("child (chars)", f, 0, 1)) continue;
        child(d, p, (const float (*)[3])m, o); const float *g = at(a + 1024), *h = o[0]; double s[3], c[3], r[4][3], tol = noise > 0 ? 3e-6 : 1e-6; for(int j = 0; j < 3; j++) { s[j] = sin(d[j] * (M_PI / 180)); c[j] = cos(d[j] * (M_PI / 180)); tol += fabs(d[j]) * (M_PI / 180) * 1.3e-7; }
        r[0][0] = c[1] * c[2]; r[0][1] = c[1] * s[2]; r[0][2] = -s[1]; r[1][0] = s[0] * s[1] * c[2] - c[0] * s[2]; r[1][1] = s[0] * s[1] * s[2] + c[0] * c[2]; r[1][2] = s[0] * c[1]; r[2][0] = c[0] * s[1] * c[2] + s[0] * s[2]; r[2][1] = c[0] * s[1] * s[2] - s[0] * c[2]; r[2][2] = c[0] * c[1]; for(int j = 0; j < 3; j++) r[3][j] = p[j];
        for(int j = 0; j < 12; j++) { double v = j > 8 ? m[3][j % 3] : 0; for(int k = 0; k < 3; k++) v += r[j / 3][k] * m[k][j % 3]; double t = j > 8 ? 4e-5 : 2 * tol, er = fabs(g[j] - v) / t; worst("child (chars)", er); if(!(er <= 1)) { bad("child (chars)", "%g %g %g degrees: element %d is %.8g, not %.8g", d[0], d[1], d[2], j, g[j], v); break; } if(!(fabs(h[j] - v) <= 2 * t)) bad("child (chars)", "C version: %.8g, not %.8g", h[j], v); }
        ok("child (chars)", 1, 0);
    }
    for(int i = 0; i < (int)(20000 * sc); i++) {
        static const uint32_t S[10] = { 0, 0x80000000u, 0x7f800000u, 1, 0x80000001u, 0x007fffffu, 0x00800000u, 0x7f7fffffu, 0x3f800000u, 0xbf800000u }; fi_t x, w; x.i = i < 10 ? S[i] : rn(); if((x.i & 0x7fffffff) > 0x7f800000) continue; int z = !(x.i & 0x7f800000);
        farg(0, 0); fr_in[5] = x; if(go("fabsf", b, 0, 1)) { if(fr_out[0].i != (x.i & 0x7fffffff)) bad("fabsf", "%08x -> %08x", x.i, fr_out[0].i); ok("fabsf", 1, 0); }
        fr_in[5] = x; if(!z && x.f == x.f && go("floorf", fl, 0, 1)) { fi_t e; e.f = floorf(x.f); if(fr_out[0].i != e.i) bad("floorf", "%08x -> %08x, not %08x", x.i, fr_out[0].i, e.i); ok("floorf", 1, 0); }
        w.f = z ? x.f * 0 : sqrtf(x.f); for(int k = 0; k < 2; k++) { fr_in[5] = x; if(go("sqrtf", k ? q2 : q, 0, 1)) { if(fr_out[0].i != w.i && !(w.f != w.f && fr_out[0].f != fr_out[0].f)) bad("sqrtf", "%08x -> %08x, not %08x", x.i, fr_out[0].i, w.i); ok("sqrtf", 1, 0); } }
    }
}
