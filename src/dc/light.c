/* light.c - see light.h */
#include <kos.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "light.h"
#include "../reference/light_ref.h"
#include "ctpack2.h"

float li_tint[3] = { 1, 1, 1 };
uint32_t li_fog = ~0u;
int li_on;
static const LiPlace *at = &LI_PLACE[0];
uint32_t li_wet;                        /* light.h */
int li_sky;
uint32_t li_fog_rgb;
static uint32_t under;                  /* 0x80RRGGBB of the same, 0xC0 with the layer; 0 = not under water */
static float fog_now;                   /* density in the table of the PVR */
static void fog(float dens, const float rgb[3]);

#define FACING 0.35f                    /* mean of max(0, N.L) over the models */
static const float base[3] = { 0.75f + 0.9f * FACING, 0.75f + 0.9f * FACING, 0.75f + 0.9f * FACING };  /* ARCADE CITY, baked in */

void li_open(const char *place) {
    at = &LI_PLACE[0];
    for(int i = 0; i < LI_PLACES; i++) if(!strcmp(LI_PLACE[i].name, place)) at = &LI_PLACE[i];
    li_tint[0] = li_tint[1] = li_tint[2] = 1.0f; li_on = 0; li_fog = ~0u;
    under = li_wet = li_sky = 0; fog_now = 0;
    if(at->dens > 0.0f) { fog(at->dens, at->fog); li_fog = ~(3u << 22); }
}

static void fog(float dens, const float rgb[3]) {
    /* entry i: 1/w = 2^(i >> 4) * (16 + (i & 15)) / 16 / 32768, i = 0 farthest; two values, here and at the next entry */
    uint32_t v = 0;
    for(int i = 128; i >= 0; i--) {
        float w = 32768.0f * 16.0f / (float)((16 + (i & 15)) << (i >> 4));
        uint32_t a = (uint32_t)((1.0f - expf(-dens * w)) * 255.0f + 0.5f);
        if(i < 128) PVR_SET(0x200 + i * 4, a << 8 | v);
        v = a;
    }
    PVR_SET(0xb8, 0x800f);              /* fog density register: 1.0 * 2^15 */
    PVR_SET(0xb0, li_fog_rgb = (uint32_t)(rgb[0] * 255.0f + 0.5f) << 16 | (uint32_t)(rgb[1] * 255.0f + 0.5f) << 8 | (uint32_t)(rgb[2] * 255.0f + 0.5f));
    fog_now = dens;
}

/* 0x1BDC58 + 0x6c * city: light and fog while the eye is under water. The city is baked with the light of its place, so all colours are multiplied
 * by (light under water) / (light of the place) on their way to the PVR, and the fog has its own colour; or the
 * whole picture, with the colour of the fog divided by it beforehand */
static const struct { float amb[3], dif[3], fog[3], dens, deep; } WATER[4] = {
    { { .1f, .4f, .6f }, { .4f, .9f, .9f }, { 0, .25f, .7f }, .001f, .06e-4f }, { { .25f, .25f, .35f }, { .04f, .34f, .44f }, { .07f, .05f, .2f }, .001f, .01e-4f },
    { { 0, .4f, .6f }, { 0, .25f, .4f }, { 0, .15f, .2f }, .0007f, .01e-4f }, { { 0, .3f, .5f }, { 0, .5f, .6f }, { .05f, .2f, .3f }, .00015f, .01e-4f } };
