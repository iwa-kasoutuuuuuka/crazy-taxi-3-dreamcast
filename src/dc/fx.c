/* fx.c - effects around the player car, see docs/FX.md for the address behind each number.
 * Values marked [P] are placeholders: not taken from the original. */
#include "fx.h"
#include "light.h"
#include "nopixel.h"
#include <math.h>
#include <string.h>
#include "fx_hop.h"

enum { FX_T_SMOKE, FX_T_FLAME = 4, FX_T_FLASH = 7, FX_T_DROPS, FX_T_SPRAY, FX_T_GRASS, FX_T_RIPPLE, FX_T_STRIP, FX_T_DIRT, FX_T_SKID, FX_T_SHADOW, FX_T2 = 16, FX_T_GREEN = FX_T2, FX_T_STAR, FX_T_WAKE, FX_T_BUBBLE };
enum { K_SMOKE, K_DRIFT, K_HOP, K_LAND, K_DASH, K_WHEEL, K_PIPE, K_DOT, K_GRASS, K_DUST, K_DIRT, K_DROP, K_SPRAY, K_SPLASH, K_COUNT };
enum { MAX_P = 160, MAX_SPARK = 70, MAX_SKID = 112, MAX_RING = 16, MAX_DEST = 4, MAX_BLOB = 24, MAX_POLY = 40, MAX_AIR = 128, MAX_WAKE = 18 };
#define NEAR_W 4.0f
#define TURN (6.2831853f / 65536.0f)

typedef struct { float pos[3], vel[3], size; uint32_t rgb; int16_t life, life0; uint8_t kind, tile, wheel, pad; } part_t;
typedef struct { float a[3], b[3], v[3]; int life, odd; } spark_t;
typedef struct { float a[2][3], b[2][3]; int life; } skid_t;
typedef struct { float drag, dragy, grav; uint8_t add; } kind_t;
typedef struct { int pixels, sparks, every; float grow; uint8_t front, spray; } level_t;

static const kind_t KIND[K_COUNT] = {
    [K_SMOKE] = { .95f, .95f, .05f, 0 },    /* 42d30 */
    [K_DRIFT] = { .95f, .95f, -.03f, 0 },   /* 44150 */
    [K_HOP]   = { .95f, .95f, .05f, 0 },    /* 448d0; drag [P] */
    [K_LAND]  = { .95f, .94f, 0, 0 },       /* 45000 */
    [K_DASH]  = { .8f, .8f, 0, 1 },         /* 43670 */
    [K_WHEEL] = { 0, 0, 0, 1 },             /* 454b0: fixed to the wheel; 48790: flows back from it */
    [K_PIPE]  = { 0, 0, 0, 1 },             /* 44080: fixed to the exhaust */
    [K_DOT]   = { .94f, .94f, -.0544f, 1 }, /* 43830 */
    [K_GRASS] = { .98f, .94f, -.0599f, 0 }, /* 45700 */
    [K_DUST]  = { .98f, .98f, -.0109f, 0 }, /* 461a0 */
    [K_DIRT]  = { .8f, .8f, 0, 0 },         /* 45e40 */
    [K_DROP]  = { .95f, .95f, -.1667f, 0 }, /* 48ef0 */
    [K_SPRAY] = { .8f, .8f, 0, 0 },         /* 46570 */
    [K_SPLASH] = { 0, 0, 0, 0 },            /* 43160: stays where it is and grows */
};
/* pixel limit, sparks per contact, puffs every n-th chance, growth of smoke, front wheels too, spray sprites */
static const level_t LEVEL[3] = { { 60000, 3, 3, .5f, 0, 0 }, { 150000, 5, 2, .7f, 0, 1 }, { 307200, 7, 1, 1.0f, 1, 1 } };
/* 1c8d60: count (second pipe mirrored), x, y, z */
static const float PIPE[15][4] = {
    { 2, 5, 3, -29 }, { 1, 4.6f, 3.3f, -21.8f }, { 1, 0, 2.7f, -26.3f }, { 2, 5.8f, 2.9f, -29.8f }, { 2, 5.8f, 2.8f, -27.5f },
    { 2, 6, 3, -30 }, { 2, 5.5f, 3, -27 }, { 2, 5.8f, 2.8f, -27.4f }, { 2, 5.5f, 2.9f, -29 }, { 2, 5.5f, 3, -28 },
    { 1, -5.3f, 3.5f, -26 }, { 2, 5.3f, 3, -26 }, { 1, -5.1f, 3, -21 }, { 1, 6, 3, -13.1f }, { 1, -5.8f, 2.8f, -27.4f } };
/* 1d2610: spark colour by steps left */
static const uint32_t SPARK[31] = {
    0x800000, 0x801000, 0x802000, 0xa03000, 0xc04000, 0xe05000, 0xe06000, 0xe07000, 0xe08008, 0xe09010, 0xe0a018, 0xe0b020, 0xe0c028, 0xe0c030, 0xe0c038,
    0xe0c040, 0xe0c040, 0xe0c040, 0xe0c040, 0xe0c040, 0xe0c040, 0xe0c040, 0xe0c040, 0xe0c040, 0xe0c040, 0xe0c040, 0xe0c040, 0xe0c040, 0xe0c040, 0xe0c040, 0xe0c040 };

static part_t part[MAX_P];
static spark_t spark[MAX_SPARK];
static skid_t skid[MAX_SKID];
static struct { float left[3], right[3]; int dir, on; } track[4];
static struct { float pos[3], rx, rz, h; int age, life, water; uint32_t rgb; float sx, cx; } burst[2];     /* 0 landing, 1 water */
static struct { float pos[3], r; uint32_t c; const float *h; } ring[MAX_RING];
static struct { const float (*p)[3]; int n; uint32_t frame; } dest[MAX_DEST];
static struct { float pos[3], fx, fz, w, l; } blob[MAX_BLOB];
static struct { float pos[3], size; } fire[12];
static struct { float at[3], w, h; uint32_t c; int tile; } plume[24]; static int nplume;
static struct { float pos[3], size, a; } bub[96]; static int nbub;
static struct { float pos[3], vel[3], ax, az, size; int life; } air[MAX_AIR];     /* 471e0: bubbles under water */
static struct { float pos[3], s, c, w, len; int life; } wake[MAX_WAKE];           /* 47070 */
static int nair, air_t, air_gap, nwake, wake_t[3], hop_fire, out_t = 12, under_t; static float was_y, wake_up, air_top, gpu_ms = 10; static int hop_room, wake_room = 60000;
static struct { const float (*tri)[4][3]; int n; float pos[3], m[3][3], scale, rgb[3]; } arrow;
static int ncoin, nfire, nring, ndest, nblob, npart, nspark, nskid, level = 1, started, clock60, dash_t, hop_t, puff_t[4], puff_n[4], puff_a[4], prev_dash, prev_hop, prev_dive;
static fx_car_t car;
static float ground;
static uint32_t seed = 1;
int fx_pixels, fx_skipped, fx_live, fx_live_max;

enum { NTEX = 3 };                                                        /* the third, with what 44ad0, 47070 and 471e0 draw, may be missing (a file made before 2026-12-23) */
static pvr_ptr_t vram[NTEX];
static uint32_t tex_tcw[NTEX], tex_tsp[NTEX];

/* ---------- loading ---------- */
void fx_free(void) {
    for(int i = 0; i < NTEX; i++) { if(vram[i]) pvr_mem_free(vram[i]); vram[i] = NULL; }
}

static int head_ok(const uint32_t *h, size_t size) {
    if(size < 96 || memcmp(h, "CTFX", 4) || h[1] != 1 || h[2] < 2 || h[2] > NTEX || h[3] != size) return 0;
    for(uint32_t i = 0; i < h[2]; i++) {
        const uint32_t *e = h + 8 + i * 8, w = e[1], ht = e[2];
        if(w < 8 || w > 128 || ht < 8 || ht > 128 || (w & (w - 1)) || (ht & (ht - 1)) || (e[3] & 31) || e[4] != (e[0] >> 30 & 1 ? 2048 + w * ht / 4 : w * ht * 2) || e[3] > size || e[4] > size - e[3]) return 0;
    }
    return 1;
}
static int texture(int i, const uint32_t *e, const void *from) {
    vram[i] = pvr_mem_malloc(e[4]);
    if(!vram[i]) return 0;
    pvr_txr_load(from, vram[i], e[4]);
    tex_tcw[i] = e[0] | (((uint32_t)(uintptr_t)vram[i] & 0x7fffff) >> 3);
    tex_tsp[i] = (uint32_t)(__builtin_ctz(e[1]) - 3) << 3 | (uint32_t)(__builtin_ctz(e[2]) - 3);
    return 1;
}

int fx_load_mem(const void *image, size_t size) {
    const uint32_t *h = image;
    if(!h || !head_ok(h, size)) return 0;
    fx_free();
    for(uint32_t i = 0; i < h[2]; i++) if(!texture((int)i, h + 8 + i * 8, (const uint8_t *)image + h[11 + i * 8]) && i < 2) { fx_free(); return 0; }
    return 1;
}

static int get(file_t f, uint8_t *to, size_t at, size_t n) {
    size_t got = 0;
    if(fs_seek(f, (off_t)at, SEEK_SET) != (off_t)at) return 0;
    for(int bad = 0; got < n; ) { ssize_t k = fs_read(f, to + got, n - got); if(k > 0) got += (size_t)k; else if(++bad >= 3 || fs_seek(f, (off_t)(at + got), SEEK_SET) != (off_t)(at + got)) break; }
    return got == n;
}
int fx_load_file(const char *fn) {
    static uint8_t buf[32 * 1024] __attribute__((aligned(32)));           /* one texture at a time */
    uint32_t h[8 + 8 * NTEX];
    file_t f = fs_open(fn, O_RDONLY);
    if(f == FILEHND_INVALID) return 0;
    size_t n = fs_total(f), k = n < sizeof h ? n : sizeof h;
    int ok = n >= 96 && get(f, buf, 0, k);
    memset(h, 0, sizeof h);
    if(ok) { memcpy(h, buf, k); ok = head_ok(h, n); }
    if(ok) {
        fx_free();
        for(uint32_t i = 0; i < h[2] && ok; i++) { const uint32_t *e = h + 8 + i * 8; ok = (get(f, buf, e[3], e[4]) && texture((int)i, e, buf)) || i > 1; }
        if(!ok) fx_free();
    }
    fs_close(f);
    return ok;
}

