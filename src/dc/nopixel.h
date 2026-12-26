/* nopixel.h - does a triangle on the screen hold the middle of any pixel?  One that holds none can be left out and the picture stays the same.  In the translucent list that is worth the time where many of them share a tile:
 * the chip counts them too, and from about 170 in one tile on it reports 0x0200 (docs/PVR_NOTES.md).  Every comparison has 1/64 pixel to spare; triangles of more than 4 pixels are not looked at */
#ifndef NOPIXEL_H
#define NOPIXEL_H
#include <math.h>
static int no_pixel(const float *s0, const float *s1, const float *s2) {         /* x, y of the corners, either way round */
    const float *s[3] = { s0, s1, s2 }; int a[2], b[2];
    for(int k = 1; k >= 0; k--) {                                       /* the height first: most are flat */
        const float p = s0[k], q = s1[k], r = s2[k], lo = p < q ? p < r ? p : r : q < r ? q : r, hi = p > q ? p > r ? p : r : q > r ? q : r;
        if(!(hi - lo <= 4.0f)) return 0;
        if(hi < -8.0f || lo > 1000.0f) return 1;                        /* beside the picture */
        a[k] = (int)(lo + 4096.484375f) - 4096; b[k] = (int)(hi + 4095.515625f) - 4096;       /* pixels a..b have their middle, k + .5, between lo and hi */
        if(a[k] > b[k]) return 1;
    }
    if((s1[0] - s0[0]) * (s2[1] - s0[1]) - (s1[1] - s0[1]) * (s2[0] - s0[0]) > 0) { s[1] = s2; s[2] = s1; }
    for(int y = a[1]; y <= b[1]; y++) for(int x = a[0]; x <= b[0]; x++) {
        int in = 1;
        for(int k = 0; k < 3 && in; k++) {
            const float *p = s[k], *q = s[k < 2 ? k + 1 : 0], dx = q[0] - p[0], dy = q[1] - p[1];
            in = dx * ((float)y + 0.5f - p[1]) - dy * ((float)x + 0.5f - p[0]) <= (__builtin_fabsf(dx) + __builtin_fabsf(dy)) * 0.015625f;
        }
        if(in) return 0;
    }
    return 1;
}
#endif
