/* rail_glue.h - part of viewer.c: trams, trains, helicopters, the plane of LV, the trucks that are ramps and the running lights: data, picture, sound (docs/RAIL.md) */
#include "rail_ref.h"
#include "fly_ref.h"
#include "boat_ref.h"
#include "yard_ref.h"
#include "sea_ref.h"
#include "volcano_ref.h"
#include "sky_play.h"
static pack_t railpak;                                  /* xx.ral: models, coarse copies, then the table of the lines */
static uint32_t *railtcw;
static RpyPlay *rp; static void *rp_file;               /* further down in viewer.c */
static Fly fly; static int fly_on; static uint32_t fly_seed;
static SkyPlay *sky; static void *sky_mem; static int sky_ok;      /* a replay of our own: helicopter, plane and boats are where they were. sky_ok: 0 not yet, -1 cannot */
static void sky_drop(void) { free(sky); free(sky_mem); sky = NULL; sky_mem = NULL; sky_ok = 0; }
static SkyKept sky_kept;                                /* of the last drive: how they were at the beginning of every block of the recording */
static void *rp_card;                                   /* further down in viewer.c */
/* Without a state of the recording (an older file from the memory card) everything is done again from the first step of the drive: up to 1.4 s after half an hour. So it is called while the
 * loading picture is there; rail_step does it for a replay that begins without loading */
static void sky_open(int city, uint32_t seed, void (*idle)(void)) {
    if(sky_ok || !rp || rp_file || !railpak.mem) return;
    sky_ok = -1;
    const SkyKey *from = !rp_card ? skyFrom(&sky_kept, rp->first) : rp->keeps && rp->keepSize == sizeof(SkyKey) ? rp->keep : NULL;
    if(rp_card && from && ((uint32_t)from->step > rp->first + 1 || !skyKeyOk(from, city))) from = NULL;
    if((sky = malloc(sizeof(*sky))) && (sky_mem = malloc(SKY_KEYS * sizeof(SkyKey))) && skyOpen(sky, city, rp->evs ? rp->evSeed : seed, rp->first, rp->evs ? rp->ev : NULL, (int)rp->evs, from, sky_mem, SKY_KEYS * sizeof(SkyKey), idle)) sky_ok = 1;
    else { sky_drop(); sky_ok = -1; }
}
static BoatSpray spray;
static struct { const ctpk_dir_t *d; float m[4][3]; int paint; } railpart[RAIL_LIVE * RAIL_CARS * 3 + FLY_PARTS + BOAT_PARTS + 3 * 4 + YARD_TRAINS * YARD_CARS + YARD_BEAMS + SEA_FISH + 2 + NESS_BONES + VOLC_ROCKS + TURTLES * 3 + 6];
static int nrailpart, rail_paint;                       /* colour table of the next part: 0x44C of the renderer */
static Yard yard;
static Ness ness; static ct_motions nessmot; static int ness_here;      /* the sea serpent in the lake of GLITTER OASIS */
static Orca orca; static Turtles turtles; static Whale whale; static WhaleFoam foam; static Coel coel; static int beasts;       /* killer whale (WEST COAST), 6 turtles and the whale (SMALL APPLE), coelacanth (the lake). beasts: bit n = turtle n is there, 6 the only other one of the city */
static uint32_t volc_t;
static Volcano volc;                                    /* WEST COAST */
static Sea sea; static int sea_on;                      /* the fish; 1: the taxi was in the water in the step before (0x22358C) */
/* Running lights: textures of the city with 4 or 8 colour tables. The original counts the table up every 4 frames (0x2CF39, 0x2D059); here the picture for every table lies in the .ral
 * file. The picture before may still be drawn from the texture (wait_pvr returns when that begins), so there are two in VRAM: the new one goes into the copy that is not in use, then the
 * headers get its address (cd_swap). A quarter of the lights has its turn in each frame, so a copy rests for 4 frames before it is written again. The entries fit textures of the city pack by
 * source number, size and format */