void fx_gpu(float ms) {
    gpu_ms = ms;
    wake_room += ms > 13.0f ? (int)((12.8f - ms) * 30000.0f) : ms < 12.5f ? 4000 : 0;
    wake_room = wake_room < 20000 ? 20000 : wake_room > 240000 ? 240000 : wake_room;
}
void fx_quality(int q) { level = q < 0 ? 0 : q > 2 ? 2 : q; }

static struct { float at[3], a, w, h; int tile; } cloud[2];                 /* 99070, 98FB0, 98EC0 */
void fx_reset(void) {
    cloud[0].a = cloud[1].a = 0;
    npart = nspark = nskid = started = dash_t = hop_t = prev_dash = prev_hop = prev_dive = fx_live = fx_live_max = 0;
    memset(track, 0, sizeof track); memset(burst, 0, sizeof burst); memset(puff_t, 0, sizeof puff_t); memset(puff_n, 0, sizeof puff_n);
    nair = air_t = air_gap = nwake = hop_fire = under_t = 0; out_t = 12; was_y = 1e9f; wake_up = 1; memset(wake_t, 0, sizeof wake_t);
}

/* ---------- simulation ---------- */
static float rnd(void) { seed = seed * 1103515245u + 12345u; return (float)(seed >> 16 & 0x7fff) * (1.0f / 32768.0f); }
static float sq(const float *v) { return v[0] * v[0] + v[1] * v[1] + v[2] * v[2]; }
static int is_water(int a) { return a == 5 || a == 7; }
static int is_soft(int a) { return a == 3 || a == 23 || a == 8 || a == 9 || a == 14; }

/* a full pool gives up its oldest particle */
static part_t *emit(int kind, int tile, const float *p, const float *v, float size, int life, uint32_t rgb) {
    if(npart == MAX_P) { memmove(part, part + 1, sizeof part - sizeof part[0]); npart--; }
    part_t *q = &part[npart++];
    memcpy(q->pos, p, 12);
    if(v) memcpy(q->vel, v, 12); else memset(q->vel, 0, 12);
    q->size = size; q->rgb = rgb; q->life = q->life0 = (int16_t)life; q->kind = (uint8_t)kind; q->tile = (uint8_t)tile; q->wheel = 0; q->pad = (uint8_t)(rnd() * 255.0f);
    return q;
}

static void cloud_step(void);
static void body(const float l[3], float o[3]) {
    for(int k = 0; k < 3; k++) o[k] = car.pos[k] + l[0] * car.rot[0][k] + l[1] * car.rot[1][k] + l[2] * car.rot[2][k];
}

static int smoke_tile(void) { return FX_T_SMOKE + ((int)(rnd() * 4.0f) & 3); }

/* 84d30: count sparks at p, velocity from v, 30 steps, moved at 30 Hz */
static void sparks(const float *p, const float *v, int count) {
    float len = sqrtf(sq(v));
    if(len * .5f < .04f) return;
    int over = nspark + count - MAX_SPARK;                                /* the oldest make room */
    if(over > 0) { memmove(spark, spark + over, (size_t)(nspark - over) * sizeof spark[0]); nspark -= over; }
    while(count-- > 0) {
        spark_t *s = &spark[nspark++];
        for(int k = 0; k < 3; k++) { s->a[k] = s->b[k] = p[k]; s->v[k] = ((rnd() - .5f) * len + v[k] - v[k] / len) * 3.0f; }
        s->life = 30; s->odd = clock60 & 1;
    }
}

/* flame at a wheel: out = towards the side of the wheel, 1 with a dash (45598), 1.3 in a drift and a jump (48a70); vehicles 12..14 are narrow: 2 back inwards with a dash (4555d) */
static void wheel_spot(int i, int dash, float *p) {
    float out = !dash ? 1.3f : car.car >= 12 ? -1.0f : 1.0f;
    if(i & 1) out = -out;
    for(int k = 0; k < 3; k++) p[k] = car.w[i].pos[k] + out * car.rot[0][k];
    p[1] += 1.5f;
}

static void step_parts(void) {
    int n = 0;
    for(int i = 0; i < npart; i++) {
        part_t *p = &part[i];
        const kind_t *k = &KIND[p->kind];
        if(--p->life <= 0) continue;
        if(p->kind == K_WHEEL) {                                                /* tile = 1: dash, stays at the wheel. vel = the way it has flowed back */
            wheel_spot(p->wheel, p->tile, p->pos);
            if(!p->tile) {                                                      /* 48790: each step (2 + speed / 2) against the movement, * .3 front or .5 rear * age / 13 */
                float v = sqrtf(sq(car.vel)), f = v > .01f ? (2.0f / v + .5f) * (p->wheel < 2 ? .3f : .5f) * (float)(13 - p->life) * (1.0f / 13.0f) : 0;
                for(int j = 0; j < 3; j++) { p->vel[j] -= car.vel[j] * f; p->pos[j] += p->vel[j]; }
            }
        }
        else if(p->kind == K_PIPE) { float l[3] = { p->vel[0], p->vel[1], p->vel[2] }; body(l, p->pos); }
        else {
            for(int j = 0; j < 3; j++) p->pos[j] += p->vel[j];
            p->vel[0] *= k->drag; p->vel[2] *= k->drag; p->vel[1] = p->vel[1] * k->dragy + (k->grav < 0 ? k->grav : 0);
            if(k->grav > 0) p->pos[1] += k->grav;
        }
        if(p->kind == K_SMOKE) p->size += .45f * LEVEL[level].grow;       /* .09 * 5 */
        if(p->kind == K_DROP) p->size += .37f;                            /* .08 * .75 * 6.2 */
        if(p->kind == K_SPLASH) p->size += .09f;
        if(p->kind == K_LAND && p->pos[1] < ground + 3.0f) p->pos[1] = ground + 3.0f;
        if(n != i) part[n] = *p;
        n++;
    }
    npart = n;
}

static void step_sparks(void) {
    int n = 0;
    for(int i = 0; i < nspark; i++) {
        spark_t *s = &spark[i];
        if(--s->life < 0) continue;
        if((clock60 & 1) == s->odd) {                                     /* 84a7f */
            memcpy(s->a, s->b, 12);
            for(int k = 0; k < 3; k++) s->b[k] += s->v[k];
            if(s->b[1] < ground && s->v[1] < 0 && s->a[1] >= ground) { s->b[1] = ground; s->v[1] *= -.8f; }     /* 849f7: v -= 1.8 (v.n) n */
            s->v[1] -= .287f;
            for(int k = 0; k < 3; k++) s->v[k] *= .9025f;
        }
        else for(int k = 0; k < 3; k++) s->a[k] = (s->a[k] + s->b[k]) * .5f;
        if(n != i) spark[n] = *s;
        n++;
    }
    nspark = n;
}

/* 47fc0: marks of the last two steps joined, 28 steps */
static void step_skids(int drift, int dir) {
    int n = 0;
    for(int i = 0; i < nskid; i++) if(--skid[i].life > 0) { if(n != i) skid[n] = skid[i]; n++; }
    nskid = n;
    for(int i = 0; i < 4; i++) {
        int a = car.w[i].attr, ok = drift && (a == 0 || a == 1 || a == 4 || (a >= 10 && a <= 13));
        if(!ok) { track[i].on = 0; continue; }
        float s = fsin((float)dir * TURN), c = fcos((float)dir * TURN), l[3], r[3];
        for(int k = 0; k < 3; k++) l[k] = r[k] = car.w[i].pos[k] + (k == 1 ? .5f : 0);
        l[0] -= c; l[2] += s; r[0] += c; r[2] -= s;                       /* model A1 is 1 wide, drawn x2 */
        int turn = (dir - track[i].dir) & 0xffff;
        if(turn > 0x8000) turn = 0x10000 - turn;
        if(track[i].on && turn <= 0x800) {
            if(nskid == MAX_SKID) { memmove(skid, skid + 1, sizeof skid - sizeof skid[0]); nskid--; }
            skid_t *k = &skid[nskid++];
            memcpy(k->a[0], track[i].left, 12); memcpy(k->a[1], track[i].right, 12); memcpy(k->b[0], l, 12); memcpy(k->b[1], r, 12); k->life = 28;
        }
        memcpy(track[i].left, l, 12); memcpy(track[i].right, r, 12); track[i].dir = dir; track[i].on = 1;
    }
}

static void wheel_flame(int i, int dash) {                                /* 454b0 dash, 48790 drift and jump */
    float p[3];
    wheel_spot(i, dash, p);
    int c = 48 + (int)(rnd() * 207.0f);
    emit(K_WHEEL, dash, p, NULL, 4.5f, 13, (uint32_t)c << 16 | (uint32_t)c | 0xc000)->wheel = (uint8_t)i;
}

/* 49260: drops thrown up by the four wheels, fast ones fly wider; from = first wheel, half = the smaller ones of 48ef0 */
static void throw_drops(int from, int every) {
    float up = (sqrtf(sq(car.vel)) - .4f) * .16f + car.vel[1] + .3f;
    for(int i = from; i < 4; i += every) {
        float v[3] = { car.vel[0] + (rnd() - .5f) * 3.0f, up + rnd(), car.vel[2] + (rnd() - .5f) * 3.0f }, p[3] = { car.w[i].pos[0], car.w[i].pos[1] - 2.0f, car.w[i].pos[2] };
        emit(K_DROP, FX_T_DROPS, p, v, (rnd() * .1f + .2f) * 6.2f, 20, 0xffffff);
    }
}

