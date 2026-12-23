/* scenery.c - transform() of src/dc/scenery.c */
#include "../../../src/dc/scenery.c"
#include "asm.h"
extern float (*host_m)[4];
void test_scenery(double sc) {
    static float hm[4][4]; static ctpk_vertex_t v[SCN_VERTS]; uint32_t f = symb("_transform", NULL), t = 0; if(!f) { bad("transform", "not in this program"); return; } cover(f, 0, "transform (scenery)");
    for(uint32_t a = f; a < f + sym_size(f); a += 4) { uint32_t w = W32(a & ~3u); if(w > 0x8c100000u && w < 0x8d000000u) t = w - 16; } if(!t || t & 31) { bad("transform", "tv[] not found"); return; }     /* the only pointer among its constants is tv + 1 */
    host_m = hm;
    for(int i = 0; i < (int)(4000 * sc); i++) {
        int n = i < 60 ? i / 10 : i % 100 == 0 ? SCN_VERTS : ri(1, 60), exact = i % 3 == 0, off = 4 * (rn() & 3);
        for(int c = 0; c < 4; c++) for(int j = 0; j < 4; j++) hm[c][j] = j == 2 ? 0 : exact ? ri(-3, 3) : c == 3 ? rf(-1e6f, 1e6f) : rf(-600, 600); if(!exact) for(int c = 0; c < 4; c++) hm[c][3] *= .002f; if(i % 20 == 1) hm[ri(0, 3)][0] = -0.0f; if(i % 50 == 1) hm[3][1] = 1e30f;
        for(int k = 0; k < n; k++) { uint32_t x[4] = { rn(), rn(), rn(), rn() }; memcpy(v + k, x, 16); if(exact) { v[k].x = ri(-6, 6); v[k].y = ri(-6, 6); v[k].z = ri(-6, 6); } } memcpy(at(FREE + off), v, n * 16); memcpy(xf_in, hm, 64);
        reads(FREE + off, n * 16); writes(t, SCN_VERTS * 16); r_in[4] = FREE + off; r_in[5] = n; for(int k = 0; k < 16 * SCN_VERTS; k += 4) W32(t + k) = 0x55555555; if(!go("transform (scenery)", f, 0, 1)) continue; int want = transform(v, n), soft = 0, any = 0, all = 63;
        for(int k = 0; k < n; k++) {
            const tv_t *g = (const tv_t *)at(t + k * 16); double c[4], S[4]; const int16_t *x = &v[k].x; for(int j = 0; j < 4; j++) { c[j] = hm[3][j]; S[j] = fabs(c[j]); for(int q = 0; q < 3; q++) { double y = (double)x[q] * hm[q][j]; c[j] += y; S[j] = fmax(S[j], fabs(y)); } } any |= g->code; all &= g->code;
            const float *o = &g->x; static const int J[3] = { 0, 1, 3 }; for(int j = 0; j < 3; j++) { double er = fabs(o[j] - c[J[j]]) / (S[J[j]] * TOL + 1e-30); worst("transform (scenery)", er); if(!(er <= 1)) bad("transform (scenery)", "value %d is %g, not %g", j, o[j], c[J[j]]); }
            int d = g->code ^ tv[k].code; if(!d) continue; double w = c[3], g_[6] = { fabs(c[0]) / S[0], fabs(c[0] - 640 * w) / (S[0] + 640 * S[3]), fabs(c[1]) / S[1], fabs(c[1] - 480 * w) / (S[1] + 480 * S[3]), fabs(w - 4) / (S[3] + 4), fmin(fabs(fabs(c[0]) - 2000 * w) / (S[0] + 2000 * S[3]), fabs(fabs(c[1]) - 2000 * w) / (S[1] + 2000 * S[3])) };
            for(int j = 0; j < 6; j++) if(d >> j & 1) { if((g_[j] < TOL && !(exact && noise == 0)) || (j == 5 && g_[4] < TOL && !exact)) soft++; else if(exact && noise > 0 && (g_[j] < TOL || g_[4] < TOL)) soft++; else bad("transform (scenery)", "code %x, C %x (margin %.2g)", g->code, tv[k].code, g_[j]); }
        }
        if(n && (int)r_out[0] != (all | any << 8)) bad("transform (scenery)", "result %x, not %x", r_out[0], all | any << 8); if(!n && r_out[0]) bad("transform (scenery)", "n = 0 gives %x", r_out[0]); if(!soft && n && (int)r_out[0] != want) bad("transform (scenery)", "result %x, C %x", r_out[0], want);
        for(int k = n * 4; k < 4 * SCN_VERTS && k < n * 4 + 64; k++) if(W32(t + k * 4) != 0x55555555) { bad("transform (scenery)", "writes behind the last vertex"); break; }
        ok("transform (scenery)", n, soft);
    }
}
