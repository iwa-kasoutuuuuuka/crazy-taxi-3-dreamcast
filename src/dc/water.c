/* water.c - see water.h.  Tables from default.xbe */
#include "water.h"

typedef float quad_t[4][2];                                 /* corners x, z */
static const quad_t AC[4] = {                               /* 1C3E38, heights 1C3EB8: ponds and basins */
    { { -4197.96f, 1677.78f }, { -3699.89f, 2199.08f }, { -4024.75f, 2576.01f }, { -4411.31f, 2344.99f } }, { { 2888.48f, -4608.59f }, { 2982.83f, -4764.34f }, { 3168.59f, -4657.17f }, { 3065.76f, -4494.24f } },
    { { -6944.87f, 2118.38f }, { -6900, 1970 }, { -6630, 2053.25f }, { -6673.51f, 2200 } }, { { 138.788f, 1130.95f }, { 252.731f, 757.969f }, { 782.721f, 931.235f }, { 742.078f, 1260.58f } } };
static const float ACY[4] = { 1327.36f, -574.371f, 1208.12f, 1500 };
static const quad_t LV[4] = {                               /* 1894B8: the lake, without the circle 189538 */
    { { -23000, 0 }, { -23000, -2000 }, { -16960, 820 }, { -17360, 2460 } }, { { -23000, -2000 }, { -23000, -4000 }, { -15700, -240 }, { -16960, 820 } },
    { { -23000, -4000 }, { -23000, -6000 }, { -14200, -400 }, { -15700, -240 } }, { { -23000, -6000 }, { -9600, -16600 }, { -2700, -11500 }, { -14200, -400 } } };
static const float LVC[3][4] = { { -1070, 0, -3170, 1100 }, { -1040, -13, -5650, 860 }, { -725, 0, -8040, 1160 } };     /* 1C3F00: x, height, z, radius */

static int in_quad(const quad_t q, float x, float z) {      /* 2DD50 */
    float a = q[3][0] - x, b = q[3][1] - z;
    for(int i = 0; i < 4; i++) {
        float c = q[i][0] - x, d = q[i][1] - z;
        if(a * d - b * c < 0) return 0;
        a = c; b = d;
    }
    return 1;
}
static int in_circle(float cx, float cz, float r, float x, float z) { x -= cx; z -= cz; return r * r > x * x + z * z; }

int water_at(int city, int stage, const float p[3], float ground_y, int attr, float *level) {
    float x = p[0], y = p[1], z = p[2], w = 0; int in = 0;
#define WATER(h) (in = 1, w = (h))                           /* a later rule replaces an earlier one, as in the original */
    if(stage >= 0) {
        w = stage == 3 ? -250.0f : stage == 16 ? -1035.0f : stage == 18 ? -161.0f : stage == 21 ? -420.0f : -1e6f;
        if(y >= w) return 0;
        *level = w; return 1;
    }
    if(city == 0) {
        if(x > 14365) { if(y < -1220) WATER(-1220); } else if(x > 2000 && y < -1236) WATER(-1236);
        if(x < -11000 && y < -725) WATER(-725);
        for(int i = 0; i < 4; i++) if(y < ACY[i] && in_quad(AC[i], x, z)) { WATER(ACY[i]); break; }
    } else if(city == 1) {
        int lake = 0;
        for(int i = 0; i < 4 && !lake; i++) lake = in_quad(LV[i], x, z);
        if(lake && !in_circle(-14663, 2255, 2742, x, z)) { if(y < -51) WATER(-50); }
        else if(ground_y < -900 && y < -951) WATER(-950);
        for(int i = 0; i < 3; i++) if(y < LVC[i][1] && in_circle(LVC[i][0], LVC[i][2], LVC[i][3], x, z)) { WATER(LVC[i][1]); break; }
    } else {
        if(z > -5400 && z < -3000 && x > -2000 && x < 450 && y <= -4) WATER(-3);
        if((z > 6400 || (x < -4000 && z > 3400)) && y <= -21 && attr != 0x18 && !(attr >= 0x11 && attr < 0x16)) WATER(-20);      /* not in the subway */
    }
    if(in) *level = w;
    return in;
}
