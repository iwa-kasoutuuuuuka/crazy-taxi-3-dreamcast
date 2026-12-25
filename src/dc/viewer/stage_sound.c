/* stage_sound.c - see stage_sound.h. Addresses are those of default.xbe */
#include <kos.h>
#include <dc/sound/sound.h>
#include <malloc.h>
#include "audio.h"
#include "sound.h"
#include "carsound.h"
#include "stage_sound.h"
#include "readahead.h"
#define ST(s) (1u << (s))
#define BANK_STAGES (ST(1) | ST(2) | ST(3) | ST(4) | ST(6) | ST(7) | ST(10) | ST(17))
#define CROWD_STAGES (ST(1) | ST(2) | ST(4) | ST(5) | ST(7))       /* 69F3A */
#define STORM 3                                             /* 1-D: only the tornado, in a small file: traf.snd has to fit too */
#define HUM 0x3010000u
enum { LONG = 1, CHEER = AUD_CHEER, CHEERS = 5, LOOPS = 4 };        /* streams: LONG = crowd or UFO, CHEER; 0 is the music, 1 also belongs to the movies */
typedef struct { uint8_t *p; uint32_t n; } file;
static aud_bank *bank;
static file lng, cheers[CHEERS];
static int stage = -1, crowd, over, leaps, asked = -1;      /* crowd: its volume 0..255, 0 = silent */
static CxLoop want[LOOPS];
static int nwant;
static struct { uint32_t id; int h; } loop[LOOPS];
static const CxGame *game;
static int count_was;                                       /* CxGame.counter during the countdown, else 0 */
static int live;                                            /* a stage is running: only then are the streams 1 and 2 ours */

static int rd_disc(void *u, uint32_t off, void *dst, uint32_t len) { file_t f = *(file_t *)u; return !(fs_seek(f, off, SEEK_SET) == (off_t)off && fs_read(f, dst, len) == (ssize_t)len); }
static int rd_ram(void *u, uint32_t off, void *dst, uint32_t len) { const file *f = u; if(off > f->n || len > f->n - off) return -1; memcpy(dst, f->p + off, len); return 0; }
static void drop(file *f) { if(f->p && !ra_lend(f->p)) free(f->p); f->p = NULL; f->n = 0; }
static void take(file *f, const char *fn) {
    file_t h;
    if(f->p) return;
    if((h = fs_open(fn, O_RDONLY)) != FILEHND_INVALID) {
        size_t n = fs_total(h);
        uint8_t *p = ra_spare(n, 0);
        if(!p) p = ra_claim(n);                                 /* the place for the large files of a city: a course of its own needs little of it */
        if(!p) p = memalign(32, n);
        if(p && fs_read(h, p, n) == (ssize_t)n) { f->n = n; __asm__ volatile("" ::: "memory"); f->p = p; } else if(p && !ra_lend(p)) free(p);      /* the cheers come while the stage runs: not to be seen half read */
        fs_close(h);
    }
    if(!f->p) printf("CT3DC: no %s\n", fn);
}
void stage_sound_stop(void) {
    for(int i = 0; i < LOOPS; i++) { if(loop[i].id) aud_stop(loop[i].h); loop[i].id = 0; }
    if(live) { aud_stream_close(LONG); aud_stream_close(CHEER); }
    live = nwant = crowd = count_was = 0; asked = -1;
}
static int had_crowd, small, more, tries;
#ifndef CT3_HOST
int stage_sound_needs(int s) {
    unsigned b = s >= 0 && s < 32 ? ST(s) : 0;
    return (b & BANK_STAGES && (!bank || small != (s == STORM)) ? 1 : 0) | (b & CROWD_STAGES && !(had_crowd && lng.p) ? 2 : 0);
}
int stage_sound_more(int go) {
    char fn[32];
    if(go && more) { int i = CHEERS - more; snprintf(fn, sizeof(fn), "/cd/x0304000%d.str", i); take(&cheers[i], fn); if(cheers[i].p || ++tries > 4) { more--; tries = 0; } }      /* the disc or the memory: once more with the next call */
    return more;
}
#endif
void stage_sound_load(int s) {
    unsigned b = s >= 0 && s < 32 ? ST(s) : 0;
    int c = (b & CROWD_STAGES) != 0;
    stage_sound_stop();
    if((!(b & BANK_STAGES) || small != (s == STORM)) && bank) { aud_bank_free(bank); bank = NULL; }
    if(!c || !had_crowd) drop(&lng);
    if(!c) for(int i = 0; i < CHEERS; i++) drop(&cheers[i]);
    had_crowd = c; stage = s;
    aud_vox_wide(!c);
    if(b & BANK_STAGES && !bank) {
        file_t f = fs_open((small = s == STORM) ? "/cd/crazy1d.snd" : "/cd/crazyx.snd", O_RDONLY);
        if(f != FILEHND_INVALID) { bank = aud_bank_load(rd_disc, &f); fs_close(f); }
        printf("CT3DC: stage sounds %d\n", bank != NULL);
    }
    more = c ? CHEERS : 0; tries = 0;
    if(c) take(&lng, "/cd/x03020000.str"); else if(s == 6) take(&lng, "/cd/x03010000.str");
}

