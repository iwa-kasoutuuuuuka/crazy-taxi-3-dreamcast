/* checks of the SH-4 model against figures others measured on a console (docs/PVR_NOTES.md) and the manual */
static void put16(u32 *a, u16 w) { *(u16 *)H(*a) = w; *a += 2; }
static double loop_cycles(const u16 *body, int n, int reps) {       /* body repeated inside a scratch function placed over _main */
    u32 a = a_main, s = a; for(int k = 0; k < reps; k++) for(int i = 0; i < n; i++) put16(&a, body[i]); put16(&a, 0x000b); put16(&a, 0x0009);
    C->pc = s; C->pr = 0xdead0000u; C->nc = 0; stop_ret = 1; perfect = 1; run(); C->pc = s; u64 t = cur; run(); perfect = 0; return (double)(cur - t - 4) / reps;
}
static void tests(void) {
    static const u16 nop2[2] = { 0x0009, 0x0009 }, add2[2] = { 0x7101, 0x7201 }, dep[2] = { 0x7101, 0x7101 }, ex_ls[2] = { 0x7101, 0x6252 }, fmul[2] = { 0xf102, 0xf122 }, fmuli[2] = { 0xf102, 0xf322 }, ftrv[1] = { 0xf1fd }, ftrv3[3] = { 0xf1fd, 0xf5fd, 0xf9fd }, mull[2] = { 0x0127, 0x031a }, ld[2] = { 0x6152, 0x7101 };
    static const struct { const char *s; const u16 *b; int n; double want; } q[] = {
        { "nop nop", nop2, 2, 1 }, { "add add (same group)", add2, 2, 2 }, { "add add (one register)", dep, 2, 2 }, { "add + mov.l @", ex_ls, 2, 1 }, { "fmul fmul, dependent", fmul, 2, 6 }, { "fmul fmul, independent", fmuli, 2, 0 }, { "ftrv, one vector", ftrv, 1, 6 }, { "3 ftrv, 3 vectors", ftrv3, 3, 12 }, { "mul.l + sts", mull, 2, 0 }, { "mov.l @, then use", ld, 2, 0 } };
    C->r[5] = 0x8c800000u;
    for(int i = 0; i < 10; i++) { double g = loop_cycles(q[i].b, q[i].n, 64); printf("%-28s %6.2f cycles per group", q[i].s, g); if(q[i].want) printf("   manual %g", q[i].want); printf("\n"); }
    load(elf_name);                                         /* the loops above destroyed _main */
    u32 src = 0x8c400000u; int n = 4096; for(int i = 0; i < n * 8; i++) H32(src + i * 4) = i & 7 ? 0 : 0xe0000000u;
    u32 st = data_of("_pvr_state"); H32(st + 48) = 0;          /* a list is open, not in DMA mode */
    u64 t = cur, one = 0; for(int i = 0; i < n; i++) call("_pvr_prim", src, 32, 0); printf("pvr_prim, one vertex per call, same source    %6.1f ns   console 260 ns (their caller's work included)\n", (cur - t) * 5.0 / n);
    t = cur; for(int i = 0; i < n; i++) call("_pvr_prim", src + i * 32, 32, 0); printf("pvr_prim, vertices one after another in RAM   %6.1f ns   console 260 ns\n", (cur - t) * 5.0 / n);
    memset(dtag, 255, sizeof(dtag)); t = cur; call("_sq_fast_cpy", 0xe0000000u, src, n); printf("store queue copy of a vertex array            %6.1f ns   console 142 ns\n", (cur - t) * 5.0 / n); (void)one;
    memset(dtag, 255, sizeof(dtag)); t = cur; call("_memcpy", 0x8c602000u, src, n * 32); printf("memcpy, both sides not cached                 %6.1f MB/s\n", n * 32 / ((cur - t) / 200.0));
}
