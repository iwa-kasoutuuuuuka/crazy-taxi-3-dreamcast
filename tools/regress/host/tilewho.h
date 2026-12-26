/* tilewho.h - for host.c. who=N:ADDR: OUT/who.txt, for every picture whose fullest tile of the translucent list holds N triangles or more that the chip keeps (tl_off() of tileload.h): who sent them. ADDR = address of view_m of viewer.c (nm vh), for the places in the world; 0 = without.
 * PIC frame seconds triangles column row, then a line for every strip with a part in that tile: triangles in the tile, those of them that the chip drops, pixels of the tile under them, header (words 0..3), place in the world of its first vertex, box on the screen, the addresses of the callers (addr2line -f -e vh) */
#define WHO_N (sizeof ta / 32)
static int who_n; static float (*who_m)[4]; static FILE *who_f; static uint32_t who_pc[WHO_N][6];
static void who_mark(void) { if(!who_n || tn / 32 >= WHO_N) return; uint32_t *o = who_pc[tn / 32]; void **f = __builtin_frame_address(0); memset(o, 0, sizeof who_pc[0]);
    for(int i = 0; i < 6; i++) { o[i] = (uint32_t)(uintptr_t)f[1] - 1; void **g = f[0]; if(g <= f || (char *)g - (char *)f > 1 << 20 || !i && 0) break; f = g; } }
static void who_place(const float *v, float *p) {       /* view_m backwards: x, y, 1/w -> the world */
    double w = 1 / v[3], a[3][4]; for(int r = 0; r < 3; r++) { const int R = r == 2 ? 3 : r; for(int c = 0; c < 3; c++) a[r][c] = who_m[c][R]; a[r][3] = (r == 0 ? v[1] * w : r == 1 ? v[2] * w : w) - who_m[3][R]; }
    for(int i = 0; i < 3; i++) { int b = i; for(int r = i; r < 3; r++) if(fabs(a[r][i]) > fabs(a[b][i])) b = r; for(int c = 0; c < 4; c++) { double t = a[i][c]; a[i][c] = a[b][c]; a[b][c] = t; }
        if(a[i][i] == 0) { p[0] = p[1] = p[2] = 0; return; } for(int r = 0; r < 3; r++) if(r != i) { double k = a[r][i] / a[i][i]; for(int c = i; c < 4; c++) a[r][c] -= k * a[i][c]; } }
    for(int i = 0; i < 3; i++) p[i] = (float)(a[i][3] / a[i][i]);
}
static void who_picture(size_t n, int fr) {
    static uint16_t cnt[300]; int best = 0;
    if(!who_n) return;
    memset(cnt, 0, sizeof cnt);
    for(int pass = 0; pass < 2; pass++) { int st = -1, li = -1, cull = 0; uint32_t h[4] = { 0 };
        if(pass) { for(int t = 0; t < 300; t++) if(cnt[t] > cnt[best]) best = t; if(cnt[best] < who_n) return; fprintf(who_f, "PIC %d %.2f %d %d %d\n", fr, clk, cnt[best], best % 20, best / 20); }
        for(size_t o = 0; o + 32 <= n; o += 32) { uint32_t w = *(uint32_t *)(ta + o);
            if(w >> 29 == 4) { memcpy(h, ta + o, 16); li = w >> 24 & 7; cull = h[1] >> 27 & 3; st = -1; continue; }
            if(w >> 29 != 7) continue; if(st < 0) st = o / 32; if(!(w >> 28 & 1)) continue;
            int in = 0, away = 0, px = 0; float B[4] = { 1e9, 1e9, -1e9, -1e9 };
            for(int i = 0; li == 2 && i < (int)(o / 32) - st - 1; i++) { float *a = (float *)(ta + (st + i) * 32), *b = a + 8, *d = b + 8, x0 = fminf(a[1], fminf(b[1], d[1])), x1 = fmaxf(a[1], fmaxf(b[1], d[1])), y0 = fminf(a[2], fminf(b[2], d[2])), y1 = fmaxf(a[2], fmaxf(b[2], d[2]));
                if(!(x1 >= 0 && x0 < 640 && y1 >= 0 && y0 < 480)) continue; int a0 = x0 < 0 ? 0 : (int)x0 >> 5, a1 = x1 >= 640 ? 19 : (int)x1 >> 5, b0 = y0 < 0 ? 0 : (int)y0 >> 5, b1 = y1 >= 480 ? 14 : (int)y1 >> 5;
                if(!pass) { for(int y = b0; y <= b1; y++) for(int x = a0; x <= a1; x++) cnt[y * 20 + x] += !tl_off(cull, ((b[1] - a[1]) * (d[2] - a[2]) - (b[2] - a[2]) * (d[1] - a[1])) * (i & 1 ? -1 : 1)); continue; }
                int X = best % 20, Y = best / 20; if(X < a0 || X > a1 || Y < b0 || Y > b1) continue;
                float D = (b[1] - a[1]) * (d[2] - a[2]) - (b[2] - a[2]) * (d[1] - a[1]), A = i & 1 ? -D : D; in++; away += tl_off(cull, A);
                if(x0 < B[0]) B[0] = x0; if(y0 < B[1]) B[1] = y0; if(x1 > B[2]) B[2] = x1; if(y1 > B[3]) B[3] = y1;
                if(D) for(int y = Y * 32; y < Y * 32 + 32; y++) for(int x = X * 32; x < X * 32 + 32; x++) { float e = x + .5f - a[1], f = y + .5f - a[2], u = (e * (d[2] - a[2]) - f * (d[1] - a[1])) / D, v = (f * (b[1] - a[1]) - e * (b[2] - a[2])) / D; px += u >= 0 && v >= 0 && u + v <= 1; } }
            if(in) { float p[3] = { 0 }; if(who_m) who_place((float *)(ta + st * 32), p);
                fprintf(who_f, "S %d %d %d %08x %08x %08x %08x %.0f %.0f %.0f %.1f %.1f %.1f %.1f", in, away, px, h[0], h[1], h[2], h[3], p[0], p[1], p[2], B[0], B[1], B[2], B[3]); for(int i = 0; i < 6; i++) fprintf(who_f, " %x", who_pc[o / 32][i]); fputc('\n', who_f); }
            st = -1; } }
}