float li_under_far(int city, float depth) { return depth <= 0.0f || city < 0 || city > 3 || WET_FAR <= 0 ? 1e9f : WET_FAR / (WATER[city].dens + depth * WATER[city].deep); }
void li_under(int city, float depth, int quad) {
    if(depth <= 0.0f || city < 0 || city > 3) {
        if(under) { under = li_wet = li_sky = 0; li_fog = ~0u; if(at->dens > 0.0f) { fog(at->dens, at->fog); li_fog = ~(3u << 22); } }
        return;
    }
    uint32_t c = 0; float f[3];
    for(int j = 0; j < 3; j++) {
        float k = (WATER[city].amb[j] + WATER[city].dif[j] * FACING) / (li_tint[j] * base[j] + 1e-3f);
        if(k > 1.0f) k = 1.0f;
        uint32_t q = (uint32_t)(k * 256.0f + 0.5f);
        c |= (q > 255 ? 255 : q) << (16 - 8 * j);
        f[j] = !quad ? WATER[city].fog[j] : k <= 0.0f ? 0 : k > WATER[city].fog[j] ? WATER[city].fog[j] / k : 1.0f;
        if(!quad) li_tint[j] *= k;                      /* li_at() makes it anew for every picture */
    }
    float d = WATER[city].dens + depth * WATER[city].deep;
    c |= quad ? 0xC0000000u : 0x80000000u;
    if((quad ? c != under : !under || under >> 30 == 3) || fabsf(d - fog_now) > .02f * fog_now) fog(d, f);
    under = c; li_fog = ~(3u << 22); li_sky = WET_SKY && city < 3;
    li_wet = quad ? 0 : c & 0xffffff ? c & 0xffffff : 1; if(!quad) li_on = 1;
}
int li_under_draw(pvr_dr_state_t *dr) {
    if(under >> 30 != 3) return 0;
    uint32_t *h = (uint32_t *)pvr_dr_target(*dr);
    h[0] = 0x82840000u; h[1] = 7u << 29 | 1u << 26; h[2] = 2u << 29 | 2u << 22; h[3] = h[4] = h[5] = h[6] = h[7] = 0;     /* flat, always, no depth write; picture * colour */
    pvr_dr_commit(h);
    for(int i = 0; i < 4; i++) {
        pvr_vertex_t *v = pvr_dr_target(*dr);
        v->flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX; v->x = i & 2 ? 640.0f : 0.0f; v->y = i & 1 ? 0.0f : 480.0f; v->z = 500.0f; v->u = v->v = 0; v->argb = under | 0xff000000u; v->oargb = 0;
        pvr_dr_commit(v);
    }
    return 4;
}

/* The light of the original is one for the whole picture and belongs to the place of the taxi (0x13610); ours is baked in where the vertices are. That is hardly to be seen where
 * the zones are wide, but the mall of LV has a small, bright one with a rim of 246 units: from the street the original shows its floor much darker. The pack holds the colours for
 * a taxi in the mall, the file those without the zone; between the two in 16 steps, written only when the step changes, 512 vertices a frame */
typedef struct { uint16_t chunk, verts, n, probe; } mall_chunk_t;
typedef struct { uint16_t v; uint8_t in[3], out[3]; } mall_vert_t;
typedef struct { char magic[4]; uint16_t zone, chunks; mall_chunk_t c[]; } mall_t;
static mall_t *mall;
static float mall_k;                    /* 1 = the taxi is in it */
void li_mall_open(void *file, size_t size) {
    free(mall); mall = file; mall_k = 0;
    size_t need = sizeof(mall_t);
    if(file && size >= need && !memcmp(mall->magic, "CTLT", 4) && size >= (need += mall->chunks * sizeof(mall_chunk_t))) {
        int ok = 1;
        for(int i = 0; i < mall->chunks; i++) { need += mall->c[i].n * sizeof(mall_vert_t); ok &= mall->c[i].probe < mall->c[i].n && mall->c[i].n <= mall->c[i].verts; }
        if(ok && size == need) return;
    }
    free(mall); mall = NULL;
}
static uint32_t mall_mix(const mall_vert_t *e, int in) {
    uint32_t c = 0;
    for(int j = 0; j < 3; j++) c = c << 8 | (uint32_t)(e->out[j] * (16 - in) + e->in[j] * in + 8) >> 4;
    return c;
}
void li_mall(void *(*chunk)(int)) {
    static int at_i, at_k, at_in, was;                  /* the chunk being written, its next vertex (0 = none), the step; the step wanted in the last frame */
    if(!mall) { at_k = 0; return; }
    int in = (int)(mall_k * 16.0f + 0.5f), cut = abs(in - was) > 3, half = cut && at_k ? at_i : -1;       /* put down somewhere else: everything at once */
    was = in; if(cut) at_k = 0;
    const mall_vert_t *e = (const mall_vert_t *)(mall->c + mall->chunks);
    for(int i = 0; i < mall->chunks; e += mall->c[i++].n) {
        const mall_chunk_t *m = &mall->c[i];
        if(at_k && i < at_i) continue;                  /* first finish that one */
        ctpk2_chunk_t *c = chunk(m->chunk);
        if(at_k && (!c || at_i >= mall->chunks)) at_k = 0;
        if(!c || c->vertex_count != m->verts) continue;
        ctpk2_vertex_t *v = (ctpk2_vertex_t *)((uint8_t *)c + c->vertex_offset);
        if(at_k && (v[e[0].v].argb & 0xffffff) != mall_mix(e, at_in)) at_k = 0;       /* thrown out and loaded again meanwhile */
        const mall_vert_t *p = e + m->probe;            /* written last: tells which step the whole chunk has, also when it has just been loaded */
        if(!at_k) { if((v[p->v].argb & 0xffffff) == mall_mix(p, in) && i != half) continue; at_i = i; at_in = in; }
        int to = !cut && at_k + 512 < m->n ? at_k + 512 : m->n;
        for(int k = at_k; k < to; k++) if(k != m->probe && e[k].v < c->vertex_count) v[e[k].v].argb = (v[e[k].v].argb & 0xff000000u) | mall_mix(e + k, at_in);
        if(to < m->n) { at_k = to; return; }
        at_k = 0; v[p->v].argb = (v[p->v].argb & 0xff000000u) | mall_mix(p, at_in);
        if(!cut) return;
    }
}