/* 474a0, 49260, 496e0, 49950: what the car does to the water.  level = height of the surface */
static void step_water(const level_t *L) {
    int in = car.water && car.pos[1] < car.water_y, n = 0;
    for(int i = 0; i < nair; i++) {                                       /* 471e0 */
        int l = air[i].life;
        for(int k = 0; k < 3; k++) { air[i].pos[k] += air[i].vel[k]; air[i].vel[k] *= .97f; }
        air[i].pos[1] += .46f; air[i].vel[0] += air[i].ax; air[i].vel[2] += air[i].az;
        if(l <= 0 || air[i].pos[1] > air_top) continue;
        if(l % 20 == 0) { air[i].ax = (rnd() - .5f) * .02f; air[i].az = (rnd() - .5f) * .02f; }
        air[i].life = l - 1;
        if(n != i) air[n] = air[i];
        n++;
    }
    nair = n;
    if(in) {                                                              /* 474a0: four per step for 20 steps, then a pause of 90 to 209 steps; one more in every third step */
        if(air_t > air_gap) { air_t = 0; air_gap = 90 + (int)(rnd() * 119.99f); }
        air_top = car.water_y - 5.0f; n = (air_t < 20 ? 4 : 0) + (rnd() < .3334f); air_t++;
        while(n-- > 0 && nair < MAX_AIR) {
            const float *w = car.w[(int)(rnd() * 4.0f) & 3].pos;
            float *p = air[nair].pos;
            p[0] = w[0] + (rnd() - .5f) * 4.0f; p[1] = w[1]; p[2] = w[2] + (rnd() - .5f) * 4.0f;
            memcpy(air[nair].vel, car.vel, 12); air[nair].vel[1] -= .23f;
            air[nair].ax = (rnd() - .5f) * .02f; air[nair].az = (rnd() - .5f) * .02f; air[nair].size = rnd() * .4f + .6f; air[nair++].life = 180;
        }
    }

    float y = car.pos[1] + 6.0f * car.vel[1];                             /* 49560: comes up through the surface within 6 steps */
    if(in && y > car.water_y && was_y <= car.water_y && car.vel[1] > 1.5f) out_t = 0;
    was_y = y;
    if(out_t < 12) {
        for(int n = 0; n < 2; n++) {
            if(n < 3 - L->every) throw_drops(L->every == 2 ? out_t & 1 : 0, L->every);
            if(rnd() < .5f) continue;
            int q = (int)(rnd() * 8.0f) & 7; float p[3];
            memcpy(p, q < 4 ? car.w[q].pos : car.pos, 12);
            if(q == 4 || q == 5) p[0] += q == 4 ? -7.0f : 7.0f;
            if(q > 5) p[2] += q == 6 ? -12.0f : 12.0f;
            emit(K_SPLASH, FX_T_DROPS, p, NULL, (rnd() + 1.0f) * .08f, 30, 0xffffff);
        }
        out_t++;
    }
    if(in && car.dash == 2 && car.dash_left > 10 && under_t++ % 4 == 0) throw_drops(2, 1);      /* 49950; its picture 51 looks like 32 */

    n = 0;                                                                /* 47070 */
    for(int i = 0; i < nwake; i++) if(--wake[i].life > 0) { wake[i].w += .15f; if(n != i) wake[n] = wake[i]; n++; }
    nwake = n;
    int l = is_water(car.w[2].attr), r = is_water(car.w[3].attr);
    if(in) for(int i = 0; i < 3; i++) {                                   /* 496e0: rear wheels and the middle of the car, each once in 5 steps */
        if(wake_t[i] == 0 && (i == 0 ? l : i == 1 ? r : l && r) && nwake < MAX_WAKE) {
            const float *p = i < 2 ? car.w[i + 2].pos : car.pos;
            float v = sqrtf(car.vel[0] * car.vel[0] + car.vel[2] * car.vel[2]), a = (float)((fabsf(car.speed) > 2.0f ? car.heading : car.yaw) & 0xffff) * TURN;
            wake[nwake].pos[0] = p[0]; wake[nwake].pos[1] = car.water_y + wake_up; wake[nwake].pos[2] = p[2]; wake[nwake].s = fsin(a); wake[nwake].c = fcos(a);
            wake[nwake].w = .3f + .05f * v; wake[nwake].len = v * .26667f; wake[nwake++].life = 30; wake_t[i] = 1;
        }
    }
    if(in) { wake_up = wake_up == 1.0f ? 1.2f : 1.0f; for(int i = 0; i < 3; i++) if(wake_t[i] && ++wake_t[i] > 5) wake_t[i] = 0; }
}

void fx_step(const fx_car_t *c) {
    const level_t *L = &LEVEL[level];
    car = *c;
    clock60++; cloud_step();
    float v2 = sq(car.vel), sp = car.speed;
    int dir = car.heading & 0xffff, diff = (car.heading - car.yaw) & 0xffff, ad = diff > 0x8000 ? 0x10000 - diff : diff;
    int ro = car.roll & 0xffff, flat, down = 0, wet = 0, land;
    if(ro > 0x8000) ro = 0x10000 - ro;
    flat = ro < 0x800;
    if(car.has_ground) ground = car.ground_y;
    float gy = 0;
    for(int i = 0; i < 4; i++) if(car.w[i].attr >= 0) { gy += car.w[i].pos[1]; down++; wet += is_water(car.w[i].attr); }
    if(down) ground = gy / (float)down;
    else if(!started && !car.has_ground) ground = car.pos[1];
    int drift = v2 > 2.0f && flat && ad > 0x1000;                         /* 48c40, 47fc0 */

    step_parts();
    step_sparks();
    step_skids(drift, dir);
    step_water(L);
    for(int i = 0; i < 2; i++) if(burst[i].life && ++burst[i].age >= burst[i].life) burst[i].life = 0;

    /* dash: exhaust burst, sparks, flames at the rear wheels (47df0) */
    if(car.dash == 2) {
        const float *pp = PIPE[car.car < 0 || car.car > 14 ? 0 : car.car];
        if(prev_dash != 2) dash_t = 0;
        for(int j = 0; j < (int)pp[0]; j++) {
            float l[3] = { j ? -pp[1] : pp[1], pp[2], pp[3] }, p[3];
            body(l, p);
            if(dash_t == 0) emit(K_PIPE, FX_T_FLASH, p, l, 1.6f, 14, 0xffffff);
            if(dash_t == 7 || dash_t == 8) for(int n = 0; n < 4; n++) {
                float v[3];
                for(int k = 0; k < 3; k++) v[k] = car.vel[k] - 3.0f * car.rot[2][k] + (rnd() - .5f) * 3.3f;    /* cone of .589 rad */
                emit(K_DOT, FX_T_FLASH, p, v, .6f, 24, 0xffd040);
            }
        }
        if(prev_dash != 2) for(int i = 0; i < 4; i++) if(car.w[i].attr >= 0) wheel_flame(i, 1);
        if(dash_t >= 7 && dash_t <= 51 && dash_t % L->every == 0) for(int i = 2; i < 4; i++) {
            int a = car.w[i].attr;
            if(a < 0 || is_water(a)) continue;
            for(int n = 0; n < (level == 2 ? 3 : 1); n++) {
                float p[3], sz = ((rnd() * 1.5f - .3f) * (sp / 15.0f + .6f)) * .9f, col = 255.0f - rnd() * sp * sp / 144.0f * 255.0f;
                for(int k = 0; k < 3; k++) p[k] = car.w[i].pos[k] - car.vel[k] * (float)n * (1.0f / 3.0f);
                if(col < 48.0f) col = 48.0f;
                p[1] -= 2.0f;
                emit(K_DASH, FX_T_FLAME + (int)(rnd() * 2.99f), p, car.vel, (sz * .6f + 1.2f) * 3.6f, 16, (uint32_t)col << 16 | 0xe000 | (uint32_t)col);
            }
        }
        dash_t++;
    }

    /* drift: flames at the wheels, light smoke from two wheels: the right ones (1, 3) while the car moves to the left of where it looks (48c40; 44530 takes yaw - heading) */
    if(drift && clock60 % (2 * L->every) == 0) for(int i = 0; i < 4; i++) if(car.w[i].attr >= 0 && (L->front || i > 1)) wheel_flame(i, 0);
    if(ad > 0x1000 && v2 > .01f && clock60 % 3 && (L->every == 1 || clock60 % 2 == 0)) for(int i = diff < 0x8000 ? 1 : 0; i < 4; i += 2) {
        if(car.w[i].attr < 0 || (!L->front && i < 2)) continue;
        float p[3] = { car.w[i].pos[0], car.w[i].pos[1] + 5.0f, car.w[i].pos[2] };
        emit(K_DRIFT, smoke_tile(), p, car.vel, 5.0f, 24, 0xf0f0ff);
    }

    for(int i = 0; i < 4; i++) {
        const fx_wheel_t *w = &car.w[i];
        int a = w->attr;
        /* tyre smoke (47900): the counter runs while the wheel slips, one puff per 6 steps; at once after a jump or on new soft ground */
        int slide = flat && ad > 0x1000 && v2 > 1.0f, slip = a >= 0 && (w->slip > (i < 2 ? .6f : .4f) || slide || (is_soft(a) && v2 > 1.0f));
        if(a < 0 || (a != puff_a[i] && is_soft(a))) puff_t[i] = 100;
        puff_a[i] = a; puff_t[i] += slip;
        if(a >= 0 && puff_t[i] > 5) {
            puff_t[i] = 0;
            if(!is_water(a) && (L->front || i > 1 || is_soft(a)) && ++puff_n[i] % (level ? 1 : 2) == 0) {
                float p[3] = { w->pos[0], w->pos[1] + 1.0f, w->pos[2] };  /* original: 2 below, with a depth offset */
                emit(K_SMOKE, smoke_tile(), p, car.vel, (rnd() + 1.0f) * (is_soft(a) ? 1.35f : slide ? 1.5f : 1.0f), 30, is_soft(a) ? 0xcc994c : 0xffffff)->wheel = is_soft(a);
            }
        }
        if(a < 0) continue;
        if((a == 3 || a == 23) && (ad > 0x1000 || (car.dash == 2 && car.dash_left > 10 && i > 1)) && v2 > .25f && clock60 % L->every == 0) {   /* 45b90 */
            float f = fabsf(sp) * .05f + .4f, v[3];
            f = f > 1.0f ? 1.0f : f < .5f ? .5f : f;
            v[0] = (car.vel[0] + rnd() * 1.5f - .75f) * f; v[1] = (car.vel[1] + rnd() * 1.5f + .5f) * f; v[2] = (car.vel[2] + rnd() * 1.5f - .75f) * f;
            emit(K_GRASS, FX_T_GRASS, w->pos, v, 1.3f, 30, 0xffffff);
        }
        if(a == 9) {
            if(car.dash == 2 && car.dash_left > 20 && clock60 % (2 * L->every) == 0) emit(K_DIRT, FX_T_DIRT, w->pos, car.vel, 6.0f, 12, 0xffffff);  /* 46100 */
            if(fabsf(sp) > 1.0f && clock60 % (4 * L->every) == 0 && (i > 1 || rnd() < .33f)) emit(K_DUST, smoke_tile(), w->pos, car.vel, 5.0f, 60, 0x937452);     /* 464d0 */
        }
        if(is_water(a) && v2 > .04f) {                                    /* 48ef0 */
            float fast = fabsf(sp) > 5.0f ? 3.0f : 1.0f, v[3], s = fabsf(sp) * .05f + .5f;
            if(clock60 % L->every == 0) for(int n = 0; n < (fast > 1.0f && level == 2 ? 2 : 1); n++) {
                v[0] = car.vel[0] + (rnd() - .5f) * fast; v[2] = car.vel[2] + (rnd() - .5f) * fast; v[1] = car.vel[1] + rnd() + (fabsf(sp) - .4f) * .16f + .3f;
                emit(K_DROP, FX_T_DROPS, w->pos, v, (rnd() * .1f + .2f) * 3.1f, 20, 0xffffff);
            }
            if(L->spray && clock60 % (3 * L->every) == 0) emit(K_SPRAY, FX_T_SPRAY, w->pos, car.vel, 7.0f * (s > 1.0f ? 1.0f : s), 10, 0xffffff);
        }
    }

    if(hop_fire > 0) hop_fire--;                                          /* 44ad0: 13 steps, also after the landing */
    /* small jump (49ae0) */
    if(car.hop == 4) {
        if(prev_hop != 4) hop_t = 0;
        if(++hop_t == 1) { for(int i = 0; i < 4; i++) wheel_flame(i, 0); hop_fire = 14; hop_room = gpu_ms > 15.3f ? 0 : gpu_ms > 14.6f ? 15000 : gpu_ms < 10.0f ? 200000 : (int)((15.0f - gpu_ms) * 40000.0f); }     /* [P] room up to 15 ms: 1 ms = 125000 pixels on average, 40000 in the worst pictures of the model */
        if(hop_t >= 3 && hop_t <= 27 && hop_t % 6 == 3) {
            float p[3] = { car.pos[0] + rnd() * 20.0f - 10.0f, ground + 3.0f, car.pos[2] + rnd() * 20.0f - 10.0f };
            emit(K_HOP, smoke_tile(), p, NULL, 5.0f, 40 - hop_t, 0xb0b0b8);
        }
    }
    /* landing (48520): ring and dust, or a splash in water */
    land = prev_hop == 4 && car.hop != 4 && down;
    if(land && wet < 2) {
        burst[0].age = 0; burst[0].life = 10; burst[0].water = 0; burst[0].rgb = 0xffffff; burst[0].rx = burst[0].rz = 58.0f; burst[0].h = 7.0f;
        burst[0].pos[0] = car.pos[0]; burst[0].pos[1] = ground + .5f; burst[0].pos[2] = car.pos[2]; burst[0].sx = 0; burst[0].cx = 1;
        for(int i = 0; i < 4; i++) if(car.w[i].attr >= 0) for(int n = 0; n < (level ? 2 : 1); n++) {
            float side = (i & 1 ? -1.0f : 1.0f), o = 2.0f + rnd() * 3.0f, k = .8f + rnd() * .3f, p[3], v[3];
            for(int j = 0; j < 3; j++) { p[j] = car.w[i].pos[j] + side * o * car.rot[0][j]; v[j] = car.vel[j] * .95f + side * k * car.rot[0][j]; }
            emit(K_LAND, smoke_tile(), p, v, 5.0f, 40, 0xc7a46c);
        }
    }
    int dive = car.water && car.pos[1] < car.water_y;
    if((land && wet >= 2) || (dive && !prev_dive && car.vel[1] < -1.0f)) {  /* 46bb0 */
        float s = fabsf(sp) * .0583f, x = s * 1.0714f + .7f, y = s * 1.2857f + .6f;
        if(x > 1.2f) x = 1.2f;
        if(y > 1.6f) y = 1.6f;
        burst[1].age = 0; burst[1].life = 50; burst[1].water = 1; burst[1].rgb = 0xffffff; burst[1].rx = 36.0f * x; burst[1].rz = 48.0f * x; burst[1].h = 31.0f * y;
        burst[1].pos[0] = car.pos[0]; burst[1].pos[1] = dive ? car.water_y : ground + .5f; burst[1].pos[2] = car.pos[2];
        burst[1].sx = fsin((float)(car.yaw & 0xffff) * TURN); burst[1].cx = fcos((float)(car.yaw & 0xffff) * TURN);
    }

    /* 43390, 269a7: where the car struck something; fewer than the original (L->sparks of 7), at most 24 per step */
    if(started) for(int i = 0, left = 24; i < car.nhit && left > 0; i++) {
        int n = (car.sparks[i] * L->sparks + 6) / 7;
        if(n > left) n = left;
        sparks(car.hit[i], car.vel, n); left -= n;
    }
    prev_dash = car.dash; prev_hop = car.hop; prev_dive = dive; started = 1;
    fx_live = npart + nspark + nskid;
    if(fx_live > fx_live_max) fx_live_max = fx_live;
}

