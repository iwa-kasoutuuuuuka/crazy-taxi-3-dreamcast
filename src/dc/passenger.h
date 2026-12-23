/* passenger.h - customers of the normal game on screen: which groups exist, what to load, poses and part lists. C99, no KOS, no malloc. docs/PASSENGER.md
 * The state machine is src/reference/passenger_ref.c; the files come from tools/dc/convert_pass.py (build/data/pass).
 * Everything here runs in the game thread. Disc reads are handed to the caller, one at a time, and never waited for. */
#ifndef DC_PASSENGER_H
#define DC_PASSENGER_H
#include "chars.h"
#include "../reference/game_ref.h"
#include "../reference/passenger_ref.h"

enum { PAS_GROUPS = 4, PAS_MODELS = 8, PAS_PEOPLE = 8, PAS_TEX = 10, PAS_HOLD = 8, PAS_DRAWS = PAS_PEOPLE + 2 };      /* groups alive, figure files in memory, people drawn, things held, PasDraw entries: people, all diving masks, the things */
/* memory: one RAM block (32-byte aligned) and one VRAM block, both kept for the whole game */
#define PAS_RAM_WAIT  70304u            /* pw.mot, always there */
#define PAS_RAM_RIDE  296544u           /* ps.mot, or pg.mot + the largest gNN.mot (convert_gesture.py: with the driver's farewells and the things held) */
#define PAS_RAM_GEOM  98304u            /* parts of the figures: 9,856..19,008 each */
#define PAS_RAM_READ  57344u            /* one file on its way */
#define PAS_RAM  (PAS_RAM_WAIT + PAS_RAM_RIDE + PAS_RAM_GEOM + PAS_RAM_READ)
#define PAS_VRAM_MIN  135552u           /* a party of four different people of the largest set */
#define PAS_SLOT 25504u                 /* 3-B, S-S: every model takes the place of the largest, so that the third always fits: the entertainer, the guest who leaves, the next one */
#define PAS_VRAM_TOUR(city) ((city) == 1 ? 4 * PAS_SLOT : 3 * PAS_SLOT)         /* LV: and his balloon */
#define PAS_VRAM_USUAL 196608u          /* textures 15,040..41,408 each */

typedef struct {
    void *user;
    int  (*load)(void *user, const char *file, void *dst, uint32_t max);   /* start reading a whole file (name without folder); 1 = accepted, 0 = busy, ask again next frame. Then call pasLoaded once. */
    void (*texture)(void *user, uint32_t vram, const void *src, uint32_t bytes);  /* pvr_txr_load; src, vram and bytes are multiples of 32 */
} PasIo;

typedef struct {                        /* a figure file in memory */
    char name[8]; uint8_t state;        /* 0 empty, 1 loading, 2 ready, 3 broken */
    int16_t type; uint32_t used;        /* last frame it was wanted */
    uint32_t ram, ram_n, vram, vram_n;  /* offsets in the two blocks */
    const ct_figure *fig; ct_char ch;
    const ctpk_texture_t *tex; void *addr[PAS_TEX];     /* same as mtex and mtx_addr of the viewer: tcw | ((addr - reserved0) & 0x7fffff) >> 3 */
} PasModel;

typedef struct { PgGroup g; const ct_figure *fig[PG_PARTY]; int idx, slot; uint8_t use, want, seen; float dist; } PasGroup;    /* use: 0 free, 1 waiting, 2 the customer of the game, 3 walking away. want 1/2 = ps / pg motions */
typedef struct { const PasModel *model; int n; ct_part part[CT_NODES]; } PasDraw;   /* one person: n parts, ct_part_matrix(&part[i]) and the meshes of part[i].chunk */

typedef struct { uint32_t motion, object; float at[4][3]; int t; uint8_t kind, on; } PasProp;       /* a thing a customer holds (0x975C0), placed in the car */
typedef struct {                        /* 3-B and S-S: the entertainer in the front seat (0x9E8D0, 0x9F800) and what he does with the guests */
    PgPerson man, out; const ct_figure *fig, *fig_out, *things; uint8_t on, show_man, show_guest, show_out, coming, done; int state, timer, n, total, served, puff; uint8_t order[40]; uint32_t seed; } PasTour;      /* seed: the random numbers the order of the guests came from */