typedef struct { uint16_t src, w, h, form; uint32_t tables, size, at; } RunLight;
static struct { pvr_ptr_t second; const uint8_t *from; uint32_t size, tables, speed, now, word[2]; void *at[2]; } runlight[16];
static uint32_t runpair[16][2];                         /* for cd_swap */
static int nrunlight;
static uint8_t *runmem;                                 /* x??.run: the same block for a stage of Crazy X */
static void run_lights(uint32_t frame) {
    static uint32_t was; static int turn;       /* not frame & 3: at 30 frames a second that would skip the same half for ever */
    if(frame == was) return;
    was = frame;
    turn = (turn + 1) & 3;
    for(int i = turn; i < nrunlight; i += 4) {
        uint32_t k = (frame >> 2 & 31) * runlight[i].speed / 16 % runlight[i].tables; int to = runpair[i][1] == runlight[i].word[0];
        if(k == runlight[i].now) continue;
        pvr_txr_load(runlight[i].from + k * runlight[i].size, runlight[i].at[to], runlight[i].size);
        runpair[i][1] = runlight[i].word[to]; runlight[i].now = k;
    }
}
static void run_close(void) { cd_swap(NULL, 0); for(int i = 0; i < nrunlight; i++) pvr_mem_free(runlight[i].second); nrunlight = 0; }    /* like the other textures: nothing is being drawn */
static void run_open(const uint8_t *p, uint32_t left) { /* p = the block "CTRN" */
    const uint32_t *h = (const uint32_t *)p; const RunLight *r = (const RunLight *)(h + 4);
    run_close();
    if(left < 16 || memcmp(p, "CTRN", 4) || h[1] > left) return;
    for(uint32_t n = 0; n < h[2]; n++) for(uint32_t i = 0; i < hd.texture_count && nrunlight < 16; i++)
        if(tex[i].source_index == r[n].src && tex[i].width == r[n].w && tex[i].height == r[n].h && (tex[i].format | tex[i].vq << 8) == r[n].form && ((tex[i].size + 31) & ~31u) == r[n].size && txaddr[i]) {
            pvr_ptr_t two = pvr_mem_malloc(r[n].size);
            if(!two) continue;                          /* no room: this one stands still */
            runlight[nrunlight].second = two; runlight[nrunlight].at[0] = txaddr[i]; runlight[nrunlight].at[1] = two; runlight[nrunlight].now = ~0u;
            for(int k = 0; k < 2; k++) runlight[nrunlight].word[k] = cd_tcw(&tex[i], runlight[nrunlight].at[k]);
            runpair[nrunlight][0] = runpair[nrunlight][1] = runlight[nrunlight].word[0];
            runlight[nrunlight].from = (const uint8_t *)(r + h[2]) + r[n].at; runlight[nrunlight].size = r[n].size; runlight[nrunlight].speed = r[n].tables >> 16; runlight[nrunlight++].tables = r[n].tables & 0xffff;
        }
    cd_swap(runpair, nrunlight); run_mark++;
}
static struct { uint32_t sound; float at[3]; } railsay[4];
static int nrailsay;
static int zone_now;                                    /* part of the city the camera is in, -1 = none: 0x223570 */