/* ---------- drawing ---------- */
typedef struct { float X, Y, w, u, v; uint32_t c; } sv_t;
static matrix_t vm __attribute__((aligned(32)));
static float eye[3], rgt[3], upv[3];
static pvr_dr_state_t *dr;
static int sent, room, limit;
static uint32_t now_hdr;
enum { H_ALPHA = 1, H_ADD, H_FLAT, H_FLATADD, H_FLATRING, H_FLATONE, H_LAMP, H_ALPHA2, H_ADD2 };

void fx_begin(const matrix_t view, const float e[3], const float r[3], const float u[3]) {
    memcpy(vm, view, sizeof vm); memcpy(eye, e, 12); memcpy(rgt, r, 12); memcpy(upv, u, 12);
    ncoin = 0; nfire = nplume = nring = ndest = nblob = nbub = arrow.n = 0;
}

void fx_ring(const float p[3], float r, uint32_t c, const float *h) {
    if(nring < MAX_RING) { memcpy(ring[nring].pos, p, 12); ring[nring].r = r; ring[nring].h = h; ring[nring++].c = c; }
}

#include "fx_coin.h"
#define MAX_COIN 12
static struct { float pos[3], scale; uint32_t rgb, turn; int n; } coins[MAX_COIN];
void fx_coin(const float p[3], int n, uint32_t rgb, uint32_t turn, float scale) {
    if(ncoin < MAX_COIN && n > 0 && n < 5) { memcpy(coins[ncoin].pos, p, 12); coins[ncoin].n = n - 1; coins[ncoin].rgb = rgb; coins[ncoin].turn = turn; coins[ncoin++].scale = scale; }
}

void fx_dest(const float (*p)[3], int n, uint32_t frame) {
    if(ndest < MAX_DEST && p && n > 1) { dest[ndest].p = p; dest[ndest].n = n > MAX_POLY ? MAX_POLY : n; dest[ndest++].frame = frame; }
}

void fx_arrow(const float (*tri)[4][3], int n, const float pos[3], const float d[3], float roll, float scale, const float rgb[3]) {
    /* a9fb0: the shortest turn that brings the tip, -z, to d; then 14ed0: roll about the arrow itself */
    float c = fcos(roll), s = fsin(roll), k = 1.0f - d[2], u[3] = { 1, 0, d[0] }, v[3] = { 0, -1, d[1] };
    if(k > .0001f) { k = 1.0f / k; u[0] = 1.0f - d[0] * d[0] * k; u[1] = v[0] = -d[0] * d[1] * k; v[1] = 1.0f - d[1] * d[1] * k; }
    for(int i = 0; i < 3; i++) { arrow.m[0][i] = u[i] * c + v[i] * s; arrow.m[1][i] = v[i] * c - u[i] * s; arrow.m[2][i] = -d[i]; }
    memcpy(arrow.pos, pos, 12); memcpy(arrow.rgb, rgb, 12); arrow.tri = tri; arrow.n = n; arrow.scale = scale;
}

void fx_shadow(const float p[3], float fx, float fz, float w, float l) {
    if(nblob < MAX_BLOB) { memcpy(blob[nblob].pos, p, 12); blob[nblob].fx = fx; blob[nblob].fz = fz; blob[nblob].w = w; blob[nblob++].l = l; }
}

/* blend codes: 0 zero, 1 one, 4 source alpha, 5 one minus source alpha */
static void header(uint32_t which) {
    static const uint8_t src[10] = { 0, 4, 4, 4, 4, 1, 1, 1, 4, 4 }, dst[10] = { 0, 5, 1, 5, 1, 5, 0, 1, 5, 1 }, tex[10] = { 0, 1, 1, 0, 0, 0, 0, 2, 3, 3 };
    if(which == now_hdr) return;
    now_hdr = which;
    uint32_t t = tex[which], *h = (uint32_t *)pvr_dr_target(*dr);
    h[0] = (which == H_FLATONE ? 0x808C0000u : 0x828C0000u) | (t ? 8 : 0) | 2;
    h[1] = 6u << 29 | (t ? 1u << 25 : 0) | (which == H_FLATONE ? 0 : 1u << 26) | 1u << 23;     /* depth test, no depth write but for what is solid, no culling */
    h[2] = (uint32_t)src[which] << 29 | (uint32_t)dst[which] << 26 | 2u << 22 | 1u << 20 | 3u << 6 | (t ? 1u << 13 | 3u << 15 | tex_tsp[t - 1] : 0);
    h[3] = t ? tex_tcw[t - 1] : 0;
    h[4] = h[5] = h[6] = h[7] = 0;
    pvr_dr_commit(h);
    sent++;
}

static inline void put(uint32_t flags, float x, float y, float z, float u, float v, uint32_t c) {
    if(li_wet) c = li_wetc(c);
    pvr_vertex_t *o = pvr_dr_target(*dr);
    o->flags = flags; o->x = x; o->y = y; o->z = z; o->u = u; o->v = v; o->argb = c; o->oargb = 0;
    pvr_dr_commit(o);
    sent++;
}

static void project(const float *p, sv_t *o) {
    register float x __asm__("fr12") = p[0], y __asm__("fr13") = p[1], z __asm__("fr14") = p[2], w __asm__("fr15") = 1.0f;
    mat_trans_nodiv(x, y, z, w);
    o->X = x; o->Y = y; o->w = w;
}

static uint32_t mixc(uint32_t a, uint32_t b, float t) {
    uint32_t r = 0;
    int k = (int)(t * 256.0f);
    for(int s = 0; s < 32; s += 8) { int p = a >> s & 255, q = b >> s & 255; r |= (uint32_t)((p + ((q - p) * k >> 8)) & 255) << s; }
    return r;
}

/* the part of a convex polygon that is on the screen, in pixels */
static float on_screen(const sv_t *s, int n) {
    float a[12][2], b[12][2], r = 0;
    for(int i = 0; i < n; i++) { a[i][0] = s[i].X; a[i][1] = s[i].Y; }
    for(int e = 0; e < 4 && n > 2; e++) {
        const int k = e & 1; const float g = e < 2 ? 1.0f : -1.0f, d = e < 2 ? 0 : k ? 480.0f : 640.0f;
        int m = 0;
        for(int i = 0; i < n; i++) {
            const float *p = a[i], *q = a[i + 1 < n ? i + 1 : 0], u = (p[k] - d) * g, v = (q[k] - d) * g;
            if(u >= 0) { b[m][0] = p[0]; b[m++][1] = p[1]; }
            if((u >= 0) != (v >= 0)) { const float t = u / (u - v); b[m][0] = p[0] + (q[0] - p[0]) * t; b[m++][1] = p[1] + (q[1] - p[1]) * t; }
        }
        memcpy(a, b, sizeof a); n = m;
    }
    for(int i = 0; i < n; i++) { const float *p = a[i], *q = a[i + 1 < n ? i + 1 : 0]; r += p[0] * q[1] - q[0] * p[1]; }
    return n > 2 ? fabsf(r) * .5f : 0;
}

