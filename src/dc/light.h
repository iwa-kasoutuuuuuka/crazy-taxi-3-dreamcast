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
/* three parts, each may be switched off by itself */
#ifndef WET_MUL
#define WET_MUL 1                       /* 1: the colour of the water is multiplied into the parts; 0: always the layer over the picture */
#endif
#ifndef WET_SKY
#define WET_SKY 1                       /* 1: the sky of the cities is all fog, like the original's; 0: the sky as above the water, tinted */
#endif
#ifndef WET_FAR
#define WET_FAR 3.9f                    /* nothing is drawn where the fog leaves exp(-WET_FAR) of the colours: 3.9 = 2 %, 6.24 = less than half of one of 255 steps; 0 = drawn as far as above the water */
#endif
#ifndef WET_LAYER_MS
#define WET_LAYER_MS 14.6f              /* from this time of the processor on the layer does it, if the graphics chip has room */
#endif
void li_under(int city, float depth, int quad); /* after li_at: the eye is depth below the water (0x13C03), <= 0 = it is not. City 3 = Crazy X. quad: 0 = li_wet does it, on the processor (1.3 ms); 1 = one layer over the picture, on the graphics chip (3.07 ms). They differ by 2 of 255 */
int li_under_draw(pvr_dr_state_t *dr);  /* that layer, in the translucent list before the HUD; vertices sent */
float li_under_far(int city, float depth);      /* WET_FAR */
extern uint32_t li_fog_rgb;             /* colour of the fog that was set last */
extern int li_sky;                      /* 1 = fog on the sky too: the cities under water */
extern uint32_t li_wet;                 /* under water: factors for all colours, 0x00RRGGBB in 1/256; 0 = the eye is not in it, or the layer does it. li_tint has them in it already.
 * picture * k is the same as every colour * k, but for layers that multiply the picture (WETS) */
#define LI_WETS(tsp) ((tsp) >> 29 != 2u)        /* TSP word: colours of this blending are to be multiplied */
static inline uint32_t li_wetc(uint32_t c) {
    uint32_t k = li_wet;
    return (c & 0xff000000u) | ((c >> 16 & 255) * (k >> 16) & 0xff00u) << 8 | ((c >> 8 & 255) * (k >> 8 & 255) & 0xff00u) | (c & 255) * (k & 255) >> 8;
}
static inline uint32_t li_tsp(uint32_t tsp) { return (tsp >> 26 & 7) == 1 || (li_wet && !LI_WETS(tsp)) ? tsp : tsp & li_fog; }      /* what is added to the picture stays without fog; under water also what multiplies it */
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
