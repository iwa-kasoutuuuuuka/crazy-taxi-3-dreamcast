/* sim.c - the model of ../sh4sim.c as a library, main program of the test.   asm_test ELF DATA_DIR DISASSEMBLY [scale=1]   or   asm_test game (as sh4sim) */
#define SH4_STRICT
#define main sh4sim_main
#include "../sh4sim.c"
#undef main
#undef T
#undef R
#undef F
#include <stdarg.h>
#include "asm.h"
fi_t fr_in[16], fr_out[16], xf_in[16], xf_out[16]; uint32_t r_in[16], r_out[16], stk_in[4], shot[1 << 19], last_queue; int nshot; double noise; const char *data_dir;
static int testing, broken; static uint32_t over_of[64];

/* ---- numbers */
static uint32_t seed = 1, nseed;
static uint32_t xstep(uint32_t *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return *s; }
uint32_t rn(void) { return xstep(&seed); }
int ri(int a, int b) { return a + (int)(rn() % (uint32_t)(b - a + 1)); }
float rf(float a, float b) { return a + (b - a) * (float)(rn() >> 8) / 16777216.0f; }
void anyrot(float m[3][3]) {
    double q[4], n = 0; for(int i = 0; i < 4; i++) { q[i] = rf(-1, 1); n += q[i] * q[i]; } if(n < .01) { anyrot(m); return; } n = 1 / sqrt(n); double w = q[0] * n, x = q[1] * n, y = q[2] * n, z = q[3] * n;
    double o[3][3] = { { 1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y) }, { 2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x) }, { 2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y) } };
    for(int i = 0; i < 9; i++) m[i / 3][i % 3] = (float)o[i / 3][i % 3];
}
static double rough(double v, double size) { return noise > 0 && size < 1e38 && size > -1e38 ? v + size * noise * ((double)xstep(&nseed) / 2147483648.0 - 1) : v; }

/* ---- results */
typedef struct { char who[40]; long cases, soft, bad; double worst; } res; static res RS[64]; static int nres;
static res *get(const char *who) { for(int i = 0; i < nres; i++) if(!strcmp(RS[i].who, who)) return &RS[i]; snprintf(RS[nres].who, 40, "%s", who); return &RS[nres++]; }
void bad(const char *who, const char *fmt, ...) { if(broken) exit(1); res *r = get(who); if(r->bad++ < 5) { va_list v; va_start(v, fmt); printf("  NG %s: ", who); vprintf(fmt, v); printf("\n"); va_end(v); } }
void ok(const char *who, long cases, long soft) { res *r = get(who); r->cases += cases; r->soft += soft; }
void worst(const char *who, double e) { res *r = get(who); if(e > r->worst) r->worst = e; }

/* ---- memory */
typedef struct { u32 a, n; } span; static span rd[16], wr_[16]; static int nrd, nwr; static u32 over_max;
void reads(uint32_t a, uint32_t n) { rd[nrd].a = a; rd[nrd++].n = n; }
void writes(uint32_t a, uint32_t n) { wr_[nwr].a = a; wr_[nwr++].n = n; }
#define STACK 0x8cfff000u
static u32 chk(u32 a, int n, int wr) {
    if(a & (n - 1)) { printf("  address %08x, %d bytes\n", a, n); die("address not aligned: the console stops here"); }
    if(!testing) return a;
    if(a >= 0xe0000000u && a < 0xe4000000u) { if(!wr) die("reads a store queue"); return a; }
    if(a >= C->r[15] && a < STACK + 64) return a;                    /* below the stack pointer nothing is safe: an interrupt writes there */
    for(int i = 0; i < nwr; i++) if(a - wr_[i].a < wr_[i].n) return a;
    if(wr) { printf("  address %08x\n", a); die("writes where it must not"); }
    if(a >= text0 && a < end_sym) return a;
    for(int i = 0; i < nrd; i++) if(a - rd[i].a < rd[i].n) return a;
    for(int i = 0; i < nrd; i++) if(a >= rd[i].a + rd[i].n && a + n <= rd[i].a + rd[i].n + 64) { u32 o = a + n - rd[i].a - rd[i].n; if(o > over_max) over_max = o; return a; }
    printf("  address %08x\n", a); die("reads where it must not"); return a;
}