/* The original lights the whole picture with the light at the taxi. The city is baked with the light at every vertex, so its colours are made again when the light has changed.
 * At most CITY_STEP vertices per picture (CITY_FAST while something is far off), the chunk that is the farthest off first; all at once after a jump */
#define CITY_STEP 2048
#define CITY_FAST 5120
static int16_t want[6];                 /* light at the taxi * 256: ambient, diffuse */
static int city_all;                    /* the light jumped: no limit */
static ctpk2_light_t *city_light(ctpk2_chunk_t *c) {
    uint32_t at = (c->vertex_offset + c->vertex_count * sizeof(ctpk2_vertex_t) + 31) & ~31u;
    ctpk2_light_t *l = (ctpk2_light_t *)((uint8_t *)c + at);
    return at + sizeof(*l) <= c->size && l->magic == CTPK2_LIGHT_MAGIC && at + sizeof(*l) + l->entries * sizeof(l->e[0]) + c->vertex_count <= c->size ? l : NULL;
}
static void city_relight(ctpk2_chunk_t *c, ctpk2_light_t *l) {
    uint32_t pal[256];
    int n = l->entries < 256 ? l->entries : 256;
    for(int i = 0; i < n; i++) {
        uint32_t v = 0;
        for(int j = 0; j < 3; j++) {
            int x = l->e[i].s[j] + ((l->e[i].a[j] * want[j] + l->e[i].d[j] * want[3 + j] + 128) >> 8);
            v = v << 8 | (uint32_t)(x < l->e[i].t[j] ? x : l->e[i].t[j]);
        }
        pal[i] = v;
    }
    const uint8_t *k = (const uint8_t *)&l->e[l->entries];
    ctpk2_vertex_t *v = (ctpk2_vertex_t *)((uint8_t *)c + c->vertex_offset);
    for(int i = c->vertex_count; i > 0; i--, v++) {
#ifdef __sh__
        __builtin_prefetch(v + 4);
#endif
        v->argb = (v->argb & 0xff000000u) | pal[*k++];
    }
    memcpy(l->light, want, sizeof(want));
}
void li_city(void *(*chunk)(int)) {
    static struct { ctpk2_chunk_t *c; ctpk2_light_t *l; int off; } q[256];
    int n = 0, sum = 0;
    ctpk2_chunk_t *c;
    if(!at->zones) return;
    for(int k = 0; n < 256 && (c = chunk(k)); k++) {
        ctpk2_light_t *l = city_light(c);
        int off = 0;
        if(!l) continue;
        for(int j = 0; j < 6; j++) { int e = abs(want[j] - l->light[j]); if(e > off) off = e; }
        if(off > 3) { q[n].c = c; q[n].l = l; q[n++].off = off; }
    }
    while(n > 0) {
        int b = 0;
        for(int i = 1; i < n; i++) if(q[i].off > q[b].off) b = i;       /* of equal ones the nearest: the order of the rest is kept */
        if(!city_all && sum && sum + (int)q[b].c->vertex_count > (q[b].off > 24 ? CITY_FAST : CITY_STEP)) break;
        sum += q[b].c->vertex_count; city_relight(q[b].c, q[b].l);
        memmove(&q[b], &q[b + 1], (--n - b) * sizeof(q[0]));
    }
    city_all = 0;
}