typedef struct {
    PasIo io; uint8_t *ram; uint32_t vram, vram_n; const void *map; size_t map_n; int city, driver;
    PgWorld w; PasGroup grp[PAS_GROUPS]; PasGroup *cur; int watch;
    PasModel model[PAS_MODELS]; ct_motions mot[3]; uint8_t mot_state[3]; int ride_kind, ride_type; uint32_t ride_used;    /* 0 pw, 1 ps or pg, 2 gNN; state as in PasModel */
    int job, again; uint32_t job_max; uint32_t frame; int8_t was_state, was_cur; int hold; uint8_t full;     /* hold: no new groups for so many frames; full: something did not fit; job: 0 none, 1..3 motion set, 4.. model */
    PasDraw draw[PAS_DRAWS]; int ndraw; ct_mtx node[PAS_DRAWS][CT_NODES];
    PasProp prop[PAS_HOLD]; const ct_figure *held;      /* held: the set of the group in the taxi, NULL = none */
    PasTour tour;
    float head[3], hip[3]; int have_head;               /* the first customer in the taxi, in the world: where the remaining time floats (0x98290) */
    uint32_t miss_id;                                   /* last motion that was looked for and not there */
    uint32_t st_miss, st_evict, st_fail; int st_hidden; /* motions not in memory yet, models thrown out, files that failed; people left out of the last pasPose */
} Pas;

/* ram: PAS_RAM bytes. vram: address from pvr_mem_malloc(vram_n), at least PAS_VRAM_MIN. map: chars.map. taxi = driver 0..11. Returns 0 = ok */
int  pasInit(Pas *p, const PasIo *io, void *ram, uintptr_t vram, uint32_t vram_n, const void *map, size_t map_n, int city, int taxi, uint32_t seed, PrpGround ground, PgRay ray, void *user);
void pasLoaded(Pas *p, uint32_t bytes);         /* the file asked for has arrived (0 = failed). Game thread */
/* Every 1/60 s after game_step: o is its result, in the GameIn of the next step (only board_done and alight_done are written; cfg.ext_anim = 1).
 * Afterwards p->w.ev[0..p->w.nev) holds the sounds and driver gestures of this step: give them to vo_events before the next pasStep. */
void pasStep(Pas *p, const PgCar *car, const Game *g, const GameOut *o, GameIn *in);
/* 3-B and S-S instead of pasStep. served = destinations reached, driving = the clock runs, dest = where to. Returns 1 when the car may go on (0x990D0).
 * p->tour.puff: 0, or 1 = smoke at the back seat, 2 = at the front seat in this step (0x99070) */
int  pasTour(Pas *p, const PgCar *car, int total, int served, int driving, int dest);
/* The same in a replay, from what was recorded: seed = PasTour.seed of the round. jump = 1: another place or time, whoever rides then sits there at once */
void pasTourReplay(Pas *p, const PgCar *car, int total, int served, int driving, int dest, uint32_t seed, int jump);
/* A replay instead of pasStep: what was recorded about the customer (docs/REPLAY2.md). state: 0 nobody, 1 getting in, 2 riding, 3 running away, 4 getting out (GameOut has the same numbers in Game.cstate) */
typedef struct { int16_t type, idx; float pos[3]; int8_t party, state, cur, rating, alive, dest[4]; int16_t wait_type, wait_idx; int8_t wait_n; float wait_pos[3]; } PasRide;      /* type: figure 45.., idx: tells customers apart; alive: bit i = person i has not left; wait: who stands nearest, wait_type 0 = nobody */
void pasReplay(Pas *p, const PgCar *car, const PasRide *r, int jump);      /* jump = 1: another place or time: customers who ride sit in the car at once */
/* Once per picture: chooses up to PAS_PEOPLE people near the eye, in front of it, and fills p->draw. Returns p->ndraw. fwd is a unit vector. */
int  pasPose(Pas *p, const float eye[3], const float fwd[3]);
#endif
