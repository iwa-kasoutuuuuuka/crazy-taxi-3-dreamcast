/* light.h - the light of the place where the taxi is, for everything that moves, and the fog of the Crazy X stages. docs/LOOK2.md
 * The original has one directional light for the whole picture, mixed from the zones round the taxi (0x13610). The city has it in its vertices;
 * the models that move are baked for ARCADE CITY and get the difference as one colour: li_tint, the face colour of the PVR's intensity polygons. */
#ifndef LIGHT_H
#define LIGHT_H
#include <stdint.h>
#include <kos.h>
extern float li_tint[3];                /* 0..1 per channel, 1 = ARCADE CITY */
extern int li_on;                       /* 0: the tint is 1 everywhere */
extern uint32_t li_fog;                 /* AND mask for the TSP word: takes the "no fog" bit away when the place has fog */
void li_open(const char *place);        /* "ac", "lv", "sa", "x1f" ...; call it between two pictures: writes the fog table */
void li_at(const float taxi[3]);        /* once per frame */
void li_mall_open(void *file, size_t size);     /* lv.lit (tools/look/mall_light.py), memory of malloc; NULL = none. After li_open */
void li_mall(void *(*chunk)(int));      /* after li_at, before the city is drawn: the colours of the mall in LV without its own light while the taxi is not in it. chunk(i) = data in memory or NULL */
void li_city(void *(*chunk)(int));      /* after li_at and cd_collect(), before the city is drawn: gives the visible chunks that have a ctpk2_light_t the light at the taxi, some per picture. chunk(k) = k-th visible one, NULL = no more */
void li_under(int city, float depth);   /* after li_at: the eye is depth below the water (0x13C03), <= 0 = it is not. City 3 = Crazy X */
int li_under_draw(pvr_dr_state_t *dr);  /* the colour of the water over the whole picture, in the translucent list before the HUD; vertices sent */
static inline uint32_t li_tsp(uint32_t tsp) { return (tsp >> 26 & 7) == 1 ? tsp : tsp & li_fog; }      /* what is added to the picture stays without fog */
/* TA header words 4-7: colour of an intensity polygon. hue = ARGB; mul = another colour r g b a, or NULL */
static inline void li_face(uint32_t *h, uint32_t hue, const float *mul) {
    typedef float __attribute__((may_alias)) fa_t;
    fa_t *f = (fa_t *)h;
    float k = 1.0f / 255.0f;
    f[4] = (float)(hue >> 24) * k; f[5] = (float)(hue >> 16 & 255) * k * li_tint[0]; f[6] = (float)(hue >> 8 & 255) * k * li_tint[1]; f[7] = (float)(hue & 255) * k * li_tint[2];
    if(mul) { f[4] *= mul[3]; f[5] *= mul[0]; f[6] *= mul[1]; f[7] *= mul[2]; }
}
/* n vertex colours (ARGB, stride bytes apart) -> brightness 0..1 as float in the same place. Returns the hue, 0 = left alone: more than one hue, needs li_mul() for every vertex */
static inline uint32_t li_mul(uint32_t c) {
    return (c & 0xff000000u) | (uint32_t)((float)(c >> 16 & 255) * li_tint[0]) << 16 | (uint32_t)((float)(c >> 8 & 255) * li_tint[1]) << 8 | (uint32_t)((float)(c & 255) * li_tint[2]);
}
uint32_t li_convert(void *argb, int n, int stride);
#endif