/* ---- running */
uint32_t symb(const char *name, const char *near_to) { u32 b = near_to ? addr_of(near_to) : 0, best = 0; for(int i = 0; i < nsy; i++) if(!strcmp(SY[i].name, name)) { u32 a = SY[i].at; if(!best || abs((int)(a - b)) < abs((int)(best - b))) best = a; } return best ? best : data_of(name); }
static const char *elf_file;
uint32_t sym_size(uint32_t a) {                                         /* as the linker wrote it, otherwise up to the next symbol */
    static u8 *f; if(!f) { FILE *o = fopen(elf_file, "rb"); fseek(o, 0, 2); long n = ftell(o); rewind(o); f = malloc(n); if(fread(f, 1, n, o) != (size_t)n) exit(2); fclose(o); }
    Elf32_Shdr *s = (Elf32_Shdr *)(f + ((Elf32_Ehdr *)f)->e_shoff); for(int i = 0; i < ((Elf32_Ehdr *)f)->e_shnum; i++) if(s[i].sh_type == SHT_SYMTAB) { Elf32_Sym *y = (Elf32_Sym *)(f + s[i].sh_offset); for(u32 k = 0; k < s[i].sh_size / 16; k++) if(y[k].st_value == a && y[k].st_size) return y[k].st_size; }
    u32 e = ~0u; for(int i = 0; i < nsy; i++) if(SY[i].at > a && SY[i].at < e) e = SY[i].at; for(int i = 0; i < nds; i++) if(DS[i].at > a && DS[i].at < e) e = DS[i].at; return e - a; }
