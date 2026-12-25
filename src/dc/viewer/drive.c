#include <stdio.h>
#ifdef CT3_COL2                 /* compact collision; without it: the plain .col format, used by the PC comparison tools */
#include "physics_col2.c"
#include "hit_gen.c"
#include "camera_gen.c"
#include "crazyx_cars.h"
#include "peds_ref.h"
#include "props_ref.h"
#define CT3_HIT
#else
#include "physics_ref.c"
#endif
#include "drive.h"
#ifdef CT3_HIT
/* walls, poles and respawn points (.wal, tools/dc/convert_walls.py); the file stays in memory */
static Ikenai walls; static const int16_t *spot; static int nSpot, hits; static Cam cam; static Chase chase; static int camHold;       /* 1 = another camera is shown, the chase camera waits (docs/DETAIL.md) */
/* boxes around 32 route points each: x from, to, z from, to */
#define SPOT_BOX 1024
static int16_t spotBox[SPOT_BOX][4]; static int nBox;
static void spotBoxes(void) {
    if (nSpot > SPOT_BOX*32) nSpot = SPOT_BOX*32;
    nBox = (nSpot + 31)/32;
    for (int i = 0; i < nSpot; i++) {
        int16_t *b = spotBox[i >> 5]; const int16_t *q = spot + i*3;
        if (!(i & 31)) { b[0] = b[1] = q[0]; b[2] = b[3] = q[2]; continue; }
        if (q[0] < b[0]) b[0] = q[0];
        if (q[0] > b[1]) b[1] = q[0];
        if (q[2] < b[2]) b[2] = q[2];
        if (q[2] > b[3]) b[3] = q[2];
    }
}
static const int16_t *spot2; static int nSpot2[2];            /* the second set of routes, for the roadside camera of the replays only (rgPath); a file without them is fine */
static float boxDist(const int16_t *b, Vec3 p) {              /* squared, height left out */
    float x0 = b[0] - p.x, x1 = p.x - b[1], z0 = b[2] - p.z, z1 = p.z - b[3], x = x0 > x1 ? x0 : x1, z = z0 > z1 ? z0 : z1;
    if (!(x > 0)) x = 0;
    if (!(z > 0)) z = 0;
    return x*x + z*z;
}
int drive_walls(const void *file, size_t len) {
    const int32_t *h = file; const uint8_t *b = file; size_t need;
    walls.count = nSpot = nBox = nSpot2[0] = nSpot2[1] = 0; spot2 = NULL;
    if (len < 40 || memcmp(b, "CTWL", 4)) return 0;
    need = 40 + (size_t)h[6]*32 + (size_t)h[7]*28 + (size_t)h[9]*6 + (size_t)h[4]*2 + (size_t)h[8]*2;
    if (need != len) {
        const int32_t *q; size_t at = (need + 3) & ~(size_t)3;
        if (at + 12 > len || memcmp(b + at, "PTS2", 4)) return 0;
        q = (const void *)(b + at); if (q[1] < 0 || q[2] < 0 || q[1] > 32767 || q[2] > 32767 || at + 12 + ((size_t)q[1] + (size_t)q[2])*6 != len) return 0;
        spot2 = (const void *)(b + at + 12); nSpot2[0] = q[1]; nSpot2[1] = q[2];
    }
    walls.minx = h[1]; walls.minz = h[2]; walls.nx = h[3]; memcpy(&walls.size, h + 5, 4);
    b += 40; walls.wall = (const void *)b; b += h[6]*32; walls.pole = (const void *)b; b += h[7]*28; spot = (const void *)b; b += h[9]*6;
    walls.grid = (const void *)b; b += h[4]*2; walls.list = (const void *)b; nSpot = h[9]; spotBoxes(); walls.count = h[4]; return 1;
}
static Traffic traf; static int haveTraf, haveRail, scrape, passed; static float passSpeed; static int32_t passState[TF_MAX], passSerial[TF_MAX];
static int trafGround(void *u, const TfVec *p, float tol, float *y, TfVec *n) {
    int a = groundAt(u, V(p->x, p->y, p->z), tol, y); if (a != -1) { n->x = groundN.x; n->y = groundN.y; n->z = groundN.z; } return a;
}
static World W; static Car C;             /* defined below */
static CxCars placed; static int fallClock;
static uint8_t pinDown[70], pinNew[70]; static int nPin;      /* 2-F */
static int floorMode; static uint8_t floorOn[4]; static float floorPush[4][2];
static Props props; static Peds peds; static PedInput pin; static int havePeople, nSay; static uint32_t say[PROP_EVENTS + 1];
_Static_assert(sizeof(PropHit) == sizeof(HitObj) && offsetof(PropHit, cls) == offsetof(HitObj, type) && sizeof(PropOrient) == sizeof(Orient), "prop hit object");
#ifdef CT3_HOST
#define timer_us_gettime64() 0ull
#else
#include <arch/timer.h>
#endif
enum { P_CAR, P_GROUP, P_PED, P_SPAWN, P_HIT, P_MOVE, P_PROP, PARTS };
static uint32_t prof[PARTS], profN, askN; static uint64_t profT;
#define LAP(k) do { uint64_t t_ = timer_us_gettime64(); prof[k] += (uint32_t)(t_ - profT); profT = t_; } while (0)
const char *drive_profile(void) {
    static char b[120]; uint32_t n = profN ? profN : 1; static uint32_t clk;
    snprintf(b, sizeof b, "car %lu group %lu ped %lu spawn %lu hit %lu move %lu prop %lu asked %lu", (unsigned long)(prof[0] / n), (unsigned long)(prof[1] / n), (unsigned long)(prof[2] / n), (unsigned long)(prof[3] / n), (unsigned long)(prof[4] / n), (unsigned long)(prof[5] / n), (unsigned long)(prof[6] / n), (unsigned long)(askN / n));
    (void)clk; memset(prof, 0, sizeof prof); profN = askN = 0; return b;
}
/* Most people stand still and ask for the same place every step, all over the neighbourhood: remembering the answers avoids unpacking collision cells again and again. */
#define ASKED 512
static struct { union { PrpVec p; uint32_t b[3]; }; float tol, y; PrpVec n; int32_t a, full; } asked[ASKED];
static int propGround(void *u, const PrpVec *p, float tol, float *y, PrpVec *n) {
    union { float f[3]; uint32_t b[3]; } k = { { p->x, p->y, p->z } };
    __typeof__(&asked[0]) e = &asked[(k.b[0] * 2654435761u ^ k.b[2] * 2246822519u) >> 23];
    if (!e->full || e->b[0] != k.b[0] || e->b[1] != k.b[1] || e->b[2] != k.b[2] || e->tol != tol) { askN++; e->b[0] = k.b[0]; e->b[1] = k.b[1]; e->b[2] = k.b[2]; e->tol = tol; e->full = 1; e->a = trafGround(u, (const TfVec *)p, tol, &e->y, (TfVec *)&e->n); }
    if (e->a != -1) { *y = e->y; n->x = e->n.x; n->y = e->n.y; n->z = e->n.z; }
    return e->a;
}
/* Props ask while they move, but most of them lie on the ground and tremble: in 19 of 20 questions x and z are those of the step before, to the last bit, and only the height is new (3-B: some 200
 * questions per step).  The faces under a place do not depend on the height, so they are kept; which of them it is, is decided as in groundAt() */