/* convex polygon of n points already multiplied out (screen x, y, 1/w): limits, then one strip */
static void polygon(uint32_t hdr, const sv_t *s, int n, float pull) {
    float x0 = 640, x1 = 0, y0 = 480, y1 = 0, area = 0, box;
    for(int i = 0; i < n; i++) {
        const sv_t *b = &s[(i + 1) % n];
        area += s[i].X * b->Y - b->X * s[i].Y;
        if(s[i].X < x0) x0 = s[i].X;
        if(s[i].X > x1) x1 = s[i].X;
        if(s[i].Y < y0) y0 = s[i].Y;
        if(s[i].Y > y1) y1 = s[i].Y;
    }
    if(x0 < 0) x0 = 0;
    if(y0 < 0) y0 = 0;
    if(x1 > 640) x1 = 640;
    if(y1 > 480) y1 = 480;
    if(x1 <= x0 || y1 <= y0) return;                                      /* outside the screen */
    area = fabsf(area) * .5f;
    if(area < .25f) return;                                               /* the PVR dislikes empty triangles */
    box = (x1 - x0) * (y1 - y0);
    if(area > box) area = box;
    if(area > 4000.0f) area = on_screen(s, n);                            /* a wall beside the car reaches far out of the picture: only what is seen costs */
    if(fx_pixels + (int)area > limit || sent + n + 1 > room) { fx_skipped++; return; }
    fx_pixels += (int)area;
    if(area < 4.0f) {                                                     /* the outline of a far destination: more than a hundred triangles on some pixels */
        int i = 2;
        while(i < n && no_pixel(&s[0].X, &s[i - 1].X, &s[i].X)) i++;
        if(i == n) return;
    }
    header(hdr);
    for(int i = 0, a = 0, b = n - 1; i < n; i++) {                        /* 0, n-1, 1, n-2 ... */
        const sv_t *p = i & 1 ? &s[b--] : &s[a++];
        put(i == n - 1 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, p->X, p->Y, p->w * pull, p->u, p->v, p->c);
    }
}

/* four corners in order around the quad, world space; pull > 1 brings the depth nearer */
static void quad(uint32_t hdr, float p[4][3], int tile, uint32_t c0, uint32_t c1, float pull) {
    sv_t in[4], o[6];
    int n = 0, near = 0;
    float u0 = 0, v0 = 0, du = 1, dv = 1;
    if(tile >= FX_T2) { u0 = ((float)(tile & 1) * 32.0f + .5f) / 64.0f; v0 = ((float)(tile >> 1 & 1) * 32.0f + .5f) / 64.0f; du = dv = 31.0f / 64.0f; }
    else if(tile >= 0) { u0 = ((float)(tile & 3) * 32.0f + .5f) / 128.0f; v0 = ((float)(tile >> 2) * 32.0f + .5f) / 128.0f; du = dv = 31.0f / 128.0f; }
    for(int i = 0; i < 4; i++) {
        project(p[i], &in[i]);
        in[i].u = u0 + (i == 1 || i == 2 ? du : 0); in[i].v = v0 + (i > 1 ? dv : 0); in[i].c = i > 1 ? c1 : c0;
        near += in[i].w <= NEAR_W;
    }
    if(near == 4) return;
    for(int i = 0; i < 4; i++) {
        const sv_t *a = &in[i], *b = &in[(i + 1) & 3];
        if(a->w > NEAR_W) o[n++] = *a;
        if(near && (a->w > NEAR_W) != (b->w > NEAR_W)) {
            float t = (NEAR_W - a->w) / (b->w - a->w);
            o[n].X = a->X + (b->X - a->X) * t; o[n].Y = a->Y + (b->Y - a->Y) * t; o[n].w = NEAR_W;
            o[n].u = a->u + (b->u - a->u) * t; o[n].v = a->v + (b->v - a->v) * t; o[n++].c = mixc(a->c, b->c, t);
        }
    }
    if(n < 3) return;
    for(int i = 0; i < n; i++) { float q = 1.0f / o[i].w; o[i].X *= q; o[i].Y *= q; o[i].w = q; }
    polygon(hdr, o, n, pull);
}

/* line of a fixed width in pixels, as the original draws it */
static void line(uint32_t hdr, const float *a, const float *b, float px, uint32_t ca, uint32_t cb) {
    sv_t s[2], o[4];
    project(a, &s[0]); project(b, &s[1]);
    if(s[0].w <= NEAR_W && s[1].w <= NEAR_W) return;
    for(int i = 0; i < 2; i++) if(s[i].w <= NEAR_W) {
        const sv_t *q = &s[!i];
        float t = (NEAR_W + .01f - s[i].w) / (q->w - s[i].w);
        s[i].X += (q->X - s[i].X) * t; s[i].Y += (q->Y - s[i].Y) * t; s[i].w = NEAR_W + .01f;
    }
    for(int i = 0; i < 2; i++) { float q = 1.0f / s[i].w; s[i].X *= q; s[i].Y *= q; s[i].w = q; }
    float dx = s[1].X - s[0].X, dy = s[1].Y - s[0].Y, l = dx * dx + dy * dy;
    if(l < .01f) return;
    l = px * .5f * frsqrt(l); dx *= l; dy *= l;
    for(int i = 0; i < 4; i++) {
        float k = i == 0 || i == 3 ? 1.0f : -1.0f;
        o[i] = s[i > 1]; o[i].X -= dy * k; o[i].Y += dx * k; o[i].u = o[i].v = 0; o[i].c = i > 1 ? cb : ca;
    }
    polygon(hdr, o, 4, 1.001f);
}

static float squash = 1.0f;                                               /* height : width of the next pictures */
static void billboard(uint32_t hdr, const float *pos, float half, float rot, int tile, uint32_t c) {
    float p[4][3], s = fsin(rot) * half, k = fcos(rot) * half, d[3] = { eye[0] - pos[0], eye[1] - pos[1], eye[2] - pos[2] }, l = sq(d);
    int a = (int)(c >> 24);
    if(l < 24.0f * 24.0f) return;
    l = fsqrt(l);
    if(l < 56.0f) a = (int)((float)a * (l - 24.0f) * (1.0f / 32.0f));     /* [P] fades before the camera, saves whole-screen quads */
    if(a < 4) return;
    for(int i = 0; i < 4; i++) {
        float x = i == 1 || i == 2 ? 1.0f : -1.0f, y = i < 2 ? squash : -squash, X = x * k - y * s, Y = x * s + y * k;
        for(int j = 0; j < 3; j++) p[i][j] = pos[j] + rgt[j] * X + upv[j] * Y;
    }
    quad(hdr, p, tile, (c & 0xffffff) | (uint32_t)a << 24, (c & 0xffffff) | (uint32_t)a << 24, l / (l - (hdr == H_ADD ? 2.0f : half < 6.0f ? half : 6.0f)));     /* 42b90: depth toward the camera; amounts [P] */
}

static void draw_shadow(void) {
    float c[3] = { 0, 0, 0 }, ax[3], az[3], p[4][3], h, grow;
    int down = 0;
    for(int i = 0; i < 4; i++) down += car.w[i].attr >= 0;
    if(down == 4) {                                                       /* plane through the wheels */
        for(int k = 0; k < 3; k++) {
            const float a = car.w[0].pos[k], b = car.w[1].pos[k], d = car.w[2].pos[k], e = car.w[3].pos[k];
            ax[k] = a + d - b - e; az[k] = a + b - d - e; c[k] = (a + b + d + e) * .25f;
        }
        h = 0;
    }
    else {
        for(int k = 0; k < 3; k++) { ax[k] = car.rot[0][k]; az[k] = car.rot[2][k]; c[k] = car.pos[k]; }
        ax[1] = az[1] = 0; c[1] = ground; h = car.pos[1] - ground;
        if(h < 0) h = 0;
    }
    if(sq(ax) < 1e-4f || sq(az) < 1e-4f) return;
    float qx = frsqrt(sq(ax)), qz = frsqrt(sq(az));
    if(h > 160.0f) return;
    grow = 1.0f + h * .004f;                                              /* [P] */
    for(int i = 0; i < 4; i++) {
        float x = (i == 1 || i == 2 ? 12.4f : -12.4f) * grow * qx, z = (i < 2 ? 28.3f : -34.3f) * grow * qz;                     /* car 0: 9.8 x 26.9 around z -3, plus the soft edge */
        for(int k = 0; k < 3; k++) p[i][k] = c[k] + ax[k] * x + az[k] * z + (k == 1 ? .4f : 0);
    }
    uint32_t col = (uint32_t)(160.0f * (1.0f - h / 160.0f)) << 24;        /* a0000000 at 5ea12 */
    quad(H_ALPHA, p, FX_T_SHADOW, col, col, 1.002f);
}

static void draw_lamps(void) {
    float f[3] = { car.rot[2][0], 0, car.rot[2][2] }, l = f[0] * f[0] + f[2] * f[2], p[4][3], g[3], dy = 0;
    if(l < .25f) return;
    l = frsqrt(l); f[0] *= l; f[2] *= l;
    if(car.w[0].attr >= 0 && car.w[2].attr >= 0) {                        /* slope of the road under the car, limited */
        float dx = car.w[0].pos[0] - car.w[2].pos[0], dz = car.w[0].pos[2] - car.w[2].pos[2], n = dx * dx + dz * dz;
        if(n > 1.0f) dy = (car.w[0].pos[1] - car.w[2].pos[1]) * frsqrt(n);
        dy = dy > .6f ? .6f : dy < -.6f ? -.6f : dy;
    }
    float len = level ? 150.0f : 110.0f;                                  /* [P]; half width = tan(.81 / 2), 72610 */
    for(int i = 0; i < 4; i++) {
        float x = (i == 1 || i == 2 ? 1.0f : -1.0f) * len * .43f, z = i < 2 ? 20.0f : 20.0f + len;
        p[i][0] = car.pos[0] + f[0] * z + f[2] * x; p[i][1] = ground + z * dy + .6f; p[i][2] = car.pos[2] + f[2] * z - f[0] * x;
    }
    quad(H_LAMP, p, -1, 0xffc0c0c0, 0xffc0c0c0, 1.003f);
    for(int i = 0; i < 4 && car.car < 12; i++) {                          /* lamp places of car 0, bank40 object 15; 12..14 have them in their own packs (ride_parts) */
        float o[3] = { i & 1 ? -8.0f : 8.0f, i < 2 ? 6.2f : 5.8f, i < 2 ? 23.0f : -29.5f };
        body(o, g);
        billboard(H_ADD, g, i < 2 ? 5.0f : 3.0f, 0, FX_T_FLASH, i < 2 ? 0x70ffffe0 : 0x60ff2010);
    }
}