static void rail_drop(void) { run_close(); drive_rail(NULL, 0); drop_pack(&railpak); free(railtcw); railtcw = NULL; fly_on = nrailpart = nrailsay = ness_here = beasts = foam.n = nessmot.count = 0; yard.h = NULL; free(runmem); runmem = NULL; }
/* before the city is read: with its streets there no piece of 0.4 MB is left after hours of play, not even when all of them are given back, and a round had no trains */
static void rail_room(int city) {                      /* load_city(), as soon as the last city is gone */
    static const uint32_t need[3] = { 242880, 410624, 263296 };      /* what "rails ... bytes" says; a file that grew takes its memory as before */
    rail_drop(); pack_spare(nscript || cx_own() ? 0 : need[city]);
}
static void load_rail(int city) {                       /* after load_traffic: the lines need the table of the traffic */
    static const char *fn[3] = { "/cd/ac.ral", "/cd/lv.ral", "/cd/sa.ral" };
    rail_drop();
    if(cx_own() && !nscript) for(uint32_t i = 0; i < hd.texture_count; i++) if(tex[i].width == 64 && tex[i].height == 8) {       /* 1-A 1-K 1-L 2-B 2-F: only they have this shape */
        char name[24]; size_t n = 0;
        snprintf(name, sizeof(name), "/cd/%s.run", cx_stage(cx_now)->file);
        if((runmem = whole_file(name, &n))) run_open(runmem, n);
        break;
    }
    pack_use = 1;
    int ok = !nscript && !cx_own() && trfbuf && load_pack(&railpak, fn[city]);
    pack_use = 0; pack_spare(0);
    if(!ok) return;
    uint32_t n = railpak.h->texture_count;
    if(!(railtcw = calloc(n + 1, sizeof(*railtcw)))) { rail_drop(); return; }
    for(uint32_t i = 0; i < n; i++) railtcw[i] = cd_tcw(&railpak.tex[i], railpak.addr[i]);
    for(uint32_t i = 0; i < railpak.h->chunk_count; i++) cd_light_chunk(railpak.mem + railpak.dir[i].offset);
    const uint8_t *p = railpak.mem + railpak.h->reserved[1] - railpak.moved, *end = railpak.mem + railpak.size;        /* behind the lines: "CTYD", "CTRN" */
    p += ((const RailHead *)p)->size;
    if(yardInit(&yard, p, (uint32_t)(end - p), 1)) {
        p += yard.h->size; run_open(p, (uint32_t)(end - p));
        for(; end - p >= 16 && (size_t)(end - p) >= ((const uint32_t *)p)[1] && ((const uint32_t *)p)[1] >= 16; p += ((const uint32_t *)p)[1]) if(!memcmp(p, "CTNS", 4)) { if(!ct_motions_open(&nessmot, p + 16, ((const uint32_t *)p)[1] - 16)) nessmot.count = 0; break; }
    }
    printf("CT3DC: rails %lu bytes, VRAM free %lu\n", (unsigned long)railpak.size, (unsigned long)pvr_mem_available());
}
static void rail_start(int city, uint32_t seed) {       /* after every drive_traffic */
    fly_on = nrailsay = 0; spray.n = 0; ness.on = ness_here = 0; ness.seed = seed; volcReset(&volc, seed); volc_t = 0; sea.seed = seed; sea_on = 0; orca.on = coel.on = beasts = foam.n = 0; turtles.seed = coel.seed = foam.seed = seed; turtleReset(&turtles); whale.state = 0;
    /* the trains go back whenever the camera is far away (0x382B8), as it is at every start; here also their waiting times begin the same each round, so a replay from the start shows what was driven */
    if(yard.h) yardInit(&yard, yard.h, (uint32_t)yard.h->size, 1);
    if(!railpak.mem) return;
    const RailHead *h = (const RailHead *)(railpak.mem + railpak.h->reserved[1] - railpak.moved);
    drive_rail(h, h->size); flyInit(&fly, city, fly_seed = seed); fly_on = 1;
}
static uint32_t foam_t; static int foam_due;
static void sea_walls(void *w, float at[3], float r) { PrpVec v; memcpy(&v, at, 12); propsWalls(w, &v, r); memcpy(at, &v, 12); }
static void rail_step(void) {                           /* 1/60 s, after drive_step */
    float p[3], a[3];
    const Rail *r = drive_rails();
    drive_rail_layer(car_layer);
    if(fly_on) drive_blow(p, a);
    yardStep(&yard, eye);
    if(taxi_wet && fly_on) {                         /* 0x361E0 */
        int kind = seaKind(fly.city, wet_y);
        if(!sea_on) seaReset(&sea);
        if(kind && eye[1] < wet_y) seaStep(&sea, eye, fwd, rgt, 60.0f, wet_y, kind, drive_ground_kind, NULL);
    }
    if(nessmot.count && fly_on) {                    /* 0x3A0F0, 0x341D0, 0x36D80, 0x37450. First the clocks of what was drawn */
        const int deep = taxi_wet && eye[1] < wet_y;
        if(fly.city == 0) { if(beasts) beastClock(&orca.b, BEAST_ORCA); beasts = orcaStep(&orca, p, a, eye, taxi_wet, wet_y, wallbuf ? sea_walls : NULL, wallbuf) << 6; }
        else if(fly.city == 1) { if(beasts) beastClock(&coel.b, BEAST_COEL); beasts = coelStep(&coel, eye, drive_ground_kind, NULL) << 6; }
        else {
            turtleClock(&turtles, beasts); if(beasts >> 6) beastClock(&whale.b, BEAST_WHALE);
            if(taxi_wet && !sea_on) { turtleReset(&turtles); whale.state = 0; foam.n = 0; }
            beasts = deep && wet_y < -10.0f ? turtleStep(&turtles, p, eye, fwd, rgt, 60.0f, wet_y, drive_ground_kind, NULL) : 0;
            if(deep) beasts |= whaleStep(&whale, p) << 6;
            foamStep(&foam, wet_y); if(beasts >> 6 && whale.spray && !(++foam_t & 3)) foam_due = 1;
        }
    }
    sea_on = taxi_wet;
    if(nessmot.count && fly_on && fly.city == 1) { if(ness_here) nessClock(&ness); ness_here = nessStep(&ness, eye, drive_ground_kind, NULL); }
    if(fly_on && fly.city == 0) volcStep(&volc, eye, p[1], volc_t++);
    if(fly_on) sky_open(fly.city, fly_seed, NULL);
    if(fly_on && rp && sky_ok > 0) { Boats *b = (Boats *)drive_boats(); skyGo(sky, (uint32_t)(rp->tick + 0.5f), p, a, car_layer, eye, &fly, b); if(b) b->horn = sky->horn; }
    else if(fly_on) flyStep(&fly, p, a, car_layer, eye);
    { const Boats *b = drive_boats(); if(b) boatSpray(&spray, b, eye, zone_now, taxi_wet && eye[1] < wet_y); if(b && b->horn && nrailsay < 4) { railsay[nrailsay].sound = 0xA001D; memcpy(railsay[nrailsay++].at, b->at, 12); } }
    if(r) for(int i = 0; i < r->says && nrailsay < 4; i++) { railsay[nrailsay].sound = r->say[i].sound; memcpy(railsay[nrailsay++].at, &r->say[i].pos, 12); }
}

