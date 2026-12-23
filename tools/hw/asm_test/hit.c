/* hit.c - hitNext() of src/dc/viewer/hit_gen.c: the loop where the compiler has put it (in hitRow), then hitRow as a whole */
#include "physics_col2.c"
#include "hit_gen.c"
#include "asm.h"
#define A (FREE + 0x1000)
#define AT(k) hitAt[(k) ? ib + (k) - 1 : ia]
/* first object that is not the same, + 1; b: objects of the console, 52 bytes, or of this program */
static int far_off(const float *a, const float *b, const uint32_t *f, const uint32_t *g) { if(memcmp(f, g, 12)) return 1; for(int q = 0; q < 8; q++) if(fabsf(a[q] - b[q]) > 2e-2f + 2e-4f * fabsf(b[q])) return 1; return 0; }
static int differ(const HitObj *o, const uint8_t *b, int n) { for(int k = 0; k <= n; k++) { const void *p = b + k * 52; if(far_off(p, &o[k].pos.x, (const uint32_t *)p + 8, &o[k].hit)) return k + 1; } return 0; }
static int differ2(const HitObj *o, const HitObj *b, int n) { for(int k = 0; k <= n; k++) if(far_off(&b[k].pos.x, &o[k].pos.x, &b[k].hit, &o[k].hit)) return k + 1; return 0; }
void test_hit(double sc) {
    uint32_t h = 0, s = 0, e = 0; static const char *const N[] = { "_hitRow.constprop.0", "_hitRow", "_hitFrame", "_drive_step" };
    for(int i = 0; i < 4 && !s; i++) { h = symb(N[i], NULL); if(!h) continue; for(uint32_t a = h; a < h + sym_size(h); a += 2) { const uint16_t *w = at(a); if(w[0] == 0xf28d && w[1] == 0xf68d) { s = a; break; } } }
    if(!s) { bad("hitNext", "loop not found"); return; } const uint16_t *w = at(s + 4); while(*w == 9) w++; int p = w[0] >> 4 & 15, l = 0; if((w[0] & 0xff0f) != 0xf009) { bad("hitNext", "loop not recognized"); return; }
    for(uint32_t a = s; a < s + 80; a += 2) { uint16_t q = *(uint16_t *)at(a); if((q & 0xf0ff) == 0x70fe) l = q >> 8 & 15; if(q == (0x7000 | p << 8 | 0xf8)) { e = a + 2; break; } } if(!l || !e) { bad("hitNext", "end of the loop not found"); return; }
    cover(s, e, "hitNext");
    static float v[HIT_MAX + 1][2];
    for(int i = 0; i < (int)(40000 * sc); i++) {
        int n = i < 300 ? 1 + i % 6 : i % 60 == 0 ? HIT_MAX : ri(1, 40), j = i % 4 ? 0 : ri(0, n - 1), exact = i % 3 == 0, off = 4 * (rn() & 7); float x = exact ? ri(-9, 9) : rf(-9000, 9000), z = exact ? ri(-9, 9) : rf(-9000, 9000), r = exact ? ri(0, 5) * 25 : rf(10, 300); if(!exact) r *= r; if(i % 50 == 1) x = -0.0f; if(i % 70 == 1) r = 0;
        for(int k = 0; k < n; k++) { v[k][0] = exact ? ri(-20, 20) : x + rf(-900, 900) * (rn() % 6 ? 1 : .1f); v[k][1] = exact ? ri(-20, 20) : z + rf(-900, 900) * (rn() % 6 ? 1 : .1f); if(rn() % 100 == 0) v[k][0] = 1e25f; if(rn() % 100 == 0) v[k][1] = 1e-40f; }
        memcpy(at(A + off), v, n * 8); reads(A + off, n * 8); for(int k = 0; k < 16; k++) r_in[k] = rn(); r_in[p] = A + off + j * 8; r_in[l] = n - j; fr_in[8].f = x; fr_in[9].f = z; fr_in[10].f = r; if(!go("hitNext", s, e, 1)) continue;
        int g = (int)(r_out[p] - A - off) / 8 - 1, c = hitNext((const float (*)[2])v, j, n, x, z, r), soft = 0; if(g > n + 1) bad("hitNext", "%d of %d", g, n); if(g > n) g = n;       /* the rest of the function in C, tested below */
        if(g != c) { int q = g < c ? g : c; double dx = (double)x - v[q][0], dz = (double)z - v[q][1]; if(fabs(dx * dx + dz * dz - r) > r * TOL * 2 || (exact && noise == 0)) bad("hitNext", "%d of %d, C says %d", g, n, c); else soft = 1; } ok("hitNext", 1, soft);
    }
    if(strcmp(N[0], "_hitRow.constprop.0") || h != symb(N[0], NULL)) { printf("hitRow: another form in this program, not tested as a whole\n"); return; }
    uint32_t ls = 0, ha = 0, ht = symb("_hitType", NULL), hb = symb("_hitBox", NULL); for(uint32_t a = h; a < h + sym_size(h); a += 4) { uint32_t q = W32(a & ~3u); if(q == symb("_hitAt", NULL)) ha = q; } for(uint32_t a = s; a < h + sym_size(h); a += 4) { uint32_t q = W32(a & ~3u); if(q > 0x8c100000u && q < 0x8d000000u && q != ha && q != ht && q != hb) ls = q; }
    if(!ls || !ha || !ht || !hb) { printf("hitRow: tables not found, not tested as a whole\n"); return; } cover(h, 0, "hitRow"); for(int i = 0; i < 24; i++) boxInit(i, boxDim[i]);
    for(int i = 0; i < (int)(3000 * sc); i++) {
        const int ia = i % 7, ib = ia + 1 + i % 3;       /* places in hitAt: of the first object, of the others */
        static HitObj o[64], o2[64]; static Orient r[64], r2[64]; HitObj *ob[64]; int16_t it[64]; int n = i < 40 ? 1 + i % 5 : ri(1, 60), ta = ri(1, 28), tb = ri(1, 28); if(rn() % 3 == 0) tb = ri(24, 28); const uint32_t O = FREE + 0x4000, Q = FREE + 0x8000; float ratio = rf(.1f, .9f);
        for(int k = 0; k <= n; k++) { float m[3][3]; anyrot(m); memset(o + k, 0, sizeof(o[0])); memset(r + k, 0, sizeof(r[0])); o[k].pos = V(rf(-250, 250), rf(-15, 15), rf(-250, 250)); o[k].disp = V(rf(-9, 9), 0, rf(-9, 9)); o[k].type = k ? tb : ta; o[k].group = rn() % 5 ? 0 : 1u << (rn() & 3); memcpy(&r[k].fwd, m[2], 12); memcpy(&r[k].up, m[1], 12); o[k].o = r + k; ob[k] = o + k; it[k] = k + 1; AT(k)[0] = o[k].pos.x; AT(k)[1] = o[k].pos.z; }
        for(int k = 0; k <= n; k++) { uint32_t a = O + k * 52; memcpy(at(a), o + k, 0x2c); W32(a + 0x2c) = Q + k * 48; W32(a + 0x30) = o[k].type; memcpy(at(Q + k * 48), r + k, 48); W32(ls + k * 4) = a; } memcpy(at(ha), hitAt, (ib + n) * 8); memcpy(at(ht), hitType, sizeof(hitType)); memcpy(at(hb), hitBox, sizeof(hitBox)); memcpy(at(FREE), it, n * 2);
        writes(O, (n + 1) * 52); writes(Q, (n + 1) * 48); writes(ha, (ib + n) * 8); reads(FREE, n * 2); r_in[4] = O; r_in[5] = FREE; r_in[6] = n; r_in[7] = tb; farg(0, ratio); stk_in[0] = ia; stk_in[1] = ib; if(!go("hitRow", h, 0, 1)) continue;
        for(int k = 0; k <= n; k++) if(memcmp(at(ha + (k ? ib + k - 1 : ia) * 8), at(O + k * 52), 4) || memcmp(at(ha + (k ? ib + k - 1 : ia) * 8 + 4), at(O + k * 52 + 8), 4)) { bad("hitRow", "hitAt of object %d of %d is not its place", k, n); break; }
        memcpy(o2, o, sizeof(o)); memcpy(r2, r, sizeof(r)); hitRow(o, ob, it, n, tb, ratio, ia, ib); int soft = 0, d = 0; if((d = differ(o, at(O), n)) != 0) {         /* one push leads to the next: a row that ends differently must also do so in C when the start is moved by the last bits of the numbers */
            static HitObj o3[64]; for(int q = 0; q < 200 && !soft; q++) { memcpy(o3, o2, sizeof(o)); memcpy(r, r2, sizeof(r)); for(int k = 0; k <= n; k++) { ob[k] = o3 + k; float *f = &o3[k].pos.x; for(int j = 0; j < 6; j++) f[j] += f[j] * rf(-3e-7f, 3e-7f); AT(k)[0] = o3[k].pos.x; AT(k)[1] = o3[k].pos.z; } hitRow(o3, ob, it, n, tb, ratio, ia, ib); if(differ(o3, (const uint8_t *)at(O), n) == 0 || differ2(o3, o, n) == d) soft = 1; }
            if(!soft) bad("hitRow", "types %d %d: object %d of %d", ta, tb, d - 1, n);
        }
        static long hits, nsoft; for(int k = 0; k <= n; k++) hits += o[k].hit != 0; nsoft += soft != 0; if(soft && nsoft > 20 + 3000 * sc / 50) bad("hitRow", "too many rows (%ld) end differently", nsoft); ok("hitRow", 1, soft != 0); if(i == (int)(3000 * sc) - 1) printf("hitRow: %ld objects were hit, %ld rows end differently, all of them so sensitive that C does it, too\n", hits, nsoft);
    }
}