void li_at(const float p[3]) {
    mall_k = 0;
    float a[3], d[3];
    memcpy(a, at->amb, 12); memcpy(d, at->dif, 12);
    for(int i = 0; i < at->zones; i++) {
        const LiZone *z = &at->zone[i];
        float x = p[0] - z->c[0], y = p[1] - z->c[1], w = p[2] - z->c[2], q = x * x + y * y + w * w;
        if(q >= z->r * z->r) continue;
        float k = (1.0f - sqrtf(q) / z->r) / (z->inner < 0.999999f ? 1.0f - z->inner : 1e-6f);
        if(k > 1.0f) k = 1.0f;
        if(mall && i == mall->zone) mall_k = k;
        for(int j = 0; j < 3; j++) { a[j] += (z->amb[j] - at->amb[j]) * k; d[j] += (z->dif[j] - at->dif[j]) * k; }
    }
    for(int j = 0; j < 6; j++) {
        int16_t w = (int16_t)((j < 3 ? a[j] : d[j - 3]) * 256.0f + 0.5f);
        if(abs(w - want[j]) > 40) city_all = 1;
        want[j] = w;
    }
    float x = p[0] - 1390.0f, y = p[1] - 100.0f, w = p[2] + 4600.0f, q = x * x + y * y + w * w, lamp = 0;        /* the one point light of the game, 0x5c000; there in every place */
    if(q < 1e6f) lamp = 0.6f / (0.46f + 0.001f * sqrtf(q) + 0.00001f * q);
    for(int j = 0; j < 3; j++) { float t = (a[j] + (d[j] + lamp) * FACING) / base[j]; li_tint[j] = t > 1.0f ? 1.0f : t; }
    li_on = li_tint[0] + li_tint[1] + li_tint[2] < 2.99f;
}

uint32_t li_convert(void *argb, int n, int stride) {   /* runs while a character is loaded, thousands of vertices at once: no calls in the loops */
    typedef uint32_t __attribute__((may_alias)) ua_t;
    typedef float __attribute__((may_alias)) fa_t;
    uint32_t t0 = 0, t1 = 0, t2 = 0, c, best, al = 0, thin = 255;
    uint8_t *p = argb;
    for(int i = 0; i < n; i++, p += stride) {           /* brightest value of every channel gives the hue */
        uint32_t a, r, g, b;
        c = *(const ua_t *)p; a = c >> 24; r = c >> 16 & 255; g = c >> 8 & 255; b = c & 255;
        if(a > al) al = a;
        if(a < thin) thin = a;
        if(r > t0) t0 = r;
        if(g > t1) t1 = g;
        if(b > t2) t2 = b;
    }
    best = t0 > t1 ? t0 : t1; if(t2 > best) best = t2;
    if(!best || !al || al - thin > 8) return 0;
    float s = 1.0f / (float)(t0 * t0 + t1 * t1 + t2 * t2), f0 = (float)t0, f1 = (float)t1, f2 = (float)t2;
    p = argb;
    for(int i = 0; i < n; i++, p += stride) {
        c = *(const ua_t *)p;
        float r = (float)(int)(c >> 16 & 255), g = (float)(int)(c >> 8 & 255), b = (float)(int)(c & 255), f = (r * f0 + g * f1 + b * f2) * s;      /* whole numbers below 2^24: exact */
        if(__builtin_fabsf(f * f0 - r) > 20.0f || __builtin_fabsf(f * f1 - g) > 20.0f || __builtin_fabsf(f * f2 - b) > 20.0f) return 0;
    }
    p = argb;
    for(int i = 0; i < n; i++, p += stride) {
        c = *(const ua_t *)p;
        float f = ((float)(int)(c >> 16 & 255) * f0 + (float)(int)(c >> 8 & 255) * f1 + (float)(int)(c & 255) * f2) * s;
        *(fa_t *)p = f > 1.0f ? 1.0f : f;
    }
    return al << 24 | t0 << 16 | t1 << 8 | t2;
}