static void draw_burst(int i) {
    float t = (float)burst[i].age / (float)burst[i].life, p[4][3], k, h, a;
    int seg = level ? 12 : 8;
    if(burst[i].water) { k = .4f + .6f * fsqrt(t); h = burst[i].h * 4.0f * t * (1.0f - t); a = t < .5f ? 1.0f : 2.0f - 2.0f * t; }  /* [P] curve of 46cc0's 50 frames */
    else { k = .04f + .96f * t; h = burst[i].h * t; a = 1.0f - t; }
    uint32_t c0 = burst[i].rgb | (uint32_t)(a * 200.0f) << 24;
    for(int s = 0; s < seg; s++) {
        for(int j = 0; j < 4; j++) {
            float g = 6.2831853f * (float)(s + (j == 1 || j == 2)) / (float)seg, w = j < 2 ? 1.0f : (burst[i].water ? .8f : .62f);
            float x = fsin(g) * burst[i].rx * k * w, z = fcos(g) * burst[i].rz * k * w;
            p[j][0] = burst[i].pos[0] + x * burst[i].cx + z * burst[i].sx; p[j][1] = burst[i].pos[1] + (j < 2 ? h : 0); p[j][2] = burst[i].pos[2] - x * burst[i].sx + z * burst[i].cx;
        }
        quad(H_ALPHA, p, FX_T_STRIP, c0, c0, 1.002f);
    }
    if(burst[i].water && level) for(int s = 0; s < 4; s++) {              /* ripple: tile = quarter ring, centre at its lower right */
        float x = s & 1 ? 1.0f : -1.0f, z = s & 2 ? 1.0f : -1.0f;
        for(int j = 0; j < 4; j++) {
            float lx = j == 0 || j == 3 ? x * 14.3f * (1.0f + 3.0f * t) * 1.4f : 0, lz = j < 2 ? z * 28.8f * (1.0f + 2.0f * t) : 0;
            p[j][0] = burst[i].pos[0] + lx * burst[i].cx + lz * burst[i].sx; p[j][1] = burst[i].pos[1] + .2f; p[j][2] = burst[i].pos[2] - lx * burst[i].sx + lz * burst[i].cx;
        }
        quad(H_ALPHA, p, FX_T_RIPPLE, c0, c0, 1.001f);
    }
}

static void draw_part(const part_t *p) {
    int n = p->life, tile = p->tile;
    float a, s = p->size, rot = 0;
    switch(p->kind) {
        case K_SMOKE: a = (float)n * 8.5f * (p->wheel ? .6f : 1.0f); rot = (float)p->pad * .02464f; break;
        case K_DRIFT: { float q = .9f; for(int i = p->life0 - n; i > 0 && q > .02f; i--) q *= .75f; s *= 1.0f - q; a = (float)n * 4.25f; rot = (float)n * .1f + p->pad; break; }
        case K_HOP:   a = (float)n * 6.375f * .5f; s *= 1.0f + 2.0f * (1.0f - (float)n / (float)p->life0); break;     /* half alpha [P] */
        case K_LAND:  a = n > 20 ? 178.5f : (float)n * 8.925f; s *= (float)(40 - n) * .075f + .8f; rot = p->pad; break;
        case K_DASH:  a = (float)n * 10.625f; if(n < 8) s *= .5f + (float)n * .0625f; tile = FX_T_FLAME + ((n >> 1) + p->pad) % 3; break;
        case K_WHEEL: a = (float)n * (255.0f / 13.0f); s *= p->wheel < 2 ? (float)n / 26.0f + .3f : ((float)n * .0538f + .5f) * 1.1f; tile = FX_T_FLAME + ((n >> 1) + p->pad) % 3; break;
        case K_PIPE:  a = (float)n * 18.0f; s = 1.6f + (float)(14 - n) * .4f; rot = (float)n; break;                    /* size EB..F0 */
        case K_DOT:   a = (float)n * 10.625f; break;
        case K_GRASS: a = n > 15 ? 255.0f : (float)n * 17.0f; rot = (float)n * .25f + p->pad; break;
        case K_DUST:  a = (float)n * 1.6f; s *= 1.0f + (float)(60 - n) * .01f; rot = (float)n * .01f + p->pad; break;
        case K_DIRT:  a = ((float)n * .0542f + .05f) * 255.0f; s *= 1.0f + (float)(12 - n) * .1f; break;
        case K_DROP:  a = (float)n * 25.5f; break;
        case K_SPLASH: a = (float)n * 8.5f; s *= 6.25f * 1.5f * .9f; squash = .65f / .9f; break;
        default:      a = (float)n * 20.0f; s *= 1.0f + (float)(10 - n) * .08f; break;
    }
    if(a > 255.0f) a = 255.0f;
    float q[3] = { p->pos[0], p->pos[1], p->pos[2] };
    if(p->kind == K_DASH || p->kind == K_SPRAY || p->kind == K_DIRT) q[1] += s;       /* the sprite stands on its foot */
    billboard(KIND[p->kind].add ? H_ADD : H_ALPHA, q, s, rot, tile, p->rgb | (uint32_t)a << 24);
    squash = 1.0f;
}

/* 44ad0: green fire at the wheels in a jump. The models turn with the way the car goes, 9.8 degrees up; the rear wheels have a second one and a flash for 7 steps.
 * Below quality 2 every other rectangle with twice the opacity [P]: they lie on each other and most of it is white anyway.
 * Right and left wheel take turns, so that what the pixel limit leaves out is missing on both sides */
static void draw_hop(void) {
    int k = 13 - hop_fire;
    float g = (float)(car.heading & 0xffff) * TURN, s = fsin(g), c = fcos(g), m[2][2][3][3], a = .4f + .6f * (float)(7 - k) / 7.0f, o[4][3]; uint32_t rgb[4]; int near[4], own = limit - fx_pixels;
    limit = fx_pixels + hop_room;
    if(car.speed < 0) { s = -s; c = -c; }
    for(int i = 0; i < 4; i++) {
        float e, l = 0;
        for(int j = 0; j < 3; j++) { o[i][j] = car.w[i].pos[j] - (j == 1 ? 2.0f : 0); e = o[i][j] - eye[j]; l += e * e; }
        near[i] = l < 24.0f * 24.0f; rgb[i] = car.water && car.w[i].pos[1] < car.water_y ? 0x2020ff : 0xffffff;
        float x = i & 1 ? 1.2f : -1.2f, y = i > 1 ? 1.0f : 1.2f, (*t)[3] = m[i > 1][i & 1];
        t[0][0] = c * x; t[0][1] = 0; t[0][2] = -s * x; t[1][0] = -.1709f * y * s; t[1][1] = .9853f * y; t[1][2] = -.1709f * y * c; t[2][0] = .9853f * y * s; t[2][1] = .1709f * y; t[2][2] = .9853f * y * c;
    }
    if(k < 7) for(int i = 2; i < 4; i++) if(!near[i]) billboard(H_ADD2, o[i], HOP_FLASH[k] * 1.1f, 0, FX_T_STAR, (uint32_t)(a * 255.0f) << 24 | rgb[i]);     /* 1.2 wide, 1 high */
    for(int part = k < 7 ? 0 : 1; part < 3; part++) {                     /* second model of the rear wheels, first of the rear, first of the front */
        int at = part ? k : 13 + k, thin = level < 2 && HOP_AT[at + 1] - HOP_AT[at] > 3;
        for(int q = HOP_AT[at]; q < HOP_AT[at + 1]; q += 1 + thin) for(int side = 0; side < 2; side++) {
            int i = part == 2 ? side : 2 + side;
            float p[4][3];
            const float (*t)[3] = m[!part][side];
            if(near[i]) continue;                                         /* as billboard() */
            for(int j = 0; j < 3; j++) {
                float C = 0, U = 0, V = 0;
                for(int n = 0; n < 3; n++) { C += (float)HOP[q].c[n] * t[n][j]; U += (float)HOP[q].u[n] * t[n][j]; V += (float)HOP[q].v[n] * t[n][j]; }
                C = o[i][j] + C * .25f; U *= .125f; V *= .125f;
                p[0][j] = C - U - V; p[1][j] = C + U - V; p[2][j] = C + U + V; p[3][j] = C - U + V;
            }
            uint32_t col = (uint32_t)((part ? 1.0f : a) * (float)HOP[q].a) << thin;
            col = (col > 255 ? 255 : col) << 24 | rgb[i];
            quad(H_ADD2, p, FX_T_GREEN, col, col, 1.0f);
        }
    }
    limit = fx_pixels + own;                                              /* the rest of the effects keep their share */
}

static void draw_wake(int i) {                                            /* 47070, model 2C0: 12.5 wide, from 24 behind to 4 before the place where it began */
    int n = wake[i].life;
    float a = n > 26 ? (float)(31 - n) * .2f : n > 21 ? 1.0f : (float)n * .04444f, s = wake[i].s, c = wake[i].c, p[4][3];
    for(int j = 0; j < 4; j++) {
        float x = (j == 1 || j == 2 ? 6.25f : -6.25f) * wake[i].w, z = (j < 2 ? -24.0f : 4.0f) * wake[i].len;
        p[j][0] = wake[i].pos[0] + x * c + z * s; p[j][1] = wake[i].pos[1]; p[j][2] = wake[i].pos[2] - x * s + z * c;
    }
    uint32_t col = (uint32_t)(a * 255.0f) << 24 | 0xffffff;
    quad(H_ALPHA2, p, FX_T_WAKE, col, col, 1.001f);
}

