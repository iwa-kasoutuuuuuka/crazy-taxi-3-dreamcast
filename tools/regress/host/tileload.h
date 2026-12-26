/* tileload.h - for host.c and tools/hw/sh4sim.c: how many translucent triangles wait in the fullest tile. From about 170 on (TILE_LIMIT) the chip reports 0x0200 "ISP out of cache" (docs/PVR_NOTES.md).
 * What counts: every triangle whose bounding box touches the tile, seen or hidden, with or without a pixel, but NOT one that the culling of its header throws away. With culling on that is also every
 * triangle whose determinant (twice its area) is below FPU_CULL_VAL (0x005F8078, 1.0 since the start of the console, KallistiOS never writes it): the far, tiny things of the cities do not count, those without culling do.
 * tile_worst(): cheap, for every picture of every run.
 * tiles=1: OUT/tiles.txt (sh4sim: PREFIX.tiles.txt), a line for every picture (the caller ends it). Frame, seconds, then for the translucent, then for the cut-out list: triangles that count, triangles
 * with the culled ones (what the TA writes and tile_scan() of diag.c reads: of its own fullest tile, often another one), vertices, pieces, layers on one point, x and y of the tile with the most that count,
 * tiles above TILE_SAY; then of the translucent list only: tile_seen() */
#define TILE_LIMIT 170
#define TILE_SAY 160
#define TILE_LOG 140
static int tl_off(int cull, float A) { return cull == 2 ? A < 1 : cull == 3 ? A > -1 : cull == 1 ? A < 1 && A > -1 : 0; }
typedef struct { int n, ta, t; uint32_t tex; int texn; } TileWorst;     /* that count, all in that tile, y * 20 + x; the texture word of the header with the most of them, and how many */
static TileWorst tile_worst(const uint8_t *ta, size_t n) {
    static uint16_t c[300], a_[300]; TileWorst r = { 0 }; memset(c, 0, sizeof c); memset(a_, 0, sizeof a_);
    for(int pass = 0; pass < 2; pass++) { int st = -1, li = -1, cull = 0; uint32_t tex = 0; static struct { uint32_t tex; int n; } h[64]; int nh = 0;
        for(size_t o = 0; o + 32 <= n; o += 32) {
            const uint32_t *w = (const uint32_t *)(ta + o);
            if(*w >> 29 == 4) { li = *w >> 24 & 7; cull = w[1] >> 27 & 3; tex = *w & 8 ? w[3] : 0; st = -1; continue; }
            if(*w >> 29 != 7) continue;
            if(st < 0) st = o / 32; if(!(*w >> 28 & 1)) continue;
            for(int i = 0; li == 2 && i < (int)(o / 32) - st - 1; i++) { const float *a = (const float *)(ta + (st + i) * 32), *b = a + 8, *d = b + 8;
                float x0 = fminf(a[1], fminf(b[1], d[1])), x1 = fmaxf(a[1], fmaxf(b[1], d[1])), y0 = fminf(a[2], fminf(b[2], d[2])), y1 = fmaxf(a[2], fmaxf(b[2], d[2]));
                if(!(x1 >= 0 && x0 < 640 && y1 >= 0 && y0 < 480)) continue;
                float D = (b[1] - a[1]) * (d[2] - a[2]) - (b[2] - a[2]) * (d[1] - a[1]); int off = tl_off(cull, i & 1 ? -D : D);
                int X0 = x0 < 0 ? 0 : (int)x0 >> 5, X1 = x1 >= 640 ? 19 : (int)x1 >> 5, Y0 = y0 < 0 ? 0 : (int)y0 >> 5, Y1 = y1 >= 480 ? 14 : (int)y1 >> 5;
                if(!pass) { for(int y = Y0; y <= Y1; y++) for(int x = X0; x <= X1; x++) { a_[y * 20 + x]++; c[y * 20 + x] += !off; } continue; }
                if(off || r.t / 20 < Y0 || r.t / 20 > Y1 || r.t % 20 < X0 || r.t % 20 > X1) continue;
                int k = 0; while(k < nh && h[k].tex != tex) k++; if(k == nh) { if(nh == 64) continue; h[nh].tex = tex; h[nh++].n = 0; } if(++h[k].n > r.texn) r.texn = h[k].n, r.tex = tex; }
            st = -1; }
        if(!pass) { for(int t = 0; t < 300; t++) if(c[t] > c[r.t]) r.t = t; r.n = c[r.t]; r.ta = a_[r.t]; if(r.n <= TILE_LOG) return r; } }
    return r;
}
static FILE *tiles;
/* tile_seen(): of the tile with the most that win a point or hold none: how many, those without a point, x and y; then the most triangles in one tile that win a point against the solid faces, that hold a point at all, points won, x and y of the tile of the first.
 * The same tiles with the depth of the solid faces: triangles of the translucent list that win at least one point (every pixel is tried), and those that are only hidden */
