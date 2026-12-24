/* volcano_ref.h - the mountain at the roller coaster of WEST COAST throws out stones, smoke and fire (0x35060, 0x2FFC0 + 0x2FD60, 0x30220 + 0x30070).
 * 24 stones (bank25 0x2B..0x2D, 30 times as large), a puff of smoke every 30 steps for 600 steps, one flame of 24 pictures. No calls into the rest, tested on the PC */
#ifndef VOLCANO_REF_H
#define VOLCANO_REF_H
#include <stdint.h>
#include <string.h>
#define VOLC_ROCKS 24
#define VOLC_SMOKE 21
#define VOLC_ROCK_SIZE 30.0f
typedef struct { float p[3], v[3]; int model, wait; } VolcRock;
typedef struct { float p[3], v[3]; int tile, age; } VolcSmoke;                  /* age < 0: not there */
typedef struct { VolcRock rock[VOLC_ROCKS]; VolcSmoke smoke[VOLC_SMOKE]; uint32_t seed; int near, flame; } Volcano;
static const float volcAt[3] = { 2925.0f, 276.0f, 602.0f };                     /* 0x1C559C */

static int volcRand(Volcano *v) { v->seed = v->seed * 0x343fdu + 0x269ec3u; return (int)(v->seed >> 16 & 0x7fff); }
static void volcReset(Volcano *v, uint32_t seed) {
    memset(v, 0, sizeof(*v)); v->seed = seed;
    for(int i = 0; i < VOLC_SMOKE; i++) v->smoke[i].age = -1;
}
/* one step of 1/60 s. taxi_y: from above the mouth nothing is seen of it and nothing moves, as in the original; the smoke that is in the air goes on */
static void volcStep(Volcano *v, const float eye[3], float taxi_y, uint32_t frame) {
    float x = eye[0] - volcAt[0], z = eye[2] - volcAt[2];
    v->near = taxi_y <= volcAt[1] && x * x + z * z <= 3.6e7f;
    for(int i = 0; i < VOLC_SMOKE; i++) {
        VolcSmoke *s = &v->smoke[i];
        if(s->age < 0) continue;
        s->v[0] += 0.2f * 0.025f;
        for(int k = 0; k < 3; k++) s->p[k] += s->v[k];
        if(++s->age > 600) s->age = -1;
    }
    v->flame = v->near ? (int)(frame % 24) : -1;
    if(!v->near) return;
    for(int i = 0; i < VOLC_ROCKS; i++) {
        VolcRock *r = &v->rock[i];
        if(r->wait && --r->wait) continue;
        r->v[1] -= 0.48f;
        for(int k = 0; k < 3; k++) r->p[k] += r->v[k];
        if(r->p[1] >= -500.0f && r->p[0] != 0) continue;                        /* [P] 0: before the first throw; the original lets them fall from the origin of the city first */
        r->model = volcRand(v) % 3; volcRand(v); memcpy(r->p, volcAt, 12);
        r->v[0] = (float)volcRand(v) * 0.00042725913f - 7.0f; r->v[1] = (float)volcRand(v) * 0.00076296274f + 5.0f; r->v[2] = (float)volcRand(v) * 0.00042725913f - 7.0f;
        r->wait = volcRand(v) % 120;
    }
    if(frame % 30 == 0) for(int i = 0; i < VOLC_SMOKE; i++) if(v->smoke[i].age < 0) {
        VolcSmoke *s = &v->smoke[i];
        memcpy(s->p, volcAt, 12); s->v[0] = s->v[2] = 0; s->v[1] = (float)volcRand(v) * 4.5777764e-5f + 1.5f; s->tile = volcRand(v) & 3; s->age = 0;
        break;
    }
}
/* half the width of a puff (the picture is 10 units wide) and its opacity */
static float volcPuff(const VolcSmoke *s, float *a) {
    if(s->age < 500) { *a = 1.0f; return 5.0f * ((float)s->age * 0.002f * 80.0f + 15.0f); }
    *a = (float)(600 - s->age) * 0.01f; return 5.0f * 80.0f;
}
#endif
