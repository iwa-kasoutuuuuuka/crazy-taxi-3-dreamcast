/* PC test of drive.c: put the car off the map, it must come back to the nearest route point.   usage: drive_test xx.cl2 xx.wal */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "drive.h"
static void *rd(const char *fn, size_t *n, size_t room) { FILE *f = fopen(fn, "rb"); if (!f) exit(2); fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); rewind(f); void *p = aligned_alloc(32, (*n + room + 31) & ~(size_t)31); if (fread(p, 1, *n, f) != *n) exit(2); fclose(f); return p; }
int main(int c, char **v) {
    size_t n, w; if (c < 3) return 2;
    void *col = rd(v[1], &n, 4 << 20), *wal = rd(v[2], &w, 0); int back = 0, bad = 0, ground = 0;
    if (!drive_load(col, n + (4 << 20), n) || !drive_walls(wal, w) || drive_walls(wal, w - 1) || !drive_walls(wal, w)) return 1;
    const int32_t *h = wal; const int16_t *s = (const int16_t *)((const char *)wal + 40 + h[6]*32 + h[7]*28);
    srand(1);
    for (int k = 0; k < 200; k++) {
        const int16_t *q = s + 3 * (rand() % h[9]); float p[3] = { q[0] + (k & 1 ? 1e5f : -1e5f), q[1], q[2] }, a[3] = { 1, 0, 0 }, e[3], t[3], r[3][3], roll; int i, got = 0;
        drive_start(k % 15, p, a);
        for (i = 0; i < 240; i++) { got += drive_step(128, 0, 0, 0, 0, 0); drive_pose(p, r); drive_camera(e, t, &roll); if (!isfinite(p[0] + p[1] + p[2] + e[0] + e[1] + e[2] + t[0] + t[1] + t[2])) bad++; }
        back += got > 0; ground += drive_grounded() != 0;
    }
    printf("%s: 200 cars beside the map, returned %d, on the ground after 4 s %d, not finite %d\n", v[2], back, ground, bad);
    return ground < 200 || bad || back < 200;
}