/* one-shot sounds; all of them have a place in the original. Those that begin when the car touches something: volume at that distance */
static void shot(uint32_t id) {
    static const uint8_t near_vol[10] = { 0, 196, 0, 0, 0, 200, 150, 0, 155, 171 };
    static const float lane[7][3] = { { 0, 60, -2130 }, { -2000, 110, -3250 }, { -1990, 160, -5460 }, { -3910, 210, -6565 }, { -2825, 260, -8485 }, { -4710, 310, -9565 }, { -1500, 360, -11555 } };     /* 1CC7E8 */
    static const float mound[3] = { 0, 45, -1301 };         /* 684DC */
    uint32_t n = id & 0xffff;
    int vol = n < 10 ? near_vol[n] : 0, pan = 128;
    const float *at = n == 2 ? mound : (n == 3 || n == 4) && game->group >= 0 && game->group < 7 ? lane[game->group] : NULL;
    if(id >> 16 != 0x300) return;                           /* loops: cxo_loops */
    if(at) { float p[3], r[3][3]; drive_pose(p, r); carsound_3d(at, p, r, &vol, &pan); }
    aud_play(bank, id, vol ? vol : CARSOUND_2D, pan, 256, AUD_STEAL);
}
/* 0x61350: how many are left to go, 180 steps after the number went down: 1-I 2-I (who = 0), 3-B (1), S-S (2) */
static int say_was, say_t, check_n, check_t, check_d;
static void say_left(int who, int left) {
    static const uint8_t last[5] = { 0xa5, 0xa4, 0xa3, 0xa2, 0xa1 }, five[3][5] = { { 0x15, 0, 0, 0, 0 }, { 0x15, 0x51, 0x50, 0x4f, 0x4e }, { 0x15, 0x14, 0x13, 0x12, 0 } };       /* 10 15 20 25 30 */
    uint32_t n = 0;
    if(left < say_was) { say_was = left; say_t = 180; }
    if(say_t < 0 || --say_t) return;
    if(left > 0 && left <= 5) n = last[left - 1]; else if(left >= 10 && left <= 30 && left % 5 == 0) n = five[who][left / 5 - 2];
    if(n) sound_say(0x1010000 | n);
}
/* 0x66400, 0x64770: 3-A, CHECK POINT and 90 steps later how far ahead or behind */
static void say_point(const CxOut *x) {
    int n = 0;
    for(int k = 0; k < 6; k++) if(x->sector[k] >= 0) { n++; if(n > check_n) check_d = x->sector[k] - x->sector_goal[k]; }
    if(n > check_n) { sound_say(0x10100a6); check_t = 90; } else if(check_t > 0 && !--check_t)
        sound_say(check_d < -1200 ? 0x10100a7 : check_d < -600 ? 0x10100a8 : check_d < 0 ? 0x10100a9 : check_d < 600 ? 0x10100aa : check_d < 1200 ? 0x10100ab : 0x10100ac);
    check_n = n;
}
void stage_sound_step(const CxGame *g, const CxOut *x, const GameOut *o) {
    static const float far_z[3] = { -2097, -5097, -7097 };  /* 1A2654.. */
    float p[3], r[3][3];
    live = 1; game = g; drive_pose(p, r);
    /* the first step of a round, also of one more try: CX_READY itself is never seen here, cx_step2 leaves it in its first step */
    if(!g->phase && g->counter > count_was) { crowd = over = leaps = nwant = 0; asked = -1; say_was = x->left; say_t = -1; check_n = check_t = 0; }
    count_was = g->phase ? 0 : g->counter;
    if(x->state == CX_RUN) { if(stage == 8 || stage == 20 || stage == 23 || stage == 24) say_left(stage < 23 ? 0 : stage - 22, x->left); if(stage == 22) say_point(x); }
    if(stage >= 0 && stage < 32 && ST(stage) & CROWD_STAGES && !over) {
        if(!crowd) crowd = 70;                              /* 81970 */
        if(stage == 5) {                                    /* 621B0: 1-F, louder down the field */
            crowd = 70 + (int)(fabsf(p[2]) * .02f);
            if(leaps < 3 && p[2] < far_z[leaps]) asked = leaps++;
        }
        for(int i = 0; i < o->nsound; i++) switch(o->sound[i]) {
            case 0x3000001: crowd = (17 - x->left) * 10; asked = x->left <= 0 ? 2 : x->left < 5 ? 1 : 0; break;             /* 65652 */
            case 0x3000005: crowd = (x->value * 5 + 35) * 2; asked = x->value < 4 ? 0 : x->value < 8 ? 1 : 2; break;        /* 62577 */
            case 0x3000006: crowd = 100; asked = 1; break;                                                                  /* 64C0C */
            case 0x3000008: crowd = (x->left * 5 + 35) * 2; asked = x->left < 5 ? 2 : x->left < 10 ? 1 : 0; break;          /* 66F59 */
        }
        if(x->state == CX_CLEAR && x->frames == 1) asked = 3;                       /* 6995B */
        if(x->state == CX_FAIL && x->frames == 0x3d) asked = 4;                     /* 69480 */
        if((x->state == CX_CLEAR && x->frames > 0x96) || (x->state == CX_FAIL && x->frames > 0xb4)) { over = 1; crowd = 0; asked = -1; aud_stream_close(LONG); aud_stream_close(CHEER); }
        if(crowd > 255) crowd = 255;
    }
    for(int i = 0; i < o->nsound; i++) if(o->sound[i] >> 24 == 3) shot(o->sound[i]);
    nwant = g->ob ? cxo_loops(g->ob, p, want, LOOPS) : 0;
    if(stage == STORM) { want[0] = (CxLoop){ 0x3010003, { 0, 2800, -16000 } }; nwant = 1; }     /* 31D50: the tornado of 1-D */
}
static void feed(int s, file *f, int vol, int pan) {        /* begins, or begins again after a stall */
    if(!aud_stream_active(s)) { if(!f->p || aud_stream_open(s, rd_ram, f, vol)) return; }
    aud_stream_pan(s, pan); aud_stream_volume(s, vol);
    while(aud_stream_fill(s) > 0) ;                         /* copies from RAM */
}
void stage_sound_frame(const drive_info_t *d) {
    static int cheer_on, muted;
    float p[3], r[3][3];
    int used[LOOPS] = { 0 }, lvol = crowd * CARSOUND_2D / 255, lpan = 128, vol, pan;
    if(!live || stage < 0) return;
    if(!d) {                                                /* 81A30 stops everything, 81AE0 goes on. Streams run on silently */
        for(int i = 0; i < LOOPS; i++) { if(loop[i].id) aud_stop(loop[i].h); loop[i].id = 0; }
        for(int s = LONG; s <= CHEER; s++) if(aud_stream_active(s)) { if(!muted) aud_stream_volume(s, 0); while(aud_stream_fill(s) > 0) ; }
        muted = 1; return;
    }
    muted = 0;
    drive_pose(p, r);
    for(int i = 0; i < nwant; i++) {
        int k, q = -1;
        carsound_3d(want[i].pos, p, r, &vol, &pan);
        if(want[i].id == HUM) { lvol = vol; lpan = pan; continue; }        /* 4.8 s: too long for one effect */
        for(k = 0; k < LOOPS; k++) if(!used[k]) { if(loop[k].id == want[i].id) break; if(!loop[k].id && q < 0) q = k; }
        if(k == LOOPS && (k = q) < 0) continue;
        used[k] = 1;
        if(!loop[k].id || !aud_playing(loop[k].h)) { loop[k].h = aud_play(bank, want[i].id, vol, pan, 256, 0); loop[k].id = loop[k].h > 0 ? want[i].id : 0; }
        else { aud_volume(loop[k].h, vol); aud_pan(loop[k].h, pan); }
    }
    for(int k = 0; k < LOOPS; k++) if(loop[k].id && !used[k]) { aud_stop(loop[k].h); loop[k].id = 0; }
    if(!over) feed(LONG, &lng, lvol * aud_effects / 255, lpan);        /* runs silently from the countdown on: filling the ring for the first time takes a while */
    vol = CARSOUND_2D * aud_effects / 255;
    if(asked >= 0) { aud_stream_close(CHEER); cheer_on = asked; asked = -1; feed(CHEER, &cheers[cheer_on], vol, 128); }        /* the new cheer replaces the old one */
    else if(aud_stream_active(CHEER)) feed(CHEER, &cheers[cheer_on], vol, 128);
}
