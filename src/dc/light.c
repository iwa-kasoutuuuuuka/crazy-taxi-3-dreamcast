/* light.c - see light.h */
#include <kos.h>
#include <math.h>
#include <string.h>
#include "light.h"
#include "../reference/light_ref.h"

float li_tint[3] = { 1, 1, 1 };
uint32_t li_fog = ~0u;
int li_on;
static const LiPlace *at = &LI_PLACE[0];

#define FACING 0.35f                    /* mean of max(0, N.L) over the models */
static const float base[3] = { 0.75f + 0.9f * FACING, 0.75f + 0.9f * FACING, 0.75f + 0.9f * FACING };  /* ARCADE CITY, baked in */

void li_open(const char *place) {
    at = &LI_PLACE[0];
    for(int i = 0; i < LI_PLACES; i++) if(!strcmp(LI_PLACE[i].name, place)) at = &LI_PLACE[i];
    li_tint[0] = li_tint[1] = li_tint[2] = 1.0f; li_on = 0; li_fog = ~0u;
    if(at->dens <= 0.0f) return;
    /* entry i: 1/w = 2^(i >> 4) * (16 + (i & 15)) / 16 / 32768, i = 0 farthest; two values, here and at the next entry */
    uint32_t v = 0;
    for(int i = 128; i >= 0; i--) {
        float w = 32768.0f * 16.0f / (float)((16 + (i & 15)) << (i >> 4));
        uint32_t a = (uint32_t)((1.0f - expf(-at->dens * w)) * 255.0f + 0.5f);
        if(i < 128) PVR_SET(0x200 + i * 4, a << 8 | v);
        v = a;
    }
    PVR_SET(0xb8, 0x800f);              /* fog density register: 1.0 * 2^15 */
    PVR_SET(0xb0, (uint32_t)(at->fog[0] * 255.0f + 0.5f) << 16 | (uint32_t)(at->fog[1] * 255.0f + 0.5f) << 8 | (uint32_t)(at->fog[2] * 255.0f + 0.5f));
    li_fog = ~(3u << 22);
}

void li_at(const float p[3]) {
    float a[3], d[3];
    memcpy(a, at->amb, 12); memcpy(d, at->dif, 12);
    for(int i = 0; i < at->zones; i++) {
        const LiZone *z = &at->zone[i];
        float x = p[0] - z->c[0], y = p[1] - z->c[1], w = p[2] - z->c[2], q = x * x + y * y + w * w;
        if(q >= z->r * z->r) continue;
        float k = (1.0f - sqrtf(q) / z->r) / (z->inner < 0.999999f ? 1.0f - z->inner : 1e-6f);
        if(k > 1.0f) k = 1.0f;
        for(int j = 0; j < 3; j++) { a[j] += (z->amb[j] - at->amb[j]) * k; d[j] += (z->dif[j] - at->dif[j]) * k; }
    }
    float x = p[0] - 1390.0f, y = p[1] - 100.0f, w = p[2] + 4600.0f, q = x * x + y * y + w * w, lamp = 0;        /* the one point light of the game, 0x5c000; there in every place */
    if(q < 1e6f) lamp = 0.6f / (0.46f + 0.001f * sqrtf(q) + 0.00001f * q);
    for(int j = 0; j < 3; j++) { float t = (a[j] + (d[j] + lamp) * FACING) / base[j]; li_tint[j] = t > 1.0f ? 1.0f : t; }
    li_on = li_tint[0] + li_tint[1] + li_tint[2] < 2.99f;
}

uint32_t li_convert(void *argb, int n, int stride) {
    uint32_t top[3] = { 0, 0, 0 }, c, best = 0, al = 0, thin = 255;
    uint8_t *p = argb;
    for(int i = 0; i < n; i++) {                        /* brightest value of every channel gives the hue */
        memcpy(&c, p + i * stride, 4); al = c >> 24 > al ? c >> 24 : al; thin = c >> 24 < thin ? c >> 24 : thin;
        for(int j = 0; j < 3; j++) { uint32_t v = c >> (16 - 8 * j) & 255; if(v > top[j]) top[j] = v; }
    }
    for(int j = 0; j < 3; j++) if(top[j] > best) best = top[j];
    if(!best || !al || al - thin > 8) return 0;
    float s = 1.0f / (float)(top[0] * top[0] + top[1] * top[1] + top[2] * top[2]);
    for(int i = 0; i < n; i++) {
        memcpy(&c, p + i * stride, 4);
        float f = (float)((c >> 16 & 255) * top[0] + (c >> 8 & 255) * top[1] + (c & 255) * top[2]) * s;
        for(int j = 0; j < 3; j++) if(fabsf(f * (float)top[j] - (float)(c >> (16 - 8 * j) & 255)) > 20.0f) return 0;
    }
    for(int i = 0; i < n; i++) {
        memcpy(&c, p + i * stride, 4);
        float f = (float)((c >> 16 & 255) * top[0] + (c >> 8 & 255) * top[1] + (c & 255) * top[2]) * s;
        if(f > 1.0f) f = 1.0f;
        memcpy(p + i * stride, &f, 4);
    }
    return al << 24 | top[0] << 16 | top[1] << 8 | top[2];
}