static void rail_part(uint32_t id, const float m[4][3], float far) {
    const ctpk_dir_t *d = NULL, *few = NULL;
    if(nrailpart >= (int)(sizeof(railpart) / sizeof(railpart[0]))) return;
    for(uint32_t i = 0; i < railpak.h->chunk_count && !d; i++) if(railpak.dir[i].id == id) d = &railpak.dir[i];
    if(!d) return;
    float r = d->radius + fsqrt(dot(d->origin, d->origin)), v[3] = { m[3][0] - eye[0], m[3][1] - eye[1], m[3][2] - eye[2] }, f = dot(v, fwd);
    if(f - r > far || !in_view(m[3], r)) return;
    if(f < r && d->half[1] > 1.0f && eye_inside(d, m)) return;
    if(d->radius * FOCAL < 12.0f * f) {                 /* small on the screen: coarser copy */
        id += d->radius * FOCAL < 6.0f * f ? 0x200000 : 0x100000;
        for(uint32_t i = 0; i < railpak.h->chunk_count && !few; i++) if(railpak.dir[i].id == id) few = &railpak.dir[i];
    }
    railpart[nrailpart].paint = rail_paint; railpart[nrailpart].d = few ? few : d; memcpy(railpart[nrailpart++].m, m, sizeof(railpart[0].m));
}
static void rail_mat(float m[4][3], const TfVec *f, const TfVec *u, float x, float y, float z) {
    m[0][0] = u->y * f->z - u->z * f->y; m[0][1] = u->z * f->x - u->x * f->z; m[0][2] = u->x * f->y - u->y * f->x;
    memcpy(m[1], u, 12); memcpy(m[2], f, 12); m[3][0] = x; m[3][1] = y; m[3][2] = z;
}
static const float *rail_at(const TfVec *v) { static float p[3]; p[0] = v->x; p[1] = v->y; p[2] = v->z; return p; }
/* the parts of an animal with bones: first = number of its first part. Not when it is smaller than a point: 1 = it was near enough */
static int beast_draw(const Beast *b, int kind, uint32_t first, float r) {
    float ch[27], m[6][4][3], v[3] = { b->m[3][0] - eye[0], b->m[3][1] - eye[1], b->m[3][2] - eye[2] }; const ct_motion *q;
    if(dot(v, v) > r * r * FOCAL * FOCAL || !in_view(b->m[3], r) || !(q = ct_motion_find(&nessmot, beastMotion[kind])) || ct_motion_eval(&nessmot, q, b->time, 27, ch) != q->channels) return 0;
    int n = beastBones(b, kind, ch, m);
    for(int i = 0; i < n; i++) rail_part(first + (kind == BEAST_TURTLE ? i == 0 ? 0 : 3 - i : i), (const float (*)[3])m[i], far_dist);
    if(kind == BEAST_WHALE && foam_due) { foamMake(&foam, (const float (*)[4][3])m); foam_due = 0; }
    return 1;
}
/* once a frame */
static void collect_rail(uint32_t run_frame) {           /* run_frame: 1/60 s, 0x2BB2FC */
    static const uint32_t MODEL[7][3] = {               /* 0x12BA98 + 0x94 * type: body, shadow, lamps */
        { 0x46000015, 0x46000016 }, { 0x48000048, 0x48000049, 0x48000042 }, { 0x48000044, 0x48000049 }, { 0x48000047, 0x48000049, 0x48000043 },
        { 0x47000027, 0x47000029, 0x4700002A }, { 0x4700002C, 0x47000029 }, { 0x47000025, 0x47000029, 0x4700002B } };
    const Rail *r = drive_rails();
    const Boats *b = drive_boats();
    float m[4][3];
    nrailpart = 0;
    if(!railpak.mem) return;
    if(r) for(int q = 0; q < RAIL_LIVE; q++) if(r->live[q].line >= 0) for(int k = 0; k < r->live[q].n; k++) {
        const TfCar *c = &r->live[q].car[k];
        if(!in_view(rail_at(&c->pos), 90.0f) || c->type < 35 || c->type > 41) continue;
        const uint32_t *id = MODEL[c->type - 35];
        TfVec g = c->o.fwd; float s = g.x * c->normal.x + g.y * c->normal.y + g.z * c->normal.z;
        g.x -= s * c->normal.x; g.y -= s * c->normal.y; g.z -= s * c->normal.z;
        s = frsqrt(g.x * g.x + g.y * g.y + g.z * g.z + 1e-20f); g.x *= s; g.y *= s; g.z *= s;        /* length 1 again, as cd_draw_chunk() asks for: on a slope it was up to 0.6% short */
        rail_mat(m, &g, &c->normal, c->pos.x, c->groundY + 0.2f, c->pos.z); rail_part(id[1], m, 1500.0f);
        rail_mat(m, &c->o.fwd, &c->o.up, c->pos.x, c->pos.y, c->pos.z); rail_part(id[0], m, far_dist); if(id[2]) rail_part(id[2], m, far_dist);
    }
    if(r) for(int i = 0; i < r->tables; i++) scenery_turn(rail_at(&r->table[i].at), (r->table[i].angle + (r->table[i].flip ? 0x8000 : 0)) & 0xffff);
    if(fly_on) {
        FlyPart o[FLY_PARTS];
        int n = flyParts(&fly, o);
        if(fly.city) rail_paint = (int)(run_frame >> 2 & 7);        /* strips of lamps on the helicopters and the plane: 8 tables. In AC nothing counts it up */
        for(int i = 0; i < n; i++) rail_part(o[i].id, (const float (*)[3])o[i].m, far_dist);
        rail_paint = 0;
    }
    if(b) {
        FlyPart o[BOAT_PARTS];
        int n = boatParts(b, eye, zone_now, o);
        for(int i = 0; i < n; i++) if(in_view(o[i].m[3], 150.0f)) rail_part(o[i].id, (const float (*)[3])o[i].m, far_dist);
    }
    if(yard.h) {
        for(int i = 0; i < yard.h->ramps; i++) if(yardRampNear(&yard.ramp[i], eye) && in_view(yard.ramp[i].p, 90.0f)) {       /* 0x32EE0: car carriers with the ramp down, solid in the collision file */
            yardRamp(&yard.ramp[i], m); rail_paint = i % 5; rail_part(0x07000045, m, 1e9f); rail_paint = 0; rail_part(0x07000046, m, 1500.0f);
            if(run_frame & 0x10) rail_part(0x07000047, m, 1e9f);
        }
        if(sea_on && fly_on && eye[1] < wet_y) for(int i = 0; i < SEA_FISH; i++) if(sea.f[i].state == 2) rail_part(0x07000000 + sea.f[i].model, (const float (*)[3])sea.f[i].m, far_dist);
        if(fly_on && fly.city == 2 && fabsf(eye[0] + 1381) < 2000 && fabsf(eye[2] - 29) < 2000) for(int i = 0; i < 2; i++) { seaHand(i, run_frame, m); rail_part(i ? 0x07000005 : 0x07000009, m, far_dist); }
        if(beasts) {
            if(fly.city == 0) beast_draw(&orca.b, BEAST_ORCA, 0x07001920, 32.0f);
            else if(fly.city == 1) beast_draw(&coel.b, BEAST_COEL, 0x070018D0, 12.0f);
            else { for(int i = 0; i < TURTLES; i++) if(beasts >> i & 1) beast_draw(&turtles.t[i].b, BEAST_TURTLE, 0x0700018E, 20.0f); if(beasts >> 6) beast_draw(&whale.b, BEAST_WHALE, 0x07001910, 260.0f); }
        }
        if(ness_here && nessmot.count && in_view(ness.at, 300.0f)) {
            float ch[NESS_CH], b[NESS_BONES][4][3]; const ct_motion *q = ct_motion_find(&nessmot, nessMotion[ness.state]);
            if(q && ct_motion_eval(&nessmot, q, ness.time, NESS_CH, ch) == NESS_CH) { nessBones((const float (*)[3])ness.root, ch, b); for(int i = 0; i < NESS_BONES; i++) rail_part(0x07001930 + i, (const float (*)[3])b[i], far_dist); }
        }
        if(fly_on && !fly.city) {                       /* 0x35060 */
            if(volc.near) for(int i = 0; i < VOLC_ROCKS; i++) if(!volc.rock[i].wait && volc.rock[i].p[0] != 0) {
                static const float one[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
                memcpy(m, one, sizeof(one)); memcpy(m[3], volc.rock[i].p, 12); rail_part(0x1900002B + volc.rock[i].model, (const float (*)[3])m, far_dist);
            }
        }
        if(yard.near) for(int i = 0; i < yard.h->lines; i++) for(int k = 0; k < YARD_CARS; k++) {       /* 0x38240 */
            static const uint32_t CAR[YARD_CARS] = { 0x46000012, 0x46000014, 0x46000011 };
            yardCar(&yard, i, k, m); if(in_view(m[3], 200.0f)) rail_part(CAR[k], m, 1e9f);
        }
        if(fly_on && fly.city == 1) for(int i = 0; i < YARD_BEAMS; i++) if(yardBeam(&yard, i, run_frame, m)) rail_part(0x1500001E + yard.colour[i], m, far_dist);        /* beams of the mirror ball */
    }
}
static void rail_fires(void) {                          /* after fx_begin: fire and smoke of the volcano, bubbles of the whale */
    if(beasts >> 6 && fly.city == 2) for(int i = 0; i < foam.n; i++) {
        float a, w = foamLook(&foam, i, &a);
        if(foam.f[i].kind < 0) fx_bubble(foam.f[i].p, w, a); else fx_plume(foam.f[i].p, 5.0f * w, 5.0f * w, foam.f[i].kind & 3, (uint32_t)(a * 255.0f) << 24 | 0xffffff);
    }
    if(!fly_on || fly.city || !railpak.mem) return;
    if(volc.flame >= 0) { float f[3] = { volcAt[0], volcAt[1] - 100.0f, volcAt[2] }; fx_plume(f, 3.6f * 30.0f, 720.0f, -1 - volc.flame, 0xffffffff); }
    for(int old = 0; old <= 600; old += 30) for(int i = 0; i < VOLC_SMOKE; i++) if(volc.smoke[i].age >= old && volc.smoke[i].age < old + 30) {      /* the youngest first: they are at the fire */
        float a, w = volcPuff(&volc.smoke[i], &a); fx_plume(volc.smoke[i].p, w, w, volc.smoke[i].tile, (uint32_t)(a * 255.0f) << 24 | 0x5f5f5f);
    }
}
static void draw_rail(int l) {
    int most = l == CTPK_LIST_OP ? CAP_OP - 2000 : l == CTPK_LIST_PT ? CAP_PT - 1000 : CAP_TR - 1000;
    if(!nrailpart) return;
    for(int i = 0; i < nrailpart && sent < most; i++) {
        const ctpk_dir_t *d = railpart[i].d;
        const ctpk2_chunk_t *c = (const ctpk2_chunk_t *)(railpak.mem + d->offset);
        const float (*r)[3] = (const float (*)[3])railpart[i].m, *g = d->origin;
        float p[3];
        if(!(l == CTPK_LIST_OP ? c->op_count : l == CTPK_LIST_PT ? c->pt_count : c->tr_count)) continue;
        for(int k = 0; k < 3; k++) p[k] = r[3][k] + g[0] * r[0][k] + g[1] * r[1][k] + g[2] * r[2][k];
        cd_textures(railtcw, railpart[i].paint);
        cd_draw_chunk(c, l, r, p, d->scale, most + 900);
    }
    cd_textures(NULL, 0);
}
/* once a frame. heard = 0: silence (pause, demonstration, ending: 0x2BA37C, 0x2BA388) */
static void sound_rails(int heard) {
    const Rail *r = drive_rails();
    const Boats *b = drive_boats();
    float p[3], m[3][3], at[3], v[3];
    const RailTrain *t = NULL; const TfCar *c = NULL;
    static int moving;
    int id = 0;
    drive_pose(p, m);
    if(heard && r) id = railSound(r, p, &t, &c);
    if(id && !moving && t) sound_at(id == 0x90006 ? 0xA0026 : 0xA0024, rail_at(&t->car[0].pos), p, m);     /* it starts to move */
    moving = id != 0;
    sound_loop(0, (unsigned)id, c ? rail_at(&c->pos) : p, p, m, 256);
    int q = heard && r && r->turned >= 0 && r->turned < r->tables ? r->turned : -1;
    sound_loop(1, q >= 0 ? 0x90007 : 0, q >= 0 ? rail_at(&r->table[q].at) : p, p, m, 256);
    sound_loop(2, heard && fly_on && flySound(&fly, 0, p, at, v) ? 0x90003 : 0, at, p, m, 256);
    sound_loop(3, heard && fly_on && flySound(&fly, 1, p, at, v) ? 0x90003 : 0, at, p, m, 819);        /* 3.2 times as fast, 0x35A90 */
    if(heard) for(int i = 0; i < nrailsay; i++) { if(railsay[i].sound == 0xA001D) sound_horn(0xA001D, railsay[i].at, p, m, b && b->city == 1 ? 384 : 256); else sound_at(railsay[i].sound, railsay[i].at, p, m); }
    nrailsay = 0;
}
