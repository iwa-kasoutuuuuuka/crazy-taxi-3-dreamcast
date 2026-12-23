/* pics.c - compares pictures (P6, 640 x 480). stdin: "LABEL OLD NEW" per line. pics SHEET.ppm TOLERATED ROWS
 * out: "LABEL different_pixels x0 y0 x1 y1". The sheet shows old | new | difference of the first ROWS pictures above TOLERATED pixels */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define W 640
#define H 480
#define LIMIT 16                                        /* a pixel counts when a colour differs by more than this */
typedef unsigned char u8; static u8 a[W * H * 3], b[W * H * 3], *sheet; enum { SW = 960, RH = 254 };
static int load(const char *n, u8 *p) { FILE *f = fopen(n, "rb"); char l[64]; if(!f) return 0; for(int i = 0; i < 3; i++) if(!fgets(l, 64, f)) return 0; int k = fread(p, 1, W * H * 3, f) == W * H * 3; fclose(f); return k; }
/* 3 x 5 letters, rows from the top, 3 bits each */
static const char *SET = "0123456789abcdefghijklmnopqrstuvwxyz_/ "; static const unsigned short G[] = { 075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717, 025755, 065656, 034443, 065556, 074647, 074644, 034553, 055755, 072227, 011157, 055655, 044447, 057755, 065555, 025552, 065644, 025573, 065655, 034216, 072222, 055557, 055552, 055775, 055255, 055222, 071247, 000007, 011244, 0 };
static void text(int row, const char *s) { for(int x = 4; *s && x < SW - 10; s++, x += 8) { const char *q = strchr(SET, *s); if(!q) continue; unsigned g = G[q - SET]; for(int i = 0; i < 60; i++) { int gx = i % 6 / 2, gy = i / 6 / 2; if(g >> (14 - gy * 3 - gx) & 1) memset(sheet + ((row * RH + 2 + i / 6) * SW + x + i % 6) * 3, 255, 3); } } }
static void put(int row, int col, const u8 *p) { for(int y = 0; y < 240; y++) for(int x = 0; x < 320; x++) for(int c = 0; c < 3; c++) { const u8 *q = p + (y * 2 * W + x * 2) * 3 + c; sheet[((row * RH + 14 + y) * SW + col * 320 + x) * 3 + c] = (q[0] + q[3] + q[W * 3] + q[W * 3 + 3]) / 4; } }
int main(int c, char **v) {
    int tol = atoi(v[2]), rows = atoi(v[3]), row = 0; char l[200], o[600], n[600]; (void)c; sheet = calloc(SW * RH * 3, rows);
    while(scanf("%199s %599s %599s", l, o, n) == 3) {
        if(!load(o, a) || !load(n, b)) { printf("%s -1 0 0 0 0\n", l); continue; }
        int k = 0, x0 = W, y0 = H, x1 = 0, y1 = 0;
        for(int i = 0; i < W * H; i++) { int d = 0; for(int j = 0; j < 3; j++) { int e = abs(a[i * 3 + j] - b[i * 3 + j]); if(e > d) d = e; } if(d > LIMIT) { int x = i % W, y = i / W; k++; if(x < x0) x0 = x; if(x > x1) x1 = x; if(y < y0) y0 = y; if(y > y1) y1 = y; } }
        printf("%s %d %d %d %d %d\n", l, k, x0, y0, x1, y1);
        if(k > tol && row < rows) { put(row, 0, a); put(row, 1, b); for(int i = 0; i < W * H * 3; i++) { int e = abs(a[i] - b[i]) * 4 + b[i] / 6; a[i] = e > 255 ? 255 : e; } put(row, 2, a); text(row, l); row++; }
    }
    FILE *f = fopen(v[1], "wb"); if(row) { fprintf(f, "P6\n%d %d\n255\n", SW, row * RH); fwrite(sheet, 3, (size_t)SW * RH * row, f); } fclose(f); return 0;
}