void *at(uint32_t a) { return H(a); }
void farg(int k, float v) { fr_in[(k ^ 1) + 4].f = v; }
static struct { u32 from, stop; char who[40]; } CV[64]; static int ncv;
void cover(uint32_t f, uint32_t s, const char *who) { for(int i = 0; i < ncv; i++) if(CV[i].from == f) return; CV[ncv].from = f; CV[ncv].stop = s; snprintf(CV[ncv++].who, 40, "%s", who); }
static void garbage(void) {                                             /* 64 bytes behind every array the function reads */
    for(int i = 0; i < nrd; i++) { u32 e = rd[i].a + rd[i].n; int k = rn() % 5; for(u32 a = e; a < e + 64; a++) {
        int in = 0; for(int j = 0; j < nrd; j++) in |= a - rd[j].a < rd[j].n; for(int j = 0; j < nwr; j++) in |= a - wr_[j].a < wr_[j].n;
        if(!in && a >= FREE) *H(a) = k == 0 ? 0 : k == 1 ? 255 : k == 2 ? (a & 3 ? 255 : 127) : rn(); } }
}
static int once(const char *who, uint32_t pc, uint32_t stop, int keep_xf) {
    thr *c = C; jmp_buf j; for(int i = 0; i < 16; i++) { c->r[i] = i >= 4 && i < 8 ? r_in[i] : rn(); u32 x = rn(); c->fi[i] = x; }
    if(stop) memcpy(c->r, r_in, 60);
    for(int i = 0; i < 12; i++) if(fr_in[i].i != 0x7fbadbadu) c->fi[i] = fr_in[i].i;
    memcpy(c->fi + 16, xf_in, 64);
    c->r[15] = STACK; memcpy(H(STACK), stk_in, 16); c->gbr = rn(); c->fpul = rn(); c->mach = rn(); c->macl = rn(); u32 fpscr = c->fpscr = 0x40000 | (rn() & 1) << 21; c->sr = 0x40000000 | (rn() & 1); c->nc = 0; c->pr = 0xdead0000u; c->pc = pc;
    for(int i = 0; i < 16; i++) sq[i] = rn();
    u32 r0[16], f0[16], gbr = c->gbr; memcpy(r0, c->r, 64); memcpy(f0, c->fi, 64);
    tn = 0; in_scene = 1; stop_ret = 1; stop_pc = stop; ins_limit = n_ins + (broken ? 1000000 : 40000000); nseed = 77777; testing = 1; died = &j;
    if(setjmp(j)) { died = NULL; testing = 0; bad(who, "stopped"); return 0; }
    run(); died = NULL; testing = 0; int good = 1;
    if(!stop) {
        for(int i = 8; i < 16; i++) if(c->r[i] != r0[i]) { bad(who, "r%d is not what it was", i); good = 0; }
        for(int i = 12; i < 16; i++) if(c->fi[i] != f0[i]) { bad(who, "fr%d is not what it was", i); good = 0; }
    }
    if(c->fpscr != (keep_xf ? fpscr : fpscr ^ 1 << 21)) { bad(who, "FPSCR %08x on return", c->fpscr); good = 0; }
    if(c->gbr != gbr) { bad(who, "GBR changed"); good = 0; }
    if(keep_xf && memcmp(c->fi + 16, xf_in, 64)) { bad(who, "the matrix changed"); good = 0; }
    return good;
}
int go(const char *who, uint32_t pc, uint32_t stop, int keep_xf) {
    static u8 *was, *got; static u32 g[1 << 19]; if(!was) was = malloc(16 << 20), got = malloc(16 << 20);
    thr *c = C; u32 k = 0; for(int i = 0; i < nwr; i++) { memcpy(was + k, H(wr_[i].a), wr_[i].n); k += wr_[i].n; }
    garbage(); over_max = 0; int good = once(who, pc, stop, keep_xf); u32 n0 = tn, o0 = over_max;
    if(good) {
        u32 q = 0; for(int i = 0; i < nwr; i++) { memcpy(got + q, H(wr_[i].a), wr_[i].n); memcpy(H(wr_[i].a), was + q, wr_[i].n); q += wr_[i].n; }
        memcpy(g, ta, tn); garbage(); good = once(who, pc, stop, keep_xf);
        if(good) {
            q = 0; for(int i = 0; i < nwr; i++) { if(memcmp(got + q, H(wr_[i].a), wr_[i].n)) { bad(who, "the result depends on what is behind the array or in a register"); good = 0; break; } q += wr_[i].n; }
            if(tn != n0) { bad(who, "the number of vertices depends on what is behind the array"); good = 0; }
            else for(u32 i = 0; i < tn / 4; i++) if((i & 7) != 7 && g[i] != ((u32 *)ta)[i]) { bad(who, "the picture depends on what is behind the array"); good = 0; break; }
                   }
    }
    memcpy(r_out, c->r, 64); memcpy(fr_out, c->fi, 64); memcpy(xf_out, c->fi + 16, 64); memcpy(shot, ta, tn); nshot = tn / 32; last_queue = last_sq & 32; nrd = nwr = 0; res *r = get(who);
    for(int i = 0; i < 16; i++) fr_in[i].i = 0x7fbadbadu;
    if(o0 > over_of[r - RS]) over_of[r - RS] = o0;
    return good;
}