static void draw_air(int i) {                                             /* one place and one corner worked out, then a square on the screen */
    float h = .5f * air[i].size, e[3], q; sv_t a, b, o[4];
    for(int j = 0; j < 3; j++) e[j] = air[i].pos[j] + (rgt[j] + upv[j]) * h;
    project(air[i].pos, &a); project(e, &b);
    if(a.w < 12.0f || b.w < 12.0f) return;
    q = 1.0f / a.w; a.X *= q; a.Y *= q; b.X = b.X * q - a.X; b.Y = b.Y * q - a.Y;
    h = fsqrt((b.X * b.X + b.Y * b.Y) * .5f);
    uint32_t c = (air[i].life < 20 ? (uint32_t)air[i].life * 12u : 255u) << 24 | 0xffffff;
    for(int k = 0; k < 4; k++) {
        int R = k == 1 || k == 2, D = k > 1;
        o[k].X = a.X + (R ? h : -h); o[k].Y = a.Y + (D ? h : -h); o[k].w = q; o[k].u = (R ? 31.5f : .5f) / 64.0f + .5f; o[k].v = (D ? 31.5f : .5f) / 64.0f + .5f; o[k].c = c;
    }
    polygon(H_ALPHA2, o, 4, 1.0f);
}

static void draw_ring(int i) {                                            /* 585e0, 58710: 12 corners, 3 above the ground, 3.5 pixels */
    float a[3], b[3], q = ring[i].r;
    a[0] = ring[i].pos[0] + q; a[1] = (ring[i].h ? ring[i].h[0] : ring[i].pos[1]) + 3.0f; a[2] = ring[i].pos[2];
    for(int k = 1; k <= 12; k++) {
        float g = (float)k * .5235988f;
        b[0] = ring[i].pos[0] + fcos(g) * q; b[2] = ring[i].pos[2] + fsin(g) * q; b[1] = (ring[i].h ? ring[i].h[k % 12] : ring[i].pos[1]) + 3.0f;
        line(H_FLATRING, a, b, 3.5f, ring[i].c, ring[i].c);
        memcpy(a, b, 12);
    }
}

static void draw_dest(int i) {                                            /* 58250 */
    uint32_t f = dest[i].frame, c = 0xd8000000u | (uint32_t)(200.0f + 48.0f * fsin((float)((f << 11) & 0xffff) * TURN)) << 8;
    int n = dest[i].n, lines = level ? 5 : 2;
    float up = (float)(f % 20) * .5f + 10.0f;
    for(int k = 0; k < n; k++) {
        const float *a = dest[i].p[k], *b = dest[i].p[(k + 1) % n];
        float p[4][3], l0[3], l1[3];
        for(int j = 0; j < 4; j++) { memcpy(p[j], j == 1 || j == 2 ? b : a, 12); if(j < 2) p[j][1] += 10.0f; }
        quad(H_FLATADD, p, -1, c, c, 1.001f);
        for(int j = 0; j < lines; j++) {
            memcpy(l0, a, 12); memcpy(l1, b, 12); l0[1] += up + 10.0f * (float)j; l1[1] += up + 10.0f * (float)j;
            line(H_FLATADD, l0, l1, 2.0f, c, c);
        }
    }
}

static void draw_arrow(void) {
    for(int i = 0; i < arrow.n; i++) {
        const float (*q)[3] = arrow.tri[i];
        float n[3], p[3], l = 0;
        sv_t s[3];
        int j;
        for(int k = 0; k < 3; k++) n[k] = q[3][0] * arrow.m[0][k] + q[3][1] * arrow.m[1][k] + q[3][2] * arrow.m[2][k];
        for(j = 0; j < 3; j++) {
            for(int k = 0; k < 3; k++) p[k] = arrow.pos[k] + arrow.scale * (q[j][0] * arrow.m[0][k] + q[j][1] * arrow.m[1][k] + q[j][2] * arrow.m[2][k]);
            project(p, &s[j]);
            if(s[j].w < 5) break;
            s[j].w = 1 / s[j].w; s[j].X *= s[j].w; s[j].Y *= s[j].w; s[j].u = s[j].v = 0;
        }
        if(j < 3 || (p[0] - eye[0]) * n[0] + (p[1] - eye[1]) * n[1] + (p[2] - eye[2]) * n[2] >= 0) continue;
        l = n[0] * (.3f * rgt[0] + .8f * upv[0]) + n[1] * (.3f * rgt[1] + .8f * upv[1]) + n[2] * (.3f * rgt[2] + .8f * upv[2]);
        l = .45f + .55f * (l > 0 ? l : 0);
        s[0].c = s[1].c = s[2].c = 0xff000000u | (uint32_t)(arrow.rgb[0] * l * 255) << 16 | (uint32_t)(arrow.rgb[1] * l * 255) << 8 | (uint32_t)(arrow.rgb[2] * l * 255);
        polygon(H_FLAT, s, 3, 1);
    }
}

/* 97ca0: nearer than 450 the ring is solid, three rows of eight faces (bank00 2D), beyond it flat (32).  The light of 5c3e0 comes over the left shoulder of the camera: .8 + .9 * light */
/* 0xA4480 (colour for the surface and the shadow, whose own grey is .498) with the light of the camera (0x5C3E0: .8 and .9); every channel stops at full by itself */
static uint32_t coin_rgb(uint32_t c, float b) {
    const uint32_t g = (uint32_t)(b * 256.0f); uint32_t r = (c >> 16 & 255) * g >> 8, e = (c >> 8 & 255) * g >> 8, u = (c & 255) * g >> 8;
    return 0xff000000u | (r > 255 ? 255 : r) << 16 | (e > 255 ? 255 : e) << 8 | (u > 255 ? 255 : u);
}
static void draw_coin(int i) {
    static const float C8[9] = { 1, .70711f, 0, -.70711f, -1, -.70711f, 0, .70711f, 1 };
    const float *o = coins[i].pos, z = coins[i].scale, d[3] = { eye[0] - o[0], eye[1] - o[1], eye[2] - o[2] }, l = sq(d);
    const float a = (float)(coins[i].turn & 0xffff) * TURN, x[3] = { fcos(a), 0, -fsin(a) }, f[3] = { fsin(a), 0, fcos(a) };
    const uint32_t rgb = coins[i].rgb & 0xffffff;
    float bk[3] = { rgt[1] * upv[2] - rgt[2] * upv[1], rgt[2] * upv[0] - rgt[0] * upv[2], rgt[0] * upv[1] - rgt[1] * upv[0] }, li[3], p[3];
    sv_t loop[3][9], q[4], c;
    const int flat = l > 450.0f * 450.0f, s = d[0] * bk[0] + d[1] * bk[1] + d[2] * bk[2] < 0 ? -1 : 1;
    for(int k = 0; k < 3; k++) { bk[k] *= (float)s; li[k] = .228f * rgt[k] + .609f * upv[k] + .761f * bk[k]; }
    project(o, &c); if(c.w < 20.0f) return;                     /* in the camera or behind it */
    c.w = 1.0f / c.w; if(c.X * c.w < -40 || c.X * c.w > 680 || c.Y * c.w < -40 || c.Y * c.w > 520) return;
    for(int r = 0; r < (flat ? 2 : 3); r++) for(int k = 0; k < 8; k++) {      /* outer edge, inner edge in front, inner edge behind */
        const float R = (r ? 11.51f : 16.0f) * z, t = flat || !r ? 0 : r == 1 ? 3.7f * z : -3.7f * z, u = C8[k] * R, v = C8[(k + 6) & 7] * R;
        for(int j = 0; j < 3; j++) p[j] = o[j] + x[j] * u + f[j] * t + (j == 1 ? v : 0);
        project(p, &loop[r][k]); if(loop[r][k].w < NEAR_W) return;
        loop[r][k].w = 1.0f / loop[r][k].w; loop[r][k].X *= loop[r][k].w; loop[r][k].Y *= loop[r][k].w; loop[r][k].u = loop[r][k].v = 0;
    }
    for(int r = 0; r < (flat ? 2 : 3); r++) loop[r][8] = loop[r][0];
    float fl = 0, xl = 0; uint32_t shade[3][9];
    for(int j = 0; j < 3; j++) { fl += f[j] * li[j]; xl += x[j] * li[j]; }
    for(int m = 0; m < (flat ? 1 : 3); m++) for(int k = 0; k < 9; k++) {      /* the light at the corners: normals of objects 45 and 50 */
        const float r = C8[k] * xl + C8[(k + 6) & 7] * li[1], b = flat ? r : m == 2 ? -r : .635f * r + (m ? -.77f : .77f) * fl;
        shade[m][k] = coin_rgb(rgb, b > 0 ? .398f + .9f * b : .398f);
    }
    for(int m = 0; m < (flat ? 1 : 3); m++) for(int k = 0; k < 8; k++) {      /* front slope, back slope, inside */
        const float cu = (C8[k] + C8[k + 1]) * .5412f, cv = (C8[(k + 6) & 7] + C8[(k + 7) & 7]) * .5412f;       /* middle of the face, length 1 */
        const float nr = m == 2 ? -1.0f : .64f, nz = m == 2 ? 0 : m ? -.77f : .77f, mr = (m == 2 ? 10.6f : 12.7f) * z, mz = m == 2 ? 0 : m ? -1.85f * z : 1.85f * z;
        float w = 0;
        for(int j = 0; j < 3; j++) { const float n = nr * (x[j] * cu + (j == 1 ? cv : 0)) + nz * f[j]; w += (d[j] - x[j] * cu * mr - (j == 1 ? cv * mr : 0) - f[j] * mz) * n; }
        if(!flat && w <= 0) continue;
        const int A = m == 2 ? 1 : 0, B = m == 1 || m == 2 ? 2 : 1;
        q[0] = loop[A][k]; q[1] = loop[A][k + 1]; q[2] = loop[B][k + 1]; q[3] = loop[B][k];
        q[0].c = q[3].c = shade[m][k]; q[1].c = q[2].c = shade[m][k + 1];
        polygon(H_FLAT, q, 4, 1);
    }
    const uint32_t sign = coin_rgb(rgb, .8f);                   /* the surface of objects 46..49 is black, only .8 of the colour is left */
    for(int t = SIGN_AT[coins[i].n]; t < SIGN_AT[coins[i].n + 1]; t++) {
        for(int j = 0; j < 3; j++) {
            const float u = (float)SIGN_P[SIGN_T[t][j]][0] * .125f * z, v = (float)SIGN_P[SIGN_T[t][j]][1] * .125f * z;
            for(int k = 0; k < 3; k++) p[k] = o[k] + rgt[k] * u + upv[k] * v;
            project(p, &q[j]); if(q[j].w < NEAR_W) return;
            q[j].w = 1.0f / q[j].w; q[j].X *= q[j].w; q[j].Y *= q[j].w; q[j].u = q[j].v = 0; q[j].c = sign;
        }
        polygon(H_FLAT, q, 3, 1);
    }
}