static float tl_z[480][640]; static int tl_seen[300], tl_hid[300], tl_px[300], tl_no[300];
static void tile_seen(const uint8_t *ta, size_t n) {
    memset(tl_z, 0, sizeof tl_z); memset(tl_seen, 0, sizeof tl_seen); memset(tl_hid, 0, sizeof tl_hid); memset(tl_px, 0, sizeof tl_px); memset(tl_no, 0, sizeof tl_no);
    for(int want = 0; want < 3; want += 2) { int st = -1, li = -1, cull = 0, zw = 1; for(size_t o = 0; o + 32 <= n; o += 32) {
        uint32_t w = *(uint32_t *)(ta + o);
        if(w >> 29 == 4) { li = w >> 24 & 7; cull = *(uint32_t *)(ta + o + 4) >> 27 & 3; zw = !(*(uint32_t *)(ta + o + 4) >> 26 & 1); st = -1; continue; }
        if(w >> 29 != 7) continue;
        if(st < 0) st = o / 32; if(!(w >> 28 & 1)) continue;
        for(int i = 0; li == want && i < (int)(o / 32) - st - 1; i++) { const float *a = (const float *)(ta + (st + i) * 32), *b = a + 8, *d = b + 8;
            float D = (b[1] - a[1]) * (d[2] - a[2]) - (b[2] - a[2]) * (d[1] - a[1]), A = i & 1 ? -D : D; if(tl_off(cull, A)) continue;
            float x0 = fminf(a[1], fminf(b[1], d[1])), x1 = fmaxf(a[1], fmaxf(b[1], d[1])), y0 = fminf(a[2], fminf(b[2], d[2])), y1 = fmaxf(a[2], fmaxf(b[2], d[2]));
            if(!(x1 >= 0 && x0 < 640 && y1 >= 0 && y0 < 480) || D == 0) continue;
            int X0 = x0 < 0 ? 0 : (int)x0, X1 = x1 >= 639 ? 639 : (int)x1, Y0 = y0 < 0 ? 0 : (int)y0, Y1 = y1 >= 479 ? 479 : (int)y1; float k = 1 / D; static int hit[300], any[300];
            for(int ty = Y0 >> 5; ty <= Y1 >> 5; ty++) for(int tx = X0 >> 5; tx <= X1 >> 5; tx++) hit[ty * 20 + tx] = any[ty * 20 + tx] = 0;
            for(int y = Y0; y <= Y1; y++) for(int x = X0; x <= X1; x++) { float px = x + .5f - a[1], py = y + .5f - a[2], u = (px * (d[2] - a[2]) - py * (d[1] - a[1])) * k, v = (py * (b[1] - a[1]) - px * (b[2] - a[2])) * k;
                if(u < 0 || v < 0 || u + v > 1) continue;
                float z = a[3] + u * (b[3] - a[3]) + v * (d[3] - a[3]); int t = (y >> 5) * 20 + (x >> 5);
                if(!want) { if(z >= tl_z[y][x] && zw) tl_z[y][x] = z; } else { any[t]++; if(z >= tl_z[y][x]) hit[t]++; } }
            if(want) for(int ty = Y0 >> 5; ty <= Y1 >> 5; ty++) for(int tx = X0 >> 5; tx <= X1 >> 5; tx++) { int t = ty * 20 + tx; if(hit[t]) tl_seen[t]++, tl_px[t] += hit[t]; else if(any[t]) tl_hid[t]++; else tl_no[t]++; } }
        st = -1; } }
    int m[4] = { 0 }; for(int t = 0; t < 300; t++) { if(tl_seen[t] > m[0]) m[0] = tl_seen[t], m[3] = t; if(tl_seen[t] + tl_hid[t] > m[1]) m[1] = tl_seen[t] + tl_hid[t]; if(tl_px[t] > m[2]) m[2] = tl_px[t]; }
    int u = 0; for(int t = 1; t < 300; t++) if(tl_seen[t] + tl_no[t] > tl_seen[u] + tl_no[u]) u = t;
    fprintf(tiles, "  %d %d %d %d", tl_seen[u] + tl_no[u], tl_no[u], u % 20, u / 20);
    fprintf(tiles, "  %d %d %d %d %d", m[0], m[1], m[2], m[3] % 20, m[3] / 20);
}
static void tile_load(const uint8_t *ta, size_t n, int frame, double clk) {
    static uint16_t c[2][5][300], pt[300][64]; static const int SL[4] = { 1, 2, 4, 6 }; int st = -1, L = 2, li = -1, cull = 0;
    memset(c, 0, sizeof c);
    for(int pass = 0; pass < 2; pass++) { memset(pt, 0, sizeof pt); st = -1; for(size_t o = 0; o + 32 <= n; o += 32) {
        uint32_t w = *(uint32_t *)(ta + o);
        if(w >> 29 == 4) { int l = w >> 24 & 7; li = l == 2 ? 0 : l == 4 ? 1 : -1; if(w >> 23 & 1) L = SL[w >> 18 & 3]; cull = *(uint32_t *)(ta + o + 4) >> 27 & 3; st = -1; continue; }
        if(w >> 29 != 7) continue;
        if(st < 0) st = o / 32; if(!(w >> 28 & 1)) continue;
        int k = o / 32 - st - 1;
        for(int g = 0; li == pass && g < k; g += L) { int m = k - g < L ? k - g : L; uint32_t row[15] = { 0 };
            for(int i = g; i < g + m; i++) { float *a = (float *)(ta + (st + i) * 32), *b = a + 8, *d = b + 8, x0 = fminf(a[1], fminf(b[1], d[1])), x1 = fmaxf(a[1], fmaxf(b[1], d[1])), y0 = fminf(a[2], fminf(b[2], d[2])), y1 = fmaxf(a[2], fmaxf(b[2], d[2]));
                if(!(x1 >= 0 && x0 < 640 && y1 >= 0 && y0 < 480)) continue;
                float A = ((b[1] - a[1]) * (d[2] - a[2]) - (b[2] - a[2]) * (d[1] - a[1])) * (i & 1 ? -1 : 1), s = A * (i & 1 ? -1 : 1) > 0 ? 1 : -1; int off = tl_off(cull, A);
                int a0 = x0 < 0 ? 0 : (int)x0 >> 5, a1 = x1 >= 640 ? 19 : (int)x1 >> 5, b0 = y0 < 0 ? 0 : (int)y0 >> 5, b1 = y1 >= 480 ? 14 : (int)y1 >> 5;
                for(int y = b0; y <= b1; y++) { row[y] |= (2u << a1) - (1u << a0); for(int x = a0; x <= a1; x++) { int t = y * 20 + x; c[li][1][t]++; if(off) continue; c[li][0][t]++;
                    for(int q = 0; q < 64; q++) { float px = x * 32 + (q & 7) * 4 + 2.5f, py = y * 32 + (q >> 3) * 4 + 2.5f;
                        pt[t][q] += s * ((b[1] - a[1]) * (py - a[2]) - (b[2] - a[2]) * (px - a[1])) >= 0 && s * ((d[1] - b[1]) * (py - b[2]) - (d[2] - b[2]) * (px - b[1])) > 0 && s * ((a[1] - d[1]) * (py - d[2]) - (a[2] - d[2]) * (px - d[1])) >= 0; } } } }
            for(int y = 0; y < 15; y++) for(uint32_t q = row[y]; q; q &= q - 1) { int t = y * 20 + __builtin_ctz(q); c[li][2][t] += m + 2; c[li][3][t]++; } }
        st = -1; }
        for(int t = 0; t < 300; t++) for(int q = 0; q < 64; q++) if(pt[t][q] > c[pass][4][t]) c[pass][4][t] = pt[t][q]; }
    fprintf(tiles, "%d %.2f", frame, clk);
    for(int l = 0; l < 2; l++) { int at = 0, full = 0, m[5] = { 0 }; for(int t = 0; t < 300; t++) { if(c[l][0][t] > c[l][0][at]) at = t; full += c[l][0][t] > TILE_SAY; for(int k = 0; k < 5; k++) if(c[l][k][t] > m[k]) m[k] = c[l][k][t]; }
        fprintf(tiles, "  %d %d %d %d %d %d %d %d", m[0], m[1], m[2], m[3], m[4], at % 20, at / 20, full); }
    tile_seen(ta, n);
}