/* ---- instructions that were never executed: every way through the function is followed */
static void walk(u32 pc, u32 stop, u8 *see) {
    for(;;) {
        if(pc < text0 || pc >= text1 || pc == stop) return; u32 k = (pc - text0) >> 1; if(see[k]) return; see[k] = 1;
        u32 w = *(u16 *)H(pc), h = w >> 8; int d8 = (s8)w * 2, d12 = (s32)(w << 20) >> 19;
        if(h == 0x89 || h == 0x8b) { walk(pc + 4 + d8, stop, see); pc += 2; continue; }
        if(h == 0x8d || h == 0x8f) { see[k + 1] = 1; walk(pc + 4 + d8, stop, see); pc += 4; continue; }
        if(w >> 12 == 0xa) { see[k + 1] = 1; pc = pc + 4 + d12; continue; }
        if(w == 0x000b || (w & 0xf0ff) == 0x402b) { see[k + 1] = 1; return; }
        if((w & 0xf0ff) == 0x400b || w >> 12 == 0xb) { see[k + 1] = 1; pc += 4; continue; }
        pc += 2;
    }
}
static int coverage(void) {
    int all = 1; printf("\ninstructions executed\n");
    for(int i = 0; i < ncv; i++) { u32 nh = (text1 - text0) >> 1; u8 *see = calloc(nh, 1); walk(CV[i].from, CV[i].stop, see); int n = 0, m = 0; char l[400] = ""; for(u32 k = 0; k < nh; k++) if(see[k]) { n++; if(ran[k]) m++; else if(strlen(l) < 380) sprintf(l + strlen(l), " %08x", text0 + k * 2); } printf("  %-26s %4d of %4d%s%s\n", CV[i].who, m, n, m < n ? "  not:" : "", l); all &= m == n; free(see); }
    return all;
}

/* ---- the whole game: rotations given to cd_draw_chunk() */
static u32 a_chunk; typedef struct { char from[40]; long n; double scale, skew; } ort; static ort OR[32]; static int nort;
static void enter(u32 pc) {
    if(a_chunk == 1) a_chunk = addr_of("_cd_draw_chunk");
    if(testing || pc != a_chunk || !a_chunk) return;
    thr *c = C; const float *m = (float *)H(c->r[6]); const char *f = c->nc > 1 ? SY[c->cs[c->nc - 2].f].name : "?"; static u32 rp; if(!rp) rp = data_of("_railpak"); if(rp && H32(rp) && c->r[4] - H32(rp) < H32(rp + 20)) f = "trams, aircraft (railpak)"; int i = 0; while(i < nort && strcmp(OR[i].from, f)) i++; if(i == nort) { if(nort == 32) return; snprintf(OR[nort++].from, 40, "%s", f); }
    double l[3], sc = 0, sk = 0; for(int a = 0; a < 3; a++) { l[a] = m[a * 3] * m[a * 3] + m[a * 3 + 1] * m[a * 3 + 1] + m[a * 3 + 2] * m[a * 3 + 2]; sc = fmax(sc, fabs(sqrt(l[a]) - 1)); }
    for(int a = 0; a < 3; a++) { int b = (a + 1) % 3; double d = m[a * 3] * m[b * 3] + m[a * 3 + 1] * m[b * 3 + 1] + m[a * 3 + 2] * m[b * 3 + 2]; sk = fmax(sk, fabs(d)); }
    OR[i].n++; if(sc > OR[i].scale) OR[i].scale = sc; if(sk > OR[i].skew) OR[i].skew = sk;
}
static void ort_print(void) { for(int i = 0; i < nort; i++) printf("cd_draw_chunk from %-24s %8ld calls  length of a row off by %.2e  rows not square by %.2e\n", OR[i].from, OR[i].n, OR[i].scale, OR[i].skew); }

