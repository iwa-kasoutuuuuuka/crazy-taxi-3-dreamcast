/* ops.c - checks the model itself: every kind of instruction that occurs in the tested functions, with random registers.  The expected result comes from the text of
 * the disassembly (sh-elf-objdump: somebody else's decoder) and the rules of the SH-4 manual written down once more here, not from the tables of sh4sim.c.
 * FIPR, FTRV, FSRRA, FSCA are inexact on the chip: compared with 2^-21 of the largest term */
#include "asm.h"
extern int one_op(uint32_t addr, uint32_t *r, uint32_t *f, uint32_t *fpul, int *t, uint32_t *fpscr, uint32_t *pr);      /* sim.c */
#define BUF (FREE + 0x100000)
typedef struct { uint32_t r[16], mach, macl, f[32], fpul, fpscr; int t; } st;
static float fl(uint32_t i) { fi_t u; u.i = i; if(!(i & 0x7f800000)) u.i &= 0x80000000u; return u.f; }     /* DN = 1 */
static uint32_t rd(double v) { fi_t u; u.f = (float)v; if(!(u.i & 0x7f800000)) u.i &= 0x80000000u; return u.i; }
static uint32_t rfl(void) { int k = rn() % 16; if(k == 0) return 0; if(k == 1) return 0x80000000u; if(k == 2) return rn() & 0x807fffffu; if(k == 3) return (rn() & 0x80ffffffu) | 0x7e000000u; if(k == 4) return 0x3f800000u; return (rn() & 0x807fffffu) | (uint32_t)(107 + rn() % 40) << 23; }
static int near2(uint32_t a, uint32_t b, double size) { float x = fl(a), y = fl(b); if(x != x && y != y) return 1; if(x == y) return 1; if(!(fabs(size) < 3e38)) return 1; return fabs((double)x - y) <= size / 2097152.0 + 1e-37; }
/* one line of text on the state s (in RAM: bytes at BUF). 0 = unknown, -1 = not for this test (branches, constants beside the code) */
static int ref(const char *m, char *o, st *s, double *size) {
    char *a = o, *b = strchr(o, ','); { char *q = o; int in = 0; b = NULL; for(; *q; q++) { if(*q == '(') in = 1; if(*q == ')') in = 0; if(*q == ',' && !in) { b = q; break; } } } if(b) *b++ = 0;
    int sz = s->fpscr >> 20 & 1; *size = 0;
#define RN(p) (s->r[atoi((p) + 1)])
#define FN(p) (s->f[atoi((p) + 2)])
    if(strstr(o, "0x") || (b && strstr(b, "0x")) || !strncmp(m, "bt", 2) || !strncmp(m, "bf", 2) || !strcmp(m, "bra") || !strcmp(m, "bsr") || !strcmp(m, "jsr") || !strcmp(m, "jmp") || !strcmp(m, "rts") || !strcmp(m, "mova") || !strcmp(m, ".word") || !strcmp(m, "nop") || (a[0] == '8' && a[1] == 'c')) return -1;
    if(!strncmp(m, "mov.", 4) || (!strncmp(m, "fmov", 4) && (a[0] == '@' || b[0] == '@'))) {      /* memory */
        int fp = m[0] == 'f', n = fp ? (sz ? 8 : 4) : m[4] == 'b' ? 1 : m[4] == 'w' ? 2 : 4, load = a[0] == '@'; char *p = load ? a : b, *g = load ? b : a; uint32_t ad, *base = NULL; int post = 0;
        if(p[1] == '-') { base = &RN(p + 2); ad = *base - n; }
        else if(p[1] == '(') { char *q = strchr(p, ','); int d; uint32_t x = p[2] == 'r' ? RN(p + 2) : 0; d = p[2] == 'r' ? 0 : atoi(p + 2); if(q[1] != 'r') return -1; ad = x + d + RN(q + 1); }
        else { base = &RN(p + 1); ad = *base; post = strchr(p, '+') != NULL; }
        if(ad < BUF || ad > BUF + 4080 || ad & (n - 1)) return -1;
        if(fp) { int k = atoi(g + 2); uint32_t *x = &s->f[sz ? (k & 14) + (k & 1) * 16 : k]; for(int i = 0; i < n / 4; i++) if(load) x[i] = W32(ad + i * 4); else W32(ad + i * 4) = x[i]; if(post) *base += n; if(!load && base && p[1] == '-') *base = ad; return 1; }
        uint32_t v = load ? 0 : RN(g); if(load) { v = 0; for(int i = 0; i < n; i++) v |= (uint32_t)*(uint8_t *)at(ad + i) << 8 * i; if(n == 1) v = (uint32_t)(int32_t)(int8_t)v; if(n == 2) v = (uint32_t)(int32_t)(int16_t)v; } else for(int i = 0; i < n; i++) *(uint8_t *)at(ad + i) = v >> 8 * i;
        if(post) *base += n; if(p[1] == '-') *base = ad; if(load) RN(g) = v; return 1;
    }
    if(!strcmp(m, "fldi0")) { FN(a) = 0; return 1; } if(!strcmp(m, "fldi1")) { FN(a) = 0x3f800000; return 1; }
    if(!strcmp(m, "fschg")) { s->fpscr ^= 1 << 20; return 1; } if(!strcmp(m, "frchg")) { s->fpscr ^= 1 << 21; for(int i = 0; i < 16; i++) { uint32_t x = s->f[i]; s->f[i] = s->f[i + 16]; s->f[i + 16] = x; } return 1; }
    if(!strcmp(m, "flds")) { s->fpul = FN(a); return 1; } if(!strcmp(m, "fsts")) { FN(b) = s->fpul; return 1; } if(!strcmp(m, "fabs")) { FN(a) &= 0x7fffffff; return 1; } if(!strcmp(m, "fneg")) { FN(a) ^= 0x80000000u; return 1; }
    if(!strcmp(m, "fmov")) { if(sz) { int x = atoi(a + 2), y = atoi(b + 2); for(int i = 0; i < 2; i++) s->f[(y & 14) + (y & 1) * 16 + i] = s->f[(x & 14) + (x & 1) * 16 + i]; } else FN(b) = FN(a); return 1; }
    if(!strcmp(m, "float")) { FN(b) = rd((double)(int32_t)s->fpul); return 1; }
    if(!strcmp(m, "ftrc")) { double v = fl(FN(a)); s->fpul = v != v ? 0x80000000u : v > 2147483647.0 ? 0x7fffffff : v < -2147483648.0 ? 0x80000000u : (uint32_t)(int32_t)v; return 1; }
    if(!strcmp(m, "fsqrt")) { FN(a) = rd(sqrt((double)fl(FN(a)))); return 1; }
    if(!strcmp(m, "fsrra")) { double v = 1 / sqrt((double)fl(FN(a))); FN(a) = rd(v); *size = v; return 1; }
    if(!strcmp(m, "fsca")) { int k = atoi(b + 2); double q = (s->fpul & 65535) * M_PI / 32768; s->f[k] = rd(sin(q)); s->f[k + 1] = rd(cos(q)); *size = 1; return 1; }
    if(!strcmp(m, "fmac")) { char *c = strchr(b, ','); double x = fl(s->f[0]), y = fl(FN(b)); FN(c + 1) = rd(fmaf(x, y, fl(FN(c + 1)))); *size = 1e-30; return 1; }
    if(!strcmp(m, "fipr")) { int x = atoi(a + 2), y = atoi(b + 2); double v = 0; for(int i = 0; i < 4; i++) { double p = (double)fl(s->f[x + i]) * fl(s->f[y + i]); v += p; *size = fmax(*size, fabs(p)); } s->f[y + 3] = rd(v); return 1; }
    if(!strcmp(m, "ftrv")) { int x = atoi(b + 2); float v[4]; for(int i = 0; i < 4; i++) v[i] = fl(s->f[x + i]); for(int i = 0; i < 4; i++) { double q = 0; for(int k = 0; k < 4; k++) { double p = (double)fl(s->f[16 + k * 4 + i]) * v[k]; q += p; *size = fmax(*size, fabs(p)); } s->f[x + i] = rd(q); } return 1; }
    if(m[0] == 'f' && b) { float x = fl(FN(a)), y = fl(FN(b)); if(!strcmp(m, "fadd")) FN(b) = rd((double)y + x); else if(!strcmp(m, "fsub")) FN(b) = rd((double)y - x); else if(!strcmp(m, "fmul")) FN(b) = rd((double)y * x); else if(!strcmp(m, "fdiv")) FN(b) = rd((double)y / x); else if(!strcmp(m, "fcmp/gt")) s->t = y > x; else if(!strcmp(m, "fcmp/eq")) s->t = y == x; else return 0; return 1; }
    if(!strcmp(m, "mul.l")) { s->macl = RN(a) * RN(b); return 1; } if(!strcmp(m, "dmulu.l")) { uint64_t v = (uint64_t)RN(a) * RN(b); s->macl = (uint32_t)v; s->mach = v >> 32; return 1; }
    if(!strcmp(m, "sts") && !strncmp(a, "mac", 3)) { RN(b) = a[3] == 'h' ? s->mach : s->macl; return 1; } if(!strcmp(m, "negc")) { int64_t v = 0 - (int64_t)RN(a) - s->t; RN(b) = (uint32_t)v; s->t = v < 0; return 1; }
    if(!strcmp(m, "lds") && !strcmp(b, "fpul")) { s->fpul = RN(a); return 1; } if(!strcmp(m, "sts") && !strcmp(a, "fpul")) { RN(b) = s->fpul; return 1; }
    if(!strcmp(m, "lds.l") || !strcmp(m, "sts.l") || !strcmp(m, "pref")) return -1;
    if(!strcmp(m, "movt")) { RN(a) = s->t; return 1; } if(!strcmp(m, "sett")) { s->t = 1; return 1; } if(!strcmp(m, "clrt")) { s->t = 0; return 1; }
    if(!b) { uint32_t *x = &RN(a), v = *x; int k = m[4] ? atoi(m + 4) : 1; if(!strcmp(m, "dt")) s->t = --*x == 0; else if(!strcmp(m, "cmp/pl")) s->t = (int32_t)v > 0; else if(!strcmp(m, "cmp/pz")) s->t = (int32_t)v >= 0; else if(!strcmp(m, "shll")) { s->t = v >> 31; *x = v << 1; } else if(!strcmp(m, "shlr")) { s->t = v & 1; *x = v >> 1; } else if(!strcmp(m, "shar")) { s->t = v & 1; *x = (uint32_t)((int32_t)v >> 1); }
        else if(!strcmp(m, "rotcl")) { *x = v << 1 | (uint32_t)s->t; s->t = v >> 31; } else if(!strncmp(m, "shll", 4)) *x = v << k; else if(!strncmp(m, "shlr", 4)) *x = v >> k; else return 0; return 1; }
    uint32_t x = a[0] == '#' ? (uint32_t)atoi(a + 1) : RN(a), *q = &RN(b), y = *q; int im = a[0] == '#';
    if(im && (!strcmp(m, "and") || !strcmp(m, "tst") || !strcmp(m, "or") || !strcmp(m, "xor"))) x &= 255;
    if(!strcmp(m, "mov")) *q = x; else if(!strcmp(m, "add")) *q = y + x; else if(!strcmp(m, "sub")) *q = y - x; else if(!strcmp(m, "and")) *q = y & x; else if(!strcmp(m, "or")) *q = y | x; else if(!strcmp(m, "xor")) *q = y ^ x; else if(!strcmp(m, "neg")) *q = 0 - x; else if(!strcmp(m, "not")) *q = ~x;
    else if(!strcmp(m, "tst")) s->t = !(y & x); else if(!strcmp(m, "cmp/eq")) s->t = y == x; else if(!strcmp(m, "cmp/gt")) s->t = (int32_t)y > (int32_t)x; else if(!strcmp(m, "cmp/ge")) s->t = (int32_t)y >= (int32_t)x; else if(!strcmp(m, "cmp/hi")) s->t = y > x; else if(!strcmp(m, "cmp/hs")) s->t = y >= x;
    else if(!strcmp(m, "exts.b")) *q = (uint32_t)(int32_t)(int8_t)x; else if(!strcmp(m, "exts.w")) *q = (uint32_t)(int32_t)(int16_t)x; else if(!strcmp(m, "extu.b")) *q = x & 255; else if(!strcmp(m, "extu.w")) *q = x & 65535; else if(!strcmp(m, "swap.b")) *q = (x & 0xffff0000u) | (x & 255) << 8 | (x >> 8 & 255); else if(!strcmp(m, "swap.w")) *q = x << 16 | x >> 16;
    else if(!strcmp(m, "addc")) { uint64_t v = (uint64_t)y + x + (uint64_t)s->t; *q = (uint32_t)v; s->t = v >> 32 != 0; } else if(!strcmp(m, "subc")) { int64_t v = (int64_t)y - x - s->t; *q = (uint32_t)v; s->t = v < 0; }
    else if(!strcmp(m, "shad")) { int c = (int32_t)x; *q = c >= 0 ? y << (c & 31) : (c & 31) ? (uint32_t)((int32_t)y >> (32 - (c & 31))) : (uint32_t)((int32_t)y >> 31); } else if(!strcmp(m, "shld")) { int c = (int32_t)x; *q = c >= 0 ? y << (c & 31) : (c & 31) ? y >> (32 - (c & 31)) : 0; }
    else return 0;
    return 1;
}
void test_ops(const char *dis) {
    static const char *fn[] = { "_fast", "_fast.constprop.0", "_scan", "_scan_edge", "_scan_edge_c", "_pick", "_slow", "_slow_strips", "_clip_tri", "_draw_chunk", "_mesh_careful", "_header", "_header_own", "_cd_matrix", "_cd_indexed", "_cd_draw_chunk", "_transform", "_child", "_sqrtf", "_fabsf", "_floorf", "_ct_mul" };
    static struct { uint32_t a, e; } sp[32]; int ns = 0; FILE *f = fopen(dis, "r"); char l[400]; static char seen[20000][40]; int nseen = 0, kinds = 0; static char kind[200][12]; long cases = 0; static char l2[4000]; if(!f) { bad("instructions", "no disassembly"); return; }
    for(unsigned i = 0; i < sizeof(fn) / sizeof(*fn); i++) { uint32_t a = symb(fn[i], !strcmp(fn[i], "_transform") || !strcmp(fn[i], "_child") ? NULL : NEAREST_TO); if(a) { sp[ns].a = a; sp[ns++].e = a + sym_size(a); } }
    while(fgets(l, sizeof(l), f)) {
        uint32_t ad = strtoul(l, NULL, 16); int in = 0; for(int i = 0; i < ns; i++) in |= ad >= sp[i].a && ad < sp[i].e; if(!in || !strchr(l, ':')) continue;
        char *p = strchr(l, '\t'), mn[16] = "", op[64] = ""; if(!p || !(p = strchr(p + 1, '\t'))) continue; { char *z = strchr(p, '!'); if(z) *z = 0; } sscanf(p + 1, "%15s %63s", mn, op); if(!*mn) continue;
        char key[40]; snprintf(key, 40, "%s %s", mn, op); int k = 0; while(k < nseen && strcmp(seen[k], key)) k++; if(k < nseen || nseen == 20000) continue; strcpy(seen[nseen++], key);
        for(int c = 0, done = 0; c < 400 && done < 60; c++) {
            st s, w; s.mach = rn(); s.macl = rn(); for(int i = 0; i < 16; i++) s.r[i] = rn() % 3 ? BUF + 8 * (rn() % 400) : rn() % 2 ? rn() : (uint32_t)ri(-40, 40); for(int i = 0; i < 32; i++) s.f[i] = rfl(); s.fpul = rn() & 1 ? rn() : rfl(); s.t = rn() & 1; s.fpscr = 0x40000 | (!strncmp(mn, "fmov", 4) && c & 1 ? 1 << 20 : 0);
            if(strstr(op, "(r0,") || strstr(op, "@(")) s.r[0] = 4 * (uint32_t)ri(0, 20);
            for(int i = 0; i < 4096; i += 4) W32(BUF + i) = rn(); static uint8_t m0[4096], m1[4096]; memcpy(m0, at(BUF), 4096); w = s; char o[64]; strcpy(o, op); double size; int q = ref(mn, o, &w, &size); if(q < 0) continue;
            if(!q) { snprintf(l2 + strlen(l2), 40, " %s", mn); break; }
            memcpy(m1, at(BUF), 4096); memcpy(at(BUF), m0, 4096); uint32_t pr; done++; cases++; if(!one_op(ad, s.r, s.f, &s.fpul, &s.t, &s.fpscr, &pr)) { bad("instructions", "%s stopped", key); break; }
            int no = s.fpul != w.fpul || s.t != w.t || s.fpscr != w.fpscr || memcmp(s.r, w.r, 72) || memcmp(m1, at(BUF), 4096); for(int i = 0; i < 32; i++) if(s.f[i] != w.f[i] && !(mn[0] == 'f' && near2(s.f[i], w.f[i], size))) no = 1;
            if(no) { bad("instructions", "%s", key); break; }
        }
        k = 0; while(k < kinds && strcmp(kind[k], mn)) k++; if(k == kinds && kinds < 200) snprintf(kind[kinds++], 12, "%s", mn);
    }
    fclose(f); ok("instructions", cases, 0); printf("instructions: %d kinds, %d with their operands; without a rule here, or words of data:%s\n", kinds, nseen, l2);
}
