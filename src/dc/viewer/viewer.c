/* Crazy Taxi 3 DC - milestone 2: streaming city viewer.
 * START: drive -> route camera -> free camera.  X: next city.
 * Drive: stick, R = accelerate, L = brake, B = D gear, A = R gear, Y = hop. Without input the car follows a traffic route.
 * Cameras: Y = culling mode, B = draw distance; free camera: stick = turn, triggers = back/forward, D-pad = height. */
#include <kos.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <dc/biosfont.h>
#include "citydraw.h"
#include "zones.c"                                      /* which objects the original draws from where */
static void big_free(void *p);
#define PVS_FREE big_free
#include "pvs.c"                                        /* which meshes can be seen from where, worked out beforehand */
#include "cores.c"                                      /* the solid middles of the leaf cards of 2-I */
#include "ui.h"
#include "drive_replay.h"
#include "replay_card.h"
#include "replay_menu.h"
#include "ja.h"
#include <time.h>
#include "passenger.h"
#include "pass_cam.h"
#include "driver_ref.h"
#include "voice.h"
#ifdef CT3_HOST
#define crash_init()
#define crash_stage(s)
#define crash_watchdog(n)
#else
#include "crash.h"
#endif
#include "readahead.h"
#include "carsound.h"
#include "drive.h"
#include "chars.h"
#include "ride.h"
#include "scenery.h"
#include "light.h"
#include "sound.h"
#include "stage_sound.h"
#include "bigscreen.h"
#include "rumble.h"
#include "water.h"
#ifdef _arch_dreamcast
#include <dc/g1ata.h>
#endif
#include "pads.h"
#include "disc.h"
#include "fx.h"
#include "diag.h"
#include "game_ref.h"
#include "traffic_ref.h"
#include "peds_ref.h"
#include "movie.h"
#include "options.h"
#include "ending.h"
#include "window.h"
#include "dest.h"
#include "tape.h"
#include "figure.h"
#include "crazyx_ref.h"
#include "crazyx_cars.h"                                  /* TF_PLACED */
#include "crazyx_play.h"
#include "props_ref.h"
#include <malloc.h>

#define VBUF_BYTES   (1077 * 1024)  /* most ever stored: 943 KB of 1,077 in the regression runs */
/* What is sent has 32 bytes for every vertex, what the chip stores of it is less: 24 for a vertex, 12 for up to 6 triangles, nothing for headers and what is beside the screen: at most
 * 27.8 for each one sent in the 13,000 places that were measured (docs/GPU.md 12), 34 at worst (39 for the few with an offset colour).  CAP_SURE of them fit in any case; how many more, more_room() asks the chip */
#define CAP_SURE     (32400 - cap_tail)     /* 34 * 32400 < VBUF_BYTES */
#define TAIL         2000           /* what comes after the city whatever the limits say: 400 of a mesh begun, effects 630, display 690 at most in the regression runs */
#define TAIL_SHOW    4200           /* the show at the end of a game: 2813 instead of 690 */
static int cap_tail = TAIL;
static int cap_l[4];     /* TA vertices allowed after each list, in any list */
#define CAP_OP       cap_l[0]
#define CAP_PT       cap_l[1]
#define CAP_TR       cap_l[2]
#define CAP_HARD     cap_l[3]
#define ROOM_LESS    36500          /* the far edge of a city comes nearer from here on, and goes back below the second one */
#define ROOM_MORE    35000
#define RAM_BUDGET   (4 * 1024 * 1024 + (cx_own() ? 0 : hd.reserved[1]))        /* + what the light data of a city takes (tools/look/city_light.py) */
#define NEAR_W       4.0f
#define MAX_VERTS    8192

KOS_INIT_FLAGS(INIT_DEFAULT);

/* shared with citydraw.c */
#define sent    cd_stat.sent
#define dropped cd_stat.dropped
#define tris    cd_stat.tris
#define dr      cd_dr
#define cull_mode cd_cull

typedef struct { uint8_t *data; int state; uint32_t marked; } slot_t;    /* 0 empty, 1 loading, 2 ready, 3 failed */

static ctpk_header_t hd;
static ctpk_dir_t *dir;
static ctpk_texture_t *tex;
static pvr_ptr_t *txaddr;
static slot_t *slot;
/* When nothing was found to read, the next pictures need not look through all chunks again: the nearest of the others is idle_free away from the edge of the drawing distance */
static float idle_x, idle_z, idle_free, idle_far = -1.0f;       /* idle_far < 0: look */
#define AHEAD_HEAD (128 * 1024)                         /* begin of a pak: header, table of the chunks; also the blocks of readahead.c */
static int cx_now = -1;                                 /* Crazy X stage being played 0..24, -1 = a city */
static int cx_own(void) { return cx_now >= 0 && cx_stage(cx_now)->city < 0; }          /* a stage with its own course; 3-A 3-B S-S use a city */
static const char *cx_title(char *to, size_t n, const CxStage *s) {      /* "1-F XM13 CRAZY FOOTBALL" -> "1-F CRAZY FOOTBALL", "3-A WC CRAZY ATTACK" -> "3-A CRAZY ATTACK" */
    const char *q = strchr(s->name + 4, ' ');
    snprintf(to, n, "%.3s%s", s->name, q ? q : "");
    return to;
}
static int cx_rule(int r) { return cx_now >= 0 && cx_stage(cx_now)->rule == r; }
static int cx_falls(void) { return cx_now >= 0 && cx_stage(cx_now)->stage == 3; }      /* 1-D: cars fall from the sky */
static float (*path)[3];
static int npath; static float path_jump;                /* 1 / the longest way in x between a point of path[] and the fourth after it */
ctpk_vertex_t tinted[MAX_VERTS] __attribute__((aligned(32)));      /* the vertices of a mesh with the colours of this place, draw_mesh() */
static size_t resident;
static int failed_reads;
static float eye[3], fwd[3], rgt[3], upv[3], far_dist;

static ctpk_dir_t *cdir;                                /* player car pack, always resident */
static ctpk_texture_t *ctex;
static pvr_ptr_t *ctx;
static uint8_t **cchunk;
static int ncar;
static const ctpk_texture_t *cur_tex;
static const pvr_ptr_t *cur_tx;
static void *colbuf, *colcells;                          /* the collision file, and its decoded cells */

static file_t fd = FILEHND_INVALID;
static mutex_t io_lock = MUTEX_INITIALIZER;
static semaphore_t io_sem;
static volatile int io_chunk = -1;
#define JOIN_BYTES (128 * 1024)
#define JOIN_GAP   (64 * 1024)
#define JOIN_MAX   64
#define JOIN_TURN  (32 * 1024)
static volatile int io_gentle;                          /* a picture is being driven in: the disc thread works in small pieces */
#define SECTORS(n) (((n) + 2047) & ~2047u)
static uint8_t *join_buf;                               /* whole sectors, at least the largest chunk */
static uint16_t *by_pos, *pos_of;                       /* chunks in file order, and back */
static uint16_t join_list[JOIN_MAX];
static int join_n;
static uint32_t join_from, join_to;
static volatile int music_asked;

static int read_at(uint32_t off, void *dst, size_t n) {
    int ok;
    mutex_lock(&io_lock);
    for(int k = ok = 0; k < 3 && !ok; k++) ok = fs_seek(fd, off, SEEK_SET) == (off_t)off && fs_read(fd, dst, n) == (ssize_t)n;      /* a read error is often gone the next time */
    mutex_unlock(&io_lock);
    return ok;
}

static int pic_steps = 1;                               /* 1/60 s the last picture took: 1 at 60 pictures a second, 4 at 15. For what is decided once per picture but means a time */
/* game thread: sounds of this frame; wakes the disc thread when the music buffer runs low */
static void do_sound(const drive_info_t *d, unsigned hit, int steps) {
    static int still;
    int was = still;
    if(d && steps) still = 0; else if((still += pic_steps) >= 6 && was < 6) rumble_stop();      /* pause, menus, results */
    sound_frame(d, hit, steps);
    stage_sound_frame(still < 6 ? d : NULL);
    if(sound_low() && !music_asked) { music_asked = 1; sem_signal(&io_sem); }
}

static void read_land(void);
static void read_pass(void);
static void read_voice(void);
static void *rp_file;                                   /* further down */
static volatile int late_go;                            /* what the player does not miss in the first seconds of a drive is read during the countdown, a piece at a time */
static int late_work(void) { return stage_sound_more(0) || bigscreen_more(0) || (!rp_file && sound_voices_more(0)); }      /* the replays on the disc need their memory and the drive for the next scenes, and nobody speaks there */
static void *io_thread(void *p) {
    (void)p;
    for(;;) {
        sem_wait(&io_sem);                              /* not sem_wait_timed: with sound on, that crashed KallistiOS within seconds (docs/AUDIO.md) */
        music_asked = 0;
        sound_io(read_voice);
        read_pass();
        sound_io(read_voice);                           /* the music never waits for more than one of the others */
        read_land();
        sound_io(read_voice);
        int c = io_chunk;
        if(late_go) { if(c < 0) { if(stage_sound_more(0)) stage_sound_more(1); else if(!bigscreen_more(1)) sound_voices_more(1); } late_go = 0; }
        if(c < 0) continue;
        int ok = read_at(join_from, join_buf, join_to - join_from);
        for(uint32_t k = 0, some = 0; k < (uint32_t)join_n; k++) {
            int i = join_list[k];
            if((some += dir[i].size) > JOIN_TURN && k && io_gentle) { some = dir[i].size; thd_sleep(8); }      /* not all of it in one picture: KallistiOS gives this thread the processor in the middle of the drawing, and 128 KB are 1.5 ms */
            if(ok) memcpy(slot[i].data, join_buf + (dir[i].offset - join_from), dir[i].size);
            slot[i].marked = 0;
            slot[i].state = ok && cd_fix_chunk(slot[i].data, dir[i].size, tex, txaddr) ? 2 : 3;
        }
        io_chunk = -1;
    }
    return NULL;
}

/* optional test files on the disc: start.txt = city letters, pad.bin = 4 bytes per physics step (steer, accel, brake, bits 1 D 2 R 4 hop) */
static uint8_t *script;
static int nscript;
static size_t small_file(const char *fn, void *dst, size_t cap) {
    file_t f = fs_open(fn, O_RDONLY);
    if(f == FILEHND_INVALID) return 0;
    ssize_t n = fs_read(f, dst, cap);
    fs_close(f);
    return n > 0 ? n : 0;
}

static float dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross(const float *a, const float *b, float *o) {
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}
static void norm(float *a) { float k = frsqrt(dot(a, a)); a[0] *= k; a[1] *= k; a[2] *= k; }

/* ---------------------------------------------------------------- loading */
static void wait_pvr(void);
static void idle_pvr(void);
static void *whole_file(const char *fn, size_t *size);
static void *big(size_t n);
static void col_drop(void) { big_free(colbuf); free(colcells); colbuf = colcells = NULL; }
static void unload_city(void) {
    while(io_chunk >= 0 || late_go) thd_pass();
    zones_free(); pvs_free(); cores_reset();
    bigscreen_close();
    if(slot) for(uint32_t i = 0; i < hd.chunk_count; i++) free(slot[i].data);
    cd_hide = 0;
    if(txaddr) for(uint32_t i = 0; i < hd.texture_count; i++) if(txaddr[i]) pvr_mem_free(txaddr[i]);
    col_drop();
    free(slot); free(txaddr); free(dir); free(tex); free(path);
    free(join_buf); free(by_pos); free(pos_of); join_buf = NULL; by_pos = pos_of = NULL;
    idle_far = -1.0f; slot = NULL; txaddr = NULL; dir = NULL; tex = NULL; path = NULL; npath = 0; resident = 0;      /* npath of the last city with no path: start_car crashed when xx.cam did not open */
    if(fd != FILEHND_INVALID) fs_close(fd);
    fd = FILEHND_INVALID;
}

static movie_t *load_mv;                                /* the movie while loading, 128x128. File in RAM (150 KB) from the menu to the start of the round */
static void *load_buf;
static void load_open(int keep) {                       /* keep = 1: only read the file, with the files of the menu */
    size_t n = 0;
    static size_t len;
    if(!load_buf && (load_buf = whole_file("/cd/load.ctm", &n))) len = n;
    if(!keep && load_buf && !load_mv) load_mv = movie_open_mem(load_buf, len);
}
static int hints;                                       /* the two lines of advice (0x5E150): 0 = still to be loaded. In the order of the read ahead, never a read of its own */
static void hint_put(uint32_t tcw, uint32_t tsp, float x, float y, float w, float h, float sx, float sy, float sw, float sh, uint32_t c) {
    float u = 1.0f / (float)(8 << (tsp >> 3 & 7)), v = 1.0f / (float)(8 << (tsp & 7));
    uint32_t *d = (uint32_t *)pvr_dr_target(dr);
    d[0] = 0x828C000A; d[1] = 6u << 29 | 1u << 25 | 1u << 23; d[2] = 1u << 29 | 5u << 26 | 2u << 22 | 1u << 20 | 3u << 15 | 1u << 13 | 3u << 6 | tsp; d[3] = tcw; d[4] = d[5] = d[6] = d[7] = 0;
    pvr_dr_commit(d);
    for(int i = 0; i < 4; i++) {
        pvr_vertex_t *o = pvr_dr_target(dr);
        o->flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX; o->x = i & 2 ? x + w : x; o->y = i & 1 ? y : y + h; o->z = 1;
        o->u = (i & 2 ? sx + sw : sx) * u; o->v = (i & 1 ? sy : sy + sh) * v; o->argb = c; o->oargb = 0;
        pvr_dr_commit(o);
    }
}
static void progress(int n), note_card(void), note_draw(void);
static int note_save;                                   /* the line about the memory card that is being written: 1 = its text is made, 2 = on the screen, in the place of the other line */
static void load_tick(void) {
    static uint64_t was;
    uint64_t now = timer_us_gettime64();
    crash_watchdog(60);                                 /* it goes on: a slow card must not look like a stop */
    if(!load_mv || now - was < 50000) return;
    was = now; progress(3); wait_pvr(); note_card();      /* a save that failed, or a second one, does not wait for the end of the loading */
    if(!hints && (ra_ready("ja_load.pak", 0, 0) || !ra_want("ja_load.pak", 0, 0, RA_CITY))) hints = ja_load(JA_LOAD) ? 1 : -1;
    if(movie_frame(load_mv)) return;
    pvr_scene_begin(); pvr_dr_init(&dr);
    pvr_list_begin(PVR_LIST_OP_POLY); movie_draw(load_mv, 261, 179, 128, 128, 1, 0xffffffff); pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY); if(now / 16667 % 50 < 30) loading_draw(&dr);
    ja_hints(hint_put); if(note_save == 2) note_draw(); pvr_list_finish();
    pvr_dr_finish(); pvr_scene_finish();
}
/* loading a round: this file is on its way, keep the picture and the sound going until it is in RAM. The reading goes on for the next ones meanwhile */
static void coming(const char *fn, uint32_t off, uint32_t len) {
    if(!strncmp(fn, "/cd/", 4)) fn += 4;
    while(load_mv && ra_coming(fn, off, len) && !disc_lost()) { do_sound(NULL, 0, 0); load_tick(); thd_sleep(5); }
}
static void load_close(void) {
    if(load_mv) { idle_pvr(); movie_close(load_mv); load_mv = NULL; ja_free(JA_LOAD); hints = 0; }
    free(load_buf); load_buf = NULL;
}

/* room for a chunk. What was read ahead goes for it, as with memalign(), but it is no fault if there is none: another chunk makes room then, or a smaller piece does */
static void *chunk_room(uint32_t n) { void *p = ra_spare(n, 0); while(!p && ra_give(n)) p = ra_spare(n, 0); return p; }
static const char *tex_file;                            /* the pack fd belongs to */
static uint32_t tex_mask;               /* only textures with this city bit (trafcar.pak), 0 = all */
static int load_textures(const ctpk_header_t *h, const ctpk_texture_t *tx, pvr_ptr_t *ad) {
    size_t bufsz = 0;
    for(uint32_t i = 0; i < h->texture_count; i++) if(tx[i].size > bufsz) bufsz = tx[i].size;
    const size_t least = bufsz > 32768 ? bufsz : 32768;
    if(bufsz < 256 * 1024) bufsz = 256 * 1024;
    uint8_t *buf;
    while(!(buf = chunk_room(bufsz + 32)) && bufsz > least) bufsz = bufsz / 2 > least ? bufsz / 2 : least;        /* after hours there may be no 256 KB in one piece: more and shorter reads */
    if(!buf) buf = memalign(32, bufsz + 32);
    if(!buf || !ad) { free(buf); return 0; }
    /* textures lie in file order: read big windows instead of one seek per texture */
    uint32_t w0 = 1, w1 = 0;
    for(uint32_t i = 0; i < h->texture_count; i++) {
        uint32_t a = tx[i].offset, b = a + tx[i].size;
        if(tex_mask && !(tx[i].reserved1 >> 8 & tex_mask)) continue;
        if(a < w0 || b > w1) {
            uint32_t had0 = w0, had1 = w1, have = 0;
            w0 = a & ~2047u;
            if(b - w0 > bufsz) w0 = a;
            w1 = w0 + bufsz;
            if((b + h->texture_data_offset) <= ((w1 + h->texture_data_offset) & ~(AHEAD_HEAD - 1u))) w1 = ((w1 + h->texture_data_offset) & ~(AHEAD_HEAD - 1u)) - h->texture_data_offset;      /* whole blocks of readahead.c */
            if(w1 > h->texture_data_size) w1 = h->texture_data_size;
            if(tex_file) coming(tex_file, h->texture_data_offset + w0, w1 - w0);
            /* a texture over the end of a window: what is there of it stays. Read again it was two jumps of the drive for some sectors, 25 times in a city */
            if(w0 >= had0 && w0 < had1 && had1 < w1 && !((had1 - w0) & 31) && !((h->texture_data_offset + had1) & 2047)) memmove(buf, buf + (w0 - had0), have = had1 - w0);
            if(!read_at(h->texture_data_offset + w0 + have, buf + have, w1 - w0 - have)) { printf("CT3DC: texture read failed\n"); free(buf); return 0; }
            load_tick();
        }
        if(!(ad[i] = pvr_mem_malloc((tx[i].size + 31) & ~31u))) { printf("CT3DC: VRAM full at texture %lu\n", (unsigned long)i); free(buf); return 0; }
        pvr_txr_load(buf + (a - w0), ad[i], (tx[i].size + 31) & ~31u);    /* whole 32-byte blocks, or the end is not copied; the allocation too: the heap keeps its data right behind it */
#if CORE_CLIP
        if(ad == txaddr && cx_own()) cores_texture(&tx[i], buf + (a - w0), cd_tcw(&tx[i], ad[i]));
#endif
    }
    free(buf);
    return 1;
}

static uint32_t car_texn;
static uint32_t car_body;                               /* the body's part number differs from car to car: it is the part with the most triangles */
static int load_car(int car) {                          /* 0..14, original number (docs/MODES.md 8); replaces the last one */
    char fn[24];
    for(uint32_t i = 0; ctx && i < car_texn; i++) if(ctx[i]) pvr_mem_free(ctx[i]);
    for(int i = 0; i < ncar; i++) free(cchunk[i]);
    free(cdir); free(ctex); free(ctx); free(cchunk); cdir = NULL; ctex = NULL; ctx = NULL; cchunk = NULL; ncar = 0; car_texn = 0;
    sprintf(fn, "/cd/car%02d.pak", car);
    ctpk_header_t h;
    int ok = 0;
    car_body = 0; tex_file = fn + 4; coming(fn, 0, 0);
    if((fd = fs_open(fn, O_RDONLY)) == FILEHND_INVALID) return 0;
    if(read_at(0, &h, sizeof(h)) && h.magic == CTPK_MAGIC && h.version == CTPK2_VERSION) {
        ncar = h.chunk_count; car_texn = h.texture_count;
        cdir = memalign(32, ncar * sizeof(*cdir)); ctex = memalign(32, h.texture_count * sizeof(*ctex));
        ctx = calloc(h.texture_count, sizeof(*ctx)); cchunk = calloc(ncar, sizeof(*cchunk));
        ok = cdir && ctex && ctx && cchunk && read_at(h.chunk_dir_offset, cdir, ncar * sizeof(*cdir)) && read_at(h.texture_dir_offset, ctex, h.texture_count * sizeof(*ctex)) && load_textures(&h, ctex, ctx);
        for(int i = 0; ok && i < ncar; i++) ok = (cchunk[i] = memalign(32, cdir[i].size)) && read_at(cdir[i].offset, cchunk[i], cdir[i].size) && cd_fix_chunk(cchunk[i], cdir[i].size, ctex, ctx);
        for(int i = 0; ok && i < ncar; i++) cd_light_chunk(cchunk[i]);
        uint32_t most = 0;
        for(int i = 0; ok && i < ncar; i++) if(cdir[i].triangle_count > most) { most = cdir[i].triangle_count; car_body = cdir[i].id; }
    }
    fs_close(fd); fd = FILEHND_INVALID; tex_file = NULL;
    if(!ok) { for(int i = 0; cchunk && i < ncar; i++) free(cchunk[i]); ncar = 0; }      /* draw_part must not find half a car (replay_car goes on without one) */
    return ok;
}

/* the driver sits in the car: chars.map (who is made of what), d00.pak (parts), lite.mot (motions) */
static ct_motions mots;
static ct_char man;
static const ctpk_texture_t *mtex;
static pvr_ptr_t *mtx_addr;
static int have_man, man_parts;
static ct_part man_part[CT_NODES];
static float man_t = 20.0f;

/* the large files of a place, 0.3 to 1.4 MB each: into the room that is kept for them (readahead.c) */
static void *big(size_t n) { void *p = ra_claim(n); return p ? p : memalign(32, (n + 31) & ~(size_t)31); }
static void big_free(void *p) { if(!ra_lend(p)) free(p); }
static void *screen_room(size_t n) { void *p = ra_spare(n, 0); if(!p) p = ra_claim(n); return p ? p : memalign(32, n); }       /* film of the big screens, 0.5 MB for the whole round: LV and SA leave more than that of the hall */
static void *read_whole(const char *fn, size_t *size, int large) {
    file_t f = fs_open(fn, O_RDONLY);
    void *p = NULL;
    if(f == FILEHND_INVALID) return NULL;
    *size = fs_total(f);
    if((p = large ? big(*size) : memalign(32, (*size + 31) & ~(size_t)31))) {
        int ok = 0;
        for(int k = 0; k < 3 && !ok; k++) ok = fs_seek(f, 0, SEEK_SET) == 0 && fs_read(f, p, *size) == (ssize_t)*size;
        if(!ok) { big_free(p); p = NULL; }
    }
    fs_close(f);
    return p;
}
static void *whole_file(const char *fn, size_t *size) { return read_whole(fn, size, 0); }

static size_t chars_n;
static const void *chars_map(void) {                    /* who is made of what: once for drivers, pedestrians and customers */
    static const void *p;
    if(!p) p = whole_file("/cd/chars.map", &chars_n);
    return p;
}

/* vehicles 12..14 (docs/CARS12.md): ride.mot, moving parts */
static ride_t ride;
static ride_in ride_now;
static ride_part ride_p[RIDE_MAX];
static int ride_n;
static ct_motions ride_mots;
static void load_ride(int car) {
    static const void *mot;
    static size_t n;
    ride_n = 0; ride_init(&ride, car);
    if(!RIDE_IS(car) || mot) return;
    if(!(mot = whole_file("/cd/ride.mot", &n)) || !ct_motions_open(&ride_mots, mot, n)) printf("CT3DC: no ride.mot\n");
}

static uint8_t *man_pak;
static uint32_t man_texn;
static int man_no;
static const void *man_mot;
static int load_man(int n) {                            /* driver 0..11, the number of his taxi */
    static const void *map;
#define mot man_mot
    static size_t nm, nt;
    size_t np = 0;
    char fn[24], name[16];
    for(uint32_t i = 0; i < man_texn; i++) if(mtx_addr[i]) pvr_mem_free(mtx_addr[i]);
    free(mtx_addr); free(man_pak); mtx_addr = NULL; man_texn = 0; man_parts = 0; man_no = n;
    if(!map) { coming("chars.map", 0, 0); map = chars_map(); nm = chars_n; }
    if(!mot) { coming("man.mot", 0, 0); coming("lite.mot", 0, 0); }
    if(!mot) if(!(mot = whole_file("/cd/man.mot", &nt))) mot = whole_file("/cd/lite.mot", &nt);
    sprintf(name, "d%02d", ct_person(n)); sprintf(fn, "/cd/%s.pak", name);
    uint8_t *pak = man_pak = fig_take(ct_person(n), &np);       /* the menu has it already */
    if(!pak) { coming(fn, 0, 0); pak = man_pak = whole_file(fn, &np); }
    const ct_figure *f = map ? ct_figure_find(map, nm, name) : NULL;
    const ctpk_header_t *h = (const ctpk_header_t *)pak;
    if(!f || !mot || !pak || !ct_motions_open(&mots, mot, nt) || ct_char_open(&man, f, pak, np) <= 0) { printf("CT3DC: no driver\n"); return 0; }
    mtex = (const ctpk_texture_t *)(pak + h->texture_dir_offset);
    if(!(mtx_addr = calloc(h->texture_count, sizeof(*mtx_addr)))) { printf("CT3DC: no memory for the driver\n"); return 0; }
    man_texn = h->texture_count;
    for(uint32_t i = 0; i < h->texture_count; i++) {    /* the file is in memory already */
        uint32_t n = (mtex[i].size + 31) & ~31u;
        if(!(mtx_addr[i] = pvr_mem_malloc(n))) { printf("CT3DC: VRAM full at the driver\n"); return 0; }
        pvr_txr_load(pak + h->texture_data_offset + mtex[i].offset, mtx_addr[i], n);
    }
    return 1;
#undef mot
}

/* the same for vehicles 12..14; its clock is in ride_step */
static void pose_ride(void) {
    static ct_mtx node[CT_NODES];
    float ch[CT_MAX_CH], at[3], gy;
    ct_mtx root;
    uint8_t sel[2];
    int rig;
    man_parts = 0;
    ride_n = ride_parts(&ride, &ride_now, &ride_mots, ride_p);
    if(!have_man) return;
    ride_feet(&ride, &ride_now, at);
    int n = ride_driver(&ride, &ride_now, &ride_mots, drive_ground(at[0], at[1], at[2], &gy) ? &gy : NULL, ch, &rig, root);
    if(!n) return;
    ct_pose(ch, n, rig, (const ct_mtx *)&root, node); ct_hands(ch, n, sel);
    man_parts = ct_char_parts(&man, (const ct_mtx *)node, sel, 0xffff, man_part);
}

/* once a frame: steering motion, its time follows the wheel by 7.5 % per 1/60 s */
/* the driver's gestures while customers get in, tip and get out (docs/DETAIL.md) */
static Pas pas;
static int have_pass;
static DrMan dg;
static const ct_motion *man_find(uint32_t id, const ct_motions **s) {       /* man.mot has what every ride needs, the group's file its own farewells */
    const ct_motion *m = ct_motion_find(*s = &mots, id);
    if(!m && pas.mot[2].count) m = ct_motion_find(*s = &pas.mot[2], id);
    return m;
}
static int man_frames(void *u, uint32_t id) { const ct_motions *s; const ct_motion *m = man_find(id, &s); (void)u; return m ? (int)m->frames : 0; }
static int man_gesture(float *a, int *rig) {                                /* channels, 0 = only steering */
    const ct_motions *s, *s2; const ct_motion *m, *m2; float b[CT_MAX_CH];
    if(!have_pass || !(m = man_find(dg.p_motion, &s))) return 0;
    int n = ct_motion_eval(s, m, dg.p_time, CT_MAX_CH, a), n2;
    *rig = m->rig;
    if(dg.p_next != 0xffffffffu && dg.p_blend > 0 && (m2 = man_find(dg.p_next, &s2)) != NULL && (m2->rig == CT_RIG_FK39) == (*rig == CT_RIG_FK39) && (n2 = ct_motion_eval(s2, m2, dg.p_next_time, CT_MAX_CH, b)) >= 30) {
        ct_motion_blend(a, b, dg.p_blend, n < n2 ? n : n2, *rig);           /* 0x95940: the channels both have, the others become 0 */
        if(n2 > n) { int t = n; n = n2; n2 = t; *rig = m2->rig; }
        for(int i = n2; i < n; i++) a[i] = 0;
    }
    return n < 30 ? 0 : n;
}
static void pose_man(int steps) {
    float ch[CT_MAX_CH], p[3];
    static ct_mtx node[CT_NODES];                       /* the parts point into it until they are drawn */
    ct_mtx seat, car, root;
    uint8_t sel[2];
    int rev = drive_reverse();
    const ct_motion *m = ct_motion_find(&mots, rev ? CT_MOT_REVERSE : CT_MOT_STEER);
    man_parts = 0;
    if(!m) return;
    for(float want = ct_steer_time(drive_steer(), rev); steps > 0; steps--) man_t += (want - man_t) * 0.075f;
    int rig = m->rig, n = man_gesture(ch, &rig);
    if(!n) { rig = m->rig; n = ct_motion_eval(&mots, m, man_t, CT_MAX_CH, ch); }
    drive_pose(p, car); memcpy(car[3], p, sizeof(p));
    ct_driver_seat(man_no, ct_person(man_no), seat); ct_mul(seat, car, root);
    ct_pose(ch, n, rig, (const ct_mtx *)&root, node); ct_hands(ch, n, sel);
    man_parts = ct_char_parts(&man, (const ct_mtx *)node, sel, 0xffff, man_part);
}

static void *wallbuf;
static int load_collision(const char *name) {
    char fn[32];
    size_t nw = 0;
    big_free(wallbuf);
    sprintf(fn, "/cd/%s.wal", name); coming(fn, 0, 0);
    wallbuf = read_whole(fn, &nw, 1);
    if(!wallbuf || !drive_walls(wallbuf, nw)) { printf("CT3DC: no walls\n"); return 0; }      /* drive.c would go on with the freed walls of the last city */
    uint32_t head[DRIVE_HEAD / 4];
    int ok = 0;
    sprintf(fn, "/cd/%s." DRIVE_EXT, name); coming(fn, 0, 0);
    file_t f = fs_open(fn, O_RDONLY);
    if(f == FILEHND_INVALID) return 0;
    size_t len = fs_total(f);
    if(fs_read(f, head, DRIVE_HEAD) == DRIVE_HEAD) {
        size_t need = drive_need(head), cells = drive_cache(head);
        fs_seek(f, 0, SEEK_SET);
        /* the file in the place that is kept for it, the decoded cells beside it: a single piece of 1.8 MB (ac) was not to be had after the two other cities, and the drive did not begin */
        if(need && (colbuf = big(need - cells)) && (!cells || (colcells = memalign(32, cells)))) ok = fs_read(f, colbuf, len) == (ssize_t)len && drive_load_at(colbuf, need - cells, len, colcells, cells);
        if(cells && !colcells) col_drop();
        printf("CT3DC: collision %lu + %lu bytes, %s\n", (unsigned long)(need - cells), (unsigned long)cells, ok ? "ok" : colbuf ? "bad file" : "out of memory");
    }
    fs_close(f);
    return ok;
}

static int cmp_pos(const void *a, const void *b) {
    uint32_t x = dir[*(const uint16_t *)a].offset, y = dir[*(const uint16_t *)b].offset;
    return x < y ? -1 : x > y;
}

static void rail_room(int city); static int rail_city;
static int load_city(const char *name) {
    char fn[32];
    unload_city();
    scenery_free();
    rail_room(rail_city);
    sprintf(fn, "/cd/%s.sky", name); coming(fn, 0, 0);
    if(!scenery_load_file(fn)) printf("CT3DC: no %s\n", fn);
    load_tick();
    sprintf(fn, "/cd/%s.pak", name); coming(fn, 0, AHEAD_HEAD);
    if((fd = fs_open(fn, O_RDONLY)) == FILEHND_INVALID) { printf("CT3DC: cannot open %s\n", fn); return 0; }
    if(!read_at(0, &hd, sizeof(hd)) || hd.magic != CTPK_MAGIC || hd.version != CTPK2_VERSION) { printf("CT3DC: bad header\n"); return 0; }
    dir = memalign(32, hd.chunk_count * sizeof(*dir) + 32);
    tex = memalign(32, hd.texture_count * sizeof(*tex) + 32);
    slot = calloc(hd.chunk_count, sizeof(*slot));
    txaddr = calloc(hd.texture_count, sizeof(*txaddr));
    if(!dir || !tex || !slot || !txaddr) return 0;
    if(!read_at(hd.chunk_dir_offset, dir, hd.chunk_count * sizeof(*dir)) || !read_at(hd.texture_dir_offset, tex, hd.texture_count * sizeof(*tex))) return 0;
    { float *z = cd_zones(), t[CD_ZONES * 4] __attribute__((aligned(32))); if(hd.reserved[0] && read_at(hd.reserved[0], t, sizeof(t))) memcpy(z, t, sizeof(t)); }
    tex_file = fn + 4;
    if(!load_textures(&hd, tex, txaddr)) { tex_file = NULL; return 0; }
    tex_file = NULL;
    int town = !strcmp(name, "lv") ? 1 : !strcmp(name, "sa") ? 2 : 0;
    for(uint32_t i = 0; town && i < hd.texture_count; i++) if(tex[i].source_index == bigscreen_source(town) && tex[i].width == 128 && tex[i].height == 128) {
        sprintf(fn, "/cd/scr_%s.ctm", name); coming(fn, 0, BIGSCREEN_FIRST);
        printf("CT3DC: big screens %d\n", bigscreen_open(fn, town, &tex[i].tcw, txaddr[i], tex[i].size));
        break;
    }
    join_buf = memalign(32, SECTORS(hd.max_chunk_size) > JOIN_BYTES ? SECTORS(hd.max_chunk_size) : JOIN_BYTES);
    by_pos = malloc(hd.chunk_count * 2); pos_of = malloc(hd.chunk_count * 2);
    if(!join_buf || !by_pos || !pos_of) return 0;
    for(uint32_t i = 0; i < hd.chunk_count; i++) by_pos[i] = i;
    qsort(by_pos, hd.chunk_count, 2, cmp_pos);
    for(uint32_t i = 0; i < hd.chunk_count; i++) pos_of[by_pos[i]] = i;
    sprintf(fn, "/cd/%s.cam", name); coming(fn, 0, 0);
    file_t c = fs_open(fn, O_RDONLY);
    if(c != FILEHND_INVALID) {
        npath = fs_total(c) / 12; path = memalign(32, npath * 12 + 32);      /* on 32 bytes: read in one go, not sector by sector */
        if(!path || fs_read(c, path, npath * 12) != npath * 12) npath = 0;
        fs_close(c);
    }
    sprintf(fn, "/cd/%s.zon", name); coming(fn, 0, 0);
    if((c = fs_open(fn, O_RDONLY)) != FILEHND_INVALID) {        /* not there: everything is drawn */
        size_t n = fs_total(c);
        void *z = malloc(n + 32);
        if(z && fs_read(c, z, n) != (ssize_t)n) { free(z); z = NULL; }
        fs_close(c);
        printf("CT3DC: zones %s\n", zones_set(z, n, hd.chunk_count) ? "ok" : "not usable");
    }
    sprintf(fn, "/cd/%s.pvs", name); coming(fn, 0, 0);
    if((c = fs_open(fn, O_RDONLY)) != FILEHND_INVALID) {        /* not there, or no memory for it: everything is drawn */
        size_t n = fs_total(c);
        void *z = big(n + 32);
        if(z && fs_read(c, z, n) != (ssize_t)n) { big_free(z); z = NULL; }
        fs_close(c);
        cd_hide = pvs_set(z, n, hd.chunk_count);
        printf("CT3DC: hidden meshes %s\n", cd_hide ? "ok" : "not usable");
    }
    if(cx_own()) cd_hide = 1;                           /* also without the table: in 2-I the mark tells which of whole card, middle and ring is drawn (cores.c), no other stage of its own has it */
    if(cx_now >= 0) {                                   /* no route file: start point and direction of the stage */
        const CxStage *s = cx_stage(cx_now);
        float a = s->yaw * (6.283185f / 65536.0f);
        free(path); path = malloc(3 * 12); npath = 3;       /* the self-driving code goes back to the start at the last point but one */
        for(int k = 0; k < 3; k++) { path[k][0] = s->start[0] + 10000.0f * k * fsin(a); path[k][1] = s->start[1]; path[k][2] = s->start[2] + 10000.0f * k * fcos(a); }
    }
    PVR_SET(0x11c, hd.pt_alpha_ref);
    li_open(cx_own() ? cx_stage(cx_now)->file : name);
    coming(strcmp(name, "lv") ? "" : "lv.lit", 0, 0);
    { size_t n = 0; void *z = strcmp(name, "lv") ? NULL : whole_file("/cd/lv.lit", &n); li_mall_open(z, n); }
    far_dist = hd.draw_distance; cull_mode = 3; cd_groups(dir, (int)hd.chunk_count);
    printf("CT3DC: %s loaded, %lu chunks, %lu textures, VRAM free %lu, path %d\n", name, (unsigned long)hd.chunk_count,
           (unsigned long)hd.texture_count, (unsigned long)pvr_mem_available(), npath);
    { float w = 1.0f; for(int i = 0; i + 4 < npath; i += 4) { float x = fabsf(path[i + 4][0] - path[i][0]); if(x > w) w = x; } path_jump = 0.99f / w; }
    return npath > 1;
}

/* ---------------------------------------------------------------- streaming */
static float chunk_dist(int i) {
    float dx = fabsf(eye[0] - dir[i].origin[0]) - dir[i].half[0], dz = fabsf(eye[2] - dir[i].origin[2]) - dir[i].half[2];
    if(dx < 0) dx = 0;
    if(dz < 0) dz = 0;
    return fsqrt(dx * dx + dz * dz);
}

/* While a round is loaded the streets around the start are read first, then blocks of up to 0.8 MB (people, trams, customers).  After some rounds the free memory lies in many pieces and none
 * is that large, although there are megabytes: a round began without trams.  Then diag.c asks here for a part of the city, the last one in memory first, so that one large piece comes free;
 * load_things() reads them again at its end */
#ifndef _arch_dreamcast
#define thd_get_current() ((void *)1)                   /* PC */
#define irq_inside_int() 0
#endif
static void *city_spare;                                /* the thread that loads; NULL = nothing is given */
static int city_gave;
static float city_keep = -1.0f;                          /* while driving: only parts farther away than this, which are not drawn */
int city_give(void) {
    int b = -1;
    if(!city_spare || irq_inside_int() || thd_get_current() != city_spare || !slot) return 0;
    for(uint32_t i = 0; i < hd.chunk_count; i++) if(slot[i].state == 2 && (b < 0 || slot[i].data > slot[b].data) && chunk_dist(i) > city_keep) b = i;
    if(b < 0) return 0;
    free(slot[b].data); slot[b].data = NULL; slot[b].state = 0; resident -= dir[b].size; idle_far = -1.0f; city_gave++;
    return 1;
}

static void city_lend(void) { city_gave = 0; city_spare = thd_get_current(); }      /* until city_back() or city_spare = NULL */

/* chunks next to "best" in the file that are wanted too; nothing is thrown out for them */
static void join_reads(int best) {
    join_n = 1; join_list[0] = best;
    join_from = dir[best].offset; join_to = join_from + SECTORS(dir[best].size);
    for(int step = 1; step >= -1; step -= 2)
        for(int k = pos_of[best] + step; k >= 0 && k < (int)hd.chunk_count && join_n < JOIN_MAX; k += step) {
            int c = by_pos[k];
            uint32_t a = dir[c].offset, b = a + SECTORS(dir[c].size);
            if(step > 0 ? a > join_to + JOIN_GAP || b - join_from > JOIN_BYTES : b + JOIN_GAP < join_from || join_to - a > JOIN_BYTES) break;
            if(slot[c].state != 0 || chunk_dist(c) >= far_dist) continue;
            if(resident + dir[c].size > RAM_BUDGET || !(slot[c].data = chunk_room(dir[c].size))) break;
            resident += dir[c].size; slot[c].state = 1; join_list[join_n++] = c;
            if(step > 0) join_to = b; else join_from = a;
        }
}

/* No piece of memory is large enough although much is free (WEST COAST: 0.8 MB in 320 pieces, the largest 68 to 97 KB, for a chunk of 117 KB).
   The farthest ones one after another make a hole only by luck, after 33 to 71 of them: here the fewest bytes that lie side by side and are all farther away */
static int make_hole(size_t need, float near) {
    static uint16_t list[1024];                         /* by address */
    int n = 0, from = -1, to = -1;
    size_t least = ~(size_t)0;
    for(uint32_t i = 0; i < hd.chunk_count && n < 1024; i++) {
        if(slot[i].state != 2 || chunk_dist(i) <= near) continue;
        int k = n++;
        for(; k > 0 && (uintptr_t)slot[list[k - 1]].data > (uintptr_t)slot[i].data; k--) list[k] = list[k - 1];
        list[k] = i;
    }
    for(int a = 0; a < n; a++) {
        uintptr_t start = (uintptr_t)slot[list[a]].data, end = start;
        size_t sum = 0;
        for(int b = a; b < n && (uintptr_t)slot[list[b]].data <= end + 64; b++) {      /* 64: what memalign leaves between two */
            end = (uintptr_t)slot[list[b]].data + dir[list[b]].size; sum += dir[list[b]].size;
            if(end - start < need + 64) continue;
            if(sum < least) { least = sum; from = a; to = b; }
            break;
        }
    }
    for(int k = from; from >= 0 && k <= to; k++) { int v = list[k]; free(slot[v].data); slot[v].data = NULL; slot[v].state = 0; resident -= dir[v].size; }
    return from >= 0;
}
static uint32_t see[32];                                /* chunks a camera sees that are not there: see_from() */
static int see_only;                                    /* 1 = stream() reads nothing else */
#define SEEN(i) (see[(i) >> 5] >> ((i) & 31) & 1)
static int stream(void) {
    static int pending;
    int best = -1, busy = 0;
    float bd = 1e9f, room = 1e9f;
    if(far_dist <= idle_far && fabsf(eye[0] - idle_x) < idle_free && fabsf(eye[2] - idle_z) < idle_free) return 0;
    idle_far = -1.0f;
    if(io_chunk >= 0) return pending;                   /* being read: the next one is looked for when it is there */
    pending = 0;
    for(uint32_t i = 0; i < hd.chunk_count; i++) {
        if(slot[i].state == 0) {
            if(see_only && !SEEN(i)) continue;
            /* most are far away: no square root for them */
            float ax = fabsf(eye[0] - dir[i].origin[0]) - dir[i].half[0] - far_dist, az = fabsf(eye[2] - dir[i].origin[2]) - dir[i].half[2] - far_dist;
            if(az > ax) ax = az;
            if(ax >= 0) { if(ax < room) room = ax; continue; }
            float d = chunk_dist(i);
            if(d >= far_dist) { d = (d - far_dist) * 0.7f; if(d < room) room = d; continue; }
            pending++;
            float vx = dir[i].origin[0] - eye[0], vz = dir[i].origin[2] - eye[2];
            if(vx * fwd[0] + vz * fwd[2] < -dir[i].radius) d += 1500.0f;       /* behind the camera: later */
            if(d < bd) { bd = d; best = i; }
        }
        else if(slot[i].state == 3) { free(slot[i].data); slot[i].data = NULL; slot[i].state = 0; resident -= dir[i].size; failed_reads++; busy = 1; }
        else if(slot[i].state == 1) busy = 1;
    }
    if(best < 0 && !busy && !see_only) { idle_x = eye[0]; idle_z = eye[2]; idle_free = room - 2.0f; idle_far = far_dist; }      /* 2: rounding */
    if(best < 0 || io_chunk >= 0) return pending;
    int holes = 0;
    while(resident + dir[best].size > RAM_BUDGET || !(slot[best].data = chunk_room(dir[best].size))) {
        if(resident + dir[best].size <= RAM_BUDGET && !holes++ && ((bd < far_dist && make_hole(dir[best].size, far_dist)) || make_hole(dir[best].size, bd))) continue;     /* first of what is not drawn */
        int v = -1;
        float vd = bd;
        for(uint32_t i = 0; i < hd.chunk_count; i++)
            if(slot[i].state == 2 && chunk_dist(i) > vd) { vd = chunk_dist(i); v = i; }
        if(v < 0) return pending;
        free(slot[v].data); slot[v].data = NULL; slot[v].state = 0; resident -= dir[v].size;
    }
    resident += dir[best].size;
    slot[best].state = 1;
    join_reads(best);
    io_chunk = best;
    sem_signal(&io_sem);
    return pending;
}

static void fill(float dist, int tries);
static int in_lv;                                       /* the city that is there is GLITTER OASIS */
#define FILL_VIEW_US 150000                             /* a card without a word in RAM reads 0.5 MB in this time */
/* fill the surroundings of the start point before the first frame */
static void preload(void) {
    for(int i = 0; i < 3; i++) { eye[i] = path[0][i]; fwd[i] = path[1][i] - path[0][i]; }
    norm(fwd);
    fill(cx_own() ? far_dist : 2500.0f, 12000);         /* a course of its own is small: all of it, or hills and stands come up in the first half second */
}
static void fill(float dist, int tries) {               /* waits until everything that near to the eye is there */
    float full = far_dist;
    int still = 0;                                      /* tries in which nothing was read and nothing came or went: there is no memory for the rest */
    far_dist = full < dist ? full : dist; io_gentle = 0;
    for(int i = 0; i < tries && still < 100; i++) {
        size_t was = resident;
        if(!stream() && io_chunk < 0) break;
        still = io_chunk >= 0 || resident != was ? 0 : still + 1;
        do_sound(NULL, 0, 0); load_tick();
        /* out of memory it takes 4 ms, and sleeping lasts 10: whoever has something to do goes on, and the next one is asked for as soon as this one is there */
        if(io_chunk < 0) { if(resident == was) thd_sleep(5); }
        else for(uint64_t t = timer_us_gettime64() + 10000; io_chunk >= 0 && timer_us_gettime64() < t; ) thd_pass();
    }
    if(still) printf("CT3DC: no memory for all of the streets\n");
    far_dist = full;
}
static const void *see_ask(int i) { if(slot[i].state != 2 && zone_shows(i, dir[i].origin[1]) && (pvs_shown(i) || zone_kept(i))) see[i >> 5] |= 1u << (i & 31); return NULL; }
static float city_far(void) {                           /* how far one looks from eye[]. In the outer part of LV the original sees further than in town (0x2C100, docs/LOOK.md) */
    if(!in_lv) return hd.draw_distance;
    float dx = eye[0] + 165.0f, dz = eye[2] + 3015.0f, d = fsqrt(dx * dx + dz * dz);
    return d < 5000.0f ? 4000.0f : d < 7000.0f ? d - 1000.0f : 6000.0f;
}
/* what the camera eye[], fwd[], roll sees and is not there, is added to see[]. As the drawing does it, which begins anew after this */
static void see_from(float roll, float deg) {
    const float up[3] = { 0, 1, 0 }, s = fsin(roll), c = fcos(roll), far = city_far();
    float r[3], u[3], a[3], b[3];
    cross(fwd, up, r); norm(r); cross(r, fwd, u);
    for(int i = 0; i < 3; i++) { a[i] = r[i] * c - u[i] * s; b[i] = r[i] * s + u[i] * c; }
    pvs_at(zones_at(eye) < 0 ? NULL : eye); cd_view_angle(deg);
    cd_begin(eye, fwd, a, b, far); cd_collect(dir, (int)hd.chunk_count, see_ask);
}
/* a cut, after fill(): also what is farther away, but only what is in the picture.  The old picture stays meanwhile; mostly ahead_scenes() has asked for it in time and it is in RAM */
static void fill_view(float roll, float deg) {
    uint64_t t = timer_us_gettime64(), us = 0;
    int n = 0, left = 0;
    if(cx_own() || hd.chunk_count > 1024) return;
    memset(see, 0, sizeof(see)); see_from(roll, deg);
    for(uint32_t i = 0; i < hd.chunk_count; i++) n += SEEN(i);
    if(!n) return;
    const float full = far_dist;
    far_dist = city_far(); see_only = 1; idle_far = -1.0f;
    while((left = stream()) || io_chunk >= 0) { if((us = timer_us_gettime64() - t) > FILL_VIEW_US) break; do_sound(NULL, 0, 0); thd_sleep(1); }
    see_only = 0; far_dist = full;
    printf("CT3DC: a cut, %d parts in the picture were not there, %d left after %d ms\n", n, left, (int)(us / 1000));
}
static void city_back(float dist) {                     /* reads again what city_give() gave */
    city_spare = NULL;
    if(city_gave) { uint64_t t = timer_us_gettime64(); fill(dist, 2000); printf("CT3DC: %d parts of the city gave room, read again in %d ms\n", city_gave, (int)((timer_us_gettime64() - t) / 1000)); }
}

/* ---------------------------------------------------------------- drawing */
static uint32_t run_mark;                               /* counts up with every table of running lights: a chunk that has another number gets its marks */
static const void *ready_chunk(int i) {
    if(slot[i].state != 2 || !zone_shows(i, dir[i].origin[1]) || !pvs_chunk(i, slot[i].data, zone_kept(i))) return NULL;
    if(slot[i].marked != run_mark) { cd_swap_chunk(slot[i].data); slot[i].marked = run_mark; }
    return slot[i].data;
}
static void *chunk_data(int i) { return i < (int)hd.chunk_count && slot[i].state == 2 ? slot[i].data : NULL; }
#include "cxlight.h"
static int cxl_on;                                      /* 1-H */

#define WIDE (415.692f / cd_focal)                      /* 1 at the normal angle of view, less through a long lens */
static float cur_scale;                                 /* chunk units -> world of the loaded matrix */
static const ctpk_mesh_t *last_mesh;    /* the mesh of the last header */
static uint32_t last_head[4];           /* same state again: no new header. Cleared by load_matrix(), so other drawing in between does no harm */
/* world = v * scale * rot + pos (row vectors) */
CD_NEAR static void load_matrix(const float rot[3][3], const float *pos, float s) {
    cd_matrix(rot, pos, s); last_head[0] = 0;
    cur_scale = s * fsqrt(dot(rot[0], rot[0]));
}


/* sky, sea and code-placed objects: world -> screen for this frame, t60 = time in 1/60 s */
static matrix_t view_m __attribute__((aligned(32)));
static void begin_scenery(uint32_t t60) {
    matrix_t *mp = &view_m;
#define m (*mp)
    for(int c = 0; c < 4; c++) {
        float r = c < 3 ? rgt[c] : -dot(rgt, eye), u = c < 3 ? upv[c] : -dot(upv, eye), f = c < 3 ? fwd[c] : -dot(fwd, eye);
        m[c][0] = 320.0f * f + FOCAL * r; m[c][1] = 240.0f * f - FOCAL * u; m[c][2] = 0.0f; m[c][3] = f;
    }
    scenery_begin(m, eye, t60, 0);
#undef m
}

static inline uint32_t argb(const ctpk_vertex_t *v) { return CTPK_ARGB((ctpk_vertex_t *)v); }     /* after cd_ready_chunk() */

static float mul_c[4]; static int mul_on;               /* colour of the thing being drawn (Crazy X), r g b a */
static int lit, odd, wet;                                    /* this mesh has a brightness instead of a colour, or many hues: light.h */
CD_NEAR static uint32_t argbx(const ctpk_vertex_t *v) {
    uint32_t c = argb(v);
    if(odd) c = li_mul(c); else if(wet) c = li_wetc(c);
    if(!mul_on || lit) return c;
    return (uint32_t)((float)(c >> 24) * mul_c[3]) << 24 | (uint32_t)((float)(c >> 16 & 255) * mul_c[0]) << 16 | (uint32_t)((float)(c >> 8 & 255) * mul_c[1]) << 8 | (uint32_t)((float)(c & 255) * mul_c[2]);
}

static inline void put(uint32_t flags, float x, float y, float z, float u, float v, uint32_t col) {
    pvr_vertex_t *o = pvr_dr_target(dr);
    o->flags = flags; o->x = x; o->y = y; o->z = z; o->u = u; o->v = v; o->argb = col; o->oargb = 0;
    pvr_dr_commit(o);
    sent++;
}

typedef struct { float X, Y, w, u, v; uint32_t c; } cv_t;

static uint32_t mixc(uint32_t a, uint32_t b, float t) {
    uint32_t r = 0;
    if(lit) { float x, y; memcpy(&x, &a, 4); memcpy(&y, &b, 4); x += (y - x) * t; memcpy(&r, &x, 4); return r; }
    int k = (int)(t * 256.0f);
    for(int s = 0; s < 32; s += 8) { int p = a >> s & 255, q = b >> s & 255; r |= (uint32_t)((p + ((q - p) * k >> 8)) & 255) << s; }
    return r;
}

/* A list is at its limit: how many vertices more?  The chip knows how much it has stored: what is left in the buffer, without the share of the lists that follow, at 34 bytes each, the most that
 * anything takes (long strips), so the buffer can not run over.  Asked again whenever the limit is reached: far below it nothing is asked */
#ifndef vbuf_used
#define vbuf_used() (PVR_GET(PVR_TA_VERTBUF_POS) - PVR_GET(PVR_TA_VERTBUF_START))
#endif
static int list_now;
static int more_room(int cap) {
    static const int later[3] = { 2000 * 28, 600 * 28, 0 }, usual[3] = { 36000, 37400, 38000 };
    const uint32_t used = vbuf_used() + 1024;                                /* what is still on its way */
    const int n = used > VBUF_BYTES + 65536 || (int)used < sent * 12 ? usual[list_now] : sent + (VBUF_BYTES - (int)used - later[list_now]) / 34 - cap_tail;     /* no sensible answer (an emulator): 27.8 bytes. A little over the end is full, not senseless */
    if(n > cap_l[list_now]) { cap_l[list_now] = n; cap_l[3] = n + 400; }
    return cap_l[list_now] > cap ? cap_l[list_now] : cap;
}
static int full(int n) { return sent + n > CAP_HARD && (more_room(0), sent + n > CAP_HARD); }

static void clip_tri(const cv_t *in, float zk) {
    cv_t o[4];
    int n = 0;
    for(int i = 0; i < 3; i++) {
        const cv_t *a = &in[i], *b = &in[(i + 1) % 3];
        if(a->w > NEAR_W) o[n++] = *a;
        if((a->w > NEAR_W) != (b->w > NEAR_W)) {
            float t = (NEAR_W - a->w) / (b->w - a->w);
            o[n].X = a->X + (b->X - a->X) * t; o[n].Y = a->Y + (b->Y - a->Y) * t; o[n].w = NEAR_W;
            o[n].u = a->u + (b->u - a->u) * t; o[n].v = a->v + (b->v - a->v) * t; o[n++].c = mixc(a->c, b->c, t);
        }
    }
    if(n < 3 || full(n)) return;
    static const uint8_t ord[2][4] = { { 0, 1, 2, 0 }, { 0, 1, 3, 2 } };       /* polygon -> strip */
    for(int i = 0; i < n; i++) {
        const cv_t *p = &o[ord[n == 4][i]];
        float iz = 1.0f / p->w;
        put(i == n - 1 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, p->X * iz, p->Y * iz, iz * zk, p->u, p->v, p->c);
    }
}

/* which bit of a power of two: the exponent of the float, the SH-4 has no instruction for it */
static inline uint32_t log2of(uint32_t p) { union { float f; uint32_t u; } k = { (float)(int)p }; return (k.u >> 23) - 127; }
CD_NEAR static void send_header(const ctpk_mesh_t *m) {
    static const uint32_t lists[3] = { 0, 4, 2 };       /* OP, PT, TR */
    uint32_t h1, h3 = 0, *h;
    if(m == last_mesh && last_head[0] && !mul_on) return;
    last_mesh = m;
    int t = m->texture != CTPK_NO_TEXTURE;
    uint32_t tsp = (uint32_t)m->src_blend << 29 | (uint32_t)m->dst_blend << 26 | 2u << 22 | (uint32_t)(m->uv_mode & 15) << 15 | (uint32_t)m->tex_env << 6;
    if(m->list != CTPK_LIST_OP) tsp |= 1u << 20;
    h1 = 6u << 29 | (uint32_t)((m->flags & CTPK_MESH_TWO_SIDED) ? 0 : cull_mode) << 27 | (t ? 1u << 25 : 0) | 1u << 23;
    if(t) {
        int ti = m->texture;
        const ctpk_texture_t *x = &cur_tex[ti];
        tsp |= 1u << 13 | (uint32_t)(x->mip_adjust & 15) << 8 | (log2of(x->width) - 3) << 3 | (log2of(x->height) - 3);
        h3 = x->tcw | ((((uint32_t)cur_tx[ti] - x->reserved0) & 0x7fffff) >> 3);
    }
    lit = m->reserved != 0;
    if(last_head[0] == h1 && last_head[1] == tsp && last_head[2] == h3 && last_head[3] == m->reserved && !(lit && mul_on)) return;
    last_head[0] = lit && mul_on ? 0 : h1; last_head[3] = m->reserved; last_head[1] = tsp; last_head[2] = h3;
    h = (uint32_t *)pvr_dr_target(dr);
    h[0] = 0x808C0000u | lists[m->list] << 24 | (t ? 8 : 0) | 2; h[1] = h1; h[2] = li_tsp(tsp); h[3] = h3;
    if(lit) { h[0] |= 0x20; li_face(h, m->reserved, mul_on ? mul_c : NULL); } else h[4] = h[5] = h[6] = h[7] = 0;
    pvr_dr_commit(h);
    sent++;                                             /* headers use the vertex buffer too */
}

/* the ball around a mesh lies behind the near plane or beside the picture.  A customer behind the camera, standing at the car, cost 1.3 ms */
static int unseen(const ctpk_mesh_t *m) {
    static float focal, mx, my;
    float x = m->center[0], y = m->center[1], z = m->center[2], w = 1.0f, r = m->radius * cur_scale * 1.01f + 0.1f;
    if(focal != cd_focal) { focal = cd_focal; mx = fsqrt(320.0f * 320.0f + focal * focal); my = fsqrt(240.0f * 240.0f + focal * focal); }
    mat_trans_nodiv(x, y, z, w);
    return w + r < NEAR_W || x < -r * mx || x - 640.0f * w > r * mx || y < -r * my || y - 480.0f * w > r * my;
}

static int draw_direct(const ctpk_chunk_t *c, const ctpk_mesh_t *m) {
    float x = m->center[0], y = m->center[1], z = m->center[2], w = 1.0f;
    mat_trans_nodiv(x, y, z, w);
    if(!(w - m->radius * cur_scale > NEAR_W)) return 0;
    const ctpk_vertex_t *vb = (const ctpk_vertex_t *)((const uint8_t *)c + c->vertex_offset) + m->first_vertex;
    const uint16_t *ix = (const uint16_t *)((const uint8_t *)c + c->index_offset) + m->first_index;
    float us = m->u_scale, vs = m->v_scale, zk = 1.0f + m->z_bias * 0.0004f;
    if(!m->index_count) return 1;
    send_header(m); tris += m->triangle_count;
    if(m->list == CTPK_LIST_TR && m->flags & CTPK_MESH_TWO_SIDED && m->index_count >= 100 && cd_indexed_few(vb, ix, m->index_count, us, vs, zk, m->center, m->radius * cur_scale)) return 1;
    cd_indexed(vb, ix, m->index_count, us, vs, zk, 0, 0);
    return 1;
}

static inline cv_t corner(const ctpk_vertex_t *p, float us, float vs) {
    float x = p->x, y = p->y, z = p->z, w = 1.0f;
    mat_trans_nodiv(x, y, z, w);
    return (cv_t){ x, y, w, p->u * us, p->v * vs, argb(p) };
}
/* a strip that reaches behind the near plane: what lies in front stays a strip, only the triangles across the plane are cut.  A strip begins with an even triangle, for the winding */
static __attribute__((noinline)) void cut_strip(const ctpk_vertex_t *vb, const uint16_t *ix, int n, float us, float vs, float zk) {
    cv_t t[4];                                          /* the last three corners and the next one, i at t[i & 3] */
    int open = 0;
    t[0] = corner(&vb[ix[0] & CTPK_INDEX_MASK], us, vs);
    for(int i = 0; i < n; i++) {
        if(i + 1 < n) t[(i + 1) & 3] = corner(&vb[ix[i + 1] & CTPK_INDEX_MASK], us, vs);
        if(i < 2) continue;
        const cv_t *a = &t[(i - 2) & 3], *b = &t[(i - 1) & 3], *c = &t[i & 3];
        if(!open && !(a->w > NEAR_W) && !(b->w > NEAR_W) && !(c->w > NEAR_W)) continue;
        if(a->w > NEAR_W && b->w > NEAR_W && c->w > NEAR_W && (open || !(i & 1))) {
            if(!open) {
                if(full(n)) return;
                put(PVR_CMD_VERTEX, a->X / a->w, a->Y / a->w, zk / a->w, a->u, a->v, a->c); put(PVR_CMD_VERTEX, b->X / b->w, b->Y / b->w, zk / b->w, b->u, b->v, b->c);
            }
            open = i + 1 < n && t[(i + 1) & 3].w > NEAR_W;
            put(open ? PVR_CMD_VERTEX : PVR_CMD_VERTEX_EOL, c->X / c->w, c->Y / c->w, zk / c->w, c->u, c->v, c->c);
            continue;
        }
        cv_t q[3] = { i & 1 ? *b : *a, i & 1 ? *a : *b, *c };
        clip_tri(q, zk);
    }
}
static void begin_list(int l, int show) {
    list_now = l; cap_tail = show ? TAIL_SHOW : TAIL; cap_l[l] = CAP_SURE; cap_l[3] = CAP_SURE + 400;
    if(sent > CAP_SURE - 7000) more_room(0);
    pvr_list_begin(l == CTPK_LIST_OP ? PVR_LIST_OP_POLY : l == CTPK_LIST_PT ? PVR_LIST_PT_POLY : PVR_LIST_TR_POLY);
}

CD_NEAR static void draw_mesh(const ctpk_chunk_t *c, const ctpk_mesh_t *m) {
    if(c->magic != CTPK_READY_MAGIC) cd_ready_chunk((ctpk_chunk_t *)c);
    if(unseen(m)) return;
    odd = li_on && (m->flags & CTPK_MESH_LIT) && !m->reserved;
    wet = li_wet && !odd && !m->reserved && m->src_blend != 2;
    if((!mul_on || m->reserved) && !odd && !wet && draw_direct(c, m)) return;
    const ctpk_vertex_t *vb = (const ctpk_vertex_t *)((const uint8_t *)c + c->vertex_offset) + m->first_vertex;
    const uint16_t *ix = (const uint16_t *)((const uint8_t *)c + c->index_offset) + m->first_index, *end = ix + m->index_count;
    int n = m->vertex_count;
    float us = m->u_scale, vs = m->v_scale, zk = 1.0f + m->z_bias * 0.0004f;
    if(n > MAX_VERTS) { dropped++; return; }
    if(!m->index_count) return;
    if((mul_on && !m->reserved) || odd || wet) {               /* first the colours, then like all the others */
        uint32_t was = argb(vb), now;
        lit = m->reserved != 0; now = argbx(vb);
        for(int i = 0; i < n; i++) {
            const ctpk_argb_t *q = (const ctpk_argb_t *)&vb[i]; ctpk_argb_t *o = (ctpk_argb_t *)&tinted[i];
            if(argb(&vb[i]) != was) { was = argb(&vb[i]); now = argbx(&vb[i]); }
            o[0] = q[0]; o[1] = q[1]; o[2] = q[2]; CTPK_ARGB(&tinted[i]) = now;
        }
        vb = tinted;
    }
    float x = m->center[0], y = m->center[1], z = m->center[2], w = 1.0f;
    mat_trans_nodiv(x, y, z, w);
    if(w - m->radius * cur_scale > NEAR_W) { send_header(m); tris += m->triangle_count; cd_indexed(vb, ix, m->index_count, us, vs, zk, 0, 0); return; }
    const uint16_t *from = ix;                          /* strips wholly in front, still to be sent */
    int head = 0;
    while(ix < end) {
        const uint16_t *s = ix;
        int front = 0, k;
        do { const ctpk_vertex_t *p = &vb[*ix & CTPK_INDEX_MASK]; x = p->x; y = p->y; z = p->z; w = 1.0f; mat_trans_nodiv(x, y, z, w); front += w > NEAR_W; } while(!(*ix++ & CTPK_STRIP_END) && ix < end);
        k = (int)(ix - s);
        if(front == k) continue;
        if((front || s > from) && !head) { head = 1; send_header(m); tris += m->triangle_count; }
        if(s > from && !full((int)(s - from))) cd_indexed(vb, from, (int)(s - from), us, vs, zk, 0, 0);
        from = ix;
        if(front) cut_strip(vb, s, k, us, vs, zk);
    }
    if(end > from) {
        if(!head) { send_header(m); tris += m->triangle_count; }
        if(!full((int)(end - from))) cd_indexed(vb, from, (int)(end - from), us, vs, zk, 0, 0);
    }
}

CD_NEAR static void draw_part(uint32_t id, int l, const float pos[3], const float rot[3][3]) {
    for(int i = 0; i < ncar; i++) if(cdir[i].id == id) {
        const float *g = cdir[i].origin;
        float p[3];
        for(int k = 0; k < 3; k++) p[k] = pos[k] + g[0] * rot[0][k] + g[1] * rot[1][k] + g[2] * rot[2][k];
        cd_draw_chunk(cchunk[i], l, rot, p, cdir[i].scale, CAP_HARD);
    }
}

static void draw_man(int l);
static void draw_car(int l) {
    static const uint32_t wheel[4] = { 0x0001, 0x1001, 0x2001, 0x3001 };
    float p[3], r[3][3];
    cur_tex = ctex; cur_tx = ctx;
    if(ride_n) {
        for(int i = 0; i < ride_n; i++) draw_part((uint32_t)ride_p[i].object << 12 | 1, l, ride_p[i].m[3], (const float (*)[3])ride_p[i].m);
        if(have_man) draw_man(l);
        return;
    }
    for(int i = 0; i < 4; i++) { drive_wheel(i, p, r); draw_part(wheel[i], l, p, (const float (*)[3])r); }
    drive_pose(p, r);
    draw_part(car_body, l, p, (const float (*)[3])r);
    if(have_man) draw_man(l);
}

CD_NEAR static void draw_figure(const ct_part *part, int n, int l) {
    for(int i = 0; i < n; i++) {
        ct_mtx t;
        const ctpk_chunk_t *c = part[i].chunk;
        const ctpk_mesh_t *m = (const ctpk_mesh_t *)(c + 1);
        if(!(l == CTPK_LIST_OP ? c->op_count : l == CTPK_LIST_PT ? c->pt_count : c->tr_count)) continue;
        ct_part_matrix(&part[i], t);
        load_matrix((const float (*)[3])t, t[3], 1.0f);
        for(int j = 0; j < part[i].chunk->mesh_count; j++) if(m[j].list == l) draw_mesh(part[i].chunk, &m[j]);
    }
}
static void draw_man(int l) { cur_tex = mtex; cur_tx = mtx_addr; draw_figure(man_part, man_parts, l); }

/* ---------------------------------------------------------------- HUD */
/* ---------------------------------------------------------------- customers, fares, effects */
static void *gambuf;                    /* xx.gam: customers, destinations, routes */
static int have_game;
static int card_test;                                   /* start.txt "k1": drives 1 minute (k2: 2 ...), then the memory card screen saves, lists and plays by itself */
static Game game;
static GameOut go;
static int night;
static int lamps_off;                                   /* switched off by hand, 0x23850: only where they burn; the original's button is the right stick, here X without a customer (with one X shows the destination again, 0x5B180) */

static void *trfbuf, *tcar, *tcar_mem;  /* xx.trf: lanes; trafcar.pak without its textures: all car models (tcar = NULL: not read), and their memory, which stays */
static size_t trflen;
static int car_layer;                                   /* SMALL APPLE: 0 = streets, 1 and 2 = below (0x223590) */
static int wet_quad;                    /* li_under() */
static uint32_t wet_bg = 1;             /* the colour behind everything as set last: 0 = above the water, 1 = not known */
static int taxi_wet; static float wet_y;                 /* the taxi is under the surface of water; its height */
static ctpk_texture_t *ttex;
static pvr_ptr_t *ttx;
static uint32_t *ttcw;                  /* texture number -> TCW word */
static uint32_t ttexn, tseed = 1;
static uint32_t round_seed(void);
#ifndef ROUND_SEED_CX
#define ROUND_SEED_CX 2
#endif
static const ctpk_dir_t *tdir;
static int ntcar;
static struct { const ctpk_dir_t *d; int lists; TfPart p; float at[3]; } tpart[160];     /* lists: bit 0 opaque, 1 punch-through, 2 translucent: spares two of three looks at the chunk */
static uint16_t tfind[1024];            /* model id -> 1 + place in tdir */
#define TFIND(id) (((id) * 0x9E3779B1u) >> 22)
static int ntpart;
#define LAMP_FAR 700.0f                                 /* a lamp is less than two pixels high there */
static struct { float at[3], r; } tflare[64];           /* head lamps of cars far away at night */
static int ntflare;

static uint32_t tcar_from; static int tcar_parts;       /* where the shapes begin in trafcar.pak, how many of them SMALL APPLE takes */
/* a model that is only translucent and lies flat at the top of its box: a shadow */
static int is_flat(const ctpk_dir_t *d, const ctpk2_chunk_t *c) {
    const ctpk2_vertex_t *v = (const ctpk2_vertex_t *)((const uint8_t *)c + c->vertex_offset);
    if(c->op_count || c->pt_count || !c->tr_count) return 0;
    for(uint32_t i = 0; i < c->vertex_count; i++) if(fabsf((float)v[i].y * d->scale - d->half[1]) > 0.01f) return 0;
    return 1;
}
static uint32_t traffic_needs(int city) { return tcar && ntcar && (city >= 0 && city < 2 ? ntcar > tcar_parts : ntcar == tcar_parts) ? tcar_from : 0; }       /* so much from the beginning: only the textures, if the shapes are still there. 0 = all of it */
static void load_traffic(int city) {
    static const char *fn[3] = { "/cd/ac.trf", "/cd/lv.trf", "/cd/sa.trf" };
    ctpk_header_t h;
    drive_traffic(NULL, 0, 0); free(trfbuf); trfbuf = NULL;
    for(uint32_t i = 0; i < ttexn; i++) if(ttx[i]) pvr_mem_free(ttx[i]);
    ttexn = 0;
    if(nscript || (cx_own() && strcmp(cx_stage(cx_now)->file, "x1f") && !cx_falls())) return;
    file_t keep = fd;
    int ok = 0;
    tex_file = "trafcar.pak"; coming(tex_file, 0, 0);
    if((fd = fs_open("/cd/trafcar.pak", O_RDONLY)) != FILEHND_INVALID) {
        if(read_at(0, &h, sizeof(h)) && h.magic == CTPK_MAGIC && h.version == CTPK2_VERSION && h.chunk_count < 640) {
            uint32_t end = 0, full = 0, use = !cx_own() && city < 2 ? h.chunk_count : h.reserved[0] ? h.reserved[0] : h.chunk_count;      /* the last parts only stand about in WEST COAST and GLITTER OASIS */
            if(tcar && ntcar != (int)use) { tcar = NULL; free((void *)tdir); tdir = NULL; ntcar = 0; }
            free(ttex); free(ttx); free(ttcw);
            ttex = memalign(32, h.texture_count * sizeof(*ttex)); ttx = calloc(h.texture_count, sizeof(*ttx)); ttcw = calloc(h.texture_count, sizeof(*ttcw));
            ok = ttex && ttx && ttcw && read_at(h.texture_dir_offset, ttex, h.texture_count * sizeof(*ttex));
            if(!tcar) {
                ctpk_dir_t *d = memalign(32, h.chunk_count * sizeof(*d));
                ok = ok && d && read_at(h.chunk_dir_offset, d, h.chunk_count * sizeof(*d));
                for(uint32_t i = 0; ok && i < h.chunk_count; i++) { if(d[i].offset + d[i].size > full) full = d[i].offset + d[i].size; if(i + 1 == use) end = full; }
                if(ok && !tcar_mem) tcar_mem = memalign(32, full - h.chunk_data_offset);       /* for all of them, once: after SMALL APPLE there was no piece of 0.8 MB left, and no traffic */
                ok = ok && (tcar = tcar_mem) && read_at(h.chunk_data_offset, tcar, end - h.chunk_data_offset);
                for(uint32_t i = 0; ok && i < use; i++) d[i].offset -= h.chunk_data_offset;
                tdir = d; ntcar = ok ? use : 0; tcar_from = h.chunk_data_offset; tcar_parts = (int)h.reserved[0];
                memset(tfind, 0, sizeof(tfind));
                for(int i = 0; i < ntcar; i++) { d[i].reserved = is_flat(&d[i], (const ctpk2_chunk_t *)((const uint8_t *)tcar + d[i].offset)); uint32_t q = TFIND(d[i].id); while(tfind[q]) q = (q + 1) & 1023; tfind[q] = i + 1; }
            }
            if(!ok) { tcar = NULL; free((void *)tdir); tdir = NULL; ntcar = 0; }      /* nothing half read may stay for the next round */
            ttexn = h.texture_count; tex_mask = cx_falls() ? 7u : cx_own() ? 1u | 4u : 1u << city | (city < 2 ? 8u : 0u);      /* the trucks of 1-F are cars of SMALL APPLE */
            ok = ok && load_textures(&h, ttex, ttx);
            tex_mask = 0;
            for(uint32_t i = 0; ok && i < ttexn; i++) ttcw[i] = cd_tcw(&ttex[i], ttx[i]);
            for(int i = 0; ok && i < ntcar; i++) cd_light_chunk((uint8_t *)tcar + tdir[i].offset);
        }
        fs_close(fd);
    }
    fd = keep; tex_file = NULL;
    if(!ok) {                                           /* nothing half read may stay for the next round */
        for(uint32_t i = 0; ttx && i < ttexn; i++) if(ttx[i]) pvr_mem_free(ttx[i]);
        ttexn = 0; tcar = NULL; free((void *)tdir); tdir = NULL; ntcar = 0;
    }
    if(cx_own()) return;
    coming(fn[city], 0, 0);
    if(ok) trfbuf = whole_file(fn[city], &trflen);
    if(!trfbuf || !drive_traffic(trfbuf, trflen, tseed)) printf("CT3DC: no traffic\n");
    printf("CT3DC: traffic models %d, VRAM free %lu\n", ntcar, (unsigned long)pvr_mem_available());
}

static const ctpk_dir_t *find_part(uint32_t id) {
    if(!tdir) return NULL;
    for(uint32_t j = TFIND(id); tfind[j]; j = (j + 1) & 1023) if(tdir[tfind[j] - 1].id == id) return &tdir[tfind[j] - 1];
    return NULL;
}

/* the camera avoids walls, not cars (as in the original, docs/CAMERA.md): a bus that passes by can go through it. From inside there are only the black backs of its windows and seats: such a car is not drawn, its shadow is */
static int eye_inside(const ctpk_dir_t *d, const float m[4][3]) {
    const float rel[3] = { eye[0] - m[3][0], eye[1] - m[3][1], eye[2] - m[3][2] };
    for(int k = 0; k < 3; k++) if(fabsf(dot(rel, m[k]) - d->origin[k]) > d->half[k] + 1.0f) return 0;
    return 1;
}
/* the car park under the streets of SMALL APPLE holds up to 100 cars at y = -80. Its roof (y = 0) has three openings; a car whose line to the camera goes through the roof elsewhere is hidden */
static int under_street(const TfVec *p) {
    static const float hole[3][4] = { { -3270, -3190, -600, -520 }, { -3790, -3580, -170, -140 }, { -2050, -1940, 150, 250 } };
    if(eye[1] < 1.0f || p->y > -60.0f || p->y < -85.0f || p->x < -3800.0f || p->x > -2050.0f || p->z < -700.0f || p->z > 490.0f) return 0;
    float k = eye[1] / (eye[1] - p->y), x = eye[0] + (p->x - eye[0]) * k, z = eye[2] + (p->z - eye[2]) * k;
    for(int i = 0; i < 3; i++) if(x > hole[i][0] - 110.0f && x < hole[i][1] + 110.0f && z > hole[i][2] - 110.0f && z < hole[i][3] + 110.0f) return 0;
    return 1;
}
/* once a frame: parts of the cars in view, their shadows go to fx */
static int in_view(const float *p, float r);
/* a box (middle p, axes r, half its size) so flat on the screen that it lies between two rows of pixel centres: nothing of it can be seen. The shadows of far cars are 0.05 pixels high, 6 triangles each,
 * and 50 of them in one tile of the translucent list were too many for the chip (0x0200 from about 170 triangles on, docs/PVR_NOTES.md), which counts triangles without pixels too */
static int between_rows(const float *p, const float (*r)[3], const float *half) {
    const float d[3] = { p[0] - eye[0], p[1] - eye[1], p[2] - eye[2] }, w = dot(d, fwd), t = dot(d, upv) / w;
    float up = 0, near = w;
    for(int k = 0; k < 3; k++) { const float a = dot(r[k], fwd); up += half[k] * fabsf(dot(r[k], upv) - t * a); near -= half[k] * fabsf(a); }
    if(near < 100.0f) return 0;
    const float y = 240.0f - FOCAL * t, h = FOCAL * up / near + 0.0625f;        /* 1/16 pixel to be safe */
    return h < 0.5f && (int)(y - h + 4095.5f) == (int)(y + h + 4095.5f);
}
static void collect_cars(uint32_t t60) {
    const Traffic *t = drive_cars();
    ntpart = ntflare = 0;
    if(!t) return;
    for(int k = 0; k < t->count; k++) {
        const TfCar *c = &t->car[t->order[k]];
        TfPart q[TF_PARTS];
        float d[3] = { c->pos.x - eye[0], c->pos.y - eye[1], c->pos.z - eye[2] }, f = dot(d, fwd), s = dot(d, rgt), u = dot(d, upv);
        if(f < -90.0f || fabsf(s) > (f > 0 ? f * 0.78f * WIDE : 0) + 120.0f || fabsf(u) > (f > 0 ? f * 0.6f * WIDE : 0) + 120.0f || (t->city == 2 && under_street(&c->pos))) continue;
        int far = f * WIDE > (cx_own() || (c->flags & (TF_PLACED | TF_DYNAMIC)) == TF_PLACED ? 150.0f : 450.0f), n = tfParts(c, far, q);     /* 1-F has 59 cars at once, a car park up to 47 */
        int body = !(c->flags & TF_TUMBLE);             /* the shadow comes first */
        uint32_t lamp = f * WIDE < LAMP_FAR ? tfLamp(c, t60) : 0;
        if(ntflare + 2 <= (int)(sizeof(tflare) / sizeof(tflare[0]))) {
            float g[2][3], r = tfFlares(c, f, fwd, (const float (*)[3])q[body].m, g);
            if(r > 0) for(int i = 0; i < 2; i++) { memcpy(tflare[ntflare].at, g[i], 12); tflare[ntflare++].r = 2.0f * r; }
        }
        if(lamp && n < TF_PARTS) { q[n] = q[body]; q[n].id = lamp; q[n++].slot = 0; }
        for(int i = 0; i < n && ntpart < (int)(sizeof(tpart) / sizeof(tpart[0])); i++) {
            const ctpk_dir_t *t = find_part(q[i].id), *few;
            if(!t) continue;
            if(f < 90.0f && t->half[1] > 1.0f && q[i].id != lamp && eye_inside(t, (const float (*)[3])q[i].m)) break;       /* the shadow is flat and comes first */
            if(far && t->radius * FOCAL < 8.0f * f && (few = find_part(t->id + (t->radius * FOCAL < 4.0f * f ? 0x200000 : 0x100000)))) t = few;     /* a few pixels wide: coarser copy, corners move by less than a pixel (convert_parts2.py) */
            const ctpk2_chunk_t *h = (const ctpk2_chunk_t *)((const uint8_t *)tcar + t->offset);
            tpart[ntpart].lists = (h->op_count != 0) | (h->pt_count != 0) << 1 | (h->tr_count != 0) << 2;
            const float (*r)[3] = (const float (*)[3])q[i].m, *g = t->origin;
            float *p = tpart[ntpart].at;
            for(int k = 0; k < 3; k++) p[k] = r[3][k] + g[0] * r[0][k] + g[1] * r[1][k] + g[2] * r[2][k];
            if(!in_view(p, t->radius)) continue;        /* most parts of the cars beside the picture */
            if(t->reserved && f > 300.0f) {             /* the shadow: all of it at the top of its box */
                const float half[3] = { t->half[0], 0, t->half[2] }, top[3] = { p[0] + r[1][0] * t->half[1], p[1] + r[1][1] * t->half[1], p[2] + r[1][2] * t->half[1] };
                if(between_rows(top, r, half)) continue;
            }
            tpart[ntpart].d = t; tpart[ntpart++].p = q[i];
        }
    }
}

/* 0x181A2: beyond 150 the head lamps are white discs that face the camera, hardly smaller with the distance; here six corners */
static void draw_flares(void) {
    static const uint32_t hdr[8] __attribute__((aligned(8))) = { 0x808C0002u, 6u << 29 | 1u << 23, 1u << 29 | 2u << 22, 0, 0, 0, 0, 0 };       /* opaque, no texture, both sides, no fog */
    static const float c[6][2] = { { -1, 0 }, { -0.5f, 0.866f }, { -0.5f, -0.866f }, { 0.5f, 0.866f }, { 0.5f, -0.866f }, { 1, 0 } };
    int first = 1;
    for(int i = 0; i < ntflare && sent < CAP_OP - 2000; i++) {
        float d[3] = { tflare[i].at[0] - eye[0], tflare[i].at[1] - eye[1], tflare[i].at[2] - eye[2] }, w = dot(d, fwd) - tflare[i].r, r = tflare[i].r;
        if(w < 100.0f) continue;                        /* the disc lies its radius before the lamp */
        float q = 1.0f / w, x = 320.0f + FOCAL * dot(d, rgt) * q, y = 240.0f - FOCAL * dot(d, upv) * q; r *= FOCAL * q;
        if(x < -r || x > 640.0f + r || y < -r || y > 480.0f + r) continue;
        if(first) { pvr_vertex_t *o = pvr_dr_target(dr); memcpy(o, hdr, 32); pvr_dr_commit(o); sent++; first = 0; }
        for(int k = 0; k < 6; k++) put(k == 5 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, x + r * c[k][0], y + r * c[k][1], q, 0, 0, li_wet ? li_wetc(0xffffffff) : 0xffffffff);
    }
}

static void draw_cars(int l) {
    int most = l == CTPK_LIST_OP ? CAP_OP - 2000 : l == CTPK_LIST_PT ? CAP_PT - 1000 : CAP_TR - 1000;
    for(int i = 0; i < ntpart && sent < most; i++) {
        if(!(tpart[i].lists >> l & 1)) continue;
        const ctpk_dir_t *d = tpart[i].d;
        const ctpk2_chunk_t *c = (const ctpk2_chunk_t *)((const uint8_t *)tcar + d->offset);
        cd_textures(ttcw, tpart[i].p.slot);
        cd_draw_chunk(c, l, (const float (*)[3])tpart[i].p.m, tpart[i].at, d->scale, most + 900);
    }
    cd_textures(NULL, 0);
    if(l == CTPK_LIST_OP && ntflare) draw_flares();
}

static void *pack_room; static size_t pack_room_n; static int pack_use;      /* memory that was taken before the city came; pack_use = 1: this load_pack() is the one it is for */
static void pack_spare(size_t n) { big_free(pack_room); pack_room = n ? chunk_room(n) : NULL; pack_room_n = pack_room ? n : 0; }
static void *pack_mem(size_t n) {
    void *p = NULL;
    if(pack_use) {
        if(pack_room_n >= n) { p = pack_room; pack_room = NULL; } else if(pack_room) printf("CT3DC: %u bytes were set aside, %u are needed\n", (unsigned)pack_room_n, (unsigned)n);
        pack_spare(0);
    }
    if(!p) p = memalign(32, n);
    return p ? p : ra_claim(n);
}
/* a version 1 pack in RAM without its texture data: header, tables, then everything behind the textures, offsets corrected */
typedef struct { uint8_t *mem; const ctpk_header_t *h; const ctpk_dir_t *dir; const ctpk_texture_t *tex; pvr_ptr_t *addr; size_t size; uint32_t moved; } pack_t;
static void drop_pack(pack_t *p) {
    if(p->addr) for(uint32_t i = 0; i < p->h->texture_count; i++) if(p->addr[i]) pvr_mem_free(p->addr[i]);
    free(p->addr); big_free(p->mem); memset(p, 0, sizeof(*p));
}
static int load_pack(pack_t *p, const char *fn) {
    ctpk_header_t h;
    file_t keep = fd;
    int ok = 0;
    drop_pack(p); coming(fn, 0, 0);
    if((fd = fs_open(fn, O_RDONLY)) != FILEHND_INVALID) {
        if(read_at(0, &h, sizeof(h)) && h.magic == CTPK_MAGIC && (h.version == CTPK_VERSION || h.version == CTPK2_VERSION)) {
            uint32_t top = (h.texture_data_offset + 31) & ~31u, rest = h.file_size - h.chunk_data_offset;
            p->size = top + rest; p->moved = h.chunk_data_offset - top;
            if((p->mem = pack_mem((p->size + 31) & ~31u)) && read_at(0, p->mem, h.texture_data_offset) && read_at(h.chunk_data_offset, p->mem + top, rest)) {
                ctpk_header_t *m = (ctpk_header_t *)p->mem;
                ctpk_dir_t *d = (ctpk_dir_t *)(p->mem + h.chunk_dir_offset);
                p->h = m; p->dir = d; p->tex = (ctpk_texture_t *)(p->mem + h.texture_dir_offset);
                for(uint32_t i = 0; i < h.chunk_count; i++) d[i].offset -= p->moved;
                m->chunk_data_offset -= p->moved; m->file_size -= p->moved; m->texture_data_size = 0;
                p->addr = calloc(h.texture_count, sizeof(*p->addr));
                ok = p->addr && load_textures(&h, p->tex, p->addr);
            }
        }
        fs_close(fd);
    }
    fd = keep;
    if(!ok) { printf("CT3DC: no %s\n", fn); if(p->h) drop_pack(p); else { big_free(p->mem); memset(p, 0, sizeof(*p)); } }
    return ok;
}

/* ---- people and street furniture */
#define PEOPLE 32
static pack_t prp, pedpak;                              /* xx.prp: props and distant people; peds.pak: figures w25..w43 */
static ct_motions pedmots;
static ct_char figure[20];
static ct_part ppart[PEOPLE][CT_NODES];
static int nppart[PEOPLE], npeople;
static struct { const ctpk_dir_t *d; int lists; float m[4][3]; } thing[256];      /* lists: as in tpart */
static int nthing, prop_shadow;

static void load_people(int city) {
    static const char *fn[3] = { "/cd/ac.prp", "/cd/lv.prp", "/cd/sa.prp" };
    static const void *map, *mot;
    static size_t nm, nt;
    char name[8];
    nthing = npeople = 0;
    drive_people(NULL, 0, NULL); drop_pack(&prp);
    if(nscript) return;
    if(cx_own()) {                                      /* models of the things in this stage, 2-F: and the table of the pins */
        int r = cx_stage(cx_now)->rule;
        char f[24];
        sprintf(f, "/cd/%s.prp", cx_stage(cx_now)->file);
        if(r == CXR_FARE || r == CXR_LEAP || r == CXR_BELT || !load_pack(&prp, f)) return;
        prop_shadow = -1;
        for(uint32_t i = 0; i < prp.h->chunk_count; i++) if(prp.dir[i].id == 0x500026A) prop_shadow = i;
        if(prp.h->reserved[1]) { if(drive_people(prp.mem + prp.h->reserved[0] - prp.moved, prp.h->reserved[1], wallbuf)) drive_props_far(50000.0f, 15000.0f, 3000.0f); else printf("CT3DC: no pins\n"); }
        return;
    }
    if(!load_pack(&prp, fn[city])) return;
    prop_shadow = -1;
    for(uint32_t i = 0; i < prp.h->chunk_count; i++) if(prp.dir[i].id == 0x500026A) prop_shadow = i;
    if(!drive_people(prp.mem + prp.h->reserved[0] - prp.moved, prp.h->reserved[1], wallbuf)) printf("CT3DC: no people\n");
    if(!map) { map = chars_map(); nm = chars_n; mot = whole_file("/cd/ped.mot", &nt); if(!map || !mot || !ct_motions_open(&pedmots, mot, nt)) printf("CT3DC: no ped.mot\n"); }
    memset(figure, 0, sizeof(figure));
    if(map && load_pack(&pedpak, "/cd/peds.pak")) for(int i = 0; i < 20; i++) {
        sprintf(name, "w%d", 25 + i);
        const ct_figure *f = ct_figure_find(map, nm, name);
        if(!f || ct_char_open(&figure[i], f, pedpak.mem, pedpak.size) <= 0) figure[i].f = NULL;
    }
    struct mallinfo mi = mallinfo();
    printf("CT3DC: people, VRAM free %lu, heap used %lu\n", (unsigned long)pvr_mem_available(), (unsigned long)mi.uordblks);
}

static int in_view(const float *p, float r) {
    float d[3] = { p[0] - eye[0], p[1] - eye[1], p[2] - eye[2] }, f = dot(d, fwd), s = dot(d, rgt), u = dot(d, upv);
    return f > -r && fabsf(s) < (f > 0 ? f * 0.78f * WIDE : 0) + r * 1.3f && fabsf(u) < (f > 0 ? f * 0.6f * WIDE : 0) + r * 1.3f;
}
#include "rail_glue.h"
static CxObjs cxobj;                                    /* the moving things of a stage */
static uint32_t cx_seed;                                /* theirs */
static CxCam batcam;                                    /* 1-B: the ball is watched from beside the home base */
static struct { float c[4]; int on; } thing_c[sizeof(thing) / sizeof(thing[0])];
static PedPair tennis[PAIRS];                           /* 0x24698: the courts on the hill of WEST COAST, in every game there */
static int tennis_on(void);
static void add_thing(int chunk, float m[4][3]);
static void collect_cx(void) {
    const float back[3] = { -fwd[0], -fwd[1], -fwd[2] };
    if(!cx_own() || !prp.mem) return;
    for(int i = 0; i < cxobj.ndraw; i++) {
        CxDraw d = cxobj.draw[i];
        int k = 0, n = nthing;
        while(k < (int)prp.h->chunk_count && prp.dir[k].id != d.model) k++;
        if(d.face) cxo_face(&d, rgt, upv, back);
        add_thing(k, d.m);
        if(nthing == n) continue;
        memcpy(thing_c[n].c, d.rgb, 12); thing_c[n].c[3] = d.alpha * (1.0f / 255.0f);
        thing_c[n].on = d.alpha != 255 || d.rgb[0] != 1.0f || d.rgb[1] != 1.0f || d.rgb[2] != 1.0f;
    }
}
/* the longest axis: things of Crazy X are stretched, the platforms of 2-A 3.6 times in one direction, the shadow of the ball of 1-C 10 times */
static float longest(const float m[4][3]) { float a = dot(m[0], m[0]), b = dot(m[1], m[1]), c = dot(m[2], m[2]); if(b > a) a = b; return fsqrt(c > a ? c : a); }
static void add_thing(int chunk, float m[4][3]) {
    if(chunk < 0 || chunk >= (int)prp.h->chunk_count || nthing >= (int)(sizeof(thing) / sizeof(thing[0]))) return;
    const ctpk_chunk_t *c = (const ctpk_chunk_t *)((const uint8_t *)prp.mem + prp.dir[chunk].offset);
    /* the flames of the rings of 1-H keep the small sphere: the camera is inside of them for one or two pictures, which take 18.5 ms with all of them */
    const int flame = cx_own() && cx_stage(cx_now)->stage == 7 && !c->op_count && !c->pt_count;
    if(!in_view(m[3], (prp.dir[chunk].radius + fsqrt(dot(prp.dir[chunk].origin, prp.dir[chunk].origin))) * (flame ? 1.0f : longest((const float (*)[3])m)))) return;
    thing[nthing].lists = (c->op_count != 0) | (c->pt_count != 0) << 1 | (c->tr_count != 0) << 2;
    thing[nthing].d = &prp.dir[chunk]; thing_c[nthing].on = 0; memcpy(thing[nthing++].m, m, sizeof(thing[0].m));
}
/* the six people on top of the double-decker of SMALL APPLE (0x4CC40, 0x4BFE0) and their bow when the taxi strikes it (0x4BF60) */
enum { BUS_BOW = 74 };
static struct { int32_t serial; uint32_t seen, bow[6]; } bus[4];       /* the buses struck last; seen = 0: free, bow: when it began, 0 = never */
static uint32_t bus_time;
static int bus_who(int32_t serial, int i, float at[3], uint32_t *idle) {        /* the original rolls this when the bus appears, here it follows from the number of the bus */
    static const uint8_t WHO[13] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 14 };      /* 0x192C50 */
    uint32_t s = ((uint32_t)serial * 6u + (uint32_t)i + 1u) * 2654435761u, r[4];
    for(int k = 0; k < 4; k++) { s = s * 214013u + 2531011u; r[k] = s >> 16 & 0x7fff; }
    at[0] = (float)r[0] * (25.0f / 32767.0f) - 12.5f; at[1] = 36.4f; at[2] = (float)r[1] * (120.0f / 32767.0f) - 60.0f;
    r[2] %= 17; *idle = r[2] == 16 ? 0x202A0u : pedMotion[r[2]]; return WHO[r[3] % 13];        /* 0x1C91A8 */
}
static void collect_bus(ct_mtx node[][CT_NODES]) {
    const Traffic *t = drive_cars();
    if(!t || t->city != 2) return;
    for(int k = 0; k < t->count; k++) {
        const TfCar *c = &t->car[t->order[k]];
        TfPart q[TF_PARTS];
        if(c->type != 23 || !in_view(&c->pos.x, 110.0f)) continue;
        const float (*b)[3] = (const float (*)[3])q[tfParts(c, 1, q) > 1].m;       /* the body; a shadow comes before it */
        const float d[3] = { c->pos.x - eye[0], c->pos.y - eye[1], c->pos.z - eye[2] };
        const int near = dot(d, fwd) < 200.0f; int s = 0;                          /* the original: 350 (0x19A17). A figure costs about .15 ms, a board nothing */
        const uint32_t parts = -dot(d, b[1]) < 36.0f ? CT_UPPER_BODY | 1 : 0xffff;     /* seen from below the upper floor: it hides the legs */
        while(s < 4 && !(bus[s].seen && bus[s].serial == c->serial)) s++;
        for(int i = 0; i < 6; i++) {
            float at[3], m[4][3]; uint32_t mot, when = bus_time;
            const int who = bus_who(c->serial, i, at, &mot);
            memcpy(m, b, sizeof(m)); for(int j = 0; j < 3; j++) m[3][j] += at[0] * b[0][j] + at[1] * b[1][j] + at[2] * b[2][j];
            if(!near) {
                const float x = -fwd[0], z = -fwd[2], l = 1.0f / fsqrt(x * x + z * z + 1e-6f); int n = 0;
                m[0][0] = z * l; m[0][1] = 0; m[0][2] = -x * l; m[1][0] = m[1][2] = 0; m[1][1] = 1; m[2][0] = x * l; m[2][1] = 0; m[2][2] = z * l;
                while(n < (int)prp.h->chunk_count && prp.dir[n].id != 0x50000E8u + (uint32_t)who) n++;         /* 0x1A3378 */
                add_thing(n, m); continue;
            }
            if(s < 4 && bus[s].bow[i] && bus_time - bus[s].bow[i] < BUS_BOW) { mot = 0x26888; when = bus_time - bus[s].bow[i]; }
            const ct_motion *mo = ct_motion_find(&pedmots, mot);
            if(npeople >= PEOPLE || !figure[who].f || !mo || !in_view(m[3], 30.0f)) continue;
            float ch[CT_MAX_CH]; uint8_t sel[2];
            int n = ct_motion_eval(&pedmots, mo, (float)when, CT_MAX_CH, ch);
            ct_pose(ch, n, CT_RIG_FK39, (const ct_mtx *)m, node[npeople]); ct_hands(ch, n, sel);
            nppart[npeople] = ct_char_parts(&figure[who], (const ct_mtx *)node[npeople], sel, parts, ppart[npeople]); npeople++;
        }
    }
}
/* what burns in this picture: size 4..6, 333a0 */
static float bonfire[4][4];
static int nbonfire;
static uint8_t far_man[PEOPLE];                         /* too far for the strings of the racket, 4 pixels wide and translucent */
static void collect_people(void) {
    static PedDraw pd[PED_MAX];
    static PropDraw qd[PROP_MAX];
    static ct_mtx node[PEOPLE][CT_NODES];               /* the parts point into it */
    nthing = npeople = nbonfire = 0; memset(far_man, 0, sizeof(far_man));
    if(!prp.mem) return;
    collect_cx();
    static ct_mtx tnode[2 * PAIRS][CT_NODES];           /* the tennis players: their last pose, see below */
    static struct { float t; uint32_t mot; uint8_t sel[2]; } tpose[2 * PAIRS];
    static unsigned tick;
    int n = drive_ped_view(pd, PED_MAX), n0 = n;
    tick++;
    if(tennis_on()) { const PrpVec e = { eye[0], eye[1], eye[2] }; n += pairsVisible(tennis, &e, 1000.0f, pd + n, PED_MAX - n);
        for(int i = n0, j = n0; i < n; i++) if(pd[i].type == 15) { const PedDraw t = pd[i]; pd[i] = pd[j]; pd[j++] = t; } }      /* one kind after the other, see draw_people */
    for(int i = 0; i < n; i++) {
        PedDraw *d = &pd[i];
        if(d->flags & PED_BILLBOARD) { if(d->chunk != PRP_NOCHUNK) add_thing(d->chunk, d->m); continue; }
        const ct_motion *m = ct_motion_find(&pedmots, d->motion);
        if(npeople >= PEOPLE || d->type < 0 || d->type >= 20 || !figure[d->type].f || !m || !in_view(d->m[3], 30.0f)) continue;
        if(i >= n0) {
            /* a player farther than 300 (where the original turns pedestrians into boards) moves in every second picture, half of them in each: 30 pixels high there */
            const int q = d->flags >> 2; float ch[CT_MAX_CH], e[3] = { d->m[3][0] - eye[0], d->m[3][1] - eye[1], d->m[3][2] - eye[2] }; const float far2 = dot(e, e);
            if(far2 < 300.0f * 300.0f || ((unsigned)q + tick) & 1 || tpose[q].mot != d->motion || fabsf(tpose[q].t - d->time) > 2.0f) {
                const int k = ct_motion_eval(&pedmots, m, d->time, CT_MAX_CH, ch);
                ct_pose(ch, k, CT_RIG_FK39, (const ct_mtx *)d->m, tnode[q]); ct_hands(ch, k, tpose[q].sel); tpose[q].mot = d->motion; tpose[q].t = d->time;
            }
            far_man[npeople] = far2 > 400.0f * 400.0f;
            nppart[npeople] = ct_char_parts(&figure[d->type], (const ct_mtx *)tnode[q], tpose[q].sel, 0xffff, ppart[npeople]); npeople++; continue;
        }
        float ch[CT_MAX_CH], sm[4][3];
        uint8_t sel[2];
        int k = ct_motion_eval(&pedmots, m, d->time, CT_MAX_CH, ch);
        ct_pose(ch, k, CT_RIG_FK39, (const ct_mtx *)d->m, node[npeople]); ct_hands(ch, k, sel);
        nppart[npeople] = ct_char_parts(&figure[d->type], (const ct_mtx *)node[npeople], sel, 0xffff, ppart[npeople]);
        npeople++;
        if(d->chunk != PRP_NOCHUNK) { pedShadow(d, ch[0], ch[2], sm); add_thing(d->chunk, sm); }
    }
    collect_bus(node);
    n = drive_prop_view(qd, PROP_MAX, eye);
    for(int i = 0; i < n; i++) if(qd[i].chunk != PRP_NOCHUNK) {
        add_thing(qd[i].chunk, qd[i].m);
        if(qd[i].type == 25 && nbonfire < 4) { memcpy(bonfire[nbonfire], qd[i].m[3], 12); bonfire[nbonfire++][3] = 4.0f + ((int)fabsf(qd[i].m[3][0]) & 7) * .28f; }      /* 7ee48; the original rolls the size */
    }
}

static void draw_chunk1(const uint8_t *base, const ctpk_dir_t *d, const float r[4][3], int l) {     /* version 1 chunk with row vectors x, y, z axis, position */
    const ctpk_chunk_t *c = (const ctpk_chunk_t *)(base + d->offset);
    const ctpk_mesh_t *m = (const ctpk_mesh_t *)(c + 1);
    const float *g = d->origin;
    float p[3];
    if(!(l == CTPK_LIST_OP ? c->op_count : l == CTPK_LIST_PT ? c->pt_count : c->tr_count)) return;
    for(int k = 0; k < 3; k++) p[k] = r[3][k] + g[0] * r[0][k] + g[1] * r[1][k] + g[2] * r[2][k];
    load_matrix(r, p, d->scale); cur_scale = d->scale * longest(r);
    for(int j = 0; j < c->mesh_count; j++) if(m[j].list == l) draw_mesh(c, &m[j]);
}
static void draw_people(int l) {
    if(l == CTPK_LIST_TR) diag_mark(3);
    if(!prp.mem) return;
    cur_tex = prp.tex; cur_tx = prp.addr;
    for(int i = 0; i < nthing && sent < (l == CTPK_LIST_OP ? CAP_OP - 6000 : l == CTPK_LIST_PT ? CAP_PT - 1000 : CAP_TR - 600); i++) {
        if(!(thing[i].lists >> l & 1)) continue;
        mul_on = thing_c[i].on; memcpy(mul_c, thing_c[i].c, sizeof(mul_c));
        draw_chunk1(prp.mem, thing[i].d, (const float (*)[3])thing[i].m, l);
    }
    mul_on = 0;
    if(l == CTPK_LIST_TR) diag_mark(4);
    if(!pedpak.mem) return;
    cur_tex = pedpak.tex; cur_tx = pedpak.addr;
    for(int i = 0, e; i < npeople; i = e) {             /* figures of one kind that follow each other (the tennis players): part by part, all with the same header and the vertices still in the cache */
        for(e = i + 1; e < npeople && nppart[i] && nppart[e] == nppart[i] && ppart[e][0].chunk == ppart[i][0].chunk && ppart[e][nppart[i] - 1].chunk == ppart[i][nppart[i] - 1].chunk; e++) { }
        for(int j = 0; j < nppart[i]; j++) for(int k = i; k < e; k++) {
            ct_mtx t;
            const ctpk_chunk_t *c = ppart[k][j].chunk;
            const ctpk_mesh_t *m = (const ctpk_mesh_t *)(c + 1);
            if(!(l == CTPK_LIST_OP ? c->op_count : l == CTPK_LIST_PT ? c->pt_count : c->tr_count) || (l == CTPK_LIST_TR && far_man[k])) continue;
            const uint32_t head = k > i ? last_head[0] : 0;     /* nothing else was drawn since the figure before */
            ct_part_matrix(&ppart[k][j], t); load_matrix((const float (*)[3])t, t[3], 1.0f); last_head[0] = head;
            for(int q = 0; q < c->mesh_count; q++) if(m[q].list == l) draw_mesh(c, &m[q]);
        }
    }
}

static void load_game(int city) {
    static const char *fn[3] = { "/cd/ac.gam", "/cd/lv.gam", "/cd/sa.gam" };
    size_t n;
    free(gambuf); if(!cx_own()) coming(fn[city], 0, 0);
    gambuf = nscript || cx_own() ? NULL : whole_file(fn[city], &n);     /* scripted runs compare machines: driving only */
    have_game = gambuf != NULL; night = city != 0; lamps_off = 0;
    if(cx_own()) { have_game = 1; night = 0x1803990u >> cx_stage(cx_now)->stage & 1; }     /* head lamps burn in 1-E 1-H 1-I 1-L 2-A 2-B 3-B S-S: 0x1C2350, 0x1C2354 + 48 * stage */
}

/* what is being played */
static CxGame cxg;
static CxOut cx;
static GameData cxgd;                                   /* 3-A 3-B S-S: destinations of the city */
static struct { int city, driver, minutes, quick, another, place, ride, drivin, hard; } play;     /* hard: 1 = no arrows, 2 = no destination mark, 3 = both, chosen with the driver; drivin = CRAZY DRIVIN', starting point 1..5, 0 = another game; place = driver's place in the menu, another = ANOTHER DAY; driver = original number; minutes: 0 = normal rules, 3/5/10 = WORK; quick: short round for tests */
static hud_state_t hs;
static int msg_left;
static void hud_events(void);

/* ---------------------------------------------------------------- customers: figures, getting in and out, voices (docs/PASSENGER.md) */
static RpyPlay *rp;                                     /* NULL = no replay is running */
static void *rp_file;                                   /* NULL = the last drive */
static int rp_game;                                     /* have_game while the replay was made ready */
static int have_replay_game, replay_state;              /* the city's customers are known although no game runs; what the customer of the replay does (Game.cstate) */
static Pas pas;
static Voice vo;
static int have_pass;
static uint8_t *pas_ram;                                /* PAS_RAM, 510 KB: claimed when the program starts and kept. After a city was loaded there may be 3.8 MB free but no piece that large: a round without customers */
static pvr_ptr_t pas_vram;
static char pas_file[20];                               /* one file for the disc thread */
static void *pas_dst;
static uint32_t pas_max, pas_got;
static volatile int pas_ask;                            /* 0 idle, 1 wanted, 2 done */
static int pas_load(void *u, const char *file, void *dst, uint32_t max) {
    (void)u;
    if(pas_ask) return 0;
    snprintf(pas_file, sizeof(pas_file), "%s", file); pas_dst = dst; pas_max = max; pas_ask = 1; sem_signal(&io_sem);
    return 1;
}
static void pas_texture(void *u, uint32_t vram, const void *src, uint32_t n) { (void)u; pvr_txr_load(src, (pvr_ptr_t)(uintptr_t)vram, n); }
static void read_voice(void) { if(have_pass) vo_io(&vo); }      /* disc thread */
/* the colours of a figure that was just read, here and not when it is drawn for the first time (0.4 ms at once).  A file with anything odd in it stays as it is: pasLoaded() decides about it */
static void ready_figure(uint8_t *f, size_t n) {
    const ctpk_header_t *h = (const ctpk_header_t *)f;
    if(n < sizeof(*h) || h->magic != CTPK_MAGIC || h->version != CTPK_VERSION || h->chunk_dir_offset & 3 || h->chunk_dir_offset > n || h->chunk_count > (n - h->chunk_dir_offset) / sizeof(ctpk_dir_t)) return;
    const ctpk_dir_t *d = (const ctpk_dir_t *)(f + h->chunk_dir_offset);
    for(uint32_t i = 0, some = 0; i < h->chunk_count; i++) {
        ctpk_chunk_t *c = (ctpk_chunk_t *)(f + d[i].offset);
        if(d[i].offset & 3 || d[i].offset > n || d[i].size > n - d[i].offset || d[i].size < sizeof(*c)) return;
        const uint32_t z = d[i].size;
        if(c->magic != CTPK_CHUNK_MAGIC || c->mesh_count > (z - sizeof(*c)) / sizeof(ctpk_mesh_t) || c->vertex_offset & 3 || c->vertex_offset > z || c->vertex_count > (z - c->vertex_offset) / sizeof(ctpk_vertex_t)) return;
        const ctpk_mesh_t *m = (const ctpk_mesh_t *)(c + 1);
        for(uint32_t k = 0; k < c->mesh_count; k++) if(m[k].first_vertex > c->vertex_count || m[k].vertex_count > c->vertex_count - m[k].first_vertex) return;
        if((some += c->vertex_count) > 400) { some = c->vertex_count; thd_sleep(8); }      /* not all of it in one picture */
        cd_ready_chunk(c);
    }
}
static void read_pass(void) {                           /* disc thread. A voice first: 12 KB against up to 230 KB of movements for the same moment */
    read_voice();
    if(pas_ask == 1) {
        char fn[32];
        snprintf(fn, sizeof(fn), "/cd/%s", pas_file);
        file_t f = fs_open(fn, O_RDONLY);
        size_t n = f == FILEHND_INVALID ? 0 : fs_total(f);
        if(n > pas_max) n = 0;
        for(size_t at = 0, k; at < n; at += k) {        /* the driver often speaks at the moment the movements are asked for */
            k = n - at < 65536 ? n - at : 65536;
            if(fs_read(f, (char *)pas_dst + at, k) != (ssize_t)k) { n = 0; break; }
            read_voice();
        }
        if(f != FILEHND_INVALID) fs_close(f);
        ready_figure(pas_dst, n);
        pas_got = n; pas_ask = 2;
        read_voice();
    }
}
static void pass_wait(void) {                           /* until the disc thread has finished with the customers */
    if(!have_pass) return;
    while(pas_ask == 1 || vo.job == 1) { sem_signal(&io_sem); thd_sleep(2); }
    pas_ask = 0;
}
static void pass_close(void) {
    pass_wait(); vo_stop(&vo, 31); have_pass = 0;
    if(pas_vram) pvr_mem_free(pas_vram);
    pas_vram = NULL;
}
/* the camera while customers get in and out, 0x8FB90-0x91DC0 (docs/DETAIL.md) */
static PassCam pcam;
static int pcam_on;
static void pcam_now(PcView *v) { memset(v, 0, sizeof(*v)); drive_camera_state(v->eye, v->eye_v, v->eye_goal, v->target, v->target_v, v->target_goal, &v->roll); v->roll_goal = v->roll; }
static void pcam_off(void) { pcInit(&pcam, drive_ray_at, prpGroundCol2, drive_col2()); pcam_on = 0; drive_camera_hold(0); }
static int cx_tour(void) { return cx_now >= 0 && (cx_stage(cx_now)->rule == CXR_TOUR || cx_stage(cx_now)->rule == CXR_FREE); }      /* 3-B, S-S: guests appear and vanish in the car */
static int pass_open(void) {                            /* a new round in a city; 0 = without figures and voices */
    static const PasIo io = { NULL, pas_load, pas_texture };
    static const void *map;
    static size_t nm;
    static uint32_t nv;
    aud_bank *a, *b;
    pass_wait(); if(have_pass) vo_stop(&vo, 31); have_pass = 0;      /* RETRY: vo_init forgets what is still being said */
    if(!map) { map = chars_map(); nm = chars_n; }
    if(!pas_ram) pas_ram = memalign(32, PAS_RAM);
    if(!pas_vram && cx_tour()) pas_vram = pvr_mem_malloc(nv = PAS_VRAM_TOUR(cx_stage(cx_now)->city));        /* S-S: over.pak (84 KB) must still fit */
    if(!pas_vram && (pvr_mem_available() < PAS_VRAM_USUAL + 112 * 1024 || !(pas_vram = pvr_mem_malloc(nv = PAS_VRAM_USUAL)))) pas_vram = pvr_mem_malloc(nv = PAS_VRAM_MIN);
    int e = !map || !pas_ram || !pas_vram ? -1 : pasInit(&pas, &io, pas_ram, (uintptr_t)pas_vram, nv, map, nm, cx_own() ? 2 : cx_now >= 0 ? cx_stage(cx_now)->city : play.city, play.driver, cx_now < 0 ? 0xD431 : 77,        /* the customers of the stages are SMALL APPLE's */
                                                                    prpGroundCol2, drive_ray, drive_col2());
    if(e) { printf("CT3DC: no customers (%d)\n", e); return 0; }
    if(play.ride) for(int i = 0; i < 6; i++) { ct_mtx m; ct_passenger_seat(play.ride, i, m); memcpy(pas.w.seat[i], m[3], 12); }
    pas.w.ride = play.ride;
    sound_voices(vo_driver_file[play.driver], &a, &b); vo_init(&vo, a, b);
    pas_ask = 0; have_pass = 1;
    pcam_off();
    drInit(&dg, man_frames, NULL); dg.voices = 1;
    printf("CT3DC: customers, voices %d %d, VRAM free %lu\n", a != NULL, b != NULL, (unsigned long)pvr_mem_available());
    return 1;
}
static void pass_step(const drive_info_t *d, GameIn *in) {      /* after game_step */
    static unsigned hit;
    PgCar c;
    float r[3][3], p[3];
    memset(&c, 0, sizeof(c));
    drive_pose(p, r);
    for(int i = 0; i < 3; i++) memcpy(c.m[i], r[i], 12);
    memcpy(c.m[3], p, 12); memcpy(c.pos, d->pos, 12);
    for(int i = 0; i < 4; i++) for(int k = 0; k < 3; k++) c.foot[k] += 0.25f * d->contact[i][k];
    c.yaw = d->rot[1]; c.speed = d->speed; c.hit = hit; hit = d->hit;
    c.ride = go.ride; c.slow = game.slow; c.playing = game.clock_mode == 1; c.reverse = dg.state == DR_REVERSE;
    c.driver_talks = vo_driver_busy(&vo); c.pass_talks = vo_pass_busy(&vo);
    if(pas_ask == 2) { pas_ask = 0; pasLoaded(&pas, pas_got); }
    pcam_on = pcStep(&pcam, &c, go.phase == GP_BOARDING || go.phase == GP_ALIGHT);
    if(cx_tour()) {
        c.ride = 30000; in->alight_done = (uint8_t)pasTour(&pas, &c, cx_stage(cx_now)->goal, cxg.value, cxg.drive, go.dest);
        if(pas.tour.puff) fx_cloud(pas.w.seat[pas.tour.puff == 2 ? 3 : 0]);
    } else
    pasStep(&pas, &c, &game, &go, in);
    if(pas.cur && !pcam_on && cx_now < 0) {                   /* 0x911B0, 0x91220: not in Crazy X */
        PcView v;
        pcam_now(&v);
        if(go.rating >= 0 && go.phase == GP_ALIGHT) pcAlight(&pcam, &pas.cur->g, &v);
        else for(int i = 0; i < pas.w.nev; i++) if(pas.w.ev[i].op == PG_EV_BOARD) pcBoard(&pcam, &pas.cur->g, &v);
    }
    drive_camera_hold(pcam.view != 0);
    drStep(&dg, &pas.w, drive_steer(), !drive_reverse(), eye);
    vo_events(&vo, &pas.w);
    for(int i = 0; i < pas.w.nev; i++) if(pas.w.ev[i].op == PG_EV_SOUND) sound_play(pas.w.ev[i].id);
}
/* a course of Crazy X with customers of its own (3-B and S-S have guests of another kind, pasTour) */
static int cx_fares(void) { return cx_now >= 0 && cx_own() && cx_stage(cx_now)->ncust > 0; }
/* what a recording keeps about the customer in aux[2], aux[3]: enough for pasReplay. aux[2] = 0 in older recordings. 3-B and S-S: bit 29, how many have arrived, whether the clock runs, where to; and the seed of the guests: they do the same again */
static void pass_keep(int32_t aux[4]) {
    int alive = 0, near_ = -1;
    float best = 200.0f * 200.0f;
    aux[2] = aux[3] = 0;
    if(cx_tour() && have_pass && pas.tour.on) { aux[2] = 1 << 29 | (cxg.value & 63) | (cxg.drive != 0) << 6 | ((go.dest + 1) & 127) << 7; aux[3] = (int32_t)pas.tour.seed; return; }
    if(!have_game || !have_pass || (cx_now >= 0 && !cx_fares())) return;
    if(cx_now >= 0 && go.rating >= 0) game.last_rating = go.rating;          /* cx_game does not fill it */
    for(int i = 0; i < 4; i++) alive |= (game.alive[i] != 0) << i;
    if(game.cust >= 0) for(int i = 3; i >= 0; i--) aux[3] = aux[3] << 7 | (game.cdest[i] & 127);
    else { for(int i = 0; i < go.near_n; i++) if(go.near_[i].state == 1 && go.near_[i].dist < best) { best = go.near_[i].dist; near_ = go.near_[i].idx; } aux[3] = near_ + 1; }
    aux[2] = 1 << 30 | (game.cust + 1) | (game.cust < 0 ? 0 : (game.cstate & 7) << 10 | (game.party & 7) << 13 | (game.cur & 3) << 16 | ((game.last_rating + 1) & 3) << 18 | alive << 20);
}
static void pass_car(PgCar *c, const drive_info_t *d) {
    static unsigned hit;
    float r[3][3], p[3];
    memset(c, 0, sizeof(*c));
    drive_pose(p, r);
    for(int i = 0; i < 3; i++) memcpy(c->m[i], r[i], 12);
    memcpy(c->m[3], p, 12); memcpy(c->pos, d->pos, 12);
    for(int i = 0; i < 4; i++) for(int k = 0; k < 3; k++) c->foot[k] += 0.25f * d->contact[i][k];
    c->yaw = d->rot[1]; c->speed = d->speed; c->hit = hit; hit = d->hit;
    c->reverse = drive_reverse(); c->driver_talks = vo_driver_busy(&vo); c->pass_talks = vo_pass_busy(&vo);
    if(pas_ask == 2) { pas_ask = 0; pasLoaded(&pas, pas_got); }
}
static int pass_seated;
/* jump: 1 = another place, 2 = the replay runs backwards */
static void pass_replay(const drive_info_t *d, const int32_t aux[4], int jump) {       /* in a replay, after its step */
    PgCar c;
    PasRide r;
    int a = aux[2], n = (a & 1023) - 1, w = aux[3] - 1, v = game.cfg.variant & 1, cust = 0, ndest = 0, quiet;
    if(!have_pass) return;
    if(cx_tour() && !rp_file) {
        replay_state = 0; pass_seated = 0;
        if(!(a >> 29 & 1)) return;                      /* an older recording */
        pass_car(&c, d); c.ride = 30000; c.playing = 1;
        pasTourReplay(&pas, &c, cx_stage(cx_now)->goal, a & 63, a >> 6 & 1, (a >> 7 & 127) - 1, (uint32_t)aux[3], jump);
        if(pas.tour.puff) fx_cloud(pas.w.seat[pas.tour.puff == 2 ? 3 : 0]);
        if(jump) { drInit(&dg, man_frames, NULL); dg.voices = 1; }
        drStep(&dg, &pas.w, drive_steer(), !drive_reverse(), eye);
        if(!jump) { vo_events(&vo, &pas.w); for(int i = 0; i < pas.w.nev; i++) if(pas.w.ev[i].op == PG_EV_SOUND) sound_play(pas.w.ev[i].id); }
        return;
    }
    if(have_replay_game && cx_now >= 0) { cx_game(&cxg, &game); v = 0; cust = cx_stage(cx_now)->ncust; ndest = cx_stage(cx_now)->ndest; }
    else if(have_replay_game) { cust = (int)game.d.h->ncust[v]; ndest = game.d.h->ndest; }
    memset(&r, 0, sizeof(r));
    if(rp_file) {                                       /* bundled: a customer from 45 on sits in the car for the whole scene */
        if(aux[0] >= 45 && aux[0] <= 106) { r.type = r.idx = aux[0]; r.state = 2; r.party = 1; r.alive = 1; memcpy(r.pos, d->pos, 12); }
    } else if(a >> 30 & 1) {
        if(n >= 0 && n < cust) {
            const GCust *q = &game.d.cust[v][n];
            r.type = 45 + q->type; r.idx = n; memcpy(r.pos, q->pos, 12);
            r.state = a >> 10 & 7; r.party = a >> 13 & 7; r.cur = a >> 16 & 3; r.rating = (a >> 18 & 3) - 1; r.alive = a >> 20 & 15;
            for(int i = 0; i < 4; i++) { int t = aux[3] >> (7 * i) & 127; r.dest[i] = t < ndest ? t : 0; }
        } else if(n < 0 && w >= 0 && w < cust) { const GCust *q = &game.d.cust[v][w]; r.wait_type = 45 + q->type; r.wait_idx = w; r.wait_n = q->nd[0]; memcpy(r.wait_pos, q->pos, 12); }
    }
    pass_seated = r.state == 2 || r.state == 4; replay_state = r.state;
    pass_car(&c, d); c.playing = 1;
    /* The customers only run forwards.  Backwards they are put there anew, already seated, which costs hundreds of their steps: only when others are there or they do something else, not in
     * every picture.  In between they sit, breathe and look around as ever */
    { static int was[6]; const int back = jump == 2, now[6] = { r.type, r.type ? r.idx : r.wait_idx, r.state == 1 ? 2 : r.state, r.party, r.alive << 2 | r.cur, r.wait_type };
      if(back && !memcmp(was, now, sizeof(was))) jump = 0;
      memcpy(was, now, sizeof(was));
      pasReplay(&pas, &c, &r, jump);
      if(back) memset(pas.w.pend, 0, sizeof(pas.w.pend));                       /* silent */
      quiet = back; }
    if(jump) { drInit(&dg, man_frames, NULL); dg.voices = 1; }
    drStep(&dg, &pas.w, drive_steer(), !drive_reverse(), eye);              /* the driver's gestures come from the same events */
    if(!rp_file && !jump && !quiet) { vo_events(&vo, &pas.w); for(int i = 0; i < pas.w.nev; i++) if(pas.w.ev[i].op == PG_EV_SOUND) sound_play(pas.w.ev[i].id); }
}
static void pass_frame(int steps) {                     /* once per picture */
    float p[3], r[3][3];
    if(!have_pass) return;
    drive_pose(p, r);
    vo_frame(&vo, steps, p, (const float (*)[3])r, (rp ? pass_seated : go.aboard > 0) || pas.tour.show_guest);
    if(vo_wants(&vo)) sem_signal(&io_sem);
    pasPose(&pas, eye, fwd);
}
static void draw_pass(int l) {
    if(have_pass) for(int i = 0; i < pas.ndraw; i++) { cur_tex = pas.draw[i].model->tex; cur_tx = (pvr_ptr_t *)pas.draw[i].model->addr; draw_figure(pas.draw[i].part, pas.draw[i].n, l); }
}

static void world_sounds(void) {                        /* props are effects, pedestrians are lines (0x01......) from pass.vox */
    for(unsigned q; (q = drive_sound()) != 0; ) if(q >> 24 != 1) sound_play(q); else if(have_pass) vo_street(&vo, q, drive_sound_pos());
}
static int vehicle(void) { return play.ride ? play.ride : play.driver; }     /* play.ride: 0 = the driver's own taxi, 12..14; the driver keeps figure, voice and records */

/* after every physics step */
static drive_info_t car_now;
static unsigned car_hit;
static void bus_step(void) {                            /* 0x4BF60: one roll for all six */
    static const uint8_t CRY[13] = { 0x7F, 0x80, 0x81, 0x7F, 0x7D, 0x7E, 0x7D, 0x87, 0x88, 0x87, 0x88, 0x84, 0x85 };      /* 0x1C9174; 13 and 14 have none */
    static uint32_t dice;
    const Traffic *t = drive_cars(); const int hit = drive_bus_hit(); int b = 0;
    bus_time++;
    if(hit < 0 || !t) return;
    for(int i = 0; i < 4; i++) { if(bus[i].seen && bus[i].serial == hit) { b = i; break; } if(bus[i].seen < bus[b].seen) b = i; }
    if(!bus[b].seen || bus[b].serial != hit) memset(&bus[b], 0, sizeof(bus[b]));
    bus[b].serial = hit; bus[b].seen = bus_time;
    dice = dice * 214013u + 2531011u;
    uint32_t r = dice >> 16 & 0x7fff;
    for(int i = 0; i < 6; i++) {
        float at[3]; uint32_t idle;
        if(!(r++ & 1) || (bus[b].bow[i] && bus_time - bus[b].bow[i] < BUS_BOW)) continue;
        bus[b].bow[i] = bus_time;
        const int who = bus_who(hit, i, at, &idle);
        if(r++ & 3 || who > 12 || !have_pass) continue;
        for(int k = 0; k < t->count; k++) if(t->car[t->order[k]].serial == hit) { memcpy(at, &t->car[t->order[k]].pos, 12); vo_street(&vo, 0x1030000u | CRY[who], at); }
    }
}
static float car_was[3];                                /* one step earlier */
/* settings and memory card: n = 1/60 s steps that went by */
static void progress(int n) {
    int ev = 0;
    while(n-- > 0) ev |= prog_step();
    if(ev & PROG_EV_LOADED) sound_volume(prog_volume(PROG_VOL_MUSIC), prog_volume(PROG_VOL_SE), prog_volume(PROG_VOL_VOICE));
    if(ev & (PROG_EV_LOADED | PROG_EV_SAVED | PROG_EV_FAILED)) printf("CARD event %d state %d slot %d\n", ev, prog_state(), prog_slot());
}

/* 0x2D7A0, bit 0 of 0x2234E0: the car is in a tunnel or under a roof. Below the streets by the ground, in WEST COAST two more places (0x2DF14); 0x2E669: a circle of SMALL APPLE does not count */
static int roof_at(int city, const float p[3], int attr) {
    static const float Q[2][4][2] = { { { -1575.085f, -7012.388f }, { -1281.187f, -7275.456f }, { -482.242f, -6168.805f }, { -1045.615f, -6108.161f } },
        { { -11690, -8170 }, { -10790, -7690 }, { -11650, -5960 }, { -12550, -6460 } } }, top[2] = { -530, -680 };      /* 189478, 189498 */
    if(city == 2 && (p[0] + 2945) * (p[0] + 2945) + (p[2] + 205) * (p[2] + 205) < 1200.f * 1200.f) return 0;
    if(car_layer && (attr < 19 || attr > 21)) return 1;
    if(!city) for(int k = 0; k < 2; k++) if(p[1] < top[k]) {
        int in = 1;
        for(int i = 0; i < 4; i++) { const float *a = Q[k][(i + 3) & 3], *b = Q[k][i]; if((b[1] - p[2]) * (a[0] - p[0]) - (b[0] - p[0]) * (a[1] - p[2]) < 0) in = 0; }    /* 0x2DD50 */
        if(in) return 1;
    }
    return 0;
}
#include "drivin.h"
#include "tape_glue.h"
static int tennis_on(void) { return !cx_own() && (cx_now >= 0 ? cx_stage(cx_now)->city : play.city) == 0; }
static int noise_off, arrow_key;                        /* arrow_key: the button of the arrow went down in this step */
static void step_world(int placed) {
    drive_info_t d;
    fx_car_t f;
    drive_info(&d); memcpy(car_was, car_now.pos, sizeof(car_was));
    bus_step();
    static int ground_attr = -1;                            /* deep water: vibration and the splash of a dive */
    float water_y = 0;
    if(placed) ground_attr = -1;
    for(int i = 0; i < 4; i++) if(d.attr[i] >= 0) ground_attr = d.attr[i];
    car_layer = ground_attr == 18 ? 2 : ground_attr >= 17 && ground_attr <= 21;      /* 0x2DCD0 */
    int water = water_at(cx_now >= 0 && !cx_own() ? cx_stage(cx_now)->city : play.city, cx_own() ? cx_stage(cx_now)->stage : -1, d.pos, d.has_ground ? d.ground_y : 0, ground_attr, &water_y);
    rumble_extra(water, water_y, drive_dust());
    taxi_wet = water; wet_y = water_y;
    if(!rp) rumble_step(&d, drive_touch(), placed);
    int roof = roof_at(cx_own() ? 3 : cx_now >= 0 ? cx_stage(cx_now)->city : play.city, d.pos, ground_attr), under = water && d.pos[1] < water_y - 2;
    sound_place(roof, under);
    car_now = d; car_hit |= d.knock; sound_step(&d, water); rail_step();
    { float at[3], p[3], r[3][3]; unsigned q = drive_clash(at); if(q) { drive_pose(p, r); sound_at(q, at, p, r); } }
    { const float *at; unsigned q = drive_noise(&at); if(q && have_pass && !noise_off && (q < 0x1020005 || !car_layer)) vo_noise(&vo, q, at, sound_level()); }      /* silent in the replays on the disc (0x825E1); 0x77798: no horns below the streets */
    if(play.ride) {
        if(placed) ride_init(&ride, play.ride);
        drive_ride(&ride_now);
        ride_now.customer = rp ? (rp_file ? 2 : replay_state == 4 ? 3 : replay_state == 3 ? 4 : replay_state) : go.phase == GP_BOARDING ? 1 : go.phase == GP_CARRY ? 2 : go.phase == GP_ALIGHT ? 3 : go.phase == GP_FLEE ? 4 : 0;
        ride_now.boarding = rp ? !rp_file && (replay_state == 1 || replay_state == 4) : go.phase == GP_BOARDING || go.phase == GP_ALIGHT;
        ride_now.lamps = night ? !lamps_off : -1;
        ride_step(&ride, &ride_now);
    }
    if(tennis_on()) pairsStep(tennis, (const PrpVec *)(const void *)d.pos, (const PrpVec *)(const void *)d.vel, in_view);
    if(placed && have_pass) pcam_off();
    if(placed) fx_reset();
    memset(&f, 0, sizeof(f)); f.car = vehicle();
    drive_pose(f.pos, f.rot); memcpy(f.vel, d.vel, sizeof(f.vel)); f.speed = d.speed; f.heading = d.heading; f.yaw = d.rot[1]; f.roll = d.rot[2];
    f.dash = d.dash; f.dash_left = d.dash_left; f.hop = d.hop; f.nhit = 0; for(int q; f.nhit < FX_HITS && (q = drive_knock(f.nhit, f.hit[f.nhit])) > 0; ) f.sparks[f.nhit++] = q; f.lamps = night && !lamps_off; f.has_ground = d.has_ground; f.ground_y = d.ground_y; f.water = water; f.water_y = water_y;
    for(int i = 0; i < 4; i++) { memcpy(f.w[i].pos, d.contact[i], sizeof(f.w[i].pos)); f.w[i].attr = d.attr[i]; f.w[i].slip = d.slip[i >> 1]; }
    fx_step(&f);
    { const float (*b)[2][3]; for(int i = 0, n = drive_boards(&b); i < n; i++) fx_dust(b[i][0], b[i][1]); }
    if(!have_game) return;
    GameIn in;
    memset(&in, 0, sizeof(in));
    memcpy(in.pos, d.pos, sizeof(in.pos)); in.speed = d.speed; in.velocity = fsqrt(dot(d.vel, d.vel)); in.yaw = d.rot[1]; in.heading = d.heading; in.roll = d.rot[2]; in.yaw_rate = d.yaw_rate;
    for(int i = 0; i < 4; i++) in.wheels_air += d.attr[i] < 0;
    in.other_layer = car_layer != 0;                        /* 0x223590 */
    in.on_ground = d.grounded; in.air_contact = (d.hit & 0x80fffffe) != 0;
    { float v; int q = drive_passed(&v); in.crash = q < 0; in.near_miss = q > 0 ? v : 0; }
    in.arrow_key = (uint8_t)arrow_key; arrow_key = 0;       /* 0x3D156 */
    static uint8_t done[2];
    int was = go.phase;
    if(have_pass) { in.board_done = done[0]; in.alight_done = done[1]; }
    const int left = game.time;
    if(cx_now >= 0) { if(placed) cx_fell(&cxg);
        CxCar cc;
        memcpy(cc.pos, d.pos, 12); memcpy(cc.vel, d.vel, 12); cc.hit = d.hit;
        for(int i = 0; i < 4; i++) { cc.wheel[i][0] = d.tread[i][0]; cc.wheel[i][1] = d.tread[i][1]; cc.attr[i] = d.attr[i]; }
        for(int q; (q = drive_pin()) >= 0; ) cx_pin(&cxg, q);
        int cs = cx.state; cx_step2(&cxg, &in, &cc, &go, &cx);
        stage_sound_step(&cxg, &cx, &go);
        if(cx.dens) drive_traffic_ease(cx.dens);
        if(cx.slow) drive_slow();
        drive_floor(cx.floor, cx.on, (const float (*)[2])cx.push); drive_fall_clock(cx.clock);
        if(cx.state != cs) printf("STAGE state %d -> %d why %d time %d\n", cs, cx.state, cx.why, cx.elapsed);
        if(have_pass) { if(cx_tour()) { game.cust = -1; game.slow = 0; game.clock_mode = cxg.clock_mode; } else cx_game(&cxg, &game); pass_step(&d, &in); done[0] = in.board_done; done[1] = in.alight_done; } }
    else { game_step(&game, &in, &go); if(have_pass) { pass_step(&d, &in); done[0] = in.board_done; done[1] = in.alight_done; } }
    drive_riders(go.phase == GP_CARRY, go.aboard);
    if(play.minutes || cx_now >= 0) hs.ranking = 0; else if(go.money_state >= 9) hs.ranking = prog_top100(play.city, play.another, go.total);      /* 0x559b7: worked out while the fare is paid */
    if(play.drivin) drivin_step(was, left);
    hud_events(); tape_rec_step(&in, &d);
    if(cx_now < 0 && go.phase == GP_CARRY && go.ride % 60 == 1 && go.ride > 60 && go.ride <= game.slow && go.time >= 600) sound_play(0x30016);       /* 0x98290: the customer's seconds */
    drive_hold(go.phase == GP_COUNTDOWN && cx_now < 0 ? 2 : !go.can_drive);        /* 0x23035: the engine can be revved before GO, in Crazy X not (0x69F2E) */
    if(was == GP_COUNTDOWN && go.phase != GP_COUNTDOWN) sound_go();     /* 0x57509 */
    if(go.phase == GP_RESULT && was != GP_RESULT) sound_music(-1);      /* 0x57734 */
    if(have_pass && cx_now < 0 && go.hint == 1 && game.hint_show == 75) drEmpty(&dg);        /* PICK UP A CUSTOMER, 105 steps after the line: he looks around (0x576a4) */
    for(int i = 0; i < go.nsound; i++) if(go.sound[i] >> 24 != 3 && !(have_pass && go.sound[i] - 0x1010064u < 4 && vo_game(&vo, go.sound[i])) && !sound_say(go.sound[i]) && (!have_pass || !vo_game(&vo, go.sound[i]))) sound_play(go.sound[i]);       /* 0x64..67: pass.vox keeps them in RAM, say.vox has them for stages without customers */
    world_sounds();
    if(go.phase != was) printf("GAME phase %d -> %d time %d cust %d dest %d total %d served %d\n", was, go.phase, go.time / 60, go.cust, go.dest, go.total, go.served);
}

/* 0x587D0: nearer than 1200 to the destination a second arrow flies there from the camera, in 40 steps, and turns above it pointing down until it is reached */
static struct { int on, roll; float t, scale, at[3]; } goal_arrow;
static void goal_step(void) {
    if(go.arrow_mode == GA_NONE || go.phase == GP_BOARDING) { if(go.phase != GP_ALIGHT) goal_arrow.scale = 0; return; }
    if(!(goal_arrow.scale > 0) || memcmp(goal_arrow.at, go.dest_pos, 12)) { memset(&goal_arrow, 0, sizeof(goal_arrow)); goal_arrow.scale = 100; memcpy(goal_arrow.at, go.dest_pos, 12); }
    if((goal_arrow.scale += 25) > 600) goal_arrow.scale = 600;
    if(!goal_arrow.on && (go.inside || go.dest_dist < 1200)) goal_arrow.on = 1;
    if(goal_arrow.on && goal_arrow.t < 1) goal_arrow.t += .025f; else if(goal_arrow.on) goal_arrow.roll += 0x200;
}
static void goal_draw(void) {
    float p[3], d[3], t = goal_arrow.t, u = 1 - t, l;
    int n;
    const float (*m)[4][3] = ui_arrow_model(&n);
    if(!goal_arrow.on || go.arrow_mode == GA_NONE) return;
    for(int i = 0; i < 3; i++) p[i] = u * u * u * (eye[i] + 20 * upv[i] + 70 * fwd[i]) + 3 * u * u * t * (eye[i] + 100 * upv[i] + 870 * fwd[i]) + (3 * u * t * t + t * t * t) * (goal_arrow.at[i] + (i == 1 ? 100 : 0));
    if(t >= 1) { l = go.dest_dist * .1f + 200; p[1] += (1 - fcos((float)((goal_arrow.roll & 0x3fff) * 4) * (6.2831853f / 65536.0f))) * l * .1f; }
    for(int i = 0; i < 3; i++) d[i] = goal_arrow.at[i] - p[i];
    l = fsqrt(dot(d, d));
    if(l < 1) return;
    for(int i = 0; i < 3; i++) d[i] /= l;
    fx_arrow(m, n, p, d, (float)(goal_arrow.roll & 0xffff) * (6.2831853f / 65536.0f), goal_arrow.scale, go.arrow_rgb);
}

/* events of one rules step for the screen */
static void hud_events(void) {
    static int phase, dest, leave;
    hs.hard = play.hard; hs.time = go.time; hs.clock_mode = play.minutes != 0; hs.clock_run = (cx_now >= 0 ? cxg.clock_mode : game.clock_mode) == 1; hs.total = go.total; hs.fare = go.fare;
    hs.money = go.money_state; hs.money_count = go.money_count; hs.money_t = go.money_timer; hs.fare_on = go.money_state == 2 || go.money_state == 3 || go.money_state >= 6;
    hs.tip = go.tip_now; hs.combo = go.tip_combo; hs.tip_kind = go.tip_now > 0 ? go.tip_kind : -1; hs.tip_level = go.tip_level; hs.tip_count = cx_now >= 0 ? 0 : go.aboard; hs.rating = cx_now >= 0 /* 0x59F54: no time is added and no word shown in Crazy X */ || (go.rating == HUD_RATE_BAD && go.time <= 0) || (go.rating >= 0 && game.left > 0) ? HUD_RATE_NONE : go.rating;      /* 0x5A14D; of a group only the last one is rated on the screen (0x59FC7, 0x57B61) */
    if(play.drivin) { hs.total = -1; hs.fare_on = 0; }                  /* 0x1CB4C4: no boards with money while it is recorded */
    hs.cust_on = go.phase == GP_CARRY; hs.cust_time = go.ride; hs.cust_fast = game.fast; hs.cust_slow = game.slow;
    hs.arrow_on = go.arrow_mode == GA_ARROW; hs.arrow_scale = go.arrow_scale; memcpy(hs.arrow_rgb, go.arrow_rgb, sizeof(hs.arrow_rgb));
    hs.city = play.city; hs.ndest = go.phase == GP_CARRY && go.dest >= 0; hs.dest[0] = go.dest; hs.dist[0] = go.dest_dist; hs.party = 1; hs.board = 0;
    leave = go.phase == GP_ALIGHT ? leave + 1 : 0;
    if(cx_now < 0) {                                        /* 0x5b180: everybody who is still aboard, the present destination first */
        hs.ndest = 0; hs.party = game.party; hs.board = go.phase == GP_BOARDING;
        if(go.phase >= GP_BOARDING && go.phase <= GP_ALIGHT) for(int j = 0; j < game.party; j++) {
            int k = (game.cur + j) % game.party;
            const GDest *t = game.d.dest + game.cdest[k];
            if(!game.alive[k]) continue;
            hs.dest[hs.ndest] = t->id; hs.dist[hs.ndest++] = fsqrt((t->c[0] - car_now.pos[0]) * (t->c[0] - car_now.pos[0]) + (t->c[2] - car_now.pos[2]) * (t->c[2] - car_now.pos[2]));
        }
    }
    if(cx_rule(CXR_TOUR)) { hs.city = cx_stage(cx_now)->city; hs.ndest = go.dest >= 0 && cx.state == CX_RUN && cx.hold != 2; }      /* 3-B 0x66450 has the photo; S-S 0x66860 has none, only the name of a place that was reached */
    if(cx_rule(CXR_FREE)) hs.city = cx_stage(cx_now)->city;
    if(go.phase == GP_CARRY || (cx_now >= 0 && hs.ndest)) dest = go.dest;
    if((hs.chosen = cx_tour() ? cx.hold == 2 : leave > 0 && leave <= 60)) hs.reached = cx_rule(CXR_FREE) ? go.dest : dest;      /* 0x5A039, 0x5A298, 0x666FD, 0x66B59 */
    hs.gear = drive_gear() != 0; /* 0x52AB7: at once, also while the car still rolls the other way */ hs.speed = -1; hs.warn = go.arrow_mode == GA_STOP ? HUD_WARN_BRAKE : go.arrow_mode == GA_OTHER_LAYER ? HUD_WARN_EXIT : go.hint;      /* 0x59a01, 0x59624 */ hs.cls = go.rank;
    goal_step();
    if(phase == GP_COUNTDOWN && go.phase != GP_COUNTDOWN) msg_left = 60;
    hs.msg = go.phase == GP_OVER || go.phase == GP_RESULT ? HUD_MSG_TIMEUP : msg_left > 0 ? HUD_MSG_GO : HUD_MSG_NONE;      /* 0x576F0: the result follows TIME UP, the word for the class (0x54CC0) belongs to replays and Crazy X */
    if(go.phase == GP_COUNTDOWN && go.countdown > 0) hs.msg = cx_now >= 0 ? (go.countdown <= 80 ? HUD_MSG_READY : HUD_MSG_NONE) : go.countdown <= 14 ? HUD_MSG_WE : go.countdown <= 40 ? HUD_MSG_HERE : HUD_MSG_NONE;      /* 0x52B00 */
    if(msg_left > 0) msg_left--;
    phase = go.phase;
    if(cx_now >= 0) { hs.total = -1; hs.money = hs.fare_on = 0; hs.warn = go.hint; if(!cx_tour()) hs.ndest = hs.chosen = 0; if(go.phase == GP_OVER && (cx.why != 1 || end_loaded(END_STAGE))) hs.msg = HUD_MSG_NONE; }
    hud_step(&hs);
}

/* once a frame, outside the lists: camera dependent values, picture of the destination */
static uint8_t land_buf[UI_LAND_SIZE] __attribute__((aligned(32)));
static volatile int land_ask = -1, land_got = -1;       /* destination number: to be read by the disc thread / lying in land_buf */
static int land_has[4] = { -1, -1, -1, -1 }, over_asked;        /* what the four places of ui.c hold.  over_asked: one try a round */
static float head_car[3];                               /* the car when pas.head was posed, in the last picture */
static void hud_cust(int steps) {                       /* steps since then: the head is carried along up to one step ago, where it is at 60 pictures a second */
    float d[3], f, go_on[3];
    for(int i = 0; i < 3; i++) go_on[i] = steps > 1 ? car_was[i] - head_car[i] : 0;
    for(int i = 0; i < 3; i++) d[i] = car_now.pos[i] + (i == 1 ? 12.0f : 0.0f) - eye[i];
    f = dot(d, fwd); if(f < 1.0f) f = 1.0f;
    hs.cust_x = 320.0f + FOCAL * dot(d, rgt) / f; hs.cust_y = 240.0f - FOCAL * dot(d, upv) / f;
    if(cx_now >= 0) hs.cust_on = 0;                             /* 0x9835B: not in Crazy X */
    if((hs.cust_near = have_pass && pas.have_head) != 0) for(int k = 0; k < 2; k++) {        /* the remaining time floats beside the customer's head */
        for(int i = 0; i < 3; i++) d[i] = (k ? pas.head : pas.hip)[i] + go_on[i] - eye[i];
        f = dot(d, fwd); if(f < 1.0f) f = 1.0f;
        *(k ? &hs.cust_x : &hs.cust_hx) = 320.0f + FOCAL * dot(d, rgt) / f; *(k ? &hs.cust_y : &hs.cust_hy) = 240.0f - FOCAL * dot(d, upv) / f;
    }
}
/* between two steps of one picture: the number at the customer's head moves by steps and needs the camera of each */
static void step_view(int steps) {
    const float up[3] = { 0, 1, 0 };
    float at[3], roll;
    if(!hs.cust_on || cx_now >= 0) return;
    drive_camera(eye, at, &roll);
    if(have_pass && pcam_on) { memcpy(eye, pcam.v.eye, sizeof(eye)); memcpy(at, pcam.v.target, sizeof(at)); roll = pcam.v.roll * (6.2831853f / 65536.0f); }
    for(int i = 0; i < 3; i++) fwd[i] = at[i] - eye[i];
    norm(fwd); cross(fwd, up, rgt); norm(rgt); cross(rgt, fwd, upv);
    for(int i = 0; i < 3; i++) { float s = fsin(roll), c = fcos(roll), x = rgt[i], y = upv[i]; rgt[i] = x * c - y * s; upv[i] = x * s + y * c; }
    hud_cust(steps);
}
static void hud_view(int steps) {
    float h = atan2f(fwd[0], fwd[2]) * (65536.0f / 6.2831853f);
    hs.arrow_yaw = (go.arrow_yaw - (int)h) & 0xffff;
    static const float day[2][2][3] = { { { .75f, .75f, .75f }, { .9f, .9f, .9f } }, { { .7f, .7f, .8f }, { .3f, .3f, .36f } } }, sun[3] = { .5f, .70711f, .5f };        /* 0x5C510: the light on the coins, by the city */
    memcpy(hs.sun_amb, day[play.city != 0][0], sizeof(hs.sun_amb)); memcpy(hs.sun_dif, day[play.city != 0][1], sizeof(hs.sun_dif)); hs.sun[0] = dot(sun, rgt); hs.sun[1] = dot(sun, upv); hs.sun[2] = -dot(sun, fwd);
    hud_cust(steps); memcpy(head_car, car_now.pos, sizeof(head_car));
    static int idle;
    idle = pas_ask || io_chunk >= 0 || go.phase == GP_ALIGHT ? 0 : idle + 1;     /* the other photos of a group never go before the people and the city */
    for(int i = 0; i < hs.ndest && land_ask < 0 && (!i || idle > 20); i++) {
        int at = 0;
        while(at < 4 && land_has[at] != hs.dest[i]) at++;
        if(at < 4) continue;
        if(land_got != hs.dest[i]) { land_ask = hs.dest[i]; sem_signal(&io_sem); break; }
        for(at = 0; at < 3; at++) { int used = 0; for(int j = 0; j < hs.ndest; j++) used |= land_has[at] == hs.dest[j]; if(!used) break; }       /* a place that is not needed now */
        hud_landmark(at, land_got, land_buf); land_has[at] = land_got;
    }
    if(go.phase != GP_OVER && go.time > 0 && go.time < 900 && go.time % 60 == 0 && !ui_loaded(UI_SET_OVER)) ra_want("over.pak", 0, 0, RA_MENU);     /* nothing to do if the menu has left it in RAM; else the last second would wait for the disc */
    if(go.phase == GP_OVER && (cx_now < 0 || cx.why == 1) && !ui_loaded(UI_SET_OVER) && !over_asked++) { static int said; city_lend(); city_keep = far_dist + 300.0f; if(!ui_load_file(UI_SET_OVER, "/cd/over.pak") && !said++) printf("CT3DC: no room for over.pak, VRAM free %lu\n", (unsigned long)pvr_mem_available()); city_spare = NULL; city_keep = -1.0f; }
}
static void read_land(void) {                           /* disc thread */
    static const char *fn[3] = { "/cd/land_ac.bin", "/cd/land_lv.bin", "/cd/land_sa.bin" };
    static int bad;
    int n = land_ask, ok = 0;
    if(n < 0) return;
    file_t f = fs_open(fn[cx_tour() ? cx_stage(cx_now)->city : play.city], O_RDONLY);
    if(f != FILEHND_INVALID) {
        fs_seek(f, n * UI_LAND_SIZE, SEEK_SET);
        ok = fs_read(f, land_buf, UI_LAND_SIZE) == UI_LAND_SIZE;
        fs_close(f);
    }
    if(!ok) memset(land_buf, 0, sizeof(land_buf));
    bad = ok ? 0 : bad + !disc_lost();
    land_got = ok || bad > 3 ? n : -1; land_ask = -1;       /* the disc was away or a read error: asked for again; a file that is never readable stays black */
}

/* waiting customers, destination; heights of a ring are looked up once per customer */
static void mark_fires(void) {
    rail_fires();
    for(int i = 0; i < spray.n; i++) fx_bubble(spray.b[i].p, 1.0f, sprayAlpha(&spray, i));       /* the screws of the ship, seen from under water */
    static const float at[8][3] = { { 25, 105, -1925 }, { -1600, 105, -2825 }, { -500, 105, -4575 }, { -2250, 105, -5500 }, { -500, 105, -6425 }, { -500, 355, -9200 }, { 1100, 355, -6650 }, { -650, 355, -5675 } };
    for(int i = 0; i < nbonfire; i++) fx_fire(bonfire[i], bonfire[i][3]);
    if(cx_now >= 0 && !strcmp(cx_stage(cx_now)->file, "x1i")) for(int i = 0; i < 8; i++) if(cxg.slot[i] < 6) {       /* 1-I, 0x1cc608, 62820: over the destination of customer i until he is there */
        float x = at[i][0] - eye[0], z = at[i][2] - eye[2], q = x * x + z * z;
        if(q < 4e6f || (q < 6.4e7f && x * fwd[0] + z * fwd[2] > .85f * fsqrt(q * (fwd[0] * fwd[0] + fwd[2] * fwd[2])))) fx_fire(at[i], 20.0f);
    }
}

static void mark_game(uint32_t t60) {
    static float h[G_MAXNEAR][12];
    static struct { int who; float x, z; } had[G_MAXNEAR];              /* the place too: another stage or city has its own customer of this number */
    static struct { int who; uint32_t last; GMark m; } coin[G_MAXNEAR];     /* 97ca0 */
    if(!have_game) return;
    for(int i = 0; i < go.near_n; i++) {
        const GNear *n = &go.near_[i];
        const int s = n->idx % G_MAXNEAR; uint32_t step = t60 - coin[s].last;
        if(coin[s].who != n->idx + 1 || step > 120) { coin[s].who = n->idx + 1; step = 0; game_mark(&coin[s].m, 1); }
        coin[s].last = t60;
        for(; step; step--) game_mark(&coin[s].m, 0);
        const float at[3] = { n->pos[0], n->pos[1] + coin[s].m.y, n->pos[2] };
        fx_coin(at, n->people, game_mark_rgb(n->people, n->mood), coin[s].m.turn, game.cust >= 0 ? .5f : 1.0f);
    }
    for(int i = 0; i < go.near_n; i++) {
        const GNear *n = &go.near_[i];
        int s = n->idx % G_MAXNEAR;
        if(!n->ring) continue;
        if(had[s].who != n->idx + 1 || had[s].x != n->pos[0] || had[s].z != n->pos[2]) {
            had[s].who = n->idx + 1; had[s].x = n->pos[0]; had[s].z = n->pos[2];
            for(int k = 0; k < 12; k++) { float a = k * 0.5235988f, y; h[s][k] = drive_ground(n->pos[0] + n->radius * fcos(a), n->pos[1] + 20.0f, n->pos[2] + n->radius * fsin(a), &y) && fabsf(y - n->pos[1]) <= 30.0f ? y : n->pos[1]; }
        }
        fx_ring(n->pos, n->radius, n->color, h[s]);
    }
    goal_draw();
    if(play.hard & 2) return;                               /* 0x58250 */
    if(cx_now < 0) {
        if(go.phase == GP_CARRY) for(int k = 0; k < game.party; k++) if(game.alive[k]) {       /* 59730..5988f: the outline of every place of the group nearer than 2000; the distance of the present one counts 3/4, except for 5 s after a change */
            const GDest *t = game.d.dest + game.cdest[k];
            float x = t->c[0] - car_now.pos[0], z = t->c[2] - car_now.pos[2];
            if(x * x + z * z < (k == game.cur && game.hold < 0 ? 7.1111e6f : 4e6f)) fx_dest(game.d.vert + t->vfirst, t->nv, t60);
        }
    }
    else if(go.dest_poly && ((go.phase >= GP_BOARDING && go.phase <= GP_ALIGHT) || (cx_now >= 0 && cx.state == CX_RUN && cx_stage(cx_now)->rule >= CXR_CHECK))) fx_dest(go.dest_poly, go.dest_verts, t60);
}

/* self-running demo of the rules: 1 = steer towards *tx, *tz at most at *lim km/h, 0 = no opinion */
static int demo_game(const float *p, float *tx, float *tz, float *lim) {
    if(!have_game) return 0;
    if(go.phase == GP_CRUISE) for(int i = 0; i < go.near_n; i++) if(go.near_[i].ring && go.near_[i].dist < 260.0f && fabsf(go.near_[i].pos[1] - p[1]) < 40.0f) {
        *tx = go.near_[i].pos[0] - p[0]; *tz = go.near_[i].pos[2] - p[2]; *lim = go.near_[i].dist < go.near_[i].radius * 0.8f ? 0.0f : 35.0f;
        return 1;
    }
    if(go.phase == GP_CARRY || (cx_now >= 0 && cx_stage(cx_now)->rule >= CXR_CHECK && go.arrow_mode == GA_ARROW)) {
        float a = go.arrow_yaw * (6.283185f / 65536.0f);
        *tx = 300.0f * fsin(a); *tz = 300.0f * fcos(a); *lim = go.inside ? 0.0f : go.dest_dist < 400.0f ? 45.0f : 90.0f;
        return 1;
    }
    return 0;
}

static int start_no(void) { return city_start(play.drivin, play.another); }
#define FRESH 8                                        /* so many pictures after a cut or loading steps_now() goes by the picture before */
static int fresh;
static void start_car(int seg, float *cam) {
    fresh = FRESH; man_t = 20.0f;                          /* 0x8D1D0, 0x8D8F0: the driver holds the wheel straight, whatever he did in the round before */
    float a[3] = { path[seg + 1][0] - path[seg][0], 0, path[seg + 1][2] - path[seg][2] };
    norm(a);
    drive_start(vehicle(), path[seg], a);
    if(seg == 0 && cx_now >= 0) { int k = cx_stage(cx_now)->stage; if(k == 24) drive_tilt(0, -1536); else if(k == 23) drive_tilt(9, 25); }      /* the other stages begin level */
    else if(seg == 0 && cx_now < 0 && start_no()) { const drivin_t *s = drivin_start(play.city, start_no()); drive_tilt(s->tilt[0], s->tilt[1]); }
    fx_reset();
    cam[0] = a[0]; cam[1] = a[2];
}

static const CxWorld cx_world = { NULL, drive_ground_n, drive_sweep };

/* 0x85843, 0x85A23, 0x85A9B: while a menu is open the gears are forgotten, whatever buttons they are on, and count again with a new press. Gas, brake and wheel go on at once */
static uint32_t gears_anew(ProgPad *p, uint32_t let_go) {
    let_go &= (uint32_t)(p->gear_d != 0) | (uint32_t)(p->gear_r != 0) << 1;
    if(let_go & 1) p->gear_d = 0;
    if(let_go & 2) p->gear_r = 0;
    return let_go;
}

/* car at a route point and a new round of the rules */
/* 0x240F5, 0x24866: every round and every RETRY begins with the same random numbers (0x50110(0x3039), 0x71BF0(0x3039), customers 0x965C0(0xD431)), so the same cars at the start.
 * Crazy X the same each time too, but with the numbers the recorded drives of tools/clear were made with */
static uint32_t round_seed(void) { return cx_now < 0 ? 0x3039 : ROUND_SEED_CX; }
static ProgResult city_result; static int city_counted, city_total;      /* the record of this round is made: city_record() */
static void start_game(int seg, float *cam) {
    city_counted = 0;
    diag_break();
    tseed = round_seed() - 1;
    lamps_off = 0;                                      /* 0x22FA0 */
    pairsInit(tennis);                                  /* 0x24204, 0x248EA */
    if(trfbuf && drive_traffic(trfbuf, trflen, ++tseed) && cx_now >= 0) drive_half();
    if(trfbuf) rail_start(cx_now < 0 ? play.city : cx_stage(cx_now)->city, tseed);
    start_car(seg, cam); if(have_game) drive_hold(2);   /* 0x23035: the first step of a round comes before the rules (0x24670), the car is held already */
    GameCfg cfg;
    int lv[4];
    prog_game_cfg(&cfg, play.another, play.driver); cfg.work = play.minutes != 0; cfg.no_arrow = play.hard & 1; prog_traffic(cx_now < 0 && !play.drivin, lv); drive_traffic_level(lv);
    if(cx_now < 0) drive_placed(play.city);      /* the cars that stand about: 0x87440 calls 0x86690 in every mode. In SMALL APPLE's thickest traffic up to 15.3 ms of processor time by the model with sound and interrupts, 15.1 to 15.8 without them (docs/TRAFFIC.md) */
    if((cx_now < 0 || cx_tour() || (cx_own() && cx_stage(cx_now)->ncust > 0)) && have_game && pass_open()) cfg.ext_anim = 1;
    memset(&cx, 0, sizeof(cx));
    if(cx_now >= 0) {
        game.cust = -1;                                 /* not the customer of the last city round: without pass_open() nobody else clears it, and the signs would be half as large */
        if(ttexn && !(cx_own() ? cx_falls() ? drive_fall(++tseed) : drive_rush(++tseed) : drive_placed(cx_stage(cx_now)->city))) printf("CT3DC: no cars\n");
        cx_init(&cxg, cx_now, &cfg);
        if(!cx_own() && (!gambuf || game_data(&cxgd, gambuf))) printf("CT3DC: bad game data\n");
        cx_bind(&cxg, &cxobj, &cx_world, &cxgd, cx_seed = ++tseed);
        if((cxl_on = !strcmp(cx_stage(cx_now)->file, "x1h"))) cxl_start(tseed);
        if(play.quick) cxg.time = 12 * 60;
    }
    else if(have_game && game_init(&game, gambuf, &cfg, path[seg])) { have_game = 0; printf("CT3DC: bad game data\n"); }
    else if(have_game) game_regions(&game, drive_region, drive_region_seen);
    memset(&go, 0, sizeof(go));
    if(play.minutes) game.time = play.minutes * 3600;
    if(play.quick) game.time = 12 * 60;
    hud_reset(); msg_left = 0; memset(&hs, 0, sizeof(hs)); hs.gear = 1; hs.speed = -1; hs.tip_kind = -1; hs.rating = HUD_RATE_NONE; land_got = -1; for(int i = 0; i < 4; i++) land_has[i] = -1;
    pvr_wait_ready(); ui_free(UI_SET_OVER); over_asked = 0;
    pads_drop();
}

/* the songs of a drive from the first one, ready for the end of the countdown (0x241C4, 0x57509). Also when the round begins again */
static void drive_song(int c) {
    sound_city(c, cx_own() ? SOUND_SHUFFLE : prog_opt()->bgm[c]);       /* 3-A 3-B S-S: the setting of their city; own courses: 0x6AFA0 reads past its table */
    if(!have_game) sound_go();
}

static pvr_ptr_t note_tex;
static uint16_t note_buf[512 * 32] __attribute__((aligned(32)));

static int note_empty = 1;                              /* no line: nothing is drawn, or its black ground would lie over the end of CRAZY DRIVIN' */
static char note_now[44];                               /* 512 pixels hold 42 letters */
static void note_make(const char *s) {
    memset(note_buf, 0, sizeof(note_buf));
    if(!diag_note(s, note_buf, 512) && !ja_note(s, note_buf, 512)) bfont_draw_str_ex(note_buf, 512, 0xffff, 0x0000, 16, true, s);
}
static void note_text(const char *s) {
    if(!note_tex) return;
    if(s != note_now) snprintf(note_now, sizeof(note_now), "%s", s);
    note_empty = !*s;
    if(note_save == 2 && prog_saving()) return;         /* the warning stays until the card is done, note_card() then brings this line */
    note_save = 0;
    if(note_empty) return;
    note_make(s); pvr_txr_load(note_buf, note_tex, sizeof(note_buf));
}
/* once a picture, before the scene: where menu.pak is not loaded (driving, loading, notices) this is the line that says the card is being written. Made in one picture, sent in the next: about 0.5 ms each */
static void __attribute__((noinline)) note_card(void) {
    if(!note_tex) return;
    if(!prog_saving()) { if(note_save) note_text(note_now); return; }
    if(!note_save) { note_make("SAVING. DO NOT REMOVE THE CARD OR TURN OFF"); note_save = 1; }
    else if(note_save == 1) { pvr_txr_load(note_buf, note_tex, sizeof(note_buf)); note_save = 2; }
}

static void note_draw(void) {
    if(!note_tex || (note_empty && note_save != 2)) return;
    pvr_poly_cxt_t cx;
    pvr_poly_hdr_t h, *o = (pvr_poly_hdr_t *)pvr_dr_target(dr);
    pvr_poly_cxt_txr(&cx, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, 512, 32, note_tex, PVR_FILTER_NONE);
    pvr_poly_compile(&h, &cx);
    memcpy(o, &h, 32);
    pvr_dr_commit(o);
    put(PVR_CMD_VERTEX, 32, 440, 1000, 0, 0, 0xffffffff);
    put(PVR_CMD_VERTEX, 544, 440, 1000, 1, 0, 0xffffffff);
    put(PVR_CMD_VERTEX, 32, 464, 1000, 0, 0.75f, 0xffffffff);
    put(PVR_CMD_VERTEX_EOL, 544, 464, 1000, 1, 0.75f, 0xffffffff);
}

/* PVR trouble: error interrupts (ISP memory, strip halt, vertex buffer full, OPB full, input error, input overflow) and render timeouts */
static volatile uint32_t pvr_err;
volatile uint32_t pvr_kind[6];          /* all, and each kind. Without the false alarms that diag_pvr_err() (diag.c) knows */
static uint32_t pvr_late;
#ifndef CT3_HOST
static void pvr_err_count(uint32_t code, void *data) { (void)data; code -= ASIC_EVT_PVR_ISP_OUTOFMEM; if(code < 6 && diag_pvr_err((int)code)) { pvr_err++; pvr_kind[code]++; } }
static void watch_pvr(void) { for(int c = ASIC_EVT_PVR_ISP_OUTOFMEM; c <= ASIC_EVT_PVR_TA_INPUT_OVERFLOW; c++) { asic_evt_set_handler(c, pvr_err_count, NULL); asic_evt_enable(c, ASIC_IRQ_DEFAULT); } }
#else
static void watch_pvr(void) { }
#endif
static uint32_t waited_us;                              /* the last wait_pvr() */
#ifndef _arch_dreamcast
#define pvr_check_ready() 0                             /* PC */
#endif
static void wait_pvr(void) { if(diag_test) diag_test_disc(1); uint64_t t = timer_us_gettime64(); while(bigscreen_late() && pvr_check_ready() < 0) { bigscreen_upload(); if(bigscreen_late()) thd_pass(); } for(int i = 0; i < 50 && pvr_wait_ready() < 0; i++) pvr_late++; diag_waited(waited_us = (uint32_t)(timer_us_gettime64() - t)); if(diag_test) diag_test_disc(2); }    /* never start a scene on top of an unfinished one */
#ifndef _arch_dreamcast
#define pvr_wait_render_done() ((void)0)                /* PC */
#endif
/* wait_pvr() returns when the last picture BEGINS to be drawn from its textures: before textures are freed and others loaded, wait for its end too */
static void idle_pvr(void) { wait_pvr(); pvr_wait_render_done(); }

/* to the console's menu. An open file does no harm, a memory card that is being written does: prog_stop() waits for it */
static void leave_game(void) __attribute__((noreturn));
static void leave_game(void) {
    crash_watchdog(30); crash_stage("exit"); printf("CT3DC: leaving\n");
    rcCancel();                                         /* a replay that is being saved: nothing was changed yet, or its last two blocks are finished */
    rumble_stop(); prog_stop(); idle_pvr();
#ifdef _arch_dreamcast
    extern void arch_shutdown(void);
    g1_ata_mutex_lock();                                /* a read that is on its way ends first, no other begins */
    arch_shutdown(); arch_menu();
#else
    exit(0);
#endif
}

/* ---------------------------------------------------------------- menus */
/* X while the game pauses: the view along the route and the free view of the first days of the port, to look at the city. Not in the finished version */
#ifdef CT3_FINAL
#define LOOK 0
#define LOOK_HINT ""
#define LOOK_MORE ""
#else
#define LOOK 1
#define LOOK_HINT "X: VIEW CHECK"
#define LOOK_MORE " X:VIEW"
#endif
static uint32_t pad_old;
static int auto_menu, auto_round;                       /* start.txt "m": the menus press their own buttons */
static int want_pause;                                  /* 1 = the controller was pulled out, 2 = the disc */
static void disc_check(void);
static int quit_all;                                    /* A+B+X+Y+START: to the title, from the title to the console's menu */
static uint32_t pad_press(cont_state_t *st) {
    disc_check();
    cont_state_t in = { 0 };
    MAPLE_FOREACH_BEGIN(MAPLE_FUNC_CONTROLLER, cont_state_t, c)
        in.buttons |= c->buttons;                       /* all pads together: an idle second one must not switch the first off */
        if(c->ltrig > in.ltrig) in.ltrig = c->ltrig;
        if(c->rtrig > in.rtrig) in.rtrig = c->rtrig;
        if(abs(c->joyx) > abs(in.joyx)) in.joyx = c->joyx;
        if(abs(c->joyy) > abs(in.joyy)) in.joyy = c->joyy;
    MAPLE_FOREACH_END()
    uint32_t tap = pads_taps();                         /* pressed since the last picture and perhaps up again: a short press between two long pictures counts too. After the states were read */
#ifndef CT3_FINAL
    if(diag_bench_on()) tap = 0; else if(in.ltrig > 128 && in.rtrig > 128) tap &= ~(CONT_DPAD_UP | CONT_DPAD_DOWN | CONT_DPAD_LEFT | CONT_DPAD_RIGHT);      /* diag.c */
#endif
    diag_pad(&in);
    uint32_t b = in.buttons | (in.joyy <= -95 ? CONT_DPAD_UP : 0) | (in.joyy >= 95 ? CONT_DPAD_DOWN : 0) | (in.joyx <= -95 ? CONT_DPAD_LEFT : 0) | (in.joyx >= 95 ? CONT_DPAD_RIGHT : 0), p = (b & ~pad_old) | tap;      /* 0xAED9D, 0x3FD02: 21000 after the dead zone = 95 of 127 */
    pad_old = b | tap;
    { static int down; const uint32_t all = CONT_A | CONT_B | CONT_X | CONT_Y | CONT_START; int c = (in.buttons & all) == all; if(c && !down) quit_all = 1; down = c; }
    if(quit_all) { p = 0; memset(&in, 0, sizeof(in)); }
    if(pads_lost()) want_pause = 1;
    if(st) *st = in;
    return p;
}

static void drop_city(void) {                           /* everything that belongs to a city, to make room for menu pictures */
    crash_watchdog(60); crash_stage("leave city");
    idle_pvr(); pvr_set_bg_color(0, 0, 0);
    while(land_ask >= 0) thd_pass();
    pass_close(); unload_city(); pack_spare(0); scenery_free(); drive_traffic(NULL, 0, 0); drive_people(NULL, 0, NULL); drop_pack(&prp); drop_pack(&pedpak); rail_drop(); nthing = npeople = 0;
    big_free(wallbuf); wallbuf = NULL; free(gambuf); gambuf = NULL; have_game = 0;
    for(uint32_t i = 0; i < ttexn; i++) if(ttx[i]) pvr_mem_free(ttx[i]);
    ttexn = 0; free(trfbuf); trfbuf = NULL;
    for(int i = 0; i < UI_SETS; i++) ui_free(i);
    for(int i = 0; i < END_SETS; i++) end_free(i);
}

static void note_frame(const char *s) {                 /* one frame with a line of text */
    note_text(s);
    wait_pvr(); pvr_scene_begin(); pvr_dr_init(&dr);
    pvr_list_begin(PVR_LIST_TR_POLY); note_draw(); pvr_list_finish();
    pvr_dr_finish(); pvr_scene_finish();
}

static void note_saving(void) {                         /* before pictures are loaded that need a second: the words must stand there from the first moment of the writing */
    if(!prog_saving()) return;
    wait_pvr(); while(note_save != 2 && note_tex) note_card();
    pvr_scene_begin(); pvr_dr_init(&dr);
    pvr_list_begin(PVR_LIST_TR_POLY); note_draw(); pvr_list_finish();
    pvr_dr_finish(); pvr_scene_finish();
}

/* disc.c: called again and again while the disc is away, also in the middle of loading: nothing here may touch files or the sounds of a car */
static void disc_show(const char *s) {
    static const char *now;
    crash_watchdog(s ? 10 : 60);                        /* loading goes on */
    if(s != now) { note_save = 0; note_text(s ? s : "LOADING"); }
    now = s;
    aud_update();                                       /* the music fades into silence instead of repeating */
    wait_pvr(); pvr_scene_begin(); pvr_dr_init(&dr);
    pvr_list_begin(PVR_LIST_TR_POLY); note_draw(); pvr_list_finish();
    pvr_dr_finish(); pvr_scene_finish();
}
static void disc_check(void) {                          /* between two frames */
    if(!disc_lost()) return;
    rumble_stop(); do_sound(NULL, 0, 0);
    disc_wait(); want_pause = 2;
}

static void ui_frame(const menu_t *m, const result_t *r) {
    static const int list[3] = { PVR_LIST_OP_POLY, PVR_LIST_PT_POLY, PVR_LIST_TR_POLY };
    crash_watchdog(10);
    do_sound(NULL, 0, 0);
    wait_pvr(); const int words = !ui_loaded(UI_SET_MENU); if(words) note_card();
    pvr_scene_begin(); pvr_dr_init(&dr);
    for(int l = 0; l < 3; l++) { pvr_list_begin(list[l]); if(!l) diag_draw(&dr); ui_begin(&dr, UI_OP + l); if(m) menu_draw(m); if(r) result_draw(r); if(l == 2 && !words) opt_notice_draw(); ui_end(); if(l == 2 && words && note_save == 2) note_draw(); pvr_list_finish(); }
    pvr_dr_finish(); pvr_scene_finish();
}

/* ---------------------------------------------------------------- reading ahead (docs/LOAD.md): the files of the next round come while the menus are shown */
static int ahead_place = -1, ahead_car = -1, ahead_start, ahead_step, ahead_left;      /* place 0..2 = city, 3.. = stage; step 1: textures and chunks of the pak still to be asked for */
static int ahead_tape = -3, spot_ok; static float spot[3];      /* the replay the list points at (as replay_open), -3 = none; where it begins */
static int ahead_from;                                  /* starting point, city_start() */
static int ahead_song = -1, ahead_was;                  /* city whose song of the driver's choice is wanted; what the player pointed at */
static void ahead_always(void) {                        /* 3.2 MB that stay in main RAM: menus and results never read the disc again */
    ra_drop(RA_SCENE | RA_OLD); ahead_song = -1; ahead_was = -2;             /* what the scenes of a replay left */
    static const char *const fn[] = { "title.pak", "menu.pak", "ja_menu.pak", "map.pak", "tape.pak", "load.ctm", "dest.pak", "bgm00.str", "select.pak", "hud.pak", "ja_hud.pak", "over.pak", "result.pak", "result.snd" };
    for(unsigned i = 0; i < sizeof(fn) / sizeof(fn[0]); i++) ra_want(fn[i], 0, 0, (i < 7 ? RA_KEEP : RA_MENU) | (0x3850u >> i & 1 ? RA_LATE : 0) | (i == 8 ? RA_EASY : 0));      /* LATE: tape, dest, over, result: nobody sees them before the first round */
}
static const char *ahead_file(void) { static const char *const city[3] = { "ac", "lv", "sa" }; return ahead_place < 3 ? city[ahead_place] : cx_stage(ahead_place - 3)->file; }
static void ahead_part(const char *f) { char fn[40]; snprintf(fn, sizeof(fn), f, ahead_file()); ra_want(fn, 0, 0, RA_CITY); }
static void ahead_rest(void) {                          /* what comes behind the pak */
    const CxStage *s = ahead_place < 3 ? NULL : cx_stage(ahead_place - 3);
    int town = !s || s->city >= 0;
    char fn[40];
    snprintf(fn, sizeof(fn), "scr_%s.ctm", ahead_file()); if(town) ra_want(fn, 0, BIGSCREEN_FIRST, RA_CITY);
    ahead_part("%s.lit"); ahead_part("%s.gam");
    if(town || s->stage == 3 || s->stage == 5) ra_want("trafcar.pak", 0, traffic_needs(!s ? ahead_place : s->city), RA_COMMON);
    ahead_part("%s.trf"); ahead_part("%s.prp");
    if(town) { if(!pedmots.count) ra_want("ped.mot", 0, 0, RA_COMMON); ra_want("peds.pak", 0, 0, RA_COMMON); ra_want("pw.mot", 0, 0, RA_COMMON); }
    ahead_part(town ? "%s.ral" : "%s.run");              /* a stage: its running lights, five have some */
    if(town) ra_want("pass.vox", 0, 84 * 1024, RA_COMMON);        /* its table */
    if(s) ra_want("stage.pak", 0, 0, RA_CITY);
}
static void ahead_poll(void) {                          /* once a frame: of the city file only the textures and the chunks around the start */
    char pak[32], fn[40];
    ctpk_header_t h;
    float at[3];
    const char *name;
    if(!ahead_step) return;
    name = ahead_file(); snprintf(pak, sizeof(pak), "%s.pak", name); snprintf(fn, sizeof(fn), "%s.cam", name);
    int route = ahead_place < 3;
    if(!ra_ready(pak, 0, AHEAD_HEAD) || (route && !ra_ready(fn, 0, 12))) return;
    ahead_step = 0;
    if(rp) { RpyCar c; rpySeek(rp, rp->first, &c); memcpy(at, c.pos, sizeof(at)); }
    else if(spot_ok > 0) memcpy(at, spot, sizeof(at));
    else if(!route) memcpy(at, cx_stage(ahead_place - 3)->start, sizeof(at));
    else if(ahead_from) memcpy(at, drivin_start(ahead_place, ahead_from)->at, sizeof(at));
    else { char f[48]; snprintf(f, sizeof(f), "/cd/%s", fn); if(small_file(f, at, 12) != 12) return; }
    snprintf(fn, sizeof(fn), "/cd/%s", pak);
    file_t f = fs_open(fn, O_RDONLY);
    if(f == FILEHND_INVALID) return;
    ctpk_dir_t *d = NULL;
    if(fs_read(f, &h, sizeof(h)) == sizeof(h) && h.magic == CTPK_MAGIC && h.chunk_dir_offset + h.chunk_count * sizeof(*d) <= AHEAD_HEAD && (d = memalign(32, h.chunk_count * sizeof(*d) + 32))
       && fs_seek(f, h.chunk_dir_offset, SEEK_SET) == (off_t)h.chunk_dir_offset && fs_read(f, d, h.chunk_count * sizeof(*d)) == (ssize_t)(h.chunk_count * sizeof(*d))) {
        const CxStage *s = ahead_place < 3 ? NULL : cx_stage(ahead_place - 3);
        ra_want(pak, 0, s && s->city < 0 ? 0 : h.texture_data_offset + h.texture_data_size, RA_CITY);      /* the own courses are small: all of it */
        for(uint32_t i = 0; ahead_start && i < h.chunk_count; i++) {
            float dx = fabsf(at[0] - d[i].origin[0]) - d[i].half[0], dz = fabsf(at[2] - d[i].origin[2]) - d[i].half[2];
            if(dx < 0) dx = 0;
            if(dz < 0) dz = 0;
            if(dx * dx + dz * dz < 2500.0f * 2500.0f) for(uint32_t p = d[i].offset / AHEAD_HEAD; p * AHEAD_HEAD < d[i].offset + d[i].size; p++) ra_want(pak, p * AHEAD_HEAD, AHEAD_HEAD, spot_ok > 0 ? RA_DRIVER : RA_CITY);      /* the streets of a replay go when another one is pointed at, the city stays */
        }
    }
    free(d); fs_close(f);
    ahead_rest();
}
static void ahead_round(int place, int car, int start) {     /* car = vehicle * 16 + driver, -1 = not known yet; start 0 = a replay, it begins somewhere else */
    char fn[40];
    if(place != ahead_place) {                          /* in the order in which main() uses them; tools/load/pack.c has the same one */
        const CxStage *s = place < 3 ? NULL : cx_stage(place - 3);
        int town = !s || s->city >= 0;
        ra_drop(RA_CITY | (town ? 0 : RA_COMMON)); ahead_place = place; ahead_start = start; ahead_step = 1;
        ra_want("ja_load.pak", 0, 0, RA_COMMON);
        if(!chars_n) ra_want("chars.map", 0, 0, RA_COMMON);
        if(!man_mot && !ra_want("man.mot", 0, 0, RA_COMMON)) ra_want("lite.mot", 0, 0, RA_COMMON);
        if(town) { if(!sound_traffic_there()) ra_want("traf.snd", 0, 0, RA_COMMON); snprintf(fn, sizeof(fn), "rail%s.snd", ahead_file()); ra_want(fn, 0, 0, RA_CITY); }
        else {                                          /* pictures and sounds of the stages, stage_sound_load */
            const int need = stage_sound_needs(s->stage);
            if(need & 1) ra_want(s->stage == 3 ? "crazy1d.snd" : "crazyx.snd", 0, 0, RA_CITY);     /* BANK_STAGES */
            if(need & 2) ra_want("x03020000.str", 0, 0, RA_CITY);
        }
        if(start) { ra_want("hud.pak", 0, 0, RA_MENU); ra_want("ja_hud.pak", 0, 0, RA_MENU); }      /* there already, unless a replay or the test of the disc has thrown it out */
        ahead_part("%s.sky"); ahead_part("%s.cam");
        snprintf(fn, sizeof(fn), "%s.pak", ahead_file()); ra_want(fn, 0, AHEAD_HEAD, RA_CITY);
        ahead_part("%s.zon"); ahead_part("%s.pvs"); ahead_part("%s.wal"); ahead_part("%s.cl2");
    }
    if(car >= 0 && car != ahead_car) {
        ra_drop(RA_DRIVER); ahead_car = car;
        snprintf(fn, sizeof(fn), "car%02d.pak", car >> 4); ra_want(fn, 0, 0, RA_DRIVER);
        snprintf(fn, sizeof(fn), "d%02d.pak", ct_person(car & 15)); if(!fig_has(ct_person(car & 15))) ra_want(fn, 0, 0, RA_DRIVER);
        if(carsound_bank(car >> 4)) ra_want(carsound_bank(car >> 4), 0, 0, RA_DRIVER);
        ra_want(vo_driver_file[(car & 15) % 12], 0, 4096, RA_DRIVER);
        if(car >> 4 > 11 && !ride_mots.count) ra_want("ride.mot", 0, 0, RA_DRIVER);
    }
    ahead_poll();
}
static void ahead_at(int from) {                        /* another starting point in the same city.  ANOTHER DAY: only what is new there is added (pack.c, other) */
    if(from == ahead_from) return;
    if(ahead_place >= 0 && ahead_place < 3 && ahead_start && from + ahead_from == 7) ahead_step = 1; else ahead_place = -1;
    ahead_from = from;
}
static int ahead_this(void) { return cx_now >= 0 ? 3 + cx_now : play.city; }
static int ahead_ride(void) { return vehicle() * 16 + play.driver; }
static void ahead_replay(int n);
static int replay_city(int n), replay_row(int row);
static void ahead_menu(const menu_t *m, const uint8_t *number) {     /* what the player points at for a third of a second; the last place until there is a choice */
    static int still, again;
    if(!disc_lost() && ra_lost() && again++ < 5) { ahead_place = ahead_car = -1; ahead_step = 0; ahead_always(); }      /* the disc is back: ask for everything once more */
    int place = play.city, car = ahead_ride(), tape = -3;
    if(m->screen == MENU_MODE && m->cursor < 3) { place = m->cursor; car = -1; }
    else if(m->screen == MENU_RULES) { place = m->city; car = -1; }
    else if(m->screen == MENU_STAGES && !m->kind && m->cursor != MAP_EXIT) { place = 3 + cx_by_stage(m->cursor < MAP_EXIT ? m->cursor : 0); car = (m->ride ? 11 + m->ride : number[m->driver % 12]) * 16 + number[m->driver % 12]; }      /* CABBIE and CAB are on the map; from there one comes to 1-A */
    else if(m->screen == MENU_DRIVER || m->screen == MENU_DRIVIN) { place = m->stage >= 0 ? 3 + cx_by_stage(m->stage) : m->city; car = (m->ride ? 11 + m->ride : number[m->driver % 12]) * 16 + number[m->driver % 12]; }
    if(m->screen == MENU_STAGES && m->kind && (tape = replay_row(m->cursor)) > -3) { car = -1; place = replay_city(tape); }
    int from = place > 2 || tape > -3 ? ahead_from : m->screen == MENU_DRIVIN ? m->drivin : city_start(0, m->another_day && (m->screen == MENU_DRIVER || (m->screen == MENU_RULES && m->wait))), now = ((tape + 3) * 256 + place * 8 + from) * 1024 + car;
    if(now != ahead_was) { ahead_was = now; still = 0; }
    if(m->screen == MENU_DRIVER && m->wait && still < 19) still = 19;       /* chosen: read it during the wait */
    if(++still == 20) {
        if(place < 3 && place != ahead_song && tape == -3) {          /* it loops, and nothing but the music would interrupt the reading for the city: all of it in RAM, one at a time */
            char fn[16];
            ra_drop(RA_SCENE | RA_OLD); ahead_song = place;
            snprintf(fn, sizeof(fn), "bgm%02d.str", 1 + 5 * place); ra_want(fn, 0, 0, RA_SCENE);
        }
        ahead_at(from);
        if(tape != ahead_tape) { ahead_tape = tape; if(spot_ok > 0) { ra_drop(RA_DRIVER); ahead_car = -1; } spot_ok = 0; if(tape < -2) ahead_start = ahead_step = 1; }       /* the streets of a replay are not those of a round */
        ahead_round(place, car, tape == -3);
    } else if(tape > -3 && ahead_tape == tape && !spot_ok) ahead_replay(tape);
    else ahead_poll();
}
/* main thread, music playing: a long read from the drive would keep aud_update waiting for more than 1.39 s and the song would begin again (audio.c, pump). First the file, with the music going on */
static void ahead_wait(const char *fn) {
    if(ra_ready(fn, 0, 0) || !ra_want(fn, 0, 0, RA_DRIVER)) return;         /* DRIVER comes before all others */
    for(int i = 0; i < 600 && !ra_ready(fn, 0, 0) && ra_busy() && !disc_lost(); i++) { do_sound(NULL, 0, 0); thd_sleep(10); }
}
static void ahead_load(int start) {                     /* the round begins: the rest of its files in one sweep over the disc */
    ra_drop(RA_SCENE | RA_OLD); ahead_song = -1;        /* the song of the menu */
    if(!rp && ahead_tape > -3) { ahead_tape = -3; spot_ok = 0; ahead_start = ahead_step = 1; }      /* from the list of replays straight into a round */
    ra_print("before loading");
    ra_hurry(1);
    if(cx_now < 0 && !rp) ahead_at(start_no());
    for(;;) {
        ahead_round(ahead_this(), ahead_ride(), start);
        if(rp && !start) { start = 1; ahead_start = ahead_step = 1; ahead_poll(); }      /* the place is known now: ahead_poll */
        if(!ra_busy() || !ahead_step) break;            /* all of it is asked for: main() goes on and takes the files as they come, coming() */
        do_sound(NULL, 0, 0); load_tick(); thd_sleep(5);
    }
    crash_watchdog(60);
}
static void ahead_end(void) { ra_hurry(0); ra_drop(RA_DRIVER); ahead_place = ahead_car = -1; ahead_step = 0; ahead_tape = -3; spot_ok = 0; ahead_left = 1; crash_watchdog(60); ra_print("loaded"); }

/* full-screen movie, nothing else may read the disc. 1 = stopped with a button. A disc without the file goes on at once */
static void movie_tick(void) { crash_watchdog(10); if(disc_lost()) { movie_pause(1); disc_check(); movie_pause(0); } ahead_poll(); do_sound(NULL, 0, 0); }
static void movie_song(void) { sound_go(); }
static int film_last;                                   /* step of the last picture, for press_steps after the film */
static void film_press(int step) { film_last = step; pvr_dr_init(&dr); press_draw(press_steps + step, &dr); pvr_dr_finish(); }      /* 0x11BEE: the words of the title go on blinking over the films of a demonstration, one count (0x215598) through all of it */
static void film_share(int on) { ra_eager(on); ra_hold(!on); }       /* while a film has a second and more in its buffer, the drive reads for what comes after it */
static void *hall_ring(size_t n) { return ra_claim(n); }
static int show_movie(const char *fn, int frames, int song) {     /* song: the picture where the song of the demonstration begins, 0 = none */
    movie_opts o = { CONT_START, 255, 0, 0, 0, 0, movie_tick, frames, song, song ? movie_song : NULL, song ? hall_ring : NULL, big_free, film_share, song ? film_press : NULL };     /* between two cities the hall is free, the rest may be full of what was read ahead */
    crash_stage("movie");
    sound_quiet();
    while(land_ask >= 0) thd_pass();
    if(song) sound_city(play.city, SOUND_DEMO);
    idle_pvr(); pvr_set_bg_color(0, 0, 0);
    film_last = 0; if(song) press_steps = 0;            /* 0x1164D */
    int r = song && (pad_press(NULL) & CONT_START) ? MOVIE_SKIPPED : movie_play(fn, &o);      /* START while the disc was read for it */
    press_steps += film_last;
    ra_eager(0); ra_hold(0);
    printf("MOVIE %s result %d shown %lu late %lu\n", fn, r, (unsigned long)movie_last.shown, (unsigned long)movie_last.late);
    crash_watchdog(60); pad_press(NULL);
    return r == MOVIE_SKIPPED;
}
/* the banks of effects go into the sound RAM behind the logo. Stopped or not read yet: main() does it afterwards */
static volatile int banks_stop;
static void *banks_thread(void *p) {
    (void)p;
    while(!banks_stop && !(ra_ready("drive.snd", 0, 0) && ra_ready("hud.snd", 0, 0))) thd_sleep(50);
    if(!banks_stop) sound_banks();
    return NULL;
}
static void show_logo(void) {
#ifdef CT3_HOST                                         /* nothing is read ahead there */
    (void)banks_thread; show_movie("/cd/logo.ctm", 0, 0);
#else
    kthread_t *th = boot_slowed() ? NULL : thd_create(false, banks_thread, NULL);
    show_movie("/cd/logo.ctm", 0, 0);
    banks_stop = 1; if(th) thd_join(th, NULL);
#endif
}

/* the short films about the drivers inside a demonstration: at[] steps after the start of each scene on a line (table 0x1BBDDC), stopped at picture end[]. 1 = stopped with a button */
static int film_n, film_t = -1, film_now;
static pvr_ptr_t film_mem[2];                           /* room for the two pictures of a film, taken before the city fills VRAM up (in the place of the display, which a demonstration does not show) */
static int film_room(int take) {
    for(int i = 0; i < 2; i++) { if(film_mem[i]) pvr_mem_free(film_mem[i]); film_mem[i] = NULL; }
    for(int i = 0; take && i < 2; i++) film_mem[i] = pvr_mem_malloc(133120);
    return film_mem[0] && film_mem[1];
}
static const short film_at[3][3] = { { 190, 129, 160 }, { 356, 261, 285 }, { 181, 243, 132 } };
static void film_step(int cut) {                        /* every step of a demonstration, after rpyAdvance */
    if(cut) { const RpyBlock *b = rpyScene(rp); film_t = b && b->cam == RPC_PATH && film_n < 3 ? 0 : -1; if(!film_t) film_n++; }
    else if(film_t >= 0 && ++film_t == film_at[rp->city % 3][film_n - 1]) { film_now = film_n; film_t = -1; }
}
#define FILM_LEAST (336 * 1024)                         /* the shortest way ahead movie.c asks for, 256 KB, and its largest picture */
static void *film_ring(size_t n) { void *p = ra_spare(n, 1024 * 1024); if(!p) p = ra_claim(n); if(!p) p = ra_spare(n, 0); while(!p && n <= FILM_LEAST && city_give()) p = ra_spare(n, 0); return p; }        /* 1.1 MB in one piece is seldom there in the middle of a drive, and malloc would first throw away all that was read ahead for the next scenes */
static int film_show(void) {
    static const char *const fn[3][3] = { { "ac1", "ac2", "ac3" }, { "lv1", "lv2", "lv3" }, { "sa3", "sa1", "sa2" } };
    static const uint8_t end[3][3] = { { 99, 95, 95 }, { 118, 110, 114 }, { 98, 100, 72 } };
    movie_opts o = { CONT_START, prog_volume(PROG_VOL_SE), 0, 0, 0, 0, movie_tick, end[rp->city % 3][film_now - 1], 0, NULL, film_ring, big_free, film_share, film_press };
    char f[16];
    snprintf(f, sizeof(f), "/cd/%s.ctm", fn[rp->city % 3][film_now - 1]); film_now = 0;
    sound_volume(prog_volume(PROG_VOL_MUSIC), 0, 0); do_sound(NULL, 0, 0);      /* only effects and voices are silent (0x82E80), the song goes on: movie_tick */
    while(io_chunk >= 0 || land_ask >= 0) thd_pass();
    idle_pvr(); film_room(0);
    film_last = 0;
    city_lend();                                        /* nobody sees the city now: after hours a film found no 0.3 MB in one piece and was left out */
    int r = movie_play(f, &o);                          /* its first 256 KB are there */
    city_spare = NULL;
    press_steps += film_last;
    ra_eager(0); ra_hold(0); film_room(1);
    printf("FILM %s result %d shown %lu late %lu, VRAM free %lu\n", f, r, (unsigned long)movie_last.shown, (unsigned long)movie_last.late, (unsigned long)pvr_mem_available());
    sound_volume(prog_volume(PROG_VOL_MUSIC), prog_volume(PROG_VOL_SE), prog_volume(PROG_VOL_VOICE));
    if(r != MOVIE_SKIPPED) city_back(far_dist);         /* the last picture stays meanwhile */
    pad_press(NULL);                                    /* as show_movie: else the title takes the five buttons that ended the film for its own and leaves the program */
    return r == MOVIE_SKIPPED;
}

static int menu_steps(uint64_t *last) {                 /* 1/60 s steps since the last call */
    uint64_t now = timer_us_gettime64();
    int n = (int)((now - *last) * 60 / 1000000);
    *last += (uint64_t)n * 1000000 / 60;
    if(n > 6) { n = 6; *last = now; }
    return n;
}

static uint32_t ui_buttons(uint32_t b) {
    return (b & CONT_X ? UI_BTN_X : 0) | (b & CONT_Y ? UI_BTN_Y : 0) | (b & CONT_DPAD_UP ? UI_BTN_UP : 0) | (b & CONT_DPAD_DOWN ? UI_BTN_DOWN : 0) | (b & CONT_DPAD_LEFT ? UI_BTN_LEFT : 0) | (b & CONT_DPAD_RIGHT ? UI_BTN_RIGHT : 0) | (b & CONT_A ? UI_BTN_A : 0) | (b & CONT_B ? UI_BTN_B : 0) | (b & CONT_START ? UI_BTN_START : 0);
}
/* one step of a menu. 0x3FCE0 0x3FD50 0x3FDC0 0x3FE70: a direction counts at once and, while it is held, again every 15 steps, each for itself. fast = a list (0x40220 0x402B0): after the first 15 every 6 */
static uint8_t rep_t[4];
static uint32_t ui_repeat(uint32_t p, int fast) {
    static const uint32_t way[4] = { UI_BTN_UP, UI_BTN_DOWN, UI_BTN_LEFT, UI_BTN_RIGHT };
    uint32_t held = ui_buttons(pad_old);
    for(int i = 0; i < 4; i++) {
        if(p & way[i]) rep_t[i] = 0;
        if(!((p | held) & way[i])) { rep_t[i] = 0; continue; }
        int again = rep_t[i] >= 15;
        p = rep_t[i] && !again ? p & ~way[i] : p | way[i] | (again ? UI_BTN_AGAIN : 0);
        rep_t[i] = (uint8_t)((again ? fast ? 9 : 0 : rep_t[i]) + 1);
    }
    return p;
}

/* 0x3FD3E up and down, 0x3FE50 left and right, 0x4004F the value goes no further, 0x3FFD7 back */
static void menu_sound(int snd, uint32_t p) {
    if(snd == MENU_SND_MOVE) sound_play(p & (UI_BTN_LEFT | UI_BTN_RIGHT) && !(p & (UI_BTN_UP | UI_BTN_DOWN)) ? 0x3001D : 0x3001C);
    if(snd == MENU_SND_OK) sound_play(0x30019);
    if(snd == MENU_SND_CANCEL) sound_play(0x3001F);
    if(snd == MENU_SND_END) sound_play(0x3001E);
}
/* settings, records, memory card: from the title menu and back */
static void run_options(int screen) {
    static options_t o;
    static const int list[3] = { PVR_LIST_OP_POLY, PVR_LIST_PT_POLY, PVR_LIST_TR_POLY };
    crash_stage("options");
    wait_pvr();
    if(!opt_load_file("/cd/opt.pak")) { printf("CT3DC: no opt.pak\n"); return; }
    printf("OPTIONS screen %d\n", screen);
    opt_init(&o, screen);
    uint64_t last = timer_us_gettime64();
    uint32_t p = 0;                                     /* kept until a step takes it: some pictures have none */
    for(int leave = 0; !leave; ) {
        p |= ui_buttons(pad_press(NULL));
        for(int n = menu_steps(&last); n > 0 && !leave; n--, p = 0) {
            p = ui_repeat(p, 0);
            if(auto_menu) { if(o.frame % 60 == 59) p |= UI_BTN_DOWN; if(o.frame > 300) p |= UI_BTN_B; }
            progress(1);
            int ev = opt_step(&o, p);
            menu_sound(o.sound, p);
            if(ev == OPT_EV_APPLY) sound_volume(prog_volume(PROG_VOL_MUSIC), prog_volume(PROG_VOL_SE), prog_volume(PROG_VOL_VOICE));
            if(ev == OPT_EV_EXIT) leave = 1;
        }
        if(quit_all) { for(int k = 0; k < 4 && opt_step(&o, UI_BTN_B) != OPT_EV_EXIT; k++) ; break; }      /* as B: what was not confirmed is undone, the rest is saved */
        crash_watchdog(10);
        do_sound(NULL, 0, 0);
        wait_pvr();
        pvr_scene_begin(); pvr_dr_init(&dr);
        for(int l = 0; l < 3; l++) { pvr_list_begin(list[l]); opt_draw(&o, &dr, UI_OP + l); pvr_list_finish(); }
        pvr_dr_finish(); pvr_scene_finish();
    }
    sound_volume(prog_volume(PROG_VOL_MUSIC), prog_volume(PROG_VOL_SE), prog_volume(PROG_VOL_VOICE));
    idle_pvr(); opt_free();
    printf("OPTIONS left, VRAM free %lu\n", (unsigned long)pvr_mem_available());
}

/* ---------------------------------------------------------------- replays (docs/REPLAY.md) */
#define REC_BYTES (96 * 1024)                           /* about 8 minutes; older parts are dropped */
#define ACT_BYTES (64 * 1024)                           /* the other cars, about 7 minutes */
static RpaRec arec;
#define RPT_BYTES (8 * 1024)                            /* the trains, 1,024 points: about one per second */
static RptRec rrec;
static void *rail_mem;
static PinRec *pins; static void *pins_mem;              /* 2-F */
static PinPlay *pin_play;                                    /* NULL = no pins in the running replay */
static RpsRec krec;                                    /* where the taxi struck something: sparks in the replay */
static CxEvents erec; static uint32_t erec_seed; static int erec_on;       /* what the taxi touched in a stage */
static RptPlay *rtp;                                /* NULL = the running replay does not know where the trains were */
static uint8_t *act_mem;
static RpaPlay *ap;                                     /* NULL = the running replay has no other cars: ordinary traffic */
static uint8_t *rec_mem;
static int rec_ok, rec_night;                           /* there is something to see */
static void *rp_card;                                   /* the file of a replay from the memory card */
/* 1-B in a replay. The original computes everything again, so the ball comes and is hit again; the camera of the ball asks for the view of that moment: from behind (0) = from
 * beside the home base (0x65117), on the car (1) = from the car (0x65066), the others stay (0x65060). A button for a view ends it. Our replay has the car only: the ball is computed
 * here from its places. The hit is looked for once; from then on the flight does not depend on the car, and running backwards goes on from a key every 16 steps */
typedef struct { int left, why, value; float dist; CxObj o; } bat_key_t;
#define BAT_STEP 16
#define BAT_KEYS 208                                    /* 55 s; the stage has 50 */
static struct { int at, launch, hit, told, nkey, cam, view; CxCar car; bat_key_t wait, *key; float pos[3], vel[3]; } bat;     /* at = steps done, hit = its step (0: not yet), car = how it was hit, cam: 1 home base, 2 from the car */
static void bat_take(bat_key_t *k) { const CxObj *o = cxo_bat(&cxobj); k->left = cxobj.left; k->why = cxobj.why; k->value = cxobj.value; k->dist = cxobj.dist; if(o) k->o = *o; }
static void bat_put(const bat_key_t *k) { cxobj.left = k->left; cxobj.why = k->why; cxobj.value = k->value; cxobj.dist = k->dist; cxobj.n = 1; cxobj.o[0] = k->o; }       /* without the smoke */
static void bat_off(void) { bat.cam = 0; batcam.on = 0; }
static void bat_open(void) {                            /* the steps up to the launch, from the rules themselves */
    static const GameCfg cfg;
    static GameOut o;
    GameIn in; CxOut x;
    free(bat.key); memset(&bat, 0, sizeof(bat)); batcam.on = 0; memset(&in, 0, sizeof(in));
    bat.key = malloc(BAT_KEYS * sizeof(*bat.key));      /* without it everything is done again from the launch */
    bat.car.pos[1] = 1e6f;
    cx_init(&cxg, cx_now, &cfg); cx_bind(&cxg, &cxobj, &cx_world, NULL, 1);
    for(int n = 1; n < 1000; n++) {
        cx_step2(&cxg, &in, &bat.car, &o, &x);
        if(cxobj.left == 1) { bat.launch = n; break; }
        bat_take(&bat.wait);
    }
    if(rp->evs && cxeOk(rp->ev, (int)rp->evs)) {        /* the file knows when it was hit, and the car of that moment */
        bat.told = (int)cxeWhen(rp->ev, (int)rp->evs, 0);
        for(uint32_t i = 0; i + 7 < rp->evs; i++) if(!(rp->ev[i] & 255) && (rp->ev[i + 1] & 255) == CXE_CAR) { memcpy(bat.car.pos, rp->ev + i + 2, 12); memcpy(bat.car.vel, rp->ev + i + 5, 12); break; }
        if(!bat.told || bat.car.pos[1] == 1e6f) bat.told = 1 << 30;
    }
    else if(rp->first >= (uint32_t)bat.launch) bat.launch = -1;  /* the beginning is not in the file: no ball */
    bat.at = 1 << 30;                                   /* the first step puts it in its place */
}
static void bat_step(const RpyCar *c) {                 /* after drive_replay_step */
    int n = (int)(rp->tick + 0.5f) + 1, was = bat.at, from;
    static GameOut o;
    CxOut x;
    CxObj *b;
    if(!bat.launch) { bat_open(); was = 0; }
    if(bat.launch < 0) return;
    memset(&x, 0, sizeof(x)); x.state = CX_RUN; o.nsound = 0;
    if(n < bat.at) {
        int k = n - 1 - bat.launch;
        if(k < 0 || !bat.nkey) { bat_put(&bat.wait); bat.at = n <= bat.launch ? n - 1 : bat.launch - 1; }
        else { k /= BAT_STEP; if(k >= bat.nkey) k = bat.nkey - 1; bat_put(&bat.key[k]); bat.at = bat.launch + BAT_STEP * k; }
        if(n < bat.hit) { if(bat.cam == 2) rpyCamView(&rcam, bat.view, 0); bat_off(); }
    }
    from = bat.at;
    while(bat.at < n) {
        CxCar q = bat.car;
        int k = ++bat.at;
        if(bat.told) { if(k != bat.told) q.pos[1] = 1e6f; }
        else if(!bat.hit && k > was) { float t = (float)(k - from) / (float)(n - from); for(int i = 0; i < 3; i++) { q.pos[i] = bat.pos[i] + (c->pos[i] - bat.pos[i]) * t; q.vel[i] = bat.vel[i] + (c->vel[i] - bat.vel[i]) * t; } }
        else if(k != bat.hit) q.pos[1] = 1e6f;
        if(k == bat.launch) cxo_launch(&cxobj);
        cxobj.nodraw = k < n; cxo_step(&cxobj, &q, 1, 1); cxobj.nodraw = 0;
        if(!bat.hit && cxobj.left == 2) { bat.hit = k; bat.car = q; }
        if(bat.key && k == bat.launch + BAT_STEP * bat.nkey && bat.nkey < BAT_KEYS) bat_take(&bat.key[bat.nkey++]);
        for(int i = 0; k > was && i < cxobj.nsound && o.nsound < (int)(sizeof(o.sound) / sizeof(o.sound[0])); i++) o.sound[o.nsound++] = cxobj.sound[i];
        cxobj.nsound = cxobj.nfx = 0;
        if(k == bat.hit && was < k) { bat.view = rcam.view; bat.cam = rcam.view == RPC_CHASE ? 1 : rcam.view == RPC_FRONT || rcam.view == RPC_BACK ? 2 : 0; }
        if(bat.cam == 1 && (k > was || k == n)) cxo_camera(&batcam, &cxobj);
    }
    memcpy(bat.pos, c->pos, 12); memcpy(bat.vel, c->vel, 12);
    if(bat.cam == 2 && cxobj.left == 2 && (b = cxo_bat(&cxobj))) rpyCamAim(&rcam, b->p, c->pos);
    stage_sound_step(&cxg, &x, &o);
}
/* the other stages with things: 1-C 1-E 1-G 1-H 1-K 2-A. The things go through the same steps again */
#define THING_BYTES (512 * 1024)                        /* their places every 16 steps, for running backwards */
static CxPlay *things;
static void *things_mem;
static int things_ok;                                   /* 0 = not yet, -1 = not in this replay */
static void things_drop(void) { free(things); free(things_mem); things = NULL; things_mem = NULL; things_ok = 0; }
static void things_open(void) {                         /* a shortened file: the steps before its beginning are done again, up to half a second. Called before the music starts */
    if(!things_ok) {
        things_ok = -1;
        if(!cxg.ob || cx_rule(CXR_BAT) || !(things = malloc(sizeof(*things)))) return;
        size_t room = THING_BYTES;
        while(!(things_mem = malloc(room)) && room > 64 * 1024) room /= 2;
        if(things_mem && cxpOpen(things, &cxobj, cx_stage(cx_now)->stage, &cx_world, rp->evs ? rp->evSeed : cx_seed, rp->first, rp->ev, (int)rp->evs, things_mem, room)) things_ok = 1;
    }
}
static void things_step(const RpyCar *c) {              /* after drive_replay_step */
    static GameOut o;
    CxOut x;
    things_open();
    if(things_ok < 0) return;
    cxpGo(things, &cxobj, (uint32_t)(rp->tick + 0.5f), c->pos, c->vel);
    memset(&x, 0, sizeof(x)); x.state = CX_RUN; x.left = cxobj.left; o.nsound = 0;
    for(int i = 0; i < things->nsound && o.nsound < (int)(sizeof(o.sound) / sizeof(o.sound[0])); i++) o.sound[o.nsound++] = things->sound[i];
    stage_sound_step(&cxg, &x, &o);
}
/* 1-I: the fire over a destination goes out when its customer is there */
static void fires_step(void) {
    if(cx_now >= 0 && rp->evs && !strcmp(cx_stage(cx_now)->file, "x1i") && cxeOk(rp->ev, (int)rp->evs))
        for(int i = 0; i < 8; i++) { uint32_t k = cxeWhen(rp->ev, (int)rp->evs, CXE_CUST + i); cxg.slot[i] = k && (float)(k - 1) <= rp->tick + 0.5f ? 7 : 0; }
}
static float rp_back; static float rp_was;                                    /* time of the last step: going back makes the customers start anew */
static int rp_chosen, rp_first, rp_row, open_replays;   /* the camera was picked with a button; before the first step; line in the list; 1 = the menu starts there */
static const struct { const char *name, *file; int city; } REPLAY[15] = {
    { "WEST COAST DEMO", "adv_ac", 0 }, { "GLITTER OASIS DEMO", "adv_lv", 1 }, { "SMALL APPLE DEMO", "adv_sa", 2 },
    { "WEST COAST ENDING", "end_ac_0", 0 }, { "GLITTER OASIS ENDING", "end_lv_0", 1 }, { "SMALL APPLE ENDING", "end_sa_0", 2 },
    { "WEST COAST ENDING 2", "end_ac_1", 0 }, { "WEST COAST ENDING 3", "end_ac_2", 0 }, { "WEST COAST ENDING 4", "end_ac_3", 0 },
    { "GLITTER OASIS ENDING 2", "end_lv_1", 1 }, { "GLITTER OASIS ENDING 3", "end_lv_2", 1 }, { "GLITTER OASIS ENDING 4", "end_lv_3", 1 },
    { "SMALL APPLE ENDING 2", "end_sa_1", 2 }, { "SMALL APPLE ENDING 3", "end_sa_2", 2 }, { "SMALL APPLE ENDING 4", "end_sa_3", 2 } };     /* 2..4: vehicles 12..14 */

static void replay_close(void) { tape_close(); things_drop(); free(bat.key); bat.key = NULL; bat.nkey = bat.launch = 0; sky_drop(); free(pin_play); pin_play = NULL; free(ap); ap = NULL; free(rtp); rtp = NULL; free(rp); free(rp_file); free(rp_card); rp = NULL; rp_file = rp_card = NULL; cd_view_angle(60.0f); }
static int rec_driver, rp_rider, rp_stage, rp_night;    /* who rode vehicle 12..14 in the last drive; the same, stage and time of day of the replay that runs */
static int tape_driver(int city, int car) {
    static const uint8_t rider[3][3] = { { 8, 9, 10 }, { 0, 1, 2 }, { 4, 5, 6 } };
    return car >= 12 && car < 15 ? rider[city % 3][car - 12] : car;
}
static int scene_driver(int car) { return car >= 0 && car < 12 ? car : !RIDE_IS(car) ? 8 : rp_file ? tape_driver(play.city, car) : rp_rider; }
static void replay_who(int car) {                       /* 0..11 = taxi and its driver, 12..14 = vehicle; its rider in the bundled replays: 0x1A2B84[city * 4 + (car & 3)] */
    play.ride = RIDE_IS(car) ? car : 0;
    play.driver = scene_driver(car);
}
static int replay_row(int row) { row -= rec_ok; return row < 0 ? -1 : row >= 1 && row <= 15 ? row - 1 : -3; }       /* of the list, run_menu(): number as below; -3 = the memory card, EXIT */
static int replay_city(int n) { return n >= 0 ? REPLAY[n].city : cx_stage(rec_stage) ? 3 + rec_stage : rec.city >= 0 && rec.city < 3 ? rec.city : 0; }
/* the list of replays, once the city is asked for: the file, and as soon as that is there the streets where it begins, the car and its driver */
static void ahead_replay(int n) {
    RpyPlay *q;
    RpyCar c;
    char fn[32];
    size_t len = 0;
    void *f = NULL;
    if(n >= 0) {
        snprintf(fn, sizeof(fn), "%s.rpy", REPLAY[n].file);
        if(!ra_ready(fn, 0, 0)) { if(!ra_coming(fn, 0, 0) && !ra_want(fn, 0, 0, RA_DRIVER)) spot_ok = -1; ahead_poll(); return; }
        snprintf(fn, sizeof(fn), "/cd/%s.rpy", REPLAY[n].file);
    }
    spot_ok = -1;                                       /* once */
    if((q = calloc(1, sizeof(*q))) && (n < 0 ? rec_ok && rpyOpenRec(q, &rec) : (f = whole_file(fn, &len)) && rpyOpen(q, f, len))) {
        rpySeek(q, q->first, &c); memcpy(spot, c.pos, sizeof(spot)); spot_ok = 1;
        ahead_start = ahead_step = 1; ahead_round(ahead_place, (int)c.car * 16 + (n < 0 && c.car > 11 ? rec_driver : tape_driver(ahead_place, (int)c.car)), 1);
    }
    free(f); free(q);
}
static int rp_all;                                      /* the picture shows a replay of Crazy X, not from behind the car: nothing is left out */
static int rp_number;                                   /* which one: 0..2 demonstrations, 3..5 endings, -1 the last drive */
static int replay_open(int n) {                         /* number in REPLAY, -1 = the last drive, -2 = what the memory card screen has loaded. Sets city, stage and driver */
    char fn[32];
    size_t len = 0;
    int ok = 0;
    replay_close(); rp_number = n;
    if(!(rp = calloc(1, sizeof(*rp)))) return 0;
    if(n == -2) { const void *f; if((rp_card = rmFile(&f, &len))) ok = rpyOpen(rp, f, len); }
    else if(n < 0) ok = rec_ok && rpyOpenRec(rp, &rec);
    else { sprintf(fn, "/cd/%s.rpy", REPLAY[n].file); if((rp_file = whole_file(fn, &len))) ok = rpyOpen(rp, rp_file, len); }
    if(ok && rp->acts && (ap = malloc(sizeof(*ap))) && !rpaOpen(ap, rp->act, rp->actCap, rp->actHead, rp->acts)) { free(ap); ap = NULL; }
    if(ap && rp->rails && (rtp = malloc(sizeof(*rtp))) && !rptOpen(rtp, rp->rail, rp->railCap, rp->railHead, rp->rails, rp->railLen[0], rp->railLen[1])) { free(rtp); rtp = NULL; }
    if(ok && rp->pins && (pin_play = malloc(sizeof(*pin_play))) && !pinOpen(pin_play, rp->pin, rp->pins)) { free(pin_play); pin_play = NULL; }
    RpyCar c;
    if(!ok) { printf("REPLAY %d cannot be opened\n", n); replay_close(); return 0; }
    rpySeek(rp, rp->first, &c);
    if(n == -2) { int car; uint32_t date; rcUnpack(rp->user, &car, &rp_rider, &rp_stage, &rp_night, &date); }
    else { rp_rider = rec_driver; rp_stage = rec_stage; rp_night = rec_night; }
    play.city = rp->city >= 0 && rp->city < 3 ? rp->city : 0; replay_who(c.car); play.minutes = play.drivin = play.hard = 0; play.another = n < 0 ? rp_night : 0;
    cx_now = n < 0 && cx_stage(rp_stage) ? rp_stage : -1;
    rpyCamInit(&rcam, 1); rp_chosen = 0; rp_first = 1; bat.launch = 0; bat_off();
    printf("REPLAY %d city %d stage %d car %ld ticks %lu..%lu, %lu blocks\n", n, play.city, cx_now, (long)c.car, (unsigned long)rp->first, (unsigned long)rp->end, (unsigned long)rp->count);
    if(ap) printf("REPLAY has the other cars, %lu blocks\n", (unsigned long)rp->acts);
    if(rtp) printf("REPLAY has the trains, %lu points\n", (unsigned long)rp->rails);
    return 1;
}
static uint32_t sky_block;                              /* the block of the recording sky_kept has seen last */
static void record_start(void) {
    rec_on = rec_ok = 0; sky_kept.n = sky_kept.head = 0; sky_block = 0;
    static int half = 2; const int h = play.drivin && play.minutes > 5 ? 3 : 2;      /* ten minutes to be seen again from the start need half as much more */
    if(h != half) { free(rec_mem); free(act_mem); rec_mem = act_mem = NULL; half = h; }
    if(!rec_mem) rec_mem = memalign(32, REC_BYTES / 2 * h);
    if(!rec_mem || !rpyRecInit(&rec, rec_mem, REC_BYTES / 2 * h, RPY_RING)) return;
    if(!act_mem) act_mem = memalign(32, ACT_BYTES / 2 * h);
    rec.acts = act_mem && rpaRecInit(&arec, act_mem, ACT_BYTES / 2 * h) ? &arec : NULL;
    erec.n = erec_on = 0;
    if(!krec.k && (krec.k = malloc(RPS_MAX * sizeof(RpyKnock)))) krec.cap = RPS_MAX;
    krec.n = krec.lost = 0;
    if(cx_rule(CXR_PINS) && !pins) { pins = malloc(sizeof(*pins)); pins_mem = memalign(32, PIN_POINTS * sizeof(PinKey)); }
    if(!cx_rule(CXR_PINS)) { free(pins); free(pins_mem); pins = NULL; pins_mem = NULL; }
    if(pins) pinRecInit(pins, pins_mem, PIN_POINTS * sizeof(PinKey));
    memset(&rrec, 0, sizeof(rrec));                         /* it begins with the first step, when the lines are there */
    if(fly_on && sky_kept.cap != (int)rec.cap + 2) { free(sky_kept.k); sky_kept.k = malloc((rec.cap + 2) * sizeof(SkyKey)); sky_kept.cap = sky_kept.k ? (int)rec.cap + 2 : 0; }      /* 50 KB, 75 for ten minutes. Without them a replay does the steps again */
    rec.city = play.city; rec_stage = cx_now; rec_night = play.another; rec_driver = play.driver; rec_on = 2;       /* 2: the first step begins a scene */
    tape_rec_start();
}
static void record_rail(uint32_t tick) {                /* every RPA_STEP steps */
    static RptAt o[RPT_CH];
    const Rail *r = drive_rails();
    if(!r || !drive_rail_get(o)) return;
    if(!rrec.k) {
        if(!rail_mem) rail_mem = malloc(RPT_BYTES);
        if(!rptRecInit(&rrec, rail_mem, RPT_BYTES, r->line[0].n, r->h->lines > 1 ? r->line[1].n : 0)) return;
        arec.rail = &rrec;
    }
    rptRecTick(&rrec, tick, o);
}
/* after rpyRecTick: a new block of the recording has begun, a replay may start there one day. The list of events would be full after 23 minutes in LV: what came before the oldest state goes */
static void record_sky(void) {
    const Boats *b = drive_boats();
    if(!fly_on || !b || rec.head + rec.count == sky_block) return;
    sky_block = rec.head + rec.count; skyKeep(&sky_kept, rec.tick, &fly, b);
    if(sky_kept.n && erec.n > CXE_WORDS - 128) cxeDrop(&erec, (uint32_t)sky_kept.k[sky_kept.head].step);
}
/* what the taxi touched in this step: a replay lets the things go by themselves and touches the same ones at the same time (crazyx_play.h) */
static void record_things(uint32_t tick) {
    static uint8_t ended, there;
    static int32_t heli;
    if(fly_on) { erec_on = 1; if(!tick) erec_seed = fly_seed; skyRecord(&erec, tick, &fly, drive_boats(), &heli); }
    if(cx_now < 0 || !cx_own()) return;
    erec_on = 1;
    if(!tick) { ended = there = 0; erec_seed = cx_seed; }
    if(pins && tick % PIN_STEP == 0) { static PinPose o[PIN_MAX]; drive_pins_get(o); pinRecTick(pins, tick, o); }
    if(cxg.ob) for(int i = 0; i < cxobj.nhit; i++) { cxeAdd(&erec, tick, cxobj.hit[i]); cxeCar(&erec, tick, car_now.pos, car_now.vel); }
    if(!strcmp(cx_stage(cx_now)->file, "x1i")) for(int i = 0; i < 8; i++) if(cxg.slot[i] >= 6 && !(there >> i & 1)) { there |= 1 << i; cxeAdd(&erec, tick, CXE_CUST + i); }
    if(cxg.state != CX_READY && cxg.state != CX_RUN && !ended) { ended = 1; cxeAdd(&erec, tick, CXE_END); }
}
static void record_knocks(uint32_t tick) {
    float at[3], r[3][3], p[3], q[3];
    const int loud = (car_now.knock & (0x854u | 0x3403u | 0xC0000000u)) != 0;
    drive_pose(at, r);
    for(int i = 0, n; (n = drive_knock(i, p)) > 0; i++) {
        for(int k = 0; k < 3; k++) q[k] = (p[0] - at[0]) * r[k][0] + (p[1] - at[1]) * r[k][1] + (p[2] - at[2]) * r[k][2];
        rpsRecAdd(&krec, tick, q, n, loud);
    }
}
static void record_stop(void) {
    if(!rec_on) return;
    rec.knock = krec.k; rec.knocks = (uint32_t)krec.n; if(krec.n) printf("RECORD %ld knocks, %ld dropped\n", (long)krec.n, (long)krec.lost);
    /* the city is often gone by now and cx_now is -1: what counts is what was recorded */
    if(erec_on) { if(!cxeWhen(erec.w, erec.n, CXE_END)) cxeAdd(&erec, rec.tick, CXE_END); rec.ev = erec.w; rec.evs = (uint32_t)erec.n; rec.evSeed = erec_seed; }
    rec.keep = sky_kept.n ? sky_kept.k : NULL; rec.keepSize = sizeof(SkyKey); rec.keepCap = (uint32_t)sky_kept.cap; rec.keepHead = (uint32_t)sky_kept.head; rec.keeps = (uint32_t)sky_kept.n;      /* saved without its beginning: aircraft and boats go on from there */
    if(pins) { pinRecEnd(pins); rec.pin = (const uint16_t *)pins_mem; rec.pins = (uint32_t)pins->n; if(pins->n) printf("RECORD %ld points of pins, %ld dropped\n", (long)pins->n, (long)pins->lost); }
    rec.score = go.total; rec.user[0] = rcPack(vehicle(), play.driver, rec_stage, rec_night);
    { time_t t = time(NULL); struct tm d; if(localtime_r(&t, &d)) rec.user[1] = (uint32_t)((d.tm_year + 1900) * 10000 + (d.tm_mon + 1) * 100 + d.tm_mday); }
    tape_rec_stop(); rpyRecEnd(&rec); rpaRecEnd(&arec); rptRecEnd(&rrec); rec_on = 0; rec_ok = rec.count > 0;
    printf("RECORD %lu ticks, %lu blocks\n", (unsigned long)rec.tick, (unsigned long)rec.count);
    if(rrec.k) printf("RECORD %lu points of trains, %lu dropped\n", (unsigned long)rrec.count, (unsigned long)rrec.lost);
}
static void replay_car(int n) {                         /* the demonstrations change cars between scenes */
    if(n < 0 || n > 14 || (n == vehicle() && play.driver == scene_driver(n))) return;      /* an ending begins with the player's own driver on the bike; the scenes have the rider of the table (0x7B773) */
    while(io_chunk >= 0) thd_sleep(1);                  /* both read through fd */
    file_t city = fd;
    city_spare = thd_get_current();                     /* after hours a scene ran without its car; what is given back here the fill() after the cut reads again */
    idle_pvr(); replay_who(n);
    { char fn[16]; snprintf(fn, sizeof(fn), "car%02d.pak", n); ahead_wait(fn); snprintf(fn, sizeof(fn), "d%02d.pak", ct_person(play.driver & 15)); ahead_wait(fn); }
    load_ride(n);
    have_man = load_car(n) && load_man(play.driver);
    if(!have_man) printf("REPLAY no car %d\n", n);
    fd = city;
    sound_scene(n);                                     /* the engine of that car; the music goes on */
    city_spare = NULL;
    if(have_pass) for(int i = 0; i < 6; i++) { ct_mtx m; ct_passenger_seat(n, i, m); memcpy(pas.w.seat[i], m[3], 12); }
}
/* after a cut: the vehicles, drivers and road of the next scenes are read while this one is running. Their places are in the file */
static struct { uint32_t mark; float at; } due[10];      /* what a scene of the next seconds needs is asked for before mark, and it begins in so many seconds */
static int ndue, head_song = -1;
#ifndef CT3_HOST
static void due_add(float at) { if(ndue < 10) { due[ndue].mark = ra_mark(); due[ndue++].at = at; } }
/* loading a replay: enough is there. The drive goes on reading while the first scene runs; twice the time, for it has the streets and the music to read as well. By what the last commands took, so a slow card waits longer */
static int due_ok(void) { for(int i = 0; i < ndue; i++) { float t = ra_time(due[i].mark); if(t > 0 && t * 2.0f + 0.5f > due[i].at) return 0; } return 1; }
static void ahead_customer(const RpyCar *c) {           /* as pass_replay */
    char fn[16];
    int type = (int)c->aux[0];
    if(type < 45 || type > 106) return;
    snprintf(fn, sizeof(fn), "c%02d.pak", type);
    if(!ra_want(fn, 0, 0, RA_SCENE)) { snprintf(fn, sizeof(fn), "c%02da.pak", type); ra_want(fn, 0, 0, RA_SCENE); }
    snprintf(fn, sizeof(fn), "o%02d.pak", type); ra_want(fn, 0, 0, RA_SCENE); ra_want("ps.mot", 0, 0, RA_SCENE);
}
#else
static int due_ok(void) { return ndue == 0; }
#endif
/* into see[]: what the camera of the scene q stands in sees at its beginning, and on a line also a second later */
static void see_scene(RpyPlay *q, const RpyBlock *b) {
    RpyCam k = rcam;
    RpyCar c;
    float e[3], f[3], at[3], ro, deg;
    memcpy(e, eye, 12); memcpy(f, fwd, 12);
    rpyCamInit(&k, 1); rpySeek(q, (float)b->tick, &c); rpyCamScene(&k, q);
    for(int i = 0; i < (b->cam == RPC_PATH ? 3 : 1) && b->cam != RPC_CHASE; i++) {
        if(i) rpySeek(q, (float)b->tick + 30.0f * (float)i, &c);
        drive_replay_camera(&k, &c, q, eye, at, &ro, &deg);
        for(int j = 0; j < 3; j++) fwd[j] = at[j] - eye[j];
        norm(fwd); see_from(ro, deg);
    }
    memcpy(eye, e, 12); memcpy(fwd, f, 12);
}
static int ending_wait(void);                           /* steps until the first scene of an ending */
static void ahead_scenes(void) {
#ifndef CT3_HOST
    static RpyPlay q;
    static const char *const city[3] = { "ac.pak", "lv.pak", "sa.pak" };
    static const char *const film[3][3] = { { "ac1.ctm", "ac2.ctm", "ac3.ctm" }, { "lv1.ctm", "lv2.ctm", "lv3.ctm" }, { "sa3.ctm", "sa1.ctm", "sa2.ctm" } };      /* film_show */
    int films = film_n;
    int ride = play.ride, driver = play.driver, scenes = 0, car = vehicle(), man = play.driver;
    if(!rp || !rp_file || rp->scene < 0) return;
    q = *rp; ra_age(); ndue = 0;
    const int begins = rp->tick <= (float)rp->first;    /* the first scene is still to come, too */
    const float lead = (float)ending_wait() / 60.0f;
    if(begins) { RpyCar c; rpySeek(&q, rp->tick, &c); ahead_customer(&c); }
    if(head_song >= 0) { char f[16]; snprintf(f, sizeof(f), "bgm%02d.str", head_song); ra_want(f, 0, 324 * 1024, RA_SCENE); due_add(0); }      /* otherwise its head stands in front of the first cut */
    if(film_t >= 0 && film_n > 0) { ra_want(film[play.city % 3][film_n - 1], 0, 256 * 1024, RA_SCENE); due_add((float)(film_at[play.city % 3][film_n - 1] - film_t) / 60.0f); }
    for(uint32_t i = (uint32_t)rp->scene + !begins; i < rp->count && scenes < 6; i++) {
        const RpyBlock *b = (const RpyBlock *)(const void *)(rp->mem + (size_t)i * RPY_BLOCK);
        char fn[16];
        RpyCar c;
        uint32_t from = 0, to = 0;
        float at[3], r = 1500.0f;
        if(!(b->flags & 1)) continue;
        if(scenes++ && (float)b->tick > rp->tick + 360.0f) break;              /* the next one, and all within six seconds */
        if(b->cam == RPC_PATH && rp_number >= 0 && rp_number < 3 && films < 3) ra_want(film[play.city % 3][films++], 0, 256 * 1024, RA_SCENE);
        rpySeek(&q, (float)b->tick, &c); memcpy(at, c.pos, sizeof(at));
        if(b->cam == RPC_FIXED) memcpy(at, b->camPos, sizeof(at));
        else if(b->track && b->track <= q.tracks) memcpy(at, q.trackPt + 6 * q.track[b->track - 1].first, sizeof(at));
        else r += 300.0f;                                                       /* the camera is somewhere around the car */
        if(b->car >= 0 && b->car < 15 && (b->car != car || scene_driver(b->car) != man)) {                      /* as replay_car */
            car = b->car; man = scene_driver(car); snprintf(fn, sizeof(fn), "car%02d.pak", b->car); ra_want(fn, 0, 0, RA_SCENE | RA_PACKED);
            replay_who(b->car); snprintf(fn, sizeof(fn), "d%02d.pak", ct_person(play.driver & 15)); ra_want(fn, 0, 0, RA_SCENE | RA_PACKED);
            if(carsound_bank(b->car)) ra_want(carsound_bank(b->car), 0, 0, RA_SCENE | RA_PACKED);
            play.ride = ride; play.driver = driver;
        }
        ahead_customer(&c);
        memset(see, 0, sizeof(see)); see_scene(&q, b);
        for(uint32_t k = 0; k <= hd.chunk_count; k++) {                         /* in file order, and what join_reads would read in one go as one piece */
            const ctpk_dir_t *d = k < hd.chunk_count ? &dir[by_pos[k]] : NULL;
            if(d) {
                float dx = fabsf(at[0] - d->origin[0]) - d->half[0], dz = fabsf(at[2] - d->origin[2]) - d->half[2];
                if(dx < 0) dx = 0;
                if(dz < 0) dz = 0;
                if(slot[by_pos[k]].state != 0 || (dx * dx + dz * dz >= r * r && !(by_pos[k] < 1024 && SEEN(by_pos[k])))) continue;
            }
            if(to && (!d || d->offset > to + JOIN_GAP)) { ra_want(city[play.city % 3], from, to - from, RA_SCENE); to = 0; }
            if(!d) break;
            if(!to) from = d->offset;
            to = d->offset + SECTORS(d->size);
        }
        due_add(lead + ((float)b->tick <= rp->tick ? 0 : ((float)b->tick - rp->tick) / 60.0f));
    }
    ra_drop(RA_OLD);
#endif
}
static void replay_keys(const char *s) { if(!ja_text(s, 320, 428, UI_CENTER, 0xffffffff, ui_put)) ui_text(UI_F_SMALL, 320, 430, UI_CENTER, 1, 0, 0xffffffff, 0xffc0c0c0, s); }
static void replay_text(int help) {
    if(!ui_loaded(UI_SET_HUD)) { replay_draw(&dr); return; }
    if(tape_loaded()) { if(help && !tape.off) replay_keys("STICK: SPEED   STICK DOWN: DISPLAY   START: PAUSE"); return; }
    ui_text(UI_F_SMALL, 600, 40, UI_RIGHT, 1.5f, 0, 0xffffff00, 0xffa0a000, "REPLAY");
    if(help) replay_keys("A B X Y L R: CAMERA   STICK: SPEED   START: PAUSE");
}

/* memory card: save the last drive, list, play, delete (docs/REPLAY2.md). 1 = a replay was opened */
static int run_card(void) {
    static const int list[3] = { PVR_LIST_OP_POLY, PVR_LIST_PT_POLY, PVR_LIST_TR_POLY };
    uint64_t last = timer_us_gettime64();
    int ev = RM_NONE, frames = 0;
    uint32_t p = 0;
    crash_stage("replay card");
    rmInit(rec_ok ? &rec : NULL);
    while(ev == RM_NONE) {
        p |= ui_buttons(pad_press(NULL));
        if(quit_all && rmQuit()) { idle_pvr(); ja_free(JA_CARD); return 0; }      /* only when the card no longer reads the recording */
        uint32_t said;
        for(int n = menu_steps(&last), snd; n > 0 && ev == RM_NONE && !quit_all; n--, p = 0) {
            p = ui_repeat(p, rmFast());
            if(card_test) p |= rmTest(frames++);
            progress(1);
            ev = rmStep(p, &snd);
            menu_sound(snd, p);
            if((said = rmVoice()) != 0) sound_say(said);
        }
        crash_watchdog(10); do_sound(NULL, 0, 0);
        wait_pvr(); pvr_scene_begin(); pvr_dr_init(&dr);
        for(int l = 0; l < 3; l++) { pvr_list_begin(list[l]); ui_begin(&dr, UI_OP + l); rmDraw(); if(l == 2) opt_notice_draw(); ui_end(); pvr_list_finish(); }
        pvr_dr_finish(); pvr_scene_finish();
    }
    idle_pvr();                                         /* the last picture is drawn from textures that go away now */
    ja_free(JA_CARD);
    return ev == RM_PLAY && replay_open(-2);
}

/* title, city, rules, driver -> play. 1 = a round was chosen, 0 = nobody pressed anything: demonstration */
static int open_main;                                   /* 1 = the menu starts at the list of modes, as after a game in the original */
static int open_card;                                   /* 1 = the memory card screen first: SAVE in the pause menu of a replay */
static int open_drivin;                                 /* 1 = the settings of CRAZY DRIVIN' */
static int open_stages;                                 /* 1 + stage: the menu starts at the stage list */
static void menu_land(menu_t *m) {                      /* the picture of the place in the MAP of a city: the disc thread reads it as for the HUD */
    const int d = dest_number(m->city, m->cursor);
    if(land_ask >= 0 || m->photo == DEST_PHOTO(m->city, d)) return;
    if(play.city == m->city && land_got == d) { idle_pvr(); if(hud_landmark(0, DEST_PHOTO(m->city, d), land_buf)) m->photo = DEST_PHOTO(m->city, d); }
    else { play.city = m->city; land_has[0] = -1; land_ask = d; sem_signal(&io_sem); }
}
static int cheer;                                       /* ride.snd is loaded */
static void cheer_off(void) { if(cheer) { cheer = 0; sound_cheer(0); } }
/* the driver himself after the choice, and the call of the vehicle once there is a choice of them (0x6F05E). Both lines are read while the announcer says the name: three lines fit in the sound memory */
static void menu_figure_voice(const menu_t *m) {
    static const uint8_t at[12] = { 36, 11, 14, 10, 20, 70, 20, 40, 11, 20, 1, 20 };       /* 0x1CDF18: time of the gesture, which itself begins after 5 steps */
    static const uint32_t call[4] = { 0x1010039, 0x30000, 0x30006, 0x30007 };       /* 0x1CDEA8 */
    int d = m->driver % 12, r = m->ride & 3;
    if(m->screen != MENU_DRIVER) { cheer_off(); return; }
    if(r && !cheer && (ra_ready("ride.snd", 0, 0) || !ra_want("ride.snd", 0, 0, RA_DRIVER))) { cheer = 1; sound_cheer(1); }
    if(!m->wait) return;
    if(m->waited == 8) sound_ready(0x1000000 | d);
    if(m->waited == 24 && m->rides && !r) sound_ready(call[0]);
    if(m->gesture != at[d] + 5) return;
    printf("MENU line %d vehicle %d\n", d, m->rides ? r : -1);
    sound_begin(0x1000000 | d);
    if(m->rides) { if(r) sound_play(call[r]); else sound_also(call[0]); }
}
/* the announcer in the menus; was = the screen before this step */
static void menu_voice(const menu_t *m, int was, int ev) {
    static const uint8_t name[12] = { 0x5f, 0x60, 0x62, 0x61, 0x83, 0x84, 0x85, 0x86, 0x1d, 0x1e, 0x1f, 0x20 };        /* 0x1CDEE8 */
    static const uint8_t stage[25] = { 0x21, 0x26, 0x25, 0x3b, 0x23, 0x24, 0x28, 0x2b, 0x2e, 0x29, 0x22, 0x2a, 0x2d, 0x2c, 0x42, 0x33, 0x30, 0x31, 0x36, 0x35, 0x32, 0x34, 0x37, 0x38, 0x39 };     /* 0x1CDE48 */
    static int wait;
    if(m->screen == MENU_MODE && was == MENU_TITLE) sound_say(0x1010075);       /* 0x6A1DF */
    if(m->screen == MENU_RULES && m->wait && !m->waited) sound_say(0x1010000 | (m->minutes == 3 ? 0xb3 : m->minutes == 5 ? 0xb4 : m->minutes ? 0xb5 : 0xb2));     /* 0x6C6E7 */
    if(m->screen == MENU_DRIVER && was == MENU_RULES) wait = 45;
    if(m->screen != MENU_DRIVER) wait = 0; else if(wait && !--wait) sound_say(0x101005e);       /* 0x6AF6C: with the next screen, on top of the end of the line before; here after it, there is one voice */
    if(m->screen == MENU_DRIVER && m->wait && !m->waited) { wait = 0; sound_say(0x1010000 | name[m->driver % 12]); }      /* 0x6EA27 */
    { static int shown, next; static float x; int a = m->screen == MENU_STAGES && !m->kind && m->advice, c = (m->screen == MENU_DRIVER && m->stage >= 0) || (m->screen == MENU_STAGES && !m->kind && m->cursor >= MAP_CABBIE);
      if(a && !shown) sound_say(0x10100AF + next++ % 3);      /* 0x5FDC2: Y, from RULE to ADVICE; the way back is silent */
      if(c && was != m->screen) sound_ready(0x3001B);
      if(c && x > 0 && m->name_x <= 0) sound_say(0x3001B);   /* 0x601B8: the name of the driver has arrived */
      shown = a; x = m->name_x; }
    menu_figure_voice(m);
    if(ev == MENU_EV_START && m->stage >= 0) sound_say_now(0x1010000 | stage[m->stage % 25]);      /* 0x6C91E */
    if(ev == MENU_EV_REPLAY && m->stage != m->card) sound_say_now(0x101007a);      /* 0x70FED */
    if(ev == MENU_EV_START && m->drivin) sound_say_now(0x101007c);      /* 0x6FF98 */
}

static void menu_figure(const menu_t *m) {
    static int have;                                    /* chars.map, 11 KB, stays */
    if(!have && m->screen >= MENU_RULES) have = ra_ready("chars.map", 0, 0) || !ra_want("chars.map", 0, 0, RA_CITY);
    if(have) fig_menu(m, chars_map(), chars_n);
}
static int run_menu(void) {
    static const uint8_t number[12] = { 8, 9, 10, 11, 4, 5, 6, 7, 0, 1, 2, 3 };        /* place in the menu -> original driver number */
    static menu_t m;
    int screen = -1, idle = 0, seen = -1;
    crash_stage("menu");
    ui_load_file(UI_SET_TITLE, "/cd/title.pak"); ui_load_file(UI_SET_MENU, "/cd/menu.pak"); if(!win_load_file(WIN_MAP, "/cd/map.pak")) printf("CT3DC: no map.pak\n"); if(!tape_heads("/cd/tape.pak")) printf("CT3DC: no tape.pak\n"); if(!dest_load_file("/cd/dest.pak")) printf("CT3DC: no dest.pak\n");
    printf("CT3DC: menu, VRAM free %lu\n", (unsigned long)pvr_mem_available());
    menu_init(&m, prog_unlock_day(), prog_unlock_drivers());

    static int shown_options;
    static const char *stage[CX_STAGES];                 /* in the order of the original, 1-A 1-B ... S-S */
    for(int i = 0; i < CX_STAGES; i++) {                /* "1-F XM13 CRAZY FOOTBALL" -> "1-F CRAZY FOOTBALL" */
        static char s[CX_STAGES][32];
        stage[i] = cx_title(s[i], sizeof(s[i]), cx_stage(cx_by_stage(i)));
    }
    m.stages = stage; m.nstages = CX_STAGES;
    static const char *names[18];
    int nr = 0;
    if(rec_ok) names[nr++] = "LAST DRIVE";
    names[nr++] = "MEMORY CARD";
    for(int i = 0; i < 15; i++) names[nr++] = REPLAY[i].name;
    m.replays = names; m.nreplays = nr; m.card = rec_ok;
    if(open_drivin) { menu_open_drivin(&m, 0); open_drivin = 0; }
    if(open_replays) { menu_open_replays(&m, rp_row); open_replays = 0; }
    if(open_stages) { menu_open_stages(&m, open_stages - 1); open_stages = 0; }
    if(open_main && m.screen == MENU_TITLE) m.screen = MENU_MODE;
    open_main = 0;
    load_open(1);
    if(m.screen != MENU_TITLE || open_card) sound_music(0);
    if(card_test && rec_ok) { ui_frame(&m, NULL); wait_pvr(); if(run_card()) return 1; }
    if(open_card) { open_card = 0; ui_frame(&m, NULL); idle_pvr(); if(run_card()) { if(rp_card) { ui_frame(&m, NULL); idle_pvr(); } return 1; } }
    uint64_t last = timer_us_gettime64();
    uint32_t p = 0;                                     /* kept until a step takes it: some pictures have none */
    for(;;) {
        cont_state_t trig;
        p |= ui_buttons(pad_press(&trig));
        if(quit_all) { if(m.screen == MENU_TITLE) leave_game(); idle_pvr(); return 1; }
        if(diag_jump) return 1;                         /* benchmark */
        if(m.screen == MENU_STAGES && !m.kind && (p & 15)) p |= ui_buttons(pad_old) & 15;      /* the map has diagonal ways too */
        for(int n = menu_steps(&last); n > 0; n--, p = 0) {
            p = menu_ready(&m) ? ui_repeat(p, menu_fast(&m)) : 0;      /* 0x3FF20: nothing counts while the rows or the car slide in */
            if(auto_menu) {                             /* city, rules and driver change from round to round */
                int want = m.screen == MENU_MODE ? auto_round % 5 : m.screen == MENU_STAGES ? auto_round / 5 % (m.kind ? 7 : CX_STAGES) : m.screen == MENU_DRIVER ? auto_round % 4 : m.screen == MENU_REPLAY ? !(auto_round / 5 % 2) : m.screen == MENU_DRIVIN ? 3 + !!m.rides : 0;
                if(m.screen == MENU_STAGES && !m.kind && win_loaded(WIN_MAP)) { m.cursor = want; m.driver = auto_round % 12; m.ride = m.rides ? auto_round % 4 : 0; } else
                if(m.frame % 40 == 39) p |= m.cursor < want ? (m.screen == MENU_DRIVER ? UI_BTN_RIGHT : UI_BTN_DOWN) : 0;
                if(m.screen == MENU_DRIVER && m.frame % 40 == 19 && m.ride != auto_round % 4) p |= UI_BTN_X;
                if(m.frame == 200) p |= m.screen == MENU_TITLE ? UI_BTN_START : UI_BTN_A;
            }
            progress(1); m.unlock_day = prog_unlock_day(); m.all_drivers = prog_unlock_drivers(); m.pad_b = prog_opt()->pad_layout == 1;
            m.open = prog_open_stages(); m.cleared = prog_cleared_stages(); m.rides = prog_free_rides(); m.dest = prog_dest_map() && dest_loaded(); m.held = ui_buttons(pad_old) | (trig.ltrig > 128 ? UI_BTN_L : 0) | (trig.rtrig > 128 ? UI_BTN_R : 0); m.talking = sound_talking();
            int ev = menu_step(&m, p);
            fig_step(&m, sound_turn());
            if(auto_menu && m.screen == MENU_MODE && m.frame == 60 && shown_options < 2) ev = shown_options++ ? MENU_EV_RECORDS : MENU_EV_OPTIONS;
            if(m.screen == MENU_TITLE && m.frame == 30) sound_say(END_SAY_TITLE);        /* 0x117E9: every time the title comes, also from the menu (0x1148B) */
            if(m.screen == MENU_TITLE && m.frame == 180) sound_say(END_SAY_TITLE2);
            if(m.sound == MENU_SND_MOVE && m.screen == MENU_DEST) sound_play(0x30002); else menu_sound(m.sound, p);
            menu_voice(&m, screen, ev);
            sound_music(ev == MENU_EV_START || m.screen == MENU_TITLE || (m.screen == MENU_RULES && m.wait) ? -1 : m.screen == MENU_DRIVER && m.stage < 0 ? 1 + 5 * m.city : m.screen == MENU_LOADING && !(ev == MENU_EV_REPLAY && m.stage == rec_ok) ? -1 : 0);     /* 0x6A1C1, 0x6AF32, 0x6FF8D */
            if(m.screen != screen) { screen = m.screen; idle = 0; printf("MENU screen %d city %d driver %d minutes %d\n", m.screen, m.city, m.driver, m.mode ? m.minutes : 0); }
            if(ev == MENU_EV_START) {
                cx_now = m.stage >= 0 ? cx_by_stage(m.stage) : -1;
                play.another = m.another_day; play.place = m.driver % 12;
                play.city = m.city; play.driver = number[m.driver % 12]; play.minutes = m.mode ? m.minutes : 0; play.ride = m.ride ? 11 + m.ride : 0; play.drivin = m.drivin > 0 ? m.drivin : 0; play.hard = m.hard;
                printf("MENU start city %d driver %d minutes %d\n", play.city, play.driver, play.minutes);
                if(play.drivin) printf("DRIVIN start %d vehicle %d\n", play.drivin, play.ride);
                if(m.stage >= 0 || play.drivin) for(int i = 0; i < 22; i++) ui_frame(&m, NULL);       /* 0x243A0: from -30 to -8. Its fade (0x24421) is never heard: every choice has stopped the song before (0x6B0D9, 0x6FF8D, 0x70030, 0x70FE2, 0x73692) */
                ui_frame(&m, NULL); idle_pvr(); auto_round++;
                return 1;
            }
            if(ev == MENU_EV_REPLAY) {
                rp_row = m.stage; auto_round++;
                ui_frame(&m, NULL); idle_pvr();
                if(m.stage == rec_ok ? run_card() : replay_open(m.stage < rec_ok ? -1 : m.stage - rec_ok - 1)) { if(rp_card) { ui_frame(&m, NULL); idle_pvr(); } return 1; }
                if(m.drivin < 0) menu_open_drivin(&m, 1); else menu_open_replays(&m, rp_row);
                last = timer_us_gettime64(); idle = 0; p = 0; break;
            }
            if(ev == MENU_EV_OPTIONS || ev == MENU_EV_RECORDS) { run_options(ev == MENU_EV_OPTIONS ? OPT_OPTIONS : OPT_RECORDS); last = timer_us_gettime64(); idle = 0; p = 0; break; }
            if(m.screen == MENU_TITLE && ++idle > 300) { static int c; uint32_t b = 0;
                for(m.leaving = 1; m.leaving <= 17 && !b; m.leaving++, press_steps++) { ui_frame(&m, NULL); b = ui_buttons(pad_press(NULL)) & UI_BTN_START; }      /* 0x5E380: it goes black before the demonstration */
                if(b) { m.leaving = 0; idle = 0; p = b; last = timer_us_gettime64(); break; }      /* START while it goes black: the menu, not a lost press */
                play.another = 0; cx_now = -1; play.city = c; c = (c + 1) % 3; play.driver = number[play.city == 0 ? 0 : play.city == 1 ? 8 : 4]; play.ride = play.minutes = play.drivin = play.hard = 0; return 0; }
        }
        if(m.screen == MENU_DEST) menu_land(&m);
        if(m.screen != seen) {                          /* 1.1 MB only the choice of the driver needs: not before the title */
            if(!ui_loaded(UI_SET_SELECT) && (m.screen == MENU_DRIVER || ra_ready("select.pak", 0, 0))) { ahead_wait("select.pak"); ra_want("select.pak", 0, 0, RA_MENU); ui_load_file(UI_SET_SELECT, "/cd/select.pak"); last = timer_us_gettime64(); }
            seen = m.screen;
        }
        { static int tried; if(m.screen != MENU_STAGES || m.kind) tried = 0; else if(!tried && !win_loaded(WIN_CABBIE) && (ra_ready("cabbie.pak", 0, 0) || !ra_want("cabbie.pak", 0, 0, RA_MENU))) { tried = 1; if(!win_load_file(WIN_CABBIE, "/cd/cabbie.pak")) printf("CT3DC: no cabbie.pak\n"); } }      /* the licences on the map */
        ahead_menu(&m, number); menu_figure(&m);
        ui_frame(&m, NULL);
    }
}

static void result_sound(const result_t *r) {           /* what this step asks for, see result_step */
    for(int i = 0; i < r->nsnd; i++) {
        uint32_t s = r->snd[i];
        if(s == RES_SPIN || s == RES_STILL) sound_spin(s == RES_SPIN);
        else if(s == RES_HUSH) sound_hush();
        else if(s >> 24 == RES_READY >> 24) sound_ready((s & 0xffffffu) | 0x1000000);
        else if(s >> 24 == 1) sound_begin(s);
        else sound_play(s);
    }
}
/* The record is made, and the card written, as soon as the sum is final: 2.5 s before the result (game_ref.c: 150 steps of TIME UP). Who switches the console off at the result keeps it (docs/OPTIONS.md) */
static void __attribute__((noinline)) city_record(int total) {
    if(city_counted && total == city_total) return;
    city_counted = 1; city_total = total;
    prog_arcade(play.city, prog_rule(play.minutes, play.another), total, play.place, RIDE_IS(play.ride) ? play.ride - 11 : 0, &city_result); progress(1); note_card();
    printf("RECORD total %d place %d\n", total, city_result.pos);
}
static int test_total(int total) { return play.quick ? 250000 + auto_round * 1000 : total; }      /* the short test rounds earn nothing: something to put on the memory card */
static void run_result(int total, int served, int rank) {
    if(play.quick) { total = test_total(total); printf("RESULT test amount\n"); }
    city_record(total);                                 /* done long ago, only not in tests that end a round at once */
    const ProgResult pr = city_result;
    note_saving();
    static const uint8_t place[12] = { 8, 9, 10, 11, 4, 5, 6, 7, 0, 1, 2, 3 };         /* original driver number -> place in the menu */
    result_t r = { .total = total, .customers = served, .cls = rank, .ranking = pr.top100, .driver = place[play.driver % 12], .timed = play.minutes != 0 };
    crash_stage("result");
    printf("RESULT total %d served %d rank %d, place %d\n", total, served, rank, pr.top100);
    ui_load_file(UI_SET_MENU, "/cd/menu.pak"); ui_load_file(UI_SET_RESULT, "/cd/result.pak"); sound_result(1);
    uint64_t last = timer_us_gettime64();
    uint32_t b = 0;
    for(int done = 0; !done; ) {                        /* it ends by itself, A and START only shorten it */
        b |= pad_press(NULL);
        for(int n = menu_steps(&last); n > 0 && !done; n--, b = 0) { progress(1); done = result_step(&r, (b & (CONT_START | CONT_A)) != 0, sound_talking()); result_sound(&r); }
        if(quit_all) break;
        ahead_round(ahead_this(), ahead_ride(), 1);           /* most likely the same place again */
        ui_frame(NULL, &r);
    }
    sound_spin(0); sound_hush(); sound_result(0);
    idle_pvr(); ui_free(UI_SET_RESULT); ui_free(UI_SET_MENU);
}

static int stage_text(void) {                           /* what the stage asks for, at the top right as in the original (0x1CB4C0: it stays until the stage is left); without stage.pak in own wording */
    char b[24];
    if(!cxg.s) return 0;
    if(end_loaded(END_STAGE)) {
        int by_goal = cx_rule(CXR_LEAP) || cx_rule(CXR_BAT) || cx_rule(CXR_RING);
        const end_goal_t g = { cxg.s->stage, by_goal ? cx.value : cx.left, by_goal ? cx.goal : cx.need, cx_rule(CXR_PINS) ? cx.group >= 0 ? cx.down : -1 : -1, cx.group >= 0 && cxg.gcount[cx.group] == 10, cx.sector, cx.sector_goal };
        return end_goal_draw(&g, &dr, UI_TR);
    }
    if(cx.goal > 0) {
        int r = cxg.s->rule;
        if(r == CXR_LEAP || r == CXR_BAT) snprintf(b, sizeof(b), "%d.%02d m", cx.value / 100, cx.value % 100);
        else snprintf(b, sizeof(b), "%d of %d", r == CXR_RING ? cx.value : cx.goal - cx.value, cx.goal);
        ui_text(UI_F_SMALL, 580, 60, UI_RIGHT, 1.5f, 0, 0xffffff00, 0xffa0a000, b);
    } else if(cx.need > 1) { snprintf(b, sizeof(b), "%d of %d", cx.need - cx.left, cx.need); ui_text(UI_F_SMALL, 580, 60, UI_RIGHT, 1.5f, 0, 0xffffff00, 0xffa0a000, b); }
    if(cx.state == CX_CLEAR || (cx.state == CX_FAIL && cx.why != 1)) ui_text(UI_F_BIG, 320, 200, UI_CENTER, 2, 0, 0xffffff40, 0xffbfbf00, cx.state == CX_CLEAR ? "CLEAR" : "FAILED");
    return 0;
}

/* Crazy X is over: 0 = again, 1 = stage list, 2 = title */
static int stage_dropped;                               /* cars and people were given up for the result pictures: load them again before RETRY */
static int run_stage_result(void) {
    static const char *why[8] = { "TOO SHORT", "TIME UP", "YOU FELL", "YOU FELL", "OUT OF THE COURSE", "FOUL", "TOO SHORT", "MISSED" };
    const CxStage *s = cx_stage(cx_now);
    ProgResult pr = { 0 };
    char name[40], l1[40], l2[40] = "";
    int cursor = cx.state == CX_CLEAR ? 1 : 0, frame = 0;
    crash_stage("stage result");
    if(auto_menu) { cx.state = CX_CLEAR; printf("STAGE test: counted as cleared\n"); }     /* nobody drives well enough in the menu test */
    cx_title(name, sizeof(name), s);
    if(cx.state == CX_CLEAR) {
        int t = prog_pack_time(cx.elapsed);
        prog_crazy(s->stage, s->kind == CXK_TIME ? cx.elapsed : cx.record, play.place, RIDE_IS(play.ride) ? play.ride - 11 : 0, &pr); progress(1);
        if(s->kind == CXK_METRE) snprintf(l1, sizeof(l1), "CLEAR  %d.%02d m", cx.record / 100, cx.record % 100);
        else if(s->kind == CXK_POINT) snprintf(l1, sizeof(l1), "CLEAR  %d POINTS", cx.record);
        else snprintf(l1, sizeof(l1), "CLEAR  %d:%02d.%02d", t / 10000, t / 100 % 100, t % 100);
        if(pr.rank) snprintf(l2, sizeof(l2), "RANKING %d", pr.rank); else strcpy(l2, "OUT OF RANKING");
    } else snprintf(l1, sizeof(l1), "%s", why[cx.why >= 0 && cx.why < 8 ? cx.why : 0]);
    printf("STAGE result %s, %s, %s\n", name, l1, l2);
    idle_pvr(); pvr_set_bg_color(0, 0, 0);
    ui_free(UI_SET_HUD); ui_free(UI_SET_OVER); note_saving();
    ui_load_file(UI_SET_MENU, "/cd/menu.pak");
    if(!cx_own()) {                                     /* 700 KB of pictures do not fit beside a whole city */
        while(io_chunk >= 0) thd_sleep(1);
        drive_traffic(NULL, 0, 0); drive_people(NULL, 0, NULL); drop_pack(&prp); drop_pack(&pedpak); rail_drop(); nthing = npeople = 0;
        for(uint32_t i = 0; i < ttexn; i++) if(ttx[i]) pvr_mem_free(ttx[i]);
        ttexn = 0; free(trfbuf); trfbuf = NULL; stage_dropped = 1;
    }
    ui_load_file(UI_SET_RESULT, "/cd/result.pak");
    if(stage_dropped) rail_room(cx_stage(cx_now)->city);        /* for RETRY: the city stays */
    printf("STAGE result VRAM free %lu\n", (unsigned long)pvr_mem_available());
    uint64_t last = timer_us_gettime64();
    for(int done = 0; !done; ) {
        static const int list[3] = { PVR_LIST_OP_POLY, PVR_LIST_PT_POLY, PVR_LIST_TR_POLY };
        uint32_t p = ui_buttons(pad_press(NULL));
        int n = menu_steps(&last);
        frame += n; progress(n);
        if(p & UI_BTN_UP) { cursor = (cursor + 2) % 3; sound_play(0x3001C); }
        if(p & UI_BTN_DOWN) { cursor = (cursor + 1) % 3; sound_play(0x3001C); }
        if(frame > 30 && (p & (UI_BTN_A | UI_BTN_START))) { done = 1; sound_play(0x30019); }
        if(quit_all || (auto_menu && frame > 300)) { cursor = 2; done = 1; }
        crash_watchdog(10); do_sound(NULL, 0, 0);
        wait_pvr(); pvr_scene_begin(); pvr_dr_init(&dr);
        for(int l = 0; l < 3; l++) { pvr_list_begin(list[l]); ui_begin(&dr, UI_OP + l); stage_result_draw(name, l1, l2, cursor, frame); if(l == 2) opt_notice_draw(); ui_end(); pvr_list_finish(); }
        pvr_dr_finish(); pvr_scene_finish();
    }
    idle_pvr(); ui_free(UI_SET_RESULT); ui_free(UI_SET_MENU);
    return cursor;
}

/* ---------------------------------------------------------------- after a game (docs/ENDING.md) */
static end_show_t show;
static int showing;                                     /* the replay on the screen is the ending */
static void end_scene(const end_note_t *note, const end_show_t *thanks, int over) {      /* one picture on black: a notice, the dedication or GAME OVER */
    static const int list[3] = { PVR_LIST_OP_POLY, PVR_LIST_PT_POLY, PVR_LIST_TR_POLY };
    disc_check(); crash_watchdog(10); do_sound(NULL, 0, 0);
    wait_pvr(); note_card(); pvr_scene_begin(); pvr_dr_init(&dr);
    for(int l = 0; l < 3; l++) {
        pvr_list_begin(list[l]);
        if(note) end_note_draw(note, &dr, UI_OP + l);
        if(thanks) end_show_draw(thanks, &dr, UI_OP + l);
        if(over >= 0 && l == 2) { ui_begin(&dr, UI_TR); hud_message(HUD_MSG_GAMEOVER, over); ui_end(); }
        if(l == 2 && note_save == 2) note_draw();
        pvr_list_finish();
    }
    pvr_dr_finish(); pvr_scene_finish();
}
/* one notice for every step of the unlocking between two numbers of prog_level(). The city is gone. No button skips them (0x2BEC0) */
static void run_notices(int from, int to) {
    if(from < 0) from = 0;
    if(to > 4) to = 4;
    if(from >= to) return;
    crash_stage("notice");
    sound_scene(-1); sound_quiet();                     /* makes room in the sound memory */
    for(int k = from; k < to && !quit_all; k++) {
        char fn[20];
        end_note_t n;
        wait_pvr(); sprintf(fn, "/cd/note%d.pak", k);
        if(!end_load_file(END_NOTE0 + k, fn)) { printf("CT3DC: no %s\n", fn); continue; }
        sprintf(fn, "/cd/note%d.snd", k); sound_bank(fn);
        printf("NOTICE %d, VRAM free %lu\n", k, (unsigned long)pvr_mem_available());
        end_note_init(&n, k); pad_press(NULL);
        uint64_t last = timer_us_gettime64();
        for(int done = 0; !done; ) {
            for(int i = menu_steps(&last); i > 0 && !done; i--) {
                progress(1); done = end_note_step(&n);
                for(int j = 0; j < n.nsnd; j++) if(n.snd[j] == END_SND_LONG) sound_long(n.snd[j]); else if(!sound_say(n.snd[j])) sound_play(n.snd[j]);
            }
            if(!done) end_scene(&n, NULL, -1);
            pad_press(NULL); if(quit_all) break;        /* no other button does anything */
        }
        wait_pvr(); sound_bank(NULL); end_free(END_NOTE0 + k);
    }
    pad_press(NULL);
}
static void run_over(void) {                            /* 0x24D20, 0x24D60: 120 steps, then the menu */
    if(quit_all) return;
    crash_stage("game over");
    wait_pvr(); pvr_set_bg_color(0, 0, 0);
    if(!ui_load_file(UI_SET_OVER, "/cd/over.pak")) return;
    printf("GAME OVER\n"); sound_say(END_SAY_OVER);
    uint64_t last = timer_us_gettime64();
    for(int t = 0; t <= 120; ) { int n = menu_steps(&last); t += n; progress(n); end_scene(NULL, NULL, t); pad_press(NULL); if(quit_all) break; }
    wait_pvr(); ui_free(UI_SET_OVER); hud_reset();
}
/* the replay behind the staff roll: 0x7A0B7 picks it by city and vehicle. 0 = not on the disc */
static RpyCar stand;                                    /* the player's vehicle at the start of the city: state 12 (0x24840, 0x122A0) sets it there, and until the first scene at step 180 the camera goes round it */
static int ending_wait(void) { return showing && rp && show.frame < (int)rp->first ? (int)rp->first - show.frame : 0; }
static int ending_open(void) {
    int n = RIDE_IS(play.ride) ? 6 + 3 * play.city + play.ride - 12 : 3 + play.city, ride = play.ride, driver = play.driver;
    if(!replay_open(n)) return 0;
    play.ride = ride; play.driver = driver;             /* the scenes have vehicles of their own: replay_car */
    end_show_init(&show, play.city); showing = 1;
    printf("ENDING city %d vehicle %d\n", play.city, play.ride);
    return 1;
}
static void ending_close(void) {                        /* the replay is over or was skipped: dedication, GAME OVER */
    printf("ENDING left at %d, state %d\n", show.frame, show.state);
    sound_quiet(); replay_close(); showing = 0;
    wait_pvr(); int roll = end_loaded(END_ROLL);
    drop_city();
    if(roll && show.state == END_SHOW_THANKS && end_load_file(END_ROLL, "/cd/roll.pak")) {
        uint64_t last = timer_us_gettime64();
        int start = 0;                                  /* kept until a step takes it */
        while(show.state != END_SHOW_OVER) {
            start |= (pad_press(NULL) & CONT_START) != 0;
            if(quit_all) break;
            for(int n = menu_steps(&last); n > 0; n--, start = 0) { progress(1); end_show_step(&show, start); }
            end_scene(NULL, &show, -1);
        }
        wait_pvr(); end_free(END_ROLL);
    }
    run_over(); open_main = 1;
}

/* Crazy X, over the picture of the stage: CLEARED / NEW RECORD with the table, FAILED and "Try again?" (0x69480, 0x69800) */
static end_clear_t clr;
static int clr_on, clr_from, clr_to, ask_at, ask_frame;
static int asking(void) { return cx_now >= 0 && !rp && end_loaded(END_STAGE) && cx.state == CX_FAIL && cx.retry; }
/* once a frame. 0 = go on, 1 = the stage once more, 2 = stage list */
static int stage_over(uint32_t press, int frames) {
    if(cx.state == CX_CLEAR) {
        if(!clr_on) {
            ProgResult pr = { 0 };
            const int stage = cx_stage(cx_now)->stage, v = cx.kind == CXK_TIME ? cx.elapsed : cx.record;      /* time in steps, distance in cm, points (0x698C6) */
            if(!diag_bench_on()) prog_crazy(stage, v, play.place, RIDE_IS(play.ride) ? play.ride - 11 : 0, &pr);
            end_clear_init(&clr, stage, v, pr.rank); sound_say(end_clear_voice(&clr));
            clr_on = 1; clr_from = pr.level_old; clr_to = pr.level_new;
            printf("STAGE clear stage %d value %d rank %d level %d -> %d\n", stage, v, pr.rank, clr_from, clr_to);
        }
        return cx.frames > END_CLEAR_FRAMES ? 2 : 0;
    }
    if(!asking()) { ask_at = ask_frame = 0; return 0; }
    if(auto_menu) { cxg.state = CX_CLEAR; cxg.frames = 0; printf("STAGE test: counted as cleared\n"); return 0; }      /* nobody drives well enough in the menu test */
    ask_frame += frames;
    uint32_t p = ui_buttons(press);
    for(int i = 0; i < frames || !i; i++) p |= ui_repeat(i ? 0 : p, 0) & 15;
    if(p & (UI_BTN_UP | UI_BTN_DOWN)) { ask_at ^= 1; sound_play(0x3001C); }
    if(ask_frame > 1 && (p & (UI_BTN_A | UI_BTN_START))) { sound_play(0x30019); sound_say(ask_at ? END_SAY_NO : END_SAY_YES); return 1 + ask_at; }
    return 0;
}
static int stage_over_draw(void) {
    if(clr_on) return end_clear_draw(&clr, cx.frames, &dr, UI_TR);
    if(cx.state != CX_FAIL) return 0;
    return end_fail_draw(&dr, UI_TR) + (cx.retry ? end_ask_draw(ask_at, ask_frame, &dr, UI_TR) : 0);
}

/* diag.c: while one of its pages is open, and for its sound test */
static void diag_tick(void) { crash_watchdog(10); do_sound(NULL, 0, 0); progress(1); }
static void diag_mute(int on) { sound_volume(on ? 0 : prog_volume(PROG_VOL_MUSIC), prog_volume(PROG_VOL_SE), prog_volume(PROG_VOL_VOICE)); }

/* the view check stays inside the box around everything the place has: outside is only the background colour */
static void view_box(float *p) {
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    for(uint32_t i = 0; i < hd.chunk_count; i++) for(int k = 0; k < 3; k++) {
        float a = dir[i].origin[k] - dir[i].half[k], b = dir[i].origin[k] + dir[i].half[k];
        if(a < lo[k]) lo[k] = a;
        if(b > hi[k]) hi[k] = b;
    }
    hi[1] += 1500.0f;
    for(int k = 0; k < 3; k++) if(lo[k] <= hi[k]) p[k] = !(p[k] >= lo[k]) ? lo[k] : p[k] > hi[k] ? hi[k] : p[k];
}
/* the route point next to the car: the view check begins where the player is, not at the start of the route, whose surroundings are no longer loaded */
static int view_seg(void) {
    float p[3], r[3][3], best = 1e30f;
    int at = by_menu ? 2 : 0;                           /* the first two are the starting point, start_path() */
    drive_pose(p, r);
    for(int i = at; i < npath - 1; i++) { float x = path[i][0] - p[0], y = path[i][1] - p[1], z = path[i][2] - p[2], q = x * x + 4.0f * y * y + z * z; if(q < best) { best = q; at = i; } }
    return at;
}

/* KallistiOS always starts with 60 Hz, a European console too, like the 60 Hz choice of its games. For a television that cannot show it: hold B while starting */
#ifdef _arch_dreamcast
#include <dc/flashrom.h>
static void choose_50hz(void) {
    int b = 0;
    if(vid_check_cable() == CT_VGA || flashrom_get_region() != FLASHROM_REGION_EUROPE) return;
    for(int k = 0; k < 10; k++) {
        thd_sleep(20);
        MAPLE_FOREACH_BEGIN(MAPLE_FUNC_CONTROLLER, cont_state_t, c)
            b |= c->buttons;
        MAPLE_FOREACH_END()
    }
    if(b & CONT_B) vid_set_mode(DM_640x480_PAL_IL, PM_RGB565);
}
#else
static void choose_50hz(void) { }
#endif

/* How many of the steps that are due.  All at once would be a trap: one late picture owes two steps, the second one makes the next picture late as well, and so on: 30 pictures a
   second for as long as the street is busy, although a picture with one step would be in time (docs/SPEED.md).  So only as many as the time allows, the others wait until a
   picture has room for them.  At most four wait, else the game would run slower than the clock; the picture that has to make up for them is late anyway, so it does
   all that fits into its second sixtieth, and the next ones have a new chance */
static float last_ms, last_step;                        /* the picture before with one step, and one of its steps */
static int steps_now(int due, float work_ms, float step_ms) {
    int n = due;
    if(n > 1) {
        /* work_ms and step_ms are smoothed: after a cut they still tell of the place before, and one late picture was followed by up to four with two steps, 17 to 18 ms each. Longer than 40: loading.
           Only then: always in force, one long picture in a busy street would keep the waiting steps waiting */
        if(fresh && last_ms < 40.0f) { if(work_ms < last_ms) work_ms = last_ms; if(step_ms < last_step) step_ms = last_step; }
        int fit = work_ms < 16.0f ? 1 + (int)((16.0f - work_ms) / (step_ms + 0.1f)) : 1;
        if(fit > 3) fit = 3;
        if(n > fit) n = fit;
        if(due - n > 4) {
            fit = work_ms < 31.0f ? 1 + (int)((31.0f - work_ms) / (step_ms + 0.1f)) : 1;
            n = due < fit ? due : fit > due - 4 ? fit : due - 4;
        }
    }
    return n;
}

/* ---------------------------------------------------------------- main */
static void load_things(int ci) {                       /* after city_lend() */
    load_tick(); load_traffic(ci); load_tick(); load_people(ci); load_rail(ci);
    city_back(cx_own() ? far_dist : 2500.0f);
}
int main(void) {
    pas_ram = memalign(32, PAS_RAM);
    static const char *city[3] = { "ac", "lv", "sa" };
    int more_lines = 0;
    cd_more = more_room;
    pvr_init_params_t pp = { { PVR_BINSIZE_32, PVR_BINSIZE_0, PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_16 }, VBUF_BYTES, 0, 0, 0, 2, 0 };     /* spare tile lists: 2 x 76800 bytes; the ball of 1-C in front of the camera wants 135296, all else below 63 KB */
    int ci = 0, frame = 0, mode, seg = 0, demo = 1, stuck = 0, resets = 0, steps = 0, posed = 0;
    float acc = 0, cam[2] = { 0, 1 }, far_from_route = 0;
    int picture_steps = 0; uint32_t picture_step_us = 0;   /* steps in this picture and their time */
    float work_ms = 10, step_ms = 2, thin = 0;                       /* what a picture with one step costs the processor, one step of it; how much is left out because of that, 0..1 */
    float t = 0, yaw = 0, roll = 0;
    int menus = 1, attract = 0, paused = 0;
    uint32_t let_go = 0;                                /* 1 = D, 2 = R: not for the car until pressed anew (gears_anew) */
    pause_t pz = { 0 };

    choose_50hz();

    diag_start();
#if !defined CT3_HOST && !defined CT3_FINAL
    fx_mark = diag_mark;
#endif
    if(boot_fast()) { ra_hurry(1); ra_want("say.vox", 0, 8192, RA_COMMON); }       /* its table. The drive works while the picture, the sound and the settings are set up */
    if(boot_fast()) { char c[2] = ""; if(small_file("/cd/start.txt", c, 1) != 1 || c[0] == '-' || c[0] == 'm' || c[0] == 'k') { ra_want("logo.ctm", 0, 162 * 1024, RA_COMMON); ra_want("logo.ctm", 0, 384 * 1024, RA_COMMON); } }      /* 162 KB is what movie.c wants before the first picture: not a sector more in front of it */
    diag_boot("GRAPHICS"); pvr_init(&pp);
    crash_init(); diag_boot("THREADS");
    watch_pvr();
    ra_init();                                          /* the slow start: here, after the file system, as ever */
    ui_room = big; ui_room_free = big_free; bigscreen_room = screen_room; bigscreen_free = big_free;
    pvr_set_zclip(1e-9f);                               /* the sea reaches past w = 10000 */
    note_tex = pvr_mem_malloc(512 * 32 * 2);
    note_text("LOADING");
    disc_init(disc_show, leave_game);
    sem_init(&io_sem, 0);
    diag_thread(thd_create(true, io_thread, NULL), "disc");
    diag_boot("SOUND FILES"); sound_init();
    diag_boot("SETTINGS FILES");
    { static uint8_t buf[4 * 3600]; char c[4] = "";
      if(small_file("/cd/start.txt", c, 2) == 2) { for(int i = 0; i < 3; i++) if(!memcmp(c, city[i], 2)) { ci = i; menus = 0; } }
#ifdef _arch_dreamcast
      /* printing waits for the serial port, 87 us per character with or without a cable: the status lines cost two frames a second. Only test images print */
      if(!c[0] || c[0] == '-') { fflush(stdout); diag_quiet(); }                 /* the RAM log goes on */
#endif
      if(c[0] == 'x') { cx_now = c[1] <= '9' ? c[1] - '0' : c[1] - 'a' + 10; if(!cx_stage(cx_now)) cx_now = 0; menus = 0; }     /* x0..xo: that Crazy X stage by itself */
      if(c[0] == 'k') { auto_menu = 1; card_test = c[1] > '0' && c[1] <= '9' ? (c[1] - '0') * 3600 : 900; }
      if(c[0] == 'm') { auto_menu = 1; play.quick = c[1] == 'q' || c[1] == 'x' || c[1] == 'd'; if(c[1] == 'x') auto_round = 3; if(c[1] == 'd') auto_round = 9; }     /* mx: begins with Crazy X, md: with CRAZY DRIVIN' */
      char d[3] = "";
      if(small_file("/cd/start.txt", d, 3) != 3 || d[2] == 'P') nscript = small_file("/cd/pad.bin", buf, sizeof(buf)) / 4;      /* the images made by build_gdi.sh always have the file, P asks for it */
       script = buf; }
    diag_boot("EFFECTS FILE");
    if(!fx_load_file("/cd/fx.pak")) printf("CT3DC: no fx.pak\n");
    if(!win_load_file(WIN_PAUSE, "/cd/pause.pak")) printf("CT3DC: no pause.pak\n");      /* 10 KB, stays */
    play.city = ci; play.driver = 8;
    { char d[3] = ""; if(small_file("/cd/start.txt", d, 3) == 3 && d[2] >= 'a' && d[2] <= 'l') play.driver = d[2] - 'a'; if(d[2] >= 'm' && d[2] <= 'o') play.ride = d[2] - 'a'; if(d[2] == 'q') play.quick = 1; }    /* third letter: car a..l, q = a round of 12 s */
    if(nscript) menus = 0;
    int self_replay = -1;
    { char d[4] = ""; int n = small_file("/cd/start.txt", d, 3); if(n == 3 && d[0] != 'r' && d[2] == 'R') { self_replay = 99; menus = 0; } if(n >= 2 && d[0] == 'r') { self_replay = d[1] >= 'a' && d[1] <= 'i' ? d[1] - 'a' + 6 : d[1] == '9' ? 99 : d[1] - '0'; menus = 0; } }           /* r0..r5, ra..ri (vehicles 12..14): that replay again and again, r9: records a drive of 20 s and shows it; xcR: the same with 15 s of a stage */
    if(self_replay >= 0 && self_replay < 15) replay_open(self_replay);
    ci = play.city;
    int have_car;
    diag_boot("MEMORY CARD"); prog_start(); sound_volume(prog_volume(PROG_VOL_MUSIC), prog_volume(PROG_VOL_SE), prog_volume(PROG_VOL_VOICE));
    diag_boot("MOVIE"); diag_boot(NULL);
    { static const diag_calls_t c = { diag_tick, wait_pvr, diag_mute, note_text }; diag_ready(&c); }
    int menus0 = 1;                                     /* before the benchmark */
    ra_hurry(0); boot_end();
    { char d[3] = ""; if(small_file("/cd/start.txt", d, 2) == 2 && d[0] == 'e' && d[1] >= '0' && d[1] < '3') { play.city = d[1] - '0'; ending_open(); }     /* e0..e2: the ending of that city, then the menu */
      if(d[0] == 'n' && d[1] == '0') { run_notices(0, 4); run_over(); open_main = 1; } }                                    /* n0: the four notices and GAME OVER */
    by_menu = menus; ahead_from = city_start(0, 0);
    if(menus) { ra_want("drive.snd", 0, 0, RA_COMMON); ra_want("hud.snd", 0, 0, RA_COMMON); ahead_always(); if(!open_main && !showing) ahead_round(ahead_this(), -1, 1); }      /* most players take the first city. Not the driver yet: his files would come before the logo */
    if(menus && !showing && !open_main && !diag_bench_on()) show_logo();
    ra_hurry(1); sound_banks(); ra_hurry(0);
new_round:
    rumble_stop();
    film_room(0);
    record_stop();
    if(quit_all) {
        if(!menus) leave_game();
        if(showing) sound_quiet();
        quit_all = 0; showing = 0; attract = 1; cx_now = -1; clr_on = stage_dropped = 0; open_main = open_stages = open_replays = open_card = open_drivin = drivin_back = 0;
    }
    if(drivin_back && !open_main) open_drivin = 1;
    else if(rp && !attract && !showing) open_replays = menus;
    drivin_back = 0;
    if(menus && !showing) replay_close();
bench:
    by_menu = menus;
    if(diag_bench_on()) showing = 0;                    /* it may start in the middle of the ending */
    if(showing) { attract = demo = 0; ci = play.city; }
    else if(menus && !diag_bench_on()) { sound_quiet(); drop_city(); sound_voices_drop(); note_frame("LOADING"); note_saving(); sound_scene(-1); ahead_always(); let_go = 0; attract = !run_menu(); demo = attract || auto_menu; ci = play.city; crash_watchdog(60); }      /* 0x85A2C: a button of the menus before the round, still held, counts in the original too */
    if(diag_bench_on()) {                               /* diag.c says what is next; the round goes as with start.txt "ac", "lv", "sa", "x0" */
        int c, x;
        replay_close(); drop_city(); sound_quiet(); note_frame("BENCHMARK");
        if(!diag_bench_next(&c, &x)) { menus = menus0; goto bench; }
        if(menus) { menus0 = menus; by_menu = menus = 0; }
        ahead_place = ahead_car = -1; ahead_step = 0;   /* the test of the disc has dropped what was there: ask again, or the car comes sector by sector */
        attract = 0; demo = 1; open_replays = 0; self_replay = -1;
        memset(&play, 0, sizeof(play)); play.city = ci = c; play.driver = 8; cx_now = x;
    }
    if(quit_all) goto new_round;
    if(attract) {                                       /* the original cuts two of them short (docs/MOVIE.md) */
        static const char *fn[3] = { "/cd/ac.ctm", "/cd/lv.ctm", "/cd/sa.ctm" };
        static const int frames[3] = { 0, 516, 468 }, song[3] = { 255, 207, 215 };      /* 0x1BB7E0..: steps 510, 415, 430 */
        const int own = replay_open(ci);                /* the original shows these; without the file our own driver takes over. Before the film: where it begins is read during it */
        ahead_round(ahead_this(), own ? ahead_ride() : -1, own);
        if(show_movie(fn[ci], frames[ci], song[ci])) goto new_round;
        sound_freeze();
    }
    for(int i = 0; i < UI_SETS; i++) if(i != UI_SET_TITLE) ui_free(i);
    win_free(WIN_MAP); win_free(WIN_CABBIE); tape_heads(NULL); dest_free(); cheer_off(); fig_end(rp || attract ? -1 : ct_person(play.driver));
    if(!menus) note_frame("LOADING");
    load_open(0); load_tick();
    if(menus && !attract) sound_quiet();                /* nobody feeds the sound chip while loading */
    int here = cx_now >= 0 ? DIAG_STAGE : ci;
    diag_load(1, here); crash_watchdog(60); crash_stage("car");
    if(rp && rp_file) ra_drop(RA_MENU);                 /* 2.5 MB for the scenes to come */
    while(late_go) thd_pass();
    sound_voices_drop();                                /* the lines are read again in the countdown (late_work) */
    ahead_load(!rp);
    load_ride(play.ride);
    if(!(have_car = load_car(vehicle()))) have_car = load_car(vehicle());       /* as the city below: once more */
    load_tick(); have_man = have_car && load_man(play.driver); load_tick();
    int cars = cx_now < 0 || !cx_own() || cx_falls() || cx_stage(cx_now)->stage == 5;       /* as load_traffic: 3-A 3-B S-S, 1-D, 1-F */
    sound_rail(-1); if(!cars) sound_traffic(0);                         /* crazyx.snd and traf.snd do not fit together: first one goes, then the other comes */
    stage_sound_load(cx_now >= 0 ? cx_stage(cx_now)->stage : -1);
    if(cars) sound_traffic(1);
    sound_rail(cx_now < 0 ? ci : cx_own() ? -1 : cx_stage(cx_now)->city);
    sound_scene(vehicle());
    idle_pvr(); ui_free(UI_SET_TITLE);
    if(attract && rp && win_loaded(WIN_PAUSE) && film_room(1)) ;      /* no display in the demonstration */
    else if(!nscript && !ui_load_file(UI_SET_HUD, "/cd/hud.pak")) printf("CT3DC: no hud.pak\n");
    crash_stage("city data");
    if(cx_now >= 0 && !cx_own()) ci = cx_stage(cx_now)->city;
    const char *place = cx_now >= 0 ? cx_stage(cx_now)->file : city[ci];
    in_lv = ci == 1; rail_city = ci;
    load_tick(); int have_city = 0, have_col = 0;
    for(int k = 0; k < 2 && !have_col; k++) { have_city = load_city(place); have_col = have_city && load_collision(place); if(!have_col) printf("CT3DC: load failed\n"); }
    if(menus && (!have_col || !have_car)) {
load_failed:
        city_spare = NULL;
        printf("CT3DC: round not loaded: %s\n", !have_car ? "car" : !have_col ? "city" : "rules");
        ahead_end();
        load_close(); if(showing) { replay_close(); showing = 0; open_main = 1; }      /* not the same ending again and again */
        note_save = 0; note_frame("DISC READ ERROR - BACK TO THE TITLE"); thd_sleep(3000);
        goto new_round;
    }
    if(!have_city) diag_stop("CITY FILE NOT LOADED", place);
    load_tick();
    mode = have_car && have_col ? 0 : 1;
    if(!rp && cx_now < 0 && have_city && start_no()) start_path(start_no());
    if(!rp || showing) preload();
    crash_stage("game data");
    city_lend(); load_game(ci); if(!have_game && !nscript) load_game(ci);
    if(menus && !have_game) goto load_failed;           /* without the rules the round would never end */
    load_things(ci); city_lend();                       /* once more for the small ones: words of a stage, staff roll, recording */
    if(rp && rp_file) {
        film_n = 0; film_t = -1; head_song = attract || rp_number < 0 ? -1 : ci * 5 + (rp_number > 2 ? 5 : 2); ahead_scenes(); head_song = -1;     /* behind a film the song goes on */
        while(ra_busy() && !due_ok()) { load_tick(); do_sound(NULL, 0, 0); thd_sleep(10); }      /* the first cuts come within seconds */
    }
    sky_open(cx_now < 0 ? play.city : cx_stage(cx_now)->city, round_seed(), load_tick);
    if(rp && !rp_file) tape_begin(rp_card ? rmNumber() : -1); else if(play.drivin && !rp) drivin_open();
    load_close();
    if(rp && rp_number > 2) sound_city(ci, SOUND_ENDING); else if(attract || (rp && rp_number >= 0)) sound_city(ci, SOUND_DEMO); else drive_song(ci);     /* after the last long read: the music needs aud_update */
    if(showing && !end_load_file(END_ROLL, "/cd/roll.pak")) printf("CT3DC: no roll.pak\n");
    if(cx_now >= 0 && !rp && !end_load_file(END_STAGE, "/cd/stage.pak")) printf("CT3DC: no stage.pak, VRAM free %lu\n", (unsigned long)pvr_mem_available());
    clr_on = 0;
    seg = 0; t = 0; paused = 0; acc = 1; stuck = 0;                            /* one step before the first picture: it places the camera and fills the display; without it a replay began with an empty screen while the streets were read */
    want_pause = 0;
    if(mode == 0) start_game(0, cam);
    if(showing) drive_replay_get(&stand);
    ahead_end();
    if(mode) { replay_close(); showing = 0; }
    have_replay_game = rp && have_game && (cx_now < 0 || cx_fares()); replay_state = 0;
    if(rp && tape_loaded()) tape_hud();
    if(rp && !rp_file && cx_own()) things_open();
    if(rp) { rp_game = have_game; have_game = 0; } else if(mode == 0 && !attract && !nscript) record_start();
    city_back(cx_own() ? far_dist : 2500.0f);
    if(rp || mode || attract || !have_game) sound_go();   /* no countdown */
    int rp_step0 = steps, press_seen = steps;
    rumble_on(!rp && !attract && prog_opt()->vibration);
    uint64_t last = timer_us_gettime64(), rep = last;
    uint32_t cpu = 0, step_us = 0;
    int step0 = steps;
    int f0 = frame, worst = 0;
    diag_load(0, here);
    pvr_set_bg_color(0.45f, 0.60f, 0.85f); wet_bg = 1;
    posed = steps; note_text(attract && !win_loaded(WIN_PAUSE) ? "DEMONSTRATION   PRESS START" : "");

    for(;;) {
        uint64_t now = timer_us_gettime64();
        float dt = (now - last) * 1e-6f;
        uint32_t press = 0;
        cont_state_t in = { 0 };
        last = now; if(diag_test) diag_test_disc(0);
        if(dt > 0.1f) dt = 0.1f;
        {   /* the clock is read at varying places of a picture: 14 ms, then 19 ms. Taken as they are, one picture gets no step and the next one two. Whole steps, the rest is kept: no time is lost */
            static float rest;
            float k = dt * 60.0f + rest; int n = (int)(k + 0.5f);
            if(n >= 1 && n < 6 && fabsf(k - n) < 0.3f) { rest = k - n; dt = n / 60.0f; } else { if(k > 0) dt = k / 60.0f; rest = 0; }
        }
        pic_steps = dt > 0.025f ? (int)(dt * 60.0f + 0.5f) : 1;

        diag_driving = mode == 0 && !paused && !attract && !rp;
        press = pad_press(&in);
        diag_driving = 0;
        if(mode) pads_drop();
        if(quit_all) goto new_round;
        if(diag_jump) { demo = 1; goto new_round; }
        if(diag_bench_on()) demo = 1;
        if(attract && (press & CONT_START)) goto new_round;     /* 0x857B0 */
        if(showing && ((press & CONT_START) || (auto_menu && show.frame > 900))) end_show_step(&show, 1);
        if(showing && show.state != END_SHOW_ROLL) { ending_close(); goto new_round; }
        if(paused || mode || asking()) let_go |= 3;     /* 0x85843; "Try again?" counts as a pause (0x69421) */
        int had = paused && !mode && win_loaded(WIN_PAUSE);      /* the pause menu (0x738E0) was open before this picture */
        if(press & CONT_START && !showing && !asking() && !clr_on && !had && (rp || cx_now < 0 || cx.state != CX_CLEAR)) { if(mode) { mode = colbuf ? 0 : 1; paused = 0; cull_mode = 3; far_dist = hd.draw_distance; }      /* Y and B of the view */ else { paused = !paused; pause_init(&pz, rp != NULL, menus && rec_ok && rp_number == -1, prog_opt()->vibration); if(paused) rumble_stop(); } }
        if(had) {
            uint32_t p = ui_buttons(press); int n = (int)(dt * 60.0f + 0.5f), fire = 0;
            for(int i = 0; i < n || !i; i++, p &= ~15u) fire |= (int)ui_repeat(p, 0) & 15;
            int q = pause_step(&pz, (ui_buttons(press) & ~15u) | (uint32_t)fire, n);
            if(pz.sound) sound_play((unsigned)pz.sound);
            if(q == PAUSE_VIBRATION) { prog_opt()->vibration = (uint8_t)pz.vibration; prog_touch(); rumble_on(pz.vibration); }
            if(q == PAUSE_SAVE && menus) { open_card = 1; drivin_back |= play.drivin != 0; goto new_round; }
            if(q == PAUSE_AGAIN && !rp) {               /* the end of CRAZY DRIVIN': the replay runs where the drive was, nothing is loaded */
                drivin_back = 1;
                if(!replay_open(-1)) goto new_round;
                have_replay_game = rp_game = have_game; have_game = 0; rumble_on(0); tape_begin(-1); tape_hud(); drive_song(ci); rp_step0 = steps; acc = 0; last = timer_us_gettime64();
            }
            if(q == PAUSE_MENU && menus) {              /* Crazy X goes back to its stages, a city to the list of modes, a replay to the list of replays */
                if(!rp && cx_now >= 0) { open_stages = cx_stage(cx_now)->stage + 1; cx_now = -1; } else if(!rp && play.drivin) drivin_back = 1; else if(!rp) open_main = 1;
                goto new_round;
            }
            if(q == PAUSE_RETRY) { clr_on = 0; record_stop(); start_game(seg = 0, cam); drive_song(ci); acc = 0; record_start(); last = timer_us_gettime64(); }
            if(q == PAUSE_AGAIN && rp) { RpyCar c; rpySeek(rp, rp->first, &c); if(rp_file) replay_car(c.car); rp_first = 1; rp_chosen = 0; acc = 0; rp_step0 = steps; last = timer_us_gettime64();
                have_game = rp_game; start_game(seg = 0, cam); have_replay_game = have_game && (cx_now < 0 || cx_fares()); replay_state = 0; have_game = 0; if(tape_loaded()) tape_hud(); }      /* 0x7B6D0, 0x24840: cars, people and random numbers as the first time */
            if(q == PAUSE_EXIT || q == PAUSE_MENU || q == PAUSE_RETRY || q == PAUSE_AGAIN) { paused = 0; note_text(""); }
            press &= pz.replay == 2 ? 0 : CONT_X;       /* the rest was for the menu */
        }
        else if(paused && !mode && !win_loaded(WIN_PAUSE) && (press & CONT_B) && menus) { open_main = 1; goto new_round; }
        if(LOOK && press & CONT_X && !rp && (mode || paused)) { if(!mode && cx_now < 0) { seg = view_seg(); t = 0; } mode = mode == 1 ? 2 : 1; yaw = atan2f(fwd[0], fwd[2]); }      /* view along the route, free view */
        if(press & CONT_X && !hs.ndest && night && have_game && mode == 0 && !paused && !rp && !attract && !showing && !asking()) lamps_off ^= 1;
        if(press & (CONT_START | CONT_X) && !showing && !asking()) note_text(mode ? "" : paused && win_loaded(WIN_PAUSE) ? (rp ? "" : LOOK_HINT) : paused && rp ? "PAUSE  START:RETURN B:MENU" : paused ? "PAUSE  START:RETURN B:TITLE" LOOK_MORE : "");
        if(want_pause) {
            if(mode == 0 && !paused && !attract && !showing && !asking() && !clr_on && (rp || cx_now < 0 || cx.state != CX_CLEAR)) {      /* 0x69E41: no pause while CLEARED is shown, the notice after it would be lost */
                int w = win_loaded(WIN_PAUSE);
                paused = 1; pause_init(&pz, rp != NULL, menus && rec_ok && rp_number == -1, prog_opt()->vibration); rumble_stop();
                note_text(want_pause == 2 ? (w ? "" : "PAUSE  START:RETURN B:TITLE" LOOK_MORE) : w ? "CONTROLLER REMOVED" : "CONTROLLER REMOVED  START:RETURN B:TITLE");
            }
            want_pause = 0;
        }
        { static float t60; t60 += dt * 60.0f; int n = (int)t60; t60 -= n; progress(n); note_card(); }
        if(mode == 0 && paused) { in = (cont_state_t){ 0 }; dt = 0; }
        if(LOOK && mode && (press & CONT_Y)) cull_mode = cull_mode == 3 ? 0 : cull_mode == 0 ? 2 : 3;   /* 3 = fronts are counter-clockwise on screen */
        if(LOOK && mode && (press & CONT_B)) far_dist = far_dist > 2000.0f ? far_dist - 1000.0f : hd.draw_distance;

        if(mode == 0) {
            float p[3], r[3][3];
            if(cx_now >= 0 && !rp && end_loaded(END_STAGE)) {
                int q = stage_over(press, dt > 0 ? (int)(dt * 60.0f + 0.5f) : 0);
                if(q == 2 && menus) { int a = clr_on ? clr_from : 0, b = clr_on ? clr_to : 0; open_stages = cx_stage(cx_now)->stage + 1; drop_city(); run_notices(a, b); cx_now = -1; goto new_round; }
                if(q) { clr_on = 0; record_stop(); start_game(seg = 0, cam); drive_song(ci); record_start(); last = timer_us_gettime64(); }
            }
            else if(cx_now >= 0 && ((cx.state == CX_CLEAR && cx.frames > 180) || (cx.state == CX_FAIL && cx.retry))) {
                int q = menus ? run_stage_result() : 0;
                if(q) { stage_dropped = 0; open_stages = q == 1 ? cx_stage(cx_now)->stage + 1 : 0; cx_now = -1; goto new_round; }
                if(stage_dropped) { stage_dropped = 0; note_frame("LOADING"); city_lend(); load_things(ci); }
                if(menus) { ui_load_file(UI_SET_HUD, "/cd/hud.pak"); pvr_set_bg_color(0.45f, 0.60f, 0.85f); wet_bg = 1; }
                record_stop(); start_game(seg = 0, cam); drive_song(ci); record_start(); last = timer_us_gettime64(); pad_press(&in); let_go |= 3;       /* the buttons of now, not of before the result */
            }
            if(card_test && rec_on && rec.tick >= (uint32_t)card_test) goto new_round;
            if(go.phase == GP_OVER && have_game && cx_now < 0 && menus && !rp && !attract && !play.drivin && !diag_bench_on() && !city_counted && game.mstate != 9 && !(game.mstate == 10 && (game.shown > 0 || game.bonus > 0))) city_record(test_total(go.total));      /* a fare that is still being counted (money states 9 and 10, a second) belongs to it */
            if(have_game && go.phase == GP_RESULT && play.drivin) {     /* 0x576F0, 0x73AF0: no result, a window with what to do with the recording */
                if(rec_on) record_stop();
                if(!paused) { drivin_back = 1; if(auto_menu || !menus || !win_loaded(WIN_PAUSE)) goto new_round; paused = 1; hs.msg = HUD_MSG_NONE; hud_step(&hs); note_text(""); rumble_stop(); pause_init(&pz, 2, rec_ok && drivin_card(), 0); printf("DRIVIN end\n"); }
            }
            else if(have_game && go.phase == GP_RESULT) {
                if(menus && !attract) { int tot = go.total, n = go.served, k = go.rank; drop_city(); run_result(tot, n, k); open_main = 1; if(k > 4 || play.minutes || !ending_open()) run_over(); }      /* 0x24B30: classes 0..4 of the two games without a time limit see the ending */
                if(menus) goto new_round;
                printf("GAME result total %d rank %d served %d\n", go.total, go.rank, go.served); start_game(seg = 0, cam); drive_song(ci);
            }
            ProgPad pad;
            prog_pad(in.rtrig, in.ltrig, !!(in.buttons & CONT_A), !!(in.buttons & CONT_B), !!(in.buttons & CONT_Y), &pad);     /* layout A or B of the settings */
            static int wheel = 128;                     /* as the original keeps it: 0..255, moves by quarters */
            int st = wheel, ac = pad.accel, br = pad.brake;
            gears_anew(&pad, let_go);
            if(ac > 30 || br > 30 || pad.gear_d || pad.gear_r || pad.hop || in.joyx > 40 || in.joyx < -40 || (in.buttons & (CONT_DPAD_LEFT | CONT_DPAD_RIGHT))) demo = attract;
            crash_stage("drive");
            static int trig;
            int cut = 0, tr = (in.ltrig > 128) | (in.rtrig > 128) << 1, tp = tr & ~trig;
            float fov = 60.0f, tgt[3] = { 0 };
            trig = tr;
            if(rp && !attract && !paused && !showing) {             /* the original's buttons; Black and White are on the triggers */
                int v = press & CONT_A ? RPC_CHASE : press & CONT_B ? RPC_SIDE : press & CONT_X ? RPC_ORBIT : press & CONT_Y ? RPC_ROAD : tp & 2 ? RPC_FRONT : tp & 1 ? RPC_BACK : -1;
                static int down; const int y = in.joyy > 60;
                if(y && !down && tape_loaded()) { tape.off ^= 1; sound_play(0x3001D); }      /* 0x56843: a button there, there is none left here */
                down = y;
                if(v >= 0) { rpyCamView(&rcam, v, 0); rp_chosen = 1; bat_off(); }
                rpyCamKey(&rcam, (in.buttons & press & CONT_DPAD_UP ? RPK_UP : 0) | (in.buttons & press & CONT_DPAD_DOWN ? RPK_DOWN : 0) | (in.buttons & press & CONT_DPAD_LEFT ? RPK_LEFT : 0) | (in.buttons & press & CONT_DPAD_RIGHT ? RPK_RIGHT : 0));
            }
            if(self_replay == 99 && !rp && steps >= (cx_now >= 0 ? 740 : 1200)) { record_stop(); replay_open(-1); have_replay_game = have_game && (cx_now < 0 || cx_fares()); rp_game = have_game; have_game = 0; memset(&cx, 0, sizeof(cx)); rp_step0 = steps; }
            static float rfov = 60.0f, rtgt[3];
            if(!rp) rp_all = 0;
            uint64_t s0 = timer_us_gettime64();
            for(int left = rp && !paused ? steps_now((int)(acc + dt * 60.0f), work_ms, step_ms) : 0; rp && left > 0; left--, acc -= 1.0f, picture_steps++) {
                RpyCar c;
                const int wait = ending_wait();
                int k;
                if(wait) { k = rp_first ? RPY_CUT : 0; c = stand; rp_first = 0; if(k) rpyCamView(&rcam, RPC_SPIN, 0); }
                else k = rpyAdvance(rp, rp_first ? 0.0f : attract || showing ? 1.0f : in.joyx > 60 ? 4.0f : in.joyx < -60 ? -2.0f : 1.0f, &c);
                if(rp_first || (showing && !wait && show.frame == (int)rp->first)) { k |= RPY_CUT; film_n = film_now = 0; film_t = -1; }
                if(attract) film_step(k & RPY_CUT);
                rp_first = 0;
                if(k & RPY_CUT) { cut = 1; if(rp_file && !rp_chosen && !wait) rpyCamScene(&rcam, rp); if(!wait) replay_car(c.car); }
                drive_replay_acts(ap, rp->tick); drive_replay_rail(rtp, rp->tick);
                drive_replay_step(&c, (k & RPY_CUT) != 0); if(!(k & RPY_CUT)) drive_replay_knocks(rp, rp_was);
                if(cx_rule(CXR_BAT)) bat_step(&c); else if(cx_own()) { drive_replay_pins(pin_play, rp->tick); things_step(&c); fires_step(); }
                drive_replay_camera(&rcam, &c, rp, eye, rtgt, &roll, &rfov); rp_all = cx_own() && rcam.view != RPC_CHASE;
                noise_off = rp_number >= 0; step_world((k & RPY_CUT) != 0); noise_off = 0;
                pass_replay(&car_now, c.aux, k & RPY_CUT ? 1 : rp->tick < rp_was ? 2 : 0); rp_was = rp->tick;
                world_sounds();
                steps++;
                if(rp_number < 0) { if(cx_now < 0 && steps - rp_step0 == 88) sound_say(0x101007E); tape_play(c.aux, rp->tick < rp_back); rp_back = rp->tick; }      /* 0x8566A */
                if(showing) {                           /* the roll counts from 0, the replay begins at step 180: ending_wait */
                    int e = end_show_step(&show, 0);
                    if(e & END_EV_VOICE) sound_long(show.voice);
                    if(e & END_EV_QUIET) break;
                    continue;
                }
                if((k & RPY_ATEND) || (auto_menu && steps - rp_step0 > 900)) { if(menus) goto new_round; rpySeek(rp, rp->first, &c); rp_first = 1; rp_chosen = 0; printf("REPLAY again\n"); }
            }
            if(film_now && attract && rp) { if(film_show()) goto new_round; last = timer_us_gettime64(); acc = 0; dt = 0; diag_break(); }
            if(rp) { acc += dt * 60.0f; dt = 0; fov = rfov; memcpy(tgt, rtgt, sizeof(tgt)); }
            acc += dt * 60.0f;
            cont_state_t each[16];
            int nstep = !rp && !paused ? steps_now((int)acc, work_ms, step_ms) : 0, got = 0, istep = 0;
            if(nstep > 16) nstep = 16;
            if(diag_test) { nstep = 1; acc = 1; }
            if(!rp) picture_steps = nstep;
            if(nstep) got = pads_take(each, nstep); else if(rp || paused) pads_drop();
            for(; !rp && istep < nstep; acc -= 1.0f, istep++) {
                const cont_state_t *q0 = istep < got ? &each[istep] : &in;
                const uint32_t b = q0->buttons;
                prog_pad(q0->rtrig, q0->ltrig, !!(b & CONT_A), !!(b & CONT_B), !!(b & CONT_Y), &pad);
                let_go = gears_anew(&pad, let_go);
                st = wheel = pad_wheel(wheel, q0->joyx, !!(b & CONT_DPAD_LEFT), !!(b & CONT_DPAD_RIGHT)); ac = pad.accel; br = pad.brake; hs.dest_key = !!(b & CONT_X);
                { static int down; const int y = (b & CONT_DPAD_UP) && !(q0->ltrig > 128 && q0->rtrig > 128); arrow_key = y && !down; down = y; }      /* the original's White, which is no button here; both triggers with it are diag.c's */
                drive_pose(p, r);
                int put = 0;
                if(diag_test) {                             /* the measuring run (diag.c): always the same places and the same steps */
                    const float *q = NULL;
                    int k = diag_test_step(&q);
                    if(k == 1) { drive_start(vehicle(), q, (float[3]){ q[3], 0, q[4] }); fx_reset(); put = 1; }
                    if(k == 2) { fill(6000.0f, 200); last = timer_us_gettime64(); }
                    if(k >= 0 && cx_now >= 0) { cxg.time = 3000; if(cxg.state != CX_RUN) { cxg.state = CX_RUN; cxg.frames = 0; cxg.falling = 0; } }      /* no end of the stage */
                    if(k >= 0 && cx_now < 0) game.time = 3000;
                    st = 128; ac = k < 0 ? 0 : 255; br = 0;
                }
                else if(nscript) {                          /* recorded input, for comparing machines */
                    const uint8_t *q = script + 4 * steps;
                    if(steps < nscript) { st = q[0]; ac = q[1]; br = q[2]; pad.gear_d = q[3] & 1; pad.gear_r = q[3] >> 1 & 1; pad.hop = q[3] >> 2 & 1; }
                    if(steps % 60 == 0 && steps <= nscript) printf("PHYS %d %d %d %d %d %d\n", steps, (int)(p[0] * 100.0f), (int)(p[1] * 100.0f), (int)(p[2] * 100.0f), (int)(drive_kmh() * 10.0f), drive_state());
                }
                else if(demo) {                                  /* follow the traffic route */
                    float tx, tz, d2;
                    for(;;) {
                        tx = path[seg][0] - p[0]; tz = path[seg][2] - p[2]; d2 = tx * tx + tz * tz;
                        if(d2 > 70.0f * 70.0f) break;
                        if(++seg == 2 && by_menu && cx_now < 0) seg = view_seg();      /* the route is somewhere else */
                        if(seg >= npath - 1) { seg = 0; start_car(0, cam); break; }
                    }
                    float cap = 110.0f;
                    int own = demo_game(p, &tx, &tz, &cap);
                    if(own) d2 = tx * tx + tz * tz;
                    float k = 1.0f / fsqrt(d2 + 1.0f), s = (tx * r[2][2] - tz * r[2][0]) * k, c = (tx * r[2][0] + tz * r[2][2]) * k;
                    float lim = cap < 30.0f ? cap : cap - (cap - 20.0f) * fabsf(s), v = drive_kmh();
                    if(c < 0) s = s < 0 ? -1.0f : 1.0f;
                    st = 128 - (int)(s * 300.0f); st = st < 0 ? 0 : st > 255 ? 255 : st;
                    ac = v < lim ? 255 : 0; br = v > lim + (cap < 60.0f ? 2.0f : 15.0f) ? 200 : 0;
                    if(cap < 1.0f) { ac = 0; br = v > 1.0f ? 255 : 0; }
                    if(!own && d2 > far_from_route) far_from_route = d2;
                    if(own) { float near = 1e15f; d2 = 1e30f; for(int i = 0; i < npath - 1; i += 4) { float x = path[i][0] - p[0], q = x * x, far = fabsf(x) - near; if(far > 0) { i += 4 * (int)(far * path_jump); continue; }     /* points that cannot be nearer are jumped over */ float y = path[i][1] - p[1], z = path[i][2] - p[2]; q = q + y * y + z * z; if(q < d2) { d2 = q; near = fsqrt(q) * 1.001f; seg = i; } } }
                    stuck = v < 4.0f && (!have_game || go.can_drive) ? stuck + 1 : 0;
                    if(stuck > 180) { stuck = 0; resets++; seg = seg + 3 < npath - 1 ? seg + 3 : 0; start_car(seg, cam); }
                }
                if(have_game && go.phase == GP_COUNTDOWN && go.countdown == 1) drive_hold(0);      /* 0x245F0: the rules come before the physics, the car is free in the step of GO */
                int fell = 0;
                if(diag_test && diag_hold) {                /* a recorded picture stands still: the car is set as in a replay instead of driven */
                    const float *h = diag_hold; RpyCar c;
                    drive_replay_get(&c); memcpy(c.pos, h + DIAG_H_POS, 12); memcpy(c.sus, h + DIAG_H_SUS, 16); c.grounded = h[DIAG_H_GROUND] != 0;
                    for(int i = 0; i < 3; i++) c.rot[i] = (int)h[DIAG_H_ROT + i];
                    drive_replay_step(&c, 0);
                }
                else fell = drive_step(st, ac, br, pad.gear_d, pad.gear_r, pad.hop) || (put && cx_now < 0);
                resets += fell; if(fell) fresh = FRESH;
                step_world(fell);
                if(cx_now >= 0) cxo_camera(&batcam, &cxobj);
                if(rec_on) { RpyCar c; drive_replay_get(&c); c.aux[0] = go.total; c.aux[1] = go.time; pass_keep(c.aux); record_things(rec.tick); record_knocks(rec.tick); rpyRecTick(&rec, &c, fell || rec_on == 2); rec_on = 1; record_sky();
                    if(rec.acts && (rec.tick - 1) % RPA_STEP) rpaRecMore(&arec);       /* the cars of one moment, spread over four steps */
                    if(rec.acts && (rec.tick - 1) % RPA_STEP == 0) { static RpaCar l[RPA_MAX]; rpaRecFlush(&arec); rpaRecStart(&arec, rec.tick - 1, c.pos, l, drive_acts_get(l, RPA_MAX)); record_rail(rec.tick - 1); } }
                steps++;
                if(istep + 1 < nstep) step_view(steps - posed);
            }
            drive_pose(p, r);
            { uint32_t u = (uint32_t)(timer_us_gettime64() - s0); step_us += u; picture_step_us = u; }
            if(rp) memcpy(r[0], tgt, sizeof(tgt)); else drive_camera(eye, r[0], &roll);
            if(have_pass && pcam_on) { memcpy(eye, pcam.v.eye, sizeof(eye)); memcpy(r[0], pcam.v.target, sizeof(r[0])); roll = pcam.v.roll * (6.2831853f / 65536.0f); }
            if(cx_now >= 0 && batcam.on) { memcpy(eye, batcam.eye, sizeof(eye)); memcpy(r[0], batcam.at, sizeof(r[0])); fov = batcam.fov; roll = 0; }
            if(diag_test && diag_hold) { memcpy(eye, diag_hold + DIAG_H_EYE, 12); memcpy(r[0], diag_hold + DIAG_H_AT, 12); roll = diag_hold[DIAG_H_ROLL]; }
            cd_view_angle(fov);
            for(int i = 0; i < 3; i++) fwd[i] = r[0][i] - eye[i];
            norm(fwd);
            if(cut) { fill(1500.0f, 200); fill_view(roll, fov); ahead_scenes(); cd_view_angle(fov); last = timer_us_gettime64(); fresh = FRESH; diag_break(); }        /* another place: at most a second */
        }
        else if(mode == 2) {
            float v = (in.rtrig - in.ltrig) * (1200.0f / 255.0f) * dt;
            yaw -= in.joyx * dt * 0.015f;
            fwd[0] = fsin(yaw); fwd[1] = 0; fwd[2] = fcos(yaw);
            eye[0] += fwd[0] * v; eye[2] += fwd[2] * v;
            if(in.buttons & CONT_DPAD_UP) eye[1] += 300 * dt;
            if(in.buttons & CONT_DPAD_DOWN) eye[1] -= 300 * dt;
            view_box(eye);
        }
        else if(cx_now >= 0 && colbuf) {                /* a stage has no route, path[] is only its start and direction and leaves the course after a few seconds: look around from the car */
            float p[3], r[3][3];
            drive_pose(p, r); p[1] += 30.0f; view_box(p); memcpy(eye, p, sizeof(eye));
            yaw += 0.35f * dt;
            fwd[0] = fsin(yaw); fwd[1] = -0.12f; fwd[2] = fcos(yaw); norm(fwd);
        }
        else {
            float *a = path[seg], *b = path[seg + 1], d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, L = fsqrt(dot(d, d)) + 0.01f;
            t += 300.0f * dt / L;                       /* about 108 km/h */
            if(t >= 1) { t = 0; if(++seg >= npath - 1) seg = 0; }
            for(int i = 0; i < 3; i++) {
                eye[i] = a[i] + d[i] * t + (i == 1 ? 30.0f : 0.0f);
                fwd[i] += (d[i] / L - fwd[i]) * (frame ? 3.0f * dt : 1.0f);
            }
            norm(fwd);
        }
        { const float up[3] = { 0, 1, 0 }; cross(fwd, up, rgt); norm(rgt); cross(rgt, fwd, upv); }
        if(mode == 0) for(int i = 0; i < 3; i++) { float s = fsin(roll), c = fcos(roll), x = rgt[i], y = upv[i]; rgt[i] = x * c - y * s; upv[i] = x * s + y * c; }

        crash_watchdog(10); crash_stage("stream");
        {                                               /* second textures only while the chip has time for them: at the measured 13.5 ms they get less room, below 12 more again.  Below 0 = none at all, for 5 s: large meshes always reach the camera */
            pvr_stats_t st;
            pvr_get_stats(&st); fx_gpu((float)st.rnd_last_time * 1e-6f);
            if(st.rnd_last_time > 12000000u) cd_detail_far = cd_detail_far > 60.0f ? cd_detail_far - 60.0f : -1200.0f; else if(st.rnd_last_time < 10500000u && cd_detail_far < 900.0f) cd_detail_far += 4.0f * pic_steps;
        }
        /* the processor.  A limit of 16.7 ms: from 15.2 on (smoothed, single slow pictures do not count) the far edge comes nearer, thin 0..1, to the 3000 that the vertex limit below
           allows itself as well.  Only if that is not enough, thin 1..2, on to 2600.  Under 14 ms it goes back, 4 s for each: far slower than it came, so that nothing flickers */
        if(diag_test) { thin = 0; cd_detail_far = 900.0f; } else if(work_ms > 15.2f) { if(thin < 1.0f || work_ms > 15.4f) thin = thin < 1.95f ? thin + 0.05f : 2.0f; } else if(work_ms < 14.0f && thin > 0) { thin -= pic_steps * (1.0f / 240.0f); if(thin < 0) thin = 0; }
        if(mode == 0 && !cx_own()) {                    /* how far to look */
            static float room = 6000.0f;                /* gets smaller while the vertex buffer is nearly full, so that nothing is left out */
            const float want = city_far();
            if(sent > ROOM_LESS) { room = (room < want ? room : want) - 150.0f; if(room < 3000.0f) room = 3000.0f; } else if(sent < ROOM_MORE && room < 6000.0f) room += 15.0f * pic_steps;
            far_dist = room < want ? room : want;
            if(far_dist > 3000.0f) far_dist -= (far_dist - 3000.0f) * (thin < 1.0f ? thin : 1.0f);
            if(thin > 1.0f && far_dist > 3000.0f - 400.0f * (thin - 1.0f)) far_dist = 3000.0f - 400.0f * (thin - 1.0f);
        }
        io_gentle = 1;
        int pend = stream();
        if(!pend || !have_game || go.phase != GP_COUNTDOWN || go.countdown < 150) sound_song();      /* the first song: behind the streets in view, but in time for the end of the countdown */
        if(!pend && !late_go && !sound_low() && late_work()) { late_go = 1; sem_signal(&io_sem); }
        if(!pend && ahead_left && !sound_low()) { ahead_left = 0; ra_drop(RA_CITY | RA_COMMON); }       /* read ahead, but not needed; the head of the first song is */
        bigscreen_frame(eye, fwd, paused ? 0 : steps - posed);
        sound_mute(paused || asking());                 /* 0x5EB4A: pause and "Try again?" */
        do_sound(mode == 0 ? &car_now : NULL, car_hit, steps - posed); car_hit = 0;
        { float p[3], r[3][3]; drive_pose(p, r); sound_fountain(mode == 0 && !paused && !attract && !(rp && rp_number >= 0) ? cx_now < 0 ? play.city : cx_stage(cx_now)->city : -1, car_layer, p, r); sound_rails(mode == 0 && !paused && !attract && !(rp && rp_number >= 0)); }     /* silent in the demonstration, the ending and the pause: 2BA388, 2BA37C */
        wait_pvr();
        if(have_game && mode == 0) hud_view(steps - posed);
        uint64_t c0 = timer_us_gettime64();
        crash_stage("draw");
        zone_now = -1; if(mode) zone_bits = NULL; else zone_now = zones_at(eye);      /* the free camera sees everything */
        pvs_at(mode || rp_all || (zone_now < 0 && !cx_own()) ? NULL : eye);     /* the table of 2-I was made for the camera of the drive; outside every zone of a city everything is drawn: the lists know only what the zones around allow */
        if(cxl_on && cx_now >= 0) cxl_frame(steps - posed);
        cd_guard = diag_var & DIAG_CLIP;
        const int wet_at = cx_own() ? 3 : ci; const float wet_d = mode == 0 && taxi_wet ? wet_y - eye[1] : 0;
        const float far_all = far_dist, far_wet = li_under_far(wet_at, wet_d);
        if(far_dist > far_wet) far_dist = far_wet;      /* for drawing only: what is loaded stays */
        {                                               /* the colour of the water: on the processor, unless it is short of time and the graphics chip is not.  Nobody sees the change */
            static int since; pvr_stats_t st;
            pvr_get_stats(&st); since += pic_steps;
            float g = (float)st.rnd_last_time * 1e-6f;
            if(diag_test || !WET_MUL) wet_quad = !WET_MUL; else if(since > 60 && (wet_quad ? g > 15.0f || work_ms < 12.5f : work_ms > WET_LAYER_MS && g < 11.8f)) { wet_quad ^= 1; since = 0; if(wet_d > 0) pvr_wait_render_done(); }      /* the two ways have other fog colours, and the picture before may still be drawn with it */
        }
        /* the recorded camera line of a demo goes down to 0.5 above the road (GLITTER OASIS, a second after the third cut): the original cuts at 0.1, with 4 the road in front was cut away. Not for the other cameras: they come close to walls, which 4 lets them see through */
        { float y; cd_near = 4.0f; if(rp && mode == 0 && rcam.view == RPC_PATH && drive_ground(eye[0], eye[1], eye[2], &y) && eye[1] - y < 5.0f) { cd_near = 0.6f * (eye[1] - y); if(cd_near < 0.3f) cd_near = 0.3f; } }
        cd_begin(eye, fwd, rgt, upv, diag_var & DIAG_NEAR ? 1500.0f : far_dist);
        cd_collect(dir, hd.chunk_count, ready_chunk);
        if(cd_hide && cx_own()) cores_frame(eye, fwd, rgt, upv, dir, hd.chunk_count, chunk_data);
        { float tp[3], tr[3][3]; if(mode == 0) { drive_pose(tp, tr); li_at(tp); } else li_at(eye); li_under(wet_at, wet_d, wet_quad); if(!cx_own()) { li_mall(chunk_data); li_city(cd_picked); } }
        { uint32_t c = wet_d > 0 ? li_sky ? li_fog_rgb : li_wet ? li_wetc(0x7399d9) : 0 : 0; if(c != wet_bg) { wet_bg = c; if(c) pvr_set_bg_color((c >> 16) / 255.0f, (c >> 8 & 255) / 255.0f, (c & 255) / 255.0f); else pvr_set_bg_color(0.45f, 0.60f, 0.85f); } }     /* behind everything, where neither sky nor ground is: under water the colour of the fog */
        if(mode == 0 && play.ride) pose_ride(); else if(mode == 0 && have_man) pose_man(steps - posed);
        if(mode == 0) pass_frame(steps - posed);
        posed = steps;
        const uint32_t t60 = diag_test && diag_hold ? (uint32_t)diag_clock : (uint32_t)(now * 3 / 50000);
        begin_scenery(t60);
        if(mode == 0) { collect_cars(t60); collect_people(); collect_rail(t60); }
        if(nrunlight) run_lights(t60);
        if(mode == 0) { fx_begin(view_m, eye, rgt, upv); mark_fires(); mark_game(t60); }
        pvr_scene_begin();
        pvr_dr_init(&dr);
        begin_list(CTPK_LIST_OP, showing); if(!(diag_var & DIAG_NO_OP)) { sent += scenery_draw(CTPK_LIST_OP, &dr, CAP_OP - sent); if(mode == 0) { draw_car(CTPK_LIST_OP); draw_cars(CTPK_LIST_OP); draw_rail(CTPK_LIST_OP); draw_people(CTPK_LIST_OP); draw_pass(CTPK_LIST_OP); } cd_draw_city(CTPK_LIST_OP, CAP_OP); CORES_CLIPPED(CTPK_LIST_OP, CAP_OP) if(mode == 0) sent += fx_draw_solid(&dr, CAP_OP - sent); if(have_game && mode == 0) { ui_begin(&dr, UI_OP); hud_solid(&hs); sent += ui_end() / 32; } diag_draw(&dr); } pvr_list_finish();
        begin_list(CTPK_LIST_PT, showing); if(!(diag_var & DIAG_NO_PT)) { sent += scenery_draw(CTPK_LIST_PT, &dr, CAP_PT - sent); if(mode == 0) { draw_car(CTPK_LIST_PT); draw_cars(CTPK_LIST_PT); draw_rail(CTPK_LIST_PT); draw_people(CTPK_LIST_PT); draw_pass(CTPK_LIST_PT); } cd_draw_city(CTPK_LIST_PT, CAP_PT); CORES_CLIPPED(CTPK_LIST_PT, CAP_PT) } pvr_list_finish();
        begin_list(CTPK_LIST_TR, showing); if(!(diag_var & DIAG_NO_TR)) { diag_mark_car((int)eye[0], (int)eye[2]); diag_mark(1); sent += scenery_draw(CTPK_LIST_TR, &dr, CAP_TR - sent); if(mode == 0) { diag_mark(2); draw_car(CTPK_LIST_TR); draw_cars(CTPK_LIST_TR); draw_rail(CTPK_LIST_TR); draw_people(CTPK_LIST_TR); draw_pass(CTPK_LIST_TR); } diag_mark(5); cd_draw_city(CTPK_LIST_TR, CAP_TR); diag_mark(6); if(mode == 0) sent += fx_draw(&dr, CAP_TR + 600 - sent); diag_mark(9); sent += li_under_draw(&dr); if(showing) sent += end_show_draw(&show, &dr, UI_TR) / 32; if(cx_now >= 0 && have_game && mode == 0 && end_loaded(END_STAGE)) sent += stage_over_draw() / 32; if(attract && !showing && mode == 0) { press_steps += steps - press_seen; press_seen = steps; sent += press_draw(press_steps, &dr) / 32; } if(rp && !showing && mode == 0) { ui_begin(&dr, UI_TR); replay_text(!attract && steps - rp_step0 < 600); ui_end(); if(tape_loaded()) sent += tape_show() / 32; } if(have_game && mode == 0) { ui_begin(&dr, UI_TR); hud_draw(&hs); if(cx_now >= 0) sent += stage_text() / 32; sent += ui_end() / 32; if(play.drivin) sent += tape_draw_rec(&tape, go.time, go.phase == GP_COUNTDOWN, &dr) / 32; } if(mode || (paused && !(rp && win_loaded(WIN_PAUSE))) || (attract && !win_loaded(WIN_PAUSE)) || diag_test || note_save == 2) note_draw(); if(paused && !mode) sent += pause_draw(&pz, &dr) / 32; } pvr_list_finish();
        pvr_dr_finish();
        far_dist = far_all;
        bigscreen_upload();
        uint64_t e = timer_us_gettime64();
        pvr_scene_finish();
        cpu += timer_us_gettime64() - c0;
        {
          float b = (float)(uint32_t)(e - now - waited_us) * 0.001f;
          if(diag_test) diag_test_frame((uint32_t)(e - now - waited_us), picture_step_us);
          if(picture_steps) { last_step = (float)picture_step_us * 0.001f / picture_steps; step_ms += (last_step - step_ms) * 0.2f; }
          if(picture_steps > 1) b -= (float)picture_step_us * 0.001f * (picture_steps - 1) / picture_steps;     /* a picture that makes up for a late one says nothing about the place */
          last_ms = b; if(b > 40.0f) fresh = FRESH; else if(fresh) fresh--;
          { static float was; float c = b < was ? b : was; was = b; work_ms += (c - work_ms) * (c > work_ms ? 0.4f : 0.1f); }        /* loading at a cut is one slow picture */
          picture_steps = 0; picture_step_us = 0; }
        if(sent > worst) worst = sent;
        frame++;
        if(more_lines) {                                /* one picture later: all the lines at once are 0.35 ms */
            const uint64_t from = timer_us_gettime64();
            printf("STEP %s\n", drive_profile());
            printf("WORK %d us with one step, step %d us, far edge %d\n", (int)(work_ms * 1000.0f), (int)(step_ms * 1000.0f), (int)far_dist);
#ifdef _arch_dreamcast
            { static unsigned was; printf("PADS %u in %d pictures\n", pads_seen - was, more_lines); was = pads_seen; }
#endif
            more_lines = 0; rep += timer_us_gettime64() - from; if(rep > now) rep = now;       /* the serial port */
        }
        if(now - rep >= 1000000) {
            char s[64];
            int n = frame - f0;
            pvr_stats_t st;
            pvr_get_stats(&st);
            sprintf(s, "%s %4.1ffps cpu%4.1f gpu%4.1f %5dtri %3dkm", place, (double)(n * 1e6f / (float)(now - rep)), (double)(cpu * 0.001f / n), (double)(st.rnd_last_time * 1e-6f), tris, mode ? 0 : (int)drive_kmh());
            if(mode) note_text(s);
            printf("CT3DC: %s verts %d worst %d dropped %d resident %lu pending %d seg %d fail %d eye %d %d %d resets %d offroute %d attr %d ground %d hits %d pvrerr %lu late %lu music %d held %d step %luus cars %ld parts %d things %d people %d\n", s, sent, worst, dropped,
                   (unsigned long)resident, pend, seg, failed_reads, (int)eye[0], (int)eye[1], (int)eye[2], resets, (int)fsqrt(far_from_route), drive_attr(), drive_grounded(), drive_hits(), (unsigned long)pvr_err, (unsigned long)pvr_late, sound_ms(), sound_holds(),
                   (unsigned long)(steps > step0 ? step_us / (steps - step0) : 0), drive_cars() ? (long)((const Traffic *)drive_cars())->count : 0L, ntpart, nthing, npeople);
            more_lines = n;
            { const Traffic *tr = drive_cars();
              diag_sec_t q = { here, here == DIAG_STAGE ? place : city[ci], { (int)eye[0], (int)eye[1], (int)eye[2] }, worst, tris, dropped, pend, failed_reads, seg, mode ? 0 : (int)drive_kmh(), tr ? tr->count : 0, nthing, npeople,
                               (int)(steps > step0 ? step_us / (steps - step0) : 0), sound_ms(), sound_holds(), (int)pvr_err, (int)pvr_late,
                               { (int)pvr_kind[0], (int)pvr_kind[1], (int)pvr_kind[2], (int)pvr_kind[3], (int)pvr_kind[4], (int)pvr_kind[5] } };
              diag_second(&q); }
            step_us = 0; step0 = steps;
            far_from_route = 0;
            now = timer_us_gettime64();                 /* the serial port takes about 30 ms for these lines: not part of the frame rate */
            rep = now; f0 = frame; cpu = 0; worst = 0;
        }
    }
}