#define NOTED 512
static GroundNote noted[NOTED] __attribute__((aligned(32)));
static int moveGround(void *u, const PrpVec *p, float tol, float *y, PrpVec *n) {
    union { float f; uint32_t b; } x = { p->x }, z = { p->z }; int cur = 0, a;
    GroundNote *g = &noted[(x.b * 2654435761u ^ z.b * 2246822519u) >> 23];
    if (!g->full || g->at.b[0] != x.b || g->at.b[1] != z.b) {
        askN++; g->at.b[0] = x.b; g->at.b[1] = z.b; g->full = 0;
        groundNote = g; a = trafGround(u, (const TfVec *)p, tol, y, (TfVec *)n); groundNote = NULL; return a;
    }
    if (!g->n) return -1;
    if (g->n == 2) {                                        /* the highest one that is not above p, else the lowest; then up to one that is at most tol higher */
        float y0 = g->y[0], y1 = g->y[1], lo; int b0 = y0 <= p->y, b1 = y1 <= p->y && !(b0 && y1 <= y0);
        if (b1) cur = 1; else if (!b0) cur = y1 < y0;
        lo = b0 || b1 ? p->y : g->y[cur];
        if (y1 > lo && lo + tol >= y1) { lo = y1; cur = 1; }
        if (y0 > lo && lo + tol >= y0) { lo = y0; cur = 0; if (y1 > lo && lo + tol >= y1) cur = 1; }
    }
    *y = g->y[cur]; n->x = g->nor[cur].x; n->y = g->nor[cur].y; n->z = g->nor[cur].z; return g->attr[cur];
}
static void pedIn(void) {
    float x = cam.target.x - cam.eye.x, z = cam.target.z - cam.eye.z, k = 1.f / sqrtf(x * x + z * z + 1e-6f);
    memcpy(&pin.car, &C.pos, 12); pin.yaw = C.rot[1]; pin.heading = C.heading; pin.speed = C.speed; pin.rYaw = C.rYaw; pin.rRoll = C.rRoll; memcpy(&pin.cam, &cam.eye, 12); pin.camFwdX = x * k; pin.camFwdZ = z * k;
}
int drive_people(const void *table, size_t len, void *wal) {
    havePeople = 0; nSay = 0; memset(asked, 0, sizeof asked); memset(noted, 0, sizeof noted);
    if (!table || !propsInit(&props, table, len, moveGround, &W, wal ? propsWalls : NULL, wal) || !pedsInit(&peds, table, len, propGround, &W)) return 0;
    peds.full2 = 180.f * 180.f;                             /* original 300: whole figures are expensive here */
    return havePeople = 1;
}
int drive_region(const float p[3]) { PrpVec v = { p[0], p[1], p[2] }; return havePeople ? pedsRegionAt(&peds, &v) : -1; }
int drive_region_seen(int r) { return !havePeople || pedsSeen(&peds, r); }
int drive_ped_view(void *out, int max) { if (!havePeople) return 0; pedIn(); return pedsVisible(&peds, &pin, out, max); }
int drive_prop_view(void *out, int max, const float e[3]) { PrpVec v = { e[0], e[1], e[2] }; return havePeople ? propsVisible(&props, &v, out, max) : 0; }
const float *drive_sound_pos(void) { return &peds.soundPos.x; }
static int dust;
int drive_dust(void) { int d = dust; dust = 0; return d; }
static float board[8][2][3]; static int nBoard;                /* the boards of a scaffold that broke in this step: place, speed (0x80BC6..0x80CAB) */
int drive_boards(const float (**at)[2][3]) { int n = nBoard; nBoard = 0; *at = (const float (*)[2][3])board; return n; }
unsigned drive_sound(void) { return nSay > 0 ? say[--nSay] : 0; }
const void *drive_cars(void) { return haveTraf ? &traf : NULL; }
static unsigned clash; static float clashAt[3]; static int clashWait;       /* 0x2D1E4C */
unsigned drive_clash(float pos[3]) { unsigned r = clash; clash = 0; if (r) memcpy(pos, clashAt, 12); return r; }
static unsigned noise; static const float *noiseAt;          /* a car that goes by close (0x7600C), or a horn (0x777DF) */
unsigned drive_noise(const float **pos) { unsigned r = noise; noise = 0; *pos = noiseAt; return r; }
int drive_passed(float *v) { int r = passed; *v = passSpeed; passed = 0; passSpeed = 0; return r; }
/* The first of the nearest route points, -1 = none.  There are up to 26,000, 5 ms on the console: only the points of the boxes that can hold it are looked at */
static int nearSpot(Vec3 p) {
    float best = FMAX, lim = FMAX; int i, k = -1, b, near = -1;
    for (b = 0; b < nBox; b++) { float d = boxDist(spotBox[b], p); if (d < lim) { lim = d; near = b; } }
    for (i = near*32; near >= 0 && i < near*32 + 32 && i < nSpot; i++) { Vec3 e = sub(p, V(spot[i*3], spot[i*3+1], spot[i*3+2])); float d = dot(e, e); if (d < best) best = d; }
    lim = near >= 0 && best < 1e12f ? best*1.001f + 1.f : FMAX; best = FMAX;
    for (b = 0; b < nBox; b++) {
        if (lim < FMAX && boxDist(spotBox[b], p) > lim) continue;
        for (i = b*32; i < b*32 + 32 && i < nSpot; i++) { Vec3 e = sub(p, V(spot[i*3], spot[i*3+1], spot[i*3+2])); float d = dot(e, e); if (d < best) { best = d; k = i; } }
    }
    return k;
}
static void afterFall(Car *c) {                              /* 0x3B400: nearest route point, 30 above it */
    int k = nearSpot(c->pos);
    if (k < 0) return;
    c->pos = c->prevPos = V(spot[k*3], (float)spot[k*3+1] + 30.f, spot[k*3+2]); c->speed = c->speedRpm = 0; c->vel = c->prevVel = V(0, 0, 0);
}
int drive_hits(void) { return hits; }
void drive_camera(float eye[3], float target[3], float *roll) { memcpy(eye, &cam.eye, 12); memcpy(target, &cam.target, 12); *roll = angf(cam.roll); }
#endif
static World W; static Car C; static Tune T; static Pad old; static Vec3 safe; static int32_t safeYaw; static float spin[2];
#ifdef CT3_COL2
static Col2 c2;
size_t drive_need(const void *p) { size_t n = col2_file_size(p); return n ? ((n + 31) & ~(size_t)31) + col2_cache_size(p, COL2_SLOTS) : 0; }
size_t drive_cache(const void *p) { return col2_file_size(p) ? col2_cache_size(p, COL2_SLOTS) : 0; }
int drive_load(void *file, size_t cap, size_t len) {
    size_t n = (col2_file_size(file) + 31) & ~(size_t)31;
    return n && cap >= drive_need(file) && drive_load_at(file, n, len, (uint8_t *)file + n, cap - n);
}
int drive_load_at(void *file, size_t cap, size_t len, void *cache, size_t cacheBytes) {
    if (!col2_file_size(file) || cap < len || cacheBytes < drive_cache(file) || !col2_open(&c2, file, len, cache, cacheBytes)) return 0;
    W.x0 = c2.x0; W.z0 = c2.z0; W.nx = c2.nx; W.count = c2.count; W.size = c2.size; W.bounce = c2.bounce; W.c2 = &c2;
    return 1;
}
#else
typedef struct { char magic[4]; int32_t x0, z0, nx, cells, faces, idx; float size, bounce[27]; int32_t pad[5]; } Head;
_Static_assert(sizeof(Head) == 160, "col header");
size_t drive_need(const void *p) { const Head *h = p; return 160 + (size_t)h->cells * sizeof(Cell) + (size_t)h->idx * 4 + (size_t)h->faces * sizeof(Face); }
size_t drive_cache(const void *p) { (void)p; return 0; }
int drive_load_at(void *file, size_t cap, size_t len, void *cache, size_t cacheBytes) { (void)cache; (void)cacheBytes; return drive_load(file, cap, len); }
int drive_load(void *file, size_t cap, size_t len) {
    Head *h = file; size_t need = 160 + (size_t)h->cells * 12 + (size_t)h->idx * 4 + (size_t)h->faces * 76; uint8_t *b = file; int i;
    if (memcmp(h->magic, "CTCL", 4) || len < need || cap < drive_need(file)) return 0;
    size_t grow = (size_t)h->cells * (sizeof(Cell) - 12);    /* 0 on the Dreamcast; on a 64-bit PC the pointers are wider */
    if (grow) memmove(b + 160 + grow, b + 160, need - 160);
    int32_t *raw = (int32_t *)(b + 160 + grow); Cell *c = (Cell *)(b + 160); const int32_t *ix = raw + h->cells * 3;
    for (i = 0; i < h->cells; i++) { int32_t g = raw[i*3], n = raw[i*3+1], f = raw[i*3+2]; c[i].nGround = g; c[i].nAll = n; c[i].face = f < 0 ? NULL : ix + f; }
    W.x0 = h->x0; W.z0 = h->z0; W.nx = h->nx; W.count = h->cells; W.size = h->size; W.cell = c; W.face = (const Face *)(ix + h->idx); W.bounce = h->bounce;
    return 1;
}
#endif
#ifdef CT3_HIT
_Static_assert(sizeof(TfHit) == sizeof(HitObj) && offsetof(TfHit, type) == offsetof(HitObj, type) && sizeof(TfOrient) == sizeof(Orient), "traffic hit object");
int drive_rush(uint32_t seed) { memset(passState, 0, sizeof passState); passed = 0; return haveTraf = rushInit(&traf, trafGround, &W, seed) ? 2 : 0; }
int drive_fall(uint32_t seed) { memset(passState, 0, sizeof passState); passed = fallClock = 0; return haveTraf = fallInit(&traf, &placed, trafGround, &W, seed) ? 3 : 0; }
void drive_fall_clock(int c) { fallClock = c; }
void drive_half(void) { traf.half = 1; }
int drive_placed(int city) { if (haveTraf != 1) return 0; carsInit(&placed, city); return haveTraf = 4; }
void drive_traffic_ease(int n) {                             /* 0x86300 */
    if (haveTraf != 1 && haveTraf != 4) return;
    tfEase(&traf, n);
}
void drive_slow(void) { C.axleF *= .2f; C.axleR *= .2f; C.speed *= .2f; setVelFromHeading(&C); }      /* 0x66e53 */
void drive_floor(int mode, const uint8_t on[4], const float push[4][2]) { floorMode = mode; memcpy(floorOn, on, sizeof floorOn); memcpy(floorPush, push, sizeof floorPush); }
int drive_ground_n(void *u, const float p[3], float tol, float *y, float n[3]) { TfVec v = { p[0], p[1], p[2] }, m; (void)u; if (trafGround(&W, &v, tol, y, &m) == -1) return 0; if (n) memcpy(n, &m, 12); return 1; }
unsigned drive_sweep(void *u, float p[3], float d[3], float radius) { Vec3 a = V(p[0], p[1], p[2]), b = V(d[0], d[1], d[2]); Sweep s = sweep(&W, &a, &b, radius); (void)u; memcpy(p, &a, 12); memcpy(d, &b, 12); return s.mask; }
void drive_props_far(float make, float drop, float draw) { props.make2 = make * make; props.drop = drop; props.draw = draw; }
int drive_pin(void) { return nPin > 0 ? pinNew[--nPin] : -1; }
static void pins(void) {                                     /* 0x80D40, what props_ref.c does not do for type 17 */
    nPin = 0;
    for (int i = 0, n = propsSlots(&props); i < n; i++) {
        Prop *q = &props.prop[i]; PrpVec *v = &q->hit.vel, *o = &q->prev;
        if (q->state <= 0 || q->type != 17 || q->variant >= 70 || pinDown[q->variant]) continue;
        float x = v->x - o->x, y = v->y - o->y, z = v->z - o->z;
        if (x * x + y * y + z * z > 4.f || q->o.up.y < .2f) { pinDown[q->variant] = 1; pinNew[nPin++] = q->variant; v->y *= .2f; } else *o = *v;
    }
}
void drive_traffic_level(const int v[4]) { if (haveTraf == 1) { traf.dens = traf.densMin = v[0]; traf.densMax = v[1]; traf.densPeriod = v[2]; traf.ridePeriod = v[3]; } }
void drive_riders(int carry, int n) { traf.riding = carry; pin.aboard = n; }          /* car +5C == 2; [2D3548]+20 */
int drive_traffic(const void *trf, size_t len, uint32_t seed) { haveRail = river = 0; pin.aboard = 0; memset(passState, 0, sizeof passState); passed = 0; return haveTraf = trf && tfInit(&traf, trf, len, trafGround, &W, seed); }
#endif
static void place(Vec3 p, int32_t yaw) {
#ifdef CT3_HIT
    if (havePeople) { propsReset(&props); pedsReset(&peds); }        /* 0x7FC40, 0x73D00 */
    memset(pinDown, 0, sizeof pinDown); nPin = 0; floorMode = 0; memset(floorOn, 0, sizeof floorOn);
#endif
    int id = T.id; float y;
    carInit(&C, &T, id);
    /* the original puts the car at the height of its table (0x1FB00), from 2 below the road (1-D) to 3.5 above it, and the springs lift it; 5 above only for a point that is not a start */
    if (groundAt(&W, V(p.x, p.y + 20.f, p.z), 0, &y) != -1 && !(p.y > y - 3.f && p.y < y + 5.f)) p.y = y + 5.f;
    C.pos = C.prevPos = C.colPos = p; C.rot[1] = C.prevRot[1] = C.heading = yaw & 0xffff; C.state = 1; safe = p; safeYaw = yaw;
#ifdef CT3_HIT
    hitInit(id); hitStuck = 0; camHold = 0; camReset(&cam); camChase(&cam, &chase, &C, &T, &W, 1); camApply(&cam);
#endif
}
static int actsOn;                                          /* the other cars of this replay come from the file */
void drive_start(int car, const float p[3], const float a[3]) { actsOn = 0; T.id = car; memset(&old, 0, sizeof old); place(V(p[0], p[1], p[2]), (int)floorf(atan2f(a[0], a[2]) * (float)RAD2ANG + .5f)); }     /* the nearest angle: atanAng cuts 32768 to 32767 */
void drive_tilt(int pitch, int roll) { C.rot[0] = C.prevRot[0] = pitch; C.rot[2] = C.prevRot[2] = roll; }
#ifdef CT3_HIT
/* the player's car against one car of the traffic, a tram or a wagon */
static int busHit = -1;
int drive_bus_hit(void) { return busHit; }
static void struckBy(const TfCar *c, int32_t *state, int32_t *serial) {
    const HitObj *h = (const HitObj *)&c->hit; int q;
    if (*serial != c->serial) { *serial = c->serial; *state = 0; }
    if (h->hit & 1 && h->o->lateral >= -.1f && h->o->lateral <= .05f) scrape = 1;          /* 0x75F2D */
    if (h->hit & 1 && !(h->o->lateral >= -.1f && h->o->lateral <= .05f) && !clashWait) {     /* 0x75F37: how hard, table 0x1A36A4 */
        static const uint8_t T[11] = { 0x13, 0x14, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x15 };
        float w = h->push * 1.5f; clash = 0x20000u | T[w > 10 ? 10 : w > 0 ? (int)w : 0]; memcpy(clashAt, &h->pos, 12); clashWait = 10;
    }
    if (!*state && h->o->near50 && c->speed > .23148f && !(h->hit & 1 && !(h->o->lateral >= -.1f && h->o->lateral <= .05f))) { noise = c->type & 1 ? 0x1020003 : 0x1020001; noiseAt = &c->pos.x; }      /* 0x75FD0 */
    if (h->hit & 1 && !(h->o->lateral >= -.1f && h->o->lateral <= .05f)) { drive_traffic_ease(-1); if (c->type == 23) busHit = c->serial; }      /* 0x75F4C: more room between the cars after a crash; 0x771C9 */
    q = throughFrame(state, h); if (q < 0) passed = -1; else if (q > 0 && passed >= 0) { passed = 1; if (h->o->closing > passSpeed) passSpeed = h->o->closing; }
}
#include "drive_rail.h"
/* everybody else for one step, and the hits between all of them; watch = 1: a replay, the player's car is not changed */
static void others(int watch) {
    scrape = 0; busHit = -1; int k; if (clashWait) clashWait--; if (!watch) railOn = 0;
    { static HitObj *list[TF_MAX + 1 + PROP_MAX + RAIL_CLASH + BOAT_HITS]; HitObj o; Orient r; int n = 1; list[0] = &o;
      if (havePeople) { propsGroups(&props, (const PrpVec *)(const void *)&C.pos); LAP(P_GROUP); pedIn(); pedsStep(&peds, &pin); LAP(P_PED); }
      if (haveTraf) { float p3[3], v3[3]; memcpy(p3, &C.pos, 12); memcpy(v3, &C.vel, 12); if (actsOn) {} else if (haveTraf == 2) rushSpawn(&traf, p3, C.rot[1]); else if (haveTraf == 3) fallSpawn(&traf, &placed, p3, v3, C.rot[1], fallClock); else if (haveTraf == 4) carsSpawn(&traf, &placed, p3, v3, C.rot[1]); else tfSpawn(&traf, p3, v3, C.rot[1]); for (k = 0; k < traf.count; k++) list[n++] = (HitObj *)&traf.car[traf.order[k]].hit; }
      if (havePeople) n += propsHitList(&props, (PropHit **)(void *)&list[n], PROP_MAX);
      n += railList(&list[n]); LAP(P_SPAWN);
      hitFromCar(&C, &o, &r); hitFrame(walls.count ? &walls : NULL, list, n); LAP(P_HIT);
      if (haveTraf) {
          for (k = 0; k < traf.count; k++) {
              struckBy(&traf.car[traf.order[k]], &passState[traf.order[k]], &passSerial[traf.order[k]]);
          }
          if (actsOn) {} else if (haveTraf == 2) { float p3[3], v3[3]; memcpy(p3, &C.pos, 12); memcpy(v3, &C.vel, 12); rushMove(&traf, p3, v3, C.state != 0 && C.state != 3); } else if (haveTraf >= 3) carsMove(&traf, &placed); else tfMove(&traf); if (traf.honk) { TfCar *c = &traf.car[traf.honk - 1]; traf.honk = 0; if (!noise && (noise = tfHornSound(c->type))) noiseAt = &c->pos.x; } railHits(watch); LAP(P_MOVE);
      }
      if (havePeople) {
          int seq = props.fragSeq; propsStep(&props, (const PrpVec *)(const void *)&C.pos); pins(); LAP(P_PROP); nSay = 0;
          for (k = 0; k < props.nEvent && k < PROP_EVENTS; k++) dust |= props.event[k].kind == PROP_EV_BREAK && props.event[k].type == 16;
          if (dust) for (k = 0; k < PROP_FRAGS && nBoard < 8; k++) { const Prop *q = &props.prop[PROP_SLOTS + k]; if (q->state >= 0 && q->type == 36 && props.fragAge[k] >= (uint32_t)seq) { memcpy(board[nBoard][0], &q->hit.pos, 12); memcpy(board[nBoard++][1], &q->hit.vel, 12); } }
          for (k = 0; k < props.nEvent && k < PROP_EVENTS; k++) if (props.event[k].kind == PROP_EV_HIT) say[nSay++] = props.event[k].sound;
          if (peds.sound) say[nSay++] = peds.sound;
      } if (!watch) { hitToCar(&o, &C); if (o.hit & 0xc0000000u) hits++; } else { C.hitMask = 0; nKnock = knockLoud = 0; } }
}
#endif
/* 0x1A380 (12: 0x1AD80): where the tyres touch, +-1 beside the wheel. The original computes it while it draws the car, before the car moves: the platforms of 2-A see the place of the step before */
static float tread[4][2];
static void treads(void) {
    Mtx m = rotm(C.rot[0], C.rot[1], C.rot[2]); m.t = C.pos;
    for (int i = 0; i < 4; i++) {
        float s = i & 1 ? -1.f : 1.f, a = i < 2 && T.id != 13 ? (float)C.w[i].steer * 9.58738e-5f : 0;
        Vec3 v = xform(&m, V((T.id == 12 && i < 2 ? 0 : T.wheel[i].x) + s * cosf(a), .67f - C.w[i].sus, T.wheel[i].z - s * sinf(a))); tread[i][0] = v.x; tread[i][1] = v.z;
    }
}
static float gas[3];                                         /* the pedal in the last steps */
int drive_step(int steer, int accel, int brake, int d, int r, int hop) {
    Pad p; int bad;
    p.steer = steer; p.accel = accel; p.brake = brake; p.pad = 0; p.d = d; p.r = r; p.hop = hop;
    p.dPress = d && !old.d; p.rPress = r && !old.r; p.hopPress = hop && !old.hop; p.hopRelease = !hop && old.hop; old = p;
    profT = timer_us_gettime64(); profN++;
    treads(); bad = carFrame(&C, &T, &W, &p); LAP(P_CAR);
    /* Ours: gas and gear pressed "at once" are a dash too if the gas was up to 3 steps earlier. The controller answers in 3 of 4 vertical blanks, so their order is chance */
    if ((p.dPress || p.rPress) && (C.dash == 1 || C.dash == 3)) for (int i = 0; i < 3; i++) if (gas[i] < C.accelAtShift) C.accelAtShift = gas[i];
    gas[2] = gas[1]; gas[1] = gas[0]; gas[0] = C.accel;
#ifdef CT3_HIT
    others(0);
    if (bad && nSpot) { camHold = 0; camChase(&cam, &chase, &C, &T, &W, 0); camApply(&cam); return 1; }
#endif
    if (!(fabsf(C.pos.y) < 20000.f)) bad = 1;
    if (bad) { place(safe, safeYaw); return 1; }             /* only without respawn points, or if the position is no longer a number */
    if (C.w[0].attr >= 0 && C.w[1].attr >= 0 && C.w[2].attr >= 0 && C.w[3].attr >= 0 && C.speed > 1.f) { safe = C.prevPos; safeYaw = C.heading; }
    spin[0] += C.axleF * (6.283185f / 3600.f); spin[1] += C.axleR * (6.283185f / 3600.f);      /* rpm -> rad per 1/60 s */
    for (int i = 0; i < 2; i++) { if (spin[i] > 6.283185f) spin[i] -= 6.283185f; if (spin[i] < 0) spin[i] += 6.283185f; }
#ifdef CT3_HIT
    /* The original goes on to its next frame here: it moves the camera (0x16330), draws the car as it is now (0x1A380) and only then moves the car. Before, the car in the picture was one step ahead */
    if (!camHold) { camChase(&cam, &chase, &C, &T, &W, 0); camApply(&cam); }
#endif
    return 0;
}
static void out(const Mtx *m, float r[3][3]) { memcpy(r, m->m, 36); }
void drive_pose(float p[3], float r[3][3]) {                 /* body is drawn 2.3 below the physics origin (0x1A422) */
    Mtx m = rotm(C.rot[0], C.rot[1], C.rot[2]); Vec3 v = add(C.pos, rot(&m, V(0, RIDE_IS(T.id) ? RIDE_BODY_Y : -2.3f, 0))); p[0] = v.x; p[1] = v.y; p[2] = v.z; out(&m, r);
}
void drive_ride(ride_in *in) {
    Mtx m = rotm(C.rot[0], C.rot[1], C.rot[2]); int i;
    memset(in, 0, sizeof *in); steerWheels(&C, &T);             /* a replay sets only C.steer */
    out(&m, in->car); memcpy(in->car[3], &C.pos, 12);
    for (i = 0; i < 4; i++) { in->sus[i] = C.w[i].sus; in->steer[i] = C.w[i].steer; }
    in->radius = C.radius; in->rpm[0] = C.axleF; in->rpm[1] = C.axleR; in->speed = C.speed; in->gear = C.gear;
}
static void wheelAt(int i, float p[3], float r[3][3]) {
    Mtx m = rotm(C.rot[0], C.rot[1], C.rot[2]); m.t = C.pos;
    Vec3 v = xform(&m, V(T.wheel[i].x, C.radius - .7f - C.w[i].sus, T.wheel[i].z)); p[0] = v.x; p[1] = v.y; p[2] = v.z;
    float s = sinf(spin[i >> 1]), c = cosf(spin[i >> 1]), a = i < 2 ? (float)C.steer * ANG : 0, sy = sinf(a), cy = cosf(a);
    Vec3 e[3] = { V(cy, 0, -sy), V(s * sy, c, s * cy), V(c * sy, -s, c * cy) };            /* spin about X, then steer about Y */
    for (int k = 0; k < 3; k++) { Vec3 q = rot(&m, e[k]); r[k][0] = q.x; r[k][1] = q.y; r[k][2] = q.z; }
}
/* asked for once per list of the picture, three times with the same answer */
void drive_wheel(int i, float p[3], float r[3][3]) {
    typedef int32_t __attribute__((may_alias)) Word; typedef struct { int32_t rot[3], steer; Vec3 pos, at; float sus, radius, spin; } Key;
    static struct { Key k; float p[3], r[3][3]; } last[4];
    Key k; for (int j = 0; j < 3; j++) k.rot[j] = C.rot[j];
    k.steer = C.steer; k.pos = C.pos; k.at = T.wheel[i]; k.sus = C.w[i].sus; k.radius = C.radius; k.spin = spin[i >> 1];
    const Word *a = (const Word *)&k, *b = (const Word *)&last[i].k; int same = 1;
    for (unsigned j = 0; j < sizeof k / 4; j++) same &= a[j] == b[j];
    if (!same) { last[i].k = k; wheelAt(i, last[i].p, last[i].r); }
    memcpy(p, last[i].p, 12); memcpy(r, last[i].r, 36);
}
int drive_ground(float x, float y, float z, float *o) { return groundAt(&W, V(x, y, z), 5.f, o) != -1; }
int drive_ground_kind(void *u, const float p[3], float *o) { (void)u; return groundAt(&W, V(p[0], p[1], p[2]), 0, o); }
void drive_hold(int on) { if (on) C.state = on == 2 ? 3 : 0; else if (C.state == 0 || C.state == 3) C.state = 1; }
void drive_info(drive_info_t *d) {
    Mtx m = rotm(C.rot[0], C.rot[1], C.rot[2]); int i;
    memset(d, 0, sizeof *d); memcpy(d->pos, &C.pos, 12); memcpy(d->vel, &C.vel, 12); memcpy(d->rot, C.rot, 12);
    d->speed = C.speed; d->rpm = C.rpm; d->accel = C.accel; d->brake = C.brake; d->state = C.state; d->slip[0] = C.slipF; d->slip[1] = C.slipR; d->heading = C.heading; d->yaw_rate = C.rYaw; d->steer = C.steer;
    d->gear = C.gear; d->dash = C.dash; d->dash_left = C.dashT; d->hop = C.hop; d->grounded = C.grounded; d->hit = C.hitFlags; d->knock = (C.hitMask & 0x3fffffffu) | (unsigned)knockLoud << 31; m.t = C.pos;
    d->has_ground = !C.grounded && groundAt(&W, C.pos, 5.f, &d->ground_y) != -1;
    for (i = 0; i < 4; i++) { Vec3 v = xform(&m, V(T.wheel[i].x, -.7f - C.w[i].sus, T.wheel[i].z)); memcpy(d->contact[i], &v, 12); d->attr[i] = C.w[i].attr; memcpy(d->tread[i], tread[i], 8); }
}
unsigned drive_touch(void) { return (C.hitMask & 0x7fffffffu) | (unsigned)scrape << 31; }
int drive_knock(int i, float p[3]) { if (i >= nKnock) return 0; memcpy(p, &knock[i].p, 12); return knock[i].n; }
float drive_kmh(void) { return fabsf(C.speed) * 17.28f; }
float drive_speed(void) { return C.speed; }
int drive_steer(void) { return C.steer; }
int drive_reverse(void) { return C.gear == 0 && C.speed < .1f; }    /* the test the driver's animation uses (docs/CHARS.md) */
int drive_gear(void) { return C.gear; }
int drive_state(void) { return C.dash; }
int drive_grounded(void) { return C.grounded; }
int drive_attr(void) { return C.w[2].attr; }
#ifdef CT3_COL2
#include "replay_glue.h"
/* one 1/60 s of a replay: the recorded car, then everybody else reacting to it */
void drive_replay_step(const RpyCar *q, int cut) {
    drive_replay_set(q, cut); profT = timer_us_gettime64(); profN++;
    if (cut) { hitInit(T.id); if (havePeople) { propsReset(&props); pedsReset(&peds); } memset(pinDown, 0, sizeof pinDown); nPin = 0; }
    if (C.hitFlags & 0xc0000000u) hits++;
    others(1);
}
int drive_acts_get(RpaCar *o, int max) { return actsGet(o, max); }
void drive_replay_acts(RpaPlay *p, float tick) { actsSet(p, tick); }
/* 2-F: where the pins are, for the recording; and in a replay put where they were, after drive_replay_step */
void drive_pins_get(PinPose o[PIN_MAX]) {
    memset(o, 0, PIN_MAX * sizeof(o[0])); if (!havePeople) return;
    for (int i = 0; i < PROP_SLOTS; i++) {
        const Prop *q = &props.prop[i]; if (q->state < 0 || q->type != 17 || q->variant >= PIN_MAX) continue;
        PinPose *p = &o[q->variant]; p->there = 1; memcpy(p->pos, &q->hit.pos, 12); memcpy(p->fwd, &q->o.fwd, 12); memcpy(p->up, &q->o.up, 12);
    }
}
void drive_replay_knocks(const RpyPlay *p, float was) {
    const RpyKnock *k[KNOCKS]; float at[3], r[3][3]; int n; if (!p->knocks || !(p->tick >= was) || p->tick - was > 8) return;
    n = rpsFind(p->knock, (int)p->knocks, (uint32_t)was + (p->tick > was), (uint32_t)p->tick, k, KNOCKS); drive_pose(at, r);
    for (int i = 0; i < n; i++) {
        float v[3]; for (int j = 0; j < 3; j++) v[j] = at[j] + .5f * ((float)k[i]->p[0] * r[0][j] + (float)k[i]->p[1] * r[1][j] + (float)k[i]->p[2] * r[2][j]);
        knockAt(V(v[0], v[1], v[2]), k[i]->n & 63); if (k[i]->n & RPS_LOUD) C.hitMask |= 1;
    }
}
void drive_replay_pins(PinPlay *p, float tick) {
    static uint8_t put[PROP_SLOTS];     /* not where it was made */
    if (!p || !havePeople) return;
    for (int i = 0; i < PROP_SLOTS; i++) {
        Prop *q = &props.prop[i]; PinPose o; if (q->state < 0 || q->type != 17 || q->variant >= PIN_MAX) continue;
        float y = q->groundY; PrpVec s = q->slope;
        if (!pinAt(p, q->variant, tick, &o)) { if (q->state || put[i]) propsRemake(&props, q); put[i] = 0; continue; }
        memcpy(&q->hit.pos, o.pos, 12); memcpy(&q->o.fwd, o.fwd, 12); memcpy(&q->o.up, o.up, 12); q->hit.vel = q->prev = q->o.angVel = (PrpVec){ 0, 0, 0 }; q->state = 0; q->hit.group = 1; q->groundY = y; q->slope = s; put[i] = 1;
    }
}
#endif
#ifdef CT3_COL2
void *drive_col2(void) { return &c2; }
int drive_ray_at(void *u, const float from[3], const float d[3], float at[3]) { float t; int i; (void)u; if (cast(&W, V(from[0], from[1], from[2]), V(d[0], d[1], d[2]), 0, &t) == -1) return 0; for (i = 0; i < 3; i++) at[i] = from[i] + d[i] * t; return 1; }
void drive_camera_state(float eye[3], float eyeVel[3], float eyeGoal[3], float target[3], float targetVel[3], float targetGoal[3], float *roll) {
    memcpy(eye, &cam.eye, 12); memcpy(eyeVel, &cam.eyeVel, 12); memcpy(eyeGoal, &cam.eyeGoal, 12);
    memcpy(target, &cam.target, 12); memcpy(targetVel, &cam.targetVel, 12); memcpy(targetGoal, &cam.targetGoal, 12); *roll = (float)cam.roll;
}
void drive_camera_hold(int on) { if (camHold && !on) { memset(&cam.eyeVel, 0, 12); memset(&cam.targetVel, 0, 12); cam.rollVel = 0; } camHold = on; }
int drive_ray(void *u, const float from[3], const float d[3]) { float t; (void)u; return cast(&W, V(from[0], from[1], from[2]), V(d[0], d[1], d[2]), 0, &t) != -1; }
#endif