void fx_fire(const float p[3], float size) {
    if(nfire < (int)(sizeof fire / sizeof fire[0])) { memcpy(fire[nfire].pos, p, 12); fire[nfire++].size = size; }
}

static void draw_fire(int i) {                                            /* 333a0: upright, turned to the camera, a new picture every step (24; 3 of them and their mirror images here [P]) */
    const float *o = fire[i].pos, w = 3.6f * .7f * fire[i].size, h = 7.2f * fire[i].size, l = fsqrt((o[0] - eye[0]) * (o[0] - eye[0]) + (o[2] - eye[2]) * (o[2] - eye[2])), q = frsqrt(rgt[0] * rgt[0] + rgt[2] * rgt[2] + 1e-6f);
    int t = (clock60 >> 1) + 3 * i, m = t * 5 >> 2 & 1;
    float p[4][3];
    if(l < 24.0f) return;                                                 /* as billboard() */
    uint32_t c = (l < 56.0f ? (uint32_t)((l - 24.0f) * 7.9f) : 255u) << 24 | 0xffffff;
    for(int k = 0; k < 4; k++) {
        float x = ((k == 1 || k == 2) == m ? -w : w) * q;
        p[k][0] = o[0] + rgt[0] * x; p[k][1] = o[1] + (k < 2 ? 0 : h); p[k][2] = o[2] + rgt[2] * x;
    }
    quad(H_ADD, p, FX_T_FLAME + t % 3, c, c, 1.0f);
}

void fx_bubble(const float p[3], float size, float a) { if(nbub < (int)(sizeof bub / sizeof bub[0])) { memcpy(bub[nbub].pos, p, 12); bub[nbub].size = size; bub[nbub++].a = a; } }
static void draw_bubble(int i) {                                          /* texture 82 is a pale disc of even strength, some pixels wide here: six corners in its mean colour instead of the picture [P] */
    static const float C6[6][2] = { { .47f, 0 }, { .235f, .407f }, { -.235f, .407f }, { -.47f, 0 }, { -.235f, -.407f }, { .235f, -.407f } };
    sv_t s[6];
    for(int k = 0; k < 6; k++) {
        float p[3], q;
        for(int j = 0; j < 3; j++) p[j] = bub[i].pos[j] + (rgt[j] * C6[k][0] + upv[j] * C6[k][1]) * bub[i].size;
        project(p, &s[k]);
        if(s[k].w <= NEAR_W) return;
        q = 1.0f / s[k].w; s[k].X *= q; s[k].Y *= q; s[k].w = q; s[k].u = s[k].v = 0; s[k].c = (uint32_t)(bub[i].a * 100.0f) << 24 | 0xdff5ff;
    }
    polygon(H_FLAT, s, 6, 1.0f);
}

/* fire and smoke of the volcano (docs/SCENERY.md): large pictures far away, with a limit of pixels of their own. The caller gives the important ones first */
void fx_plume(const float at[3], float w, float h, int tile, uint32_t argb) {
    if(nplume < (int)(sizeof plume / sizeof plume[0])) { memcpy(plume[nplume].at, at, 12); plume[nplume].w = w; plume[nplume].h = h; plume[nplume].tile = tile; plume[nplume++].c = argb; }
}
static void draw_plume(int i) {                                           /* tile < 0: flame, picture -1 - tile of 24, foot at at[]; otherwise smoke, middle at at[] */
    float p[4][3]; int t = -1 - plume[i].tile, fire = t >= 0, m = fire && (t >> 1) * 5 >> 2 & 1;
    float q = frsqrt(rgt[0] * rgt[0] + rgt[2] * rgt[2] + 1e-6f);         /* [P] the smoke stands upright too and a little behind the flame: the PVR sorts every pixel, pictures that cut each other would show stripes */
    for(int k = 0; k < 4; k++) {
        float x = ((k == 1 || k == 2) == m ? -plume[i].w : plume[i].w) * q, y = k < 2 ? plume[i].h : -plume[i].h;
        p[k][0] = plume[i].at[0] + rgt[0] * x; p[k][1] = plume[i].at[1] + (!fire ? y : k < 2 ? 0 : plume[i].h); p[k][2] = plume[i].at[2] + rgt[2] * x;
    }
    quad(fire ? H_ADD : H_ALPHA, p, fire ? FX_T_FLAME + (t >> 1) % 3 : FX_T_SMOKE + plume[i].tile, plume[i].c, plume[i].c, fire ? 1.0f : .97f - .002f * (float)i);
}

void fx_dust(const float pos[3], const float vel[3]) {
    float p[3] = { pos[0], pos[1] - 2.0f, pos[2] };
    if(rnd() < .75f) emit(K_SMOKE, smoke_tile(), p, vel, (rnd() + 1.0f) * 1.35f, 30, 0xcc994c)->wheel = 1;
}
void fx_cloud(const float at[3]) {
    int i = cloud[0].a > 0;
    memcpy(cloud[i].at, at, 12); cloud[i].at[1] += 5.0f; cloud[i].a = .99f; cloud[i].w = 1; cloud[i].h = 2; cloud[i].tile = smoke_tile();
}
static void cloud_step(void) {
    for(int i = 0; i < 2; i++) if(cloud[i].a > 0) { cloud[i].a -= (1 - cloud[i].a) * .175f; cloud[i].w += (3 - cloud[i].w) * .018f; cloud[i].h += (4 - cloud[i].h) * .091f; }
}
static void draw_cloud(int i) {
    float g[3], p[4][3];
    body(cloud[i].at, g);
    for(int k = 0; k < 4; k++) { float x = (k == 1 || k == 2 ? 5.0f : -5.0f) * cloud[i].w, y = (k < 2 ? 5.0f : -5.0f) * cloud[i].h; for(int j = 0; j < 3; j++) p[k][j] = g[j] + rgt[j] * x + upv[j] * y; }
    uint32_t c = (uint32_t)(cloud[i].a * 255.0f) << 24 | 0xffffff;
    quad(H_ALPHA, p, cloud[i].tile, c, c, 1.002f);
}

static int solid_px;
/* 84760: the sparks, 2.8 pixels, ends drawn 30 % longer. No blending, so they belong into the opaque list: up to 70 of them close together are 140 triangles in one tile, and the chip has room for about 170
 * translucent ones (0x0200, docs/PVR_NOTES.md) */
int fx_draw_solid(pvr_dr_state_t *d, int max_verts) {
    dr = d; sent = 0; room = max_verts; now_hdr = 0; fx_pixels = 0; limit = LEVEL[level].pixels; solid_px = 0;
    if(!nspark) return 0;
    mat_load(&vm);
    for(int i = 0; i < nspark; i++) {
        const spark_t *s = &spark[i];
        float a[3], b[3];
        for(int k = 0; k < 3; k++) { float e = (s->b[k] - s->a[k]) * .3f; a[k] = s->a[k] - e; b[k] = s->b[k] + e; }
        uint32_t c = 0xf0000000u | SPARK[s->life];
        line(H_FLATONE, a, b, 2.8f, c, c);
    }
    solid_px = fx_pixels;
    return sent;
}
void (*fx_mark)(int kind);                                                /* told before the bubbles (7) and the smoke (8): diag_mark() */
int fx_draw(pvr_dr_state_t *d, int max_verts) {
    dr = d; sent = 0; room = max_verts; now_hdr = 0; fx_pixels = fx_skipped = 0; limit = LEVEL[level].pixels;
    mat_load(&vm);
    /* the important things first: what does not fit any more is left out */
    if(vram[0]) {
        if(started) draw_shadow();
        for(int i = 0; i < nblob; i++) {
            float p[4][3];
            for(int j = 0; j < 4; j++) {
                float x = (j == 1 || j == 2 ? 1.25f : -1.25f) * blob[i].w, z = (j < 2 ? 1.16f : -1.16f) * blob[i].l;
                p[j][0] = blob[i].pos[0] + blob[i].fz * x + blob[i].fx * z; p[j][1] = blob[i].pos[1] + .4f; p[j][2] = blob[i].pos[2] - blob[i].fx * x + blob[i].fz * z;
            }
            quad(H_ALPHA, p, FX_T_SHADOW, 0xa0000000u, 0xa0000000u, 1.002f);
        }
        if(started && car.lamps) draw_lamps();
    }
    if(vram[0]) for(int i = 0; i < nfire; i++) draw_fire(i);
    for(int i = 0; i < nbub; i++) draw_bubble(i);
    for(int i = 0; i < nring; i++) draw_ring(i);
    for(int i = 0; i < ndest; i++) draw_dest(i);
    draw_arrow();
    for(int i = 0; i < ncoin; i++) draw_coin(i);
    if(vram[0]) for(int i = 0; i < 2; i++) if(cloud[i].a > 0) draw_cloud(i);
    fx_pixels += solid_px; solid_px = 0;                                  /* the sparks count as before */
    if(vram[0]) {
        for(int i = nskid - 1; i >= 0; i--) {
            float p[4][3];
            memcpy(p[0], skid[i].b[0], 12); memcpy(p[1], skid[i].b[1], 12); memcpy(p[2], skid[i].a[1], 12); memcpy(p[3], skid[i].a[0], 12);
            uint32_t a = (uint32_t)((float)skid[i].life * 7.2857f), b = a > 7 ? a - 7 : 0;
            quad(H_ALPHA, p, FX_T_SKID, a << 24 | 0xffffff, b << 24 | 0xffffff, 1.002f);
        }
        for(int i = 0; i < 2; i++) if(burst[i].life) draw_burst(i);
        if(vram[2]) {
            int own = limit - fx_pixels;                                  /* [P] the newest ones first; what no longer fits is old, wide and thin */
            limit = fx_pixels + wake_room;
            if(fx_mark) fx_mark(7);
            for(int i = nwake - 1; i >= 0; i--) draw_wake(i);
            limit = fx_pixels + own;
            for(int i = 0; i < nair; i++) draw_air(i);
            if(hop_fire && hop_fire < 14) draw_hop();
        }
        if(fx_mark) fx_mark(8);
        for(int pass = 0; pass < 2; pass++) for(int i = npart - 1; i >= 0; i--) if(KIND[part[i].kind].add == !pass) draw_part(&part[i]);     /* flames, then smoke: two headers */
        for(int i = 0; i < nplume; i++) { if(!i || plume[i - 1].tile < 0) limit = fx_pixels + (plume[i].tile < 0 ? 160000 : level == 2 ? 100000 : level ? 60000 : 25000); draw_plume(i); }      /* the flame, if there is one, comes first and is always drawn */
    }
    return sent;
}