void *slurp(const char *name, size_t *n) { char b[600]; snprintf(b, 600, "%s/%s", data_dir, name); FILE *f = fopen(b, "rb"); if(!f) { printf("no file %s\n", b); exit(2); } fseek(f, 0, 2); *n = ftell(f); rewind(f); void *p = aligned_alloc(64, (*n + 127) & ~63ul); if(fread(p, 1, *n, f) != *n) exit(2); fclose(f); return p; }
int main(int c, char **v) {
    setvbuf(stdout, NULL, _IOLBF, 0); ran = calloc(8 << 20, 1);
    if(c > 4 && !strcmp(v[1], "game")) { atexit(ort_print); extern int asm_game(int, char **); return asm_game(c - 1, v + 1); }
    if(c < 4) { printf("asm_test ELF DATA_DIR DISASSEMBLY [scale]\n"); return 2; }
    data_dir = v[2]; double scale = c > 4 ? atof(v[4]) : 1; _mm_setcsr(_mm_getcsr() | 0x8040); perfect = 1; lg = stderr;
    ram = calloc(1, (16 << 20) + 64); mktab(); memset(itag, 255, sizeof(itag)); memset(dtag, 255, sizeof(dtag)); elf_file = v[1]; load(v[1]); mainthr = newthr(a_main, STACK, 65536); C = mainthr;
    for(int i = 0; i < 16; i++) fr_in[i].i = 0x7fbadbadu;
    if(getenv("BREAK")) { u32 a = strtoul(getenv("BREAK"), NULL, 16); *(u16 *)H(a) = 9; broken = 1; }     /* does the test notice?  This instruction becomes a nop (break.sh) */
    else test_ops(v[3]);
    for(int k = 0; k < 2; k++) { noise = k ? 1.0 / 4194304 : 0; seed = (getenv("SEED") ? atoi(getenv("SEED")) * 2 : 4711) + k; test_city(scale); test_scenery(scale); test_hit(scale); test_chars(scale); }
    if(broken) return 0;
    if(getenv("LIST")) { for(int i = 0; i < ncv; i++) { u8 *see = calloc((text1 - text0) >> 1, 1); walk(CV[i].from, CV[i].stop, see); for(u32 k = 0; k < (text1 - text0) >> 1; k++) if(see[k] && *(u16 *)H(text0 + k * 2) != 9) printf("@ %08x %s\n", text0 + k * 2, CV[i].who); free(see); } return 0; }
    noise = 0; test_skew();
    printf("\n%-26s %9s %9s %6s %10s %s\n", "function", "cases", "borderline", "NG", "error/tol", "reads behind the array"); long b = 0;
    for(int i = 0; i < nres; i++) { printf("%-26s %9ld %9ld %6ld %10.3f %u bytes\n", RS[i].who, RS[i].cases, RS[i].soft, RS[i].bad, RS[i].worst, over_of[i]); b += RS[i].bad; }
    int all = coverage(); printf("\n%s\n", b ? "NG" : all ? "OK" : "OK, but not every instruction was executed"); return b != 0;
}
int asm_game(int c, char **v) { FILE *f = fopen(v[1], "rb"); if(!f) return 2; fclose(f); a_chunk = 1; return sh4sim_main(c, v); }
int one_op(uint32_t ad, uint32_t *r, uint32_t *f, uint32_t *fpul, int *t, uint32_t *fpscr, uint32_t *pr) {      /* one instruction by itself, for ops.c; at a place of its own because stop_pc would be hit in a loop */
    thr *c = C; u32 a = a_main; u16 k = *(u16 *)H(a); *(u16 *)H(a) = *(u16 *)H(ad); u8 r0 = ran[(a - text0) >> 1];
    memcpy(c->r, r, 64); c->mach = r[16]; c->macl = r[17]; memcpy(c->fi, f, 128); c->fpul = *fpul; c->sr = 0x40000000 | (u32)*t; c->fpscr = *fpscr; c->pc = a; stop_pc = a + 2; ins_limit = n_ins + 10; jmp_buf j; died = &j; int good = 0;
    if(!setjmp(j)) { run(); good = 1; }
    died = NULL; stop_pc = 0; *(u16 *)H(a) = k; ran[(a - text0) >> 1] = r0; memcpy(r, c->r, 64); r[16] = c->mach; r[17] = c->macl; memcpy(f, c->fi, 128); *fpul = c->fpul; *t = c->sr & 1; *fpscr = c->fpscr; *pr = c->pr; return good;
}
