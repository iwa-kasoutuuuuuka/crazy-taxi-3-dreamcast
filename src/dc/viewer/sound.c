#include <kos.h>
#include <dc/sound/sound.h>
#include "audio.h"
#include "sound.h"
#include "carsound.h"
#include "stage_sound.h"
#include "disc.h"
#include "readahead.h"
#include <math.h>
/* below LOW ms the disc thread refills the whole buffer in one go: few seeks, about 0.2 round trips per second */
#define LOW 2500
static mutex_t lock = MUTEX_INITIALIZER;        /* opening the music (main thread) against refilling it (disc thread) */
static aud_bank *drive, *hud, *engine, *extra, *say, *traffic, *rails;
static file_t say_file = FILEHND_INVALID, speech = FILEHND_INVALID;
static volatile uint32_t say_want, say_got, long_want, load_want;      /* line for the disc thread to load; loaded, to be started; stream to be opened; line to load without starting it */
static volatile int long_hold; static int say_h, spin, fount;      /* the stream waits for sound_begin; handles: line of say.vox, 0x50001, water */
static uint32_t fount_id;
static file_t music[2] = { FILEHND_INVALID, FILEHND_INVALID };      /* as in the original two streams take turns (1D2160): a song begins while the last 8 s of the one before are still playing */
static const int SONG[2] = { 0, AUD_SONG2 };                /* streams only for songs: 1 and 2 belong to movies, speech, crowds */
static int cur;                                             /* the newest song, 0 or 1 */
static volatile int ahead;                                  /* the newest song is open and filled (83CD1), it begins when the other one has OVERLAP left */
#define OVERLAP 7350                                        /* ms: 352800 samples of 48 kHz (83B5E) */
#define FADE 11025                                          /* 529200: from here the old song gets quieter (83ADC), silent at 3675 */
#define NOTHING (-2)
static uint32_t song_ms, fade_at, fade_ms;                  /* time the song has been heard; where it begins to fade to silence, 0 = never; how long that takes */
static int frozen;                                          /* the demonstration's song waits at its place while the city is loaded */
static int tick; static uint64_t tick_at;                   /* 0x60000 repeats: the original stops it one frame after it began (0x558DD) */
static volatile int song_want = NOTHING;                    /* for the disc thread: song that repeats, -1 = silence */
static volatile int waiting;
static int asked = NOTHING, mute;                  /* game thread: last sound_music; pause; a song opened now waits for sound_go */
static int on, music_set = 255, song_vol[2] = { 48, 48 }; /* setting of the player, levels of the songs being played */
static volatile int first;                                  /* the first song of a drive: 1 = chosen, 2 = the disc thread may open it */
static uint8_t list[9];                                     /* songs of this drive */
static int nlist, at, tries;
/* the original's music levels, of 255 (831A0, 83B73): 16 to 13 dB below a sound at full volume. first = the city's own song opens the drive */
static int level(int song, int first) { return song == 6 ? 58 : song >= 7 && song <= 9 ? (first ? 48 : 52) : song >= 2 && song <= 14 && song % 5 > 1 ? 40 : 48; }
/* In a drive the song is twice as loud (6 dB) as in the original, on the player's word that it was not heard well: the setting 7 is the original's 7 and 6 dB, about 3.5 is the
   original's 7, 8 is 7.2 dB above it. While somebody speaks it goes back by 3 dB (duck, 0..1) */
static float duck;
static int song_level(int vol) { return (vol * (aud_drive ? 2 : 1) * music_set + 127) / 255; }
static int music_vol(int s) {
    int v = mute || song_want != NOTHING ? 0 : (int)((float)song_level(song_vol[s]) * (1.f - .29f * duck) + .5f), left;
    if(fade_at && song_ms > fade_at) v = song_ms - fade_at < fade_ms ? v * (int)(fade_ms - (song_ms - fade_at)) / (int)fade_ms : 0;     /* 0x839CC */
    if(!v || nlist < 2 || !aud_stream_active(SONG[s]) || (left = aud_stream_left_ms(SONG[s])) >= FADE || left <= 0) return v;
    if(left >= OVERLAP) return v * left / FADE;             /* down to 2/3 when the next song begins */
    return left > OVERLAP / 2 ? v * 2 * (left - OVERLAP / 2) / (3 * OVERLAP / 2) : 0;
}

static int rd(void *user, uint32_t off, void *dst, uint32_t len) {
    file_t f = *(file_t *)user;
    return !(fs_seek(f, off, SEEK_SET) == (off_t)off && fs_read(f, dst, len) == (ssize_t)len);
}
static aud_bank *vox(const char *fn, file_t *f);
static aud_bank *bank(const char *fn) {
    file_t f = fs_open(fn, O_RDONLY);
    if(f == FILEHND_INVALID) return NULL;
    aud_bank *b = aud_bank_load(rd, &f);
    fs_close(f);
    return b;
}
void sound_init(void) {
    if(aud_init()) { printf("CT3DC: no sound\n"); return; }
    on = 1;
    say = vox("/cd/say.vox", &say_file);
}
void sound_banks(void) {
    if(!on || (drive && hud)) return;                       /* called twice: what the thread behind the logo could not read, lid open, main() reads now */
    if(!drive) drive = bank("/cd/drive.snd");
    if(!hud) hud = bank("/cd/hud.snd");
    printf("CT3DC: sound banks drive %d hud %d, sound RAM free %lu\n", !!drive, !!hud, (unsigned long)snd_mem_available());
}
static void stop_song(int s) {                              /* with the lock */
    if(music[s] == FILEHND_INVALID) return;
    aud_stream_close(SONG[s]); fs_close(music[s]); music[s] = FILEHND_INVALID;
}
static int plays(int s) { return aud_stream_active(SONG[s]); }
static void open_song(const char *fn, int vol, int early) { /* with the lock: on the other stream, the song before goes on */
    int s = plays(cur) ? cur ^= 1 : cur;                /* a stream that could not be opened is used again, the song before goes on */
    stop_song(s); song_vol[s] = vol; ahead = early;
    if((music[s] = fs_open(fn, O_RDONLY)) == FILEHND_INVALID || aud_stream_open(SONG[s], rd, &music[s], mute || song_want != NOTHING ? 0 : song_level(vol))) { printf("CT3DC: no music %s\n", fn); tries++; ahead = 0; } else { tries = 0; aud_stream_wait(SONG[s], waiting || ahead); if(!waiting && !ahead) aud_stream_wait(SONG[s], 0); }      /* asked again: sound_go or sound_frame may have come in between */
}
static void play_list(void) {                               /* with the lock: song number at of the list */
    char fn[24];
    int o = plays(cur) ? cur : cur ^ 1, early = plays(o) && aud_stream_left_ms(SONG[o]) > OVERLAP;
    sprintf(fn, "/cd/bgm%02d.str", list[at]);
    open_song(fn, level(list[at], !at && nlist != 9), early);
    printf("CT3DC: song %d of %d: %s\n", at + 1, nlist, fn);
}
void sound_scene(int car) {
    static int now = -2;
    char fn[40];
    if(!on) return;
    if(car == now) { if(car >= 0) carsound_init(drive, engine, car); return; }      /* sound_quiet may have stopped it: the ending with the same car */
    carsound_stop();
    if(engine) { aud_bank_free(engine); engine = NULL; }
    if((now = car) < 0) return;
    sprintf(fn, "/cd/%s", carsound_bank(car)); engine = bank(fn);
    if(!engine) printf("CT3DC: no %s\n", fn);
    carsound_init(drive, engine, car);
}
void sound_volume(int m, int e, int v) {
    int t = (e * 8 + 127) / 255 * 127 / 8 * 9 / 8;          /* 0x1C090: 70 at the setting 4 */
    carsound_track = t > 127 ? 127 : t; music_set = m; aud_effects = e; aud_voices = v; for(int s = 0; s < 2; s++) if(on) aud_stream_volume(SONG[s], music_vol(s));
}
void sound_mute(int m) { mute = m; }
void sound_music(int song) { if(on && song != asked) { asked = song; __sync_synchronize(); song_want = song; } }
void sound_freeze(void) { if(!on || !nlist) return; frozen = 1; aud_stream_freeze(SONG[0], 1); aud_stream_freeze(SONG[1], 1); }
void sound_song(void) { if(first == 1) first = 2; }
void sound_go(void) { if(!on) return; sound_song(); if(waiting) printf("CT3DC: music begins, %d ms ready\n", sound_ms()); waiting = 0; for(int s = 0; s < 2; s++) if(!ahead || s != cur) aud_stream_wait(SONG[s], 0); }
void sound_quiet(void) {                                 /* no music and no engine: the disc is free */
    if(!on) return;
    carsound_stop(); stage_sound_stop(); sound_place(0, 0);
    if(tick) { aud_stop(tick); tick = 0; }
    sound_spin(0); sound_fountain(-1, 0, NULL, NULL); for(int k = 0; k < 4; k++) sound_loop(k, 0, NULL, NULL, NULL, 0);
    mutex_lock(&lock);
    aud_drive = duck = 0; song_ms = fade_at = 0; frozen = 0; nlist = 0; first = 0; asked = -1; song_want = NOTHING; mute = waiting = ahead = 0;
    stop_song(0); stop_song(1);
    say_want = say_got = long_want = load_want = 0; long_hold = 0; aud_stream_close(1);
    if(speech != FILEHND_INVALID) { fs_close(speech); speech = FILEHND_INVALID; }
    mutex_unlock(&lock);
}
void sound_city(int city, int songs) {
    static uint8_t mix[9] = { 2, 3, 4, 7, 8, 9, 12, 13, 14 };       /* 1D2450: keeps its order from drive to drive */
    static uint32_t r;
    if(!on) return;
    if(songs == SOUND_DEMO && frozen && !waiting && plays(cur)) {       /* it began in the movie of the city: go on with it */
        frozen = 0; aud_stream_freeze(SONG[0], 0); aud_stream_freeze(SONG[1], 0);
        return;
    }
    mutex_lock(&lock);
    aud_drive = songs != SOUND_ENDING; duck = 0;       /* the ending is no drive: its long speech is a stream, which duck does not know, and keeps the original's distance to the song */
    song_ms = fade_at = 0; frozen = 0;
    if(songs == SOUND_DEMO || songs == SOUND_ENDING) {      /* 0x833F8, 0x834DF: samples of 48 kHz; 352800 and 480000 of them */
        static const uint32_t demo[3] = { 69127, 65599, 76999 }, ending[3] = { 113950, 114681, 116000 };
        fade_at = (songs == SOUND_DEMO ? demo : ending)[city % 3]; fade_ms = songs == SOUND_DEMO ? 7350 : 10000;
    }
    at = tries = 0; asked = song_want = NOTHING; mute = ahead = 0; waiting = 1;
    stop_song(0); stop_song(1);
    if(songs == SOUND_DEMO || songs == SOUND_ENDING) { nlist = 1; list[0] = (uint8_t)(city * 5 + (songs == SOUND_DEMO ? 2 : 5)); }     /* 1170F, 24EB5 */
    else if(songs >= 0 && songs < SOUND_SHUFFLE) { nlist = 3; for(int i = 0; i < 3; i++) list[i] = (uint8_t)(songs * 5 + 2 + i); }     /* 83CFB */
    else {
        r ^= (uint32_t)timer_us_gettime64();
        for(int i = 0; i < 14; i++) {                       /* 83659 */
            r = r * 1664525u + 1013904223u; int a = (r >> 16) % 9;
            r = r * 1664525u + 1013904223u; int b = (r >> 16) % 9;
            uint8_t t = mix[a]; mix[a] = mix[b]; mix[b] = t;
        }
        nlist = 9; memcpy(list, mix, 9);
    }
    if(songs >= 0) first = 1; else { first = 0; play_list(); }      /* the drive begins without waiting for its song: sound_song */
    mutex_unlock(&lock);
}
static int song_over(void) {                                /* time to open the next one: 11 s before the end when there is a list (83CD1; sound_frame lets it begin 7.35 s before), at the end when one song repeats */
    if(!nlist || first || tries >= nlist) return 0;                  /* all files missing: silence */
    if(!plays(cur)) return 1;
    return nlist > 1 && !plays(cur ^ 1) && aud_stream_left_ms(SONG[cur]) <= FADE;
}
static int low(int s) { s = SONG[s]; return aud_stream_active(s) && aud_stream_ms(s) < LOW && aud_stream_left_ms(s) > aud_stream_ms(s); }      /* nothing to read any more at the end of a song */
/* Stream 1 has three users: long speech (this thread), movies and the crowd (main thread, from RAM). Only the one that opened it may fill it:
   two at once count wrongly and never end */
static int speech_low(void) { return speech != FILEHND_INVALID && aud_stream_active(1) && aud_stream_ms(1) < 1500; }
void sound_io(void (*between)(void)) {
    if(!on || disc_lost()) return;
    mutex_lock(&lock);
    if(long_want) {
        char fn[32];
        uint32_t id = long_want;                            /* cleared last: sound_talking looks at it */
        sprintf(fn, "/cd/x%08x.str", (unsigned)id);
        aud_stream_close(1);
        if(speech != FILEHND_INVALID) fs_close(speech);
        if((speech = fs_open(fn, O_RDONLY)) == FILEHND_INVALID || aud_stream_open(1, rd, &speech, CARSOUND_2D * aud_voices / 255)) printf("CT3DC: no speech %s\n", fn);
        else aud_stream_wait(1, long_hold > 0);                 /* sound_frame lets it go once more: sound_begin may have come just now */
        __sync_bool_compare_and_swap(&long_want, id, 0);
    }
    if(speech_low()) while(aud_stream_fill(1) > 0) ;
    if(say_want) { uint32_t id = say_want; if(!aud_vox_load(say, id)) say_got = id; else printf("CT3DC: line %x not loaded\n", (unsigned)id); __sync_bool_compare_and_swap(&say_want, id, 0); }
    if(load_want) { uint32_t id = load_want; load_want = 0; if(aud_vox_load(say, id)) printf("CT3DC: line %x not loaded\n", (unsigned)id); }
    int want = song_want;
    if(want != NOTHING) {
        nlist = 0; first = 0; waiting = ahead = 0; stop_song(0); stop_song(1); song_ms = fade_at = 0; aud_drive = 0;
        if(want >= 0) {
            list[0] = (uint8_t)want; at = tries = 0; nlist = 1; play_list();
            if(tries && want != 1) { list[0] = 1; tries = 0; play_list(); }       /* a disc without bgm00, 06, 11 */
        }
        __sync_bool_compare_and_swap(&song_want, want, NOTHING);       /* another wish in the meantime: next time */
    }
    if(first == 2) { first = 0; play_list(); }
    if(song_over()) { if((tries || plays(cur) || !aud_stream_cut(SONG[cur])) && ++at >= nlist) at = 0; play_list(); }       /* broken off: that song again, not the next */
    for(int s = 0; s < 2; s++) if(low(s)) while(aud_stream_fill(SONG[s]) > 0) between();
    mutex_unlock(&lock);
}
static int roof;
void sound_place(int over, int under) { roof = over; if(on) aud_room(under ? 2 : over ? 1 : 0); }        /* 0x84384 */
static void car(carsound_in *c, const drive_info_t *d) {
    c->rpm = d->rpm; c->speed = d->speed; c->brake = d->brake; c->vel = sqrtf(d->vel[0] * d->vel[0] + d->vel[1] * d->vel[1] + d->vel[2] * d->vel[2]);
    c->slipF = d->slip[0]; c->slipR = d->slip[1]; c->state = d->state; c->gear = d->gear; c->dash = d->dash; c->hop = d->hop;
    c->yaw = d->rot[1]; c->roll = d->rot[2]; c->heading = d->heading; c->hit = d->knock;
    memcpy(c->attr, d->attr, sizeof(c->attr)); c->roof = roof;
}
void sound_step(const drive_info_t *d, int water) {
    carsound_in c;
    if(!on) return;
    memset(&c, 0, sizeof(c)); c.steps = 1; c.water = water; car(&c, d);
    carsound_step(&c);
}
void sound_frame(const drive_info_t *d, unsigned hit, int steps) {
    static uint64_t was;
    carsound_in c;
    uint64_t now = timer_ms_gettime64();
    if(!on) return;
    if(nlist && !waiting && !frozen && plays(cur)) song_ms += now - was < 100 ? (uint32_t)(now - was) : 100;
    { float s = now - was < 100 ? (float)(uint32_t)(now - was) : 100.f; duck += aud_drive && aud_speaking() ? s * .01f : s * -.002f; duck = duck < 0 ? 0 : duck > 1 ? 1 : duck; }      /* down in .1 s, up in .5 s */
    was = now;
    if(!d) for(int k = 0; k < 4; k++) sound_loop(k, 0, NULL, NULL, NULL, 0);
    if(!d && fount) { aud_stop(fount); fount = 0; }         /* menus and results after a stage in a city */
    if(tick && now - tick_at >= 16) { aud_stop(tick); tick = 0; }
    if(ahead && !waiting && !frozen && (!plays(cur ^ 1) || aud_stream_left_ms(SONG[cur ^ 1]) <= OVERLAP)) { ahead = 0; __sync_synchronize(); aud_stream_wait(SONG[cur], 0); }      /* 83B5E */
    for(int s = 0; s < 2; s++) aud_stream_volume(SONG[s], music_vol(s));       /* pause, end of a song; no command while nothing changes */
    aud_update();
    if(say_got) { say_h = aud_play(say, say_got, CARSOUND_2D, 128, 256, AUD_STEAL); say_got = 0; }
    if(long_hold < 0) { aud_stream_wait(1, 0); if(!long_want && !aud_stream_active(1)) long_hold = 0; }
    memset(&c, 0, sizeof(c));
    c.paused = !d;
    c.steps = d ? steps : 1;
    if(d) { car(&c, d); c.hit = hit; }
    carsound_frame(&c);
}
void sound_play(unsigned id) {
    static unsigned missing;
    aud_bank *b[4] = { drive, hud, id >> 16 ? engine : NULL, extra };      /* the banks of the bicycle, the baby car and the horse also have their cheers */
    int h = 0;
    if(!on) return;
    for(int i = 0; i < 4 && !h; i++) h = aud_play(b[i], id, CARSOUND_2D, 128, 256, AUD_STEAL);
    if(!h && id != missing) { missing = id; printf("CT3DC: no sound %x\n", id); }
    if(id == 0x60000) { tick = h; tick_at = timer_ms_gettime64(); }
}
void sound_at(unsigned id, const float pos[3], const float ear[3], float rot[3][3]) {
    int vol, pan;
    if(!on) return;
    carsound_3d(pos, ear, rot, &vol, &pan);
    aud_play(id >> 16 == 10 ? rails : traffic, id, vol, pan, 256, AUD_STEAL);
}
void sound_horn(unsigned id, const float pos[3], const float ear[3], float rot[3][3], int pitch) {     /* 0x39FF5: louder with the square of the distance */
    int vol, pan;
    float x = pos[0] - ear[0], z = pos[2] - ear[2], v = 1.0f - (x * x + z * z) * 2.777778e-8f;
    if(!on || v <= 0.0f) return;
    carsound_3d(pos, ear, rot, &vol, &pan);
    aud_play(rails, id, (int)(255.0f * v), pan, pitch, AUD_STEAL);
}
void sound_traffic(int want) {
    if(!on || !want == !traffic) return;
    if(!want) { aud_bank_free(traffic); traffic = NULL; return; }
    traffic = bank("/cd/traf.snd");
    printf("CT3DC: sounds of the traffic %d\n", !!traffic);
}
int sound_traffic_there(void) { return traffic != NULL; }
void sound_rail(int city) {
    static const char *const fn[3] = { "/cd/railac.snd", "/cd/raillv.snd", "/cd/railsa.snd" };
    if(!on) return;
    for(int k = 0; k < 4; k++) sound_loop(k, 0, NULL, NULL, NULL, 0);
    aud_bank_free(rails); rails = NULL;
    if(city < 0 || city > 2 || (rails = bank(fn[city]))) return;
    sound_scene(-1); rails = bank(fn[city]);                /* no piece that large: the engine is in the middle. The caller loads it again behind this bank */
    printf("CT3DC: rail sounds %d in the second try\n", !!rails);
}
void sound_loop(int k, unsigned id, const float pos[3], const float ear[3], float rot[3][3], int pitch) {
    static struct { unsigned id; int h; } L[4];
    int vol, pan;
    if(!on) return;
    if(L[k].id != id && L[k].h) { aud_stop(L[k].h); L[k].h = 0; }
    L[k].id = id;
    if(!id) return;
    carsound_3d(pos, ear, rot, &vol, &pan);
    if(!L[k].h || !aud_playing(L[k].h)) { if(!(L[k].h = aud_play(drive, id, vol, pan, pitch, 0))) L[k].h = aud_play(rails, id, vol, pan, pitch, 0); }
    else { aud_volume(L[k].h, vol); aud_pan(L[k].h, pan); }
}
int sound_say(unsigned id) {
    if(!on || !aud_has(say, id)) return 0;
    say_want = id;
    return 1;
}
void sound_say_now(unsigned id) {
    if(!on || !aud_has(say, id)) return;
    mutex_lock(&lock);
    say_want = say_got = 0;
    if(!aud_vox_load(say, id)) aud_play(say, id, CARSOUND_2D, 128, 256, AUD_STEAL);
    mutex_unlock(&lock);
}
void sound_long(unsigned id) { if(on) { long_hold = 0; long_want = id; } }
void sound_ready(unsigned id) {
    if(!on) return;
    if(aud_has(say, id)) load_want = id; else { long_hold = 1; __sync_synchronize(); long_want = id; }
}
void sound_begin(unsigned id) { if(on && !sound_say(id)) { if(long_hold <= 0) long_want = id; long_hold = -1; } }
void sound_hush(void) {
    if(!on) return;
    mutex_lock(&lock);
    say_want = say_got = long_want = load_want = 0; long_hold = 0; aud_stop(say_h);
    if(speech != FILEHND_INVALID) { aud_stream_close(1); fs_close(speech); speech = FILEHND_INVALID; }
    mutex_unlock(&lock);
}
int sound_level(void) { return aud_voices > aud_effects ? 255 * aud_effects / aud_voices : 255; }      /* 0x81E60 */
int sound_talking(void) { return on && (say_want || say_got || long_want || aud_playing(say_h) || (speech != FILEHND_INVALID && long_hold <= 0 && aud_stream_active(1))); }
void sound_also(unsigned id) { if(on) aud_play(say, id, CARSOUND_2D, 128, 256, AUD_STEAL); }
void sound_cheer(int want) { if(!on || (!want && !extra)) return; aud_bank_free(extra); extra = want ? bank("/cd/ride.snd") : NULL; if(want && !extra) printf("CT3DC: no ride.snd\n"); }
int sound_turn(void) { return on && nlist ? aud_stream_turn(SONG[cur]) : -1; }
void sound_spin(int want) { if(!on || !want == !spin) return; if(want) spin = aud_play(drive, 0x50001, CARSOUND_2D, 128, 256, AUD_STEAL); else { aud_stop(spin); spin = 0; } }
void sound_result(int want) { if(!on) return; if(want) sound_rail(-1); aud_bank_free(extra); extra = want ? bank("/cd/result.snd") : NULL; if(want && !extra) printf("CT3DC: no result.snd\n"); }
/* 0x2FAB0 ac, 0x30360 lv: 0x90002 without a place; 0x30D20 sa: 0x90000 at the nearest of four. Up to 2000 away, height does not count; volume 1 - (d/2000)^2 */
void sound_fountain(int city, int layer, const float ear[3], float rot[3][3]) {
    static const struct { uint32_t id; int n; float at[4][3]; } F[3] = {
        { 0x90002, 1, { { -14210, 0, -3610 } } }, { 0x90002, 1, { { -825, 0, -3320 } } },       /* 1C4030, 1C55A8 */
        { 0x90000, 4, { { 1270, 3, -3550 }, { 1270, 3, -4550 }, { -7060, 53, -2400 }, { 1025, -77, 520 } } } };      /* 1C561C */
    float best = 4e6f; int k = -1, vol, pan = 128;
    if(!on) return;
    if(city >= 0 && city < 3 && !(city == 2 && layer)) for(int i = 0; i < F[city].n; i++) {
        float x = ear[0] - F[city].at[i][0], z = ear[2] - F[city].at[i][2], d = x * x + z * z;
        if(d < best) { best = d; k = i; }
    }
    if(k < 0) { if(fount) aud_stop(fount); fount = 0; return; }
    vol = 255;
    if(city == 2) carsound_3d(F[2].at[k], ear, rot, &vol, &pan);
    vol = (int)((float)vol * (1.f - best * 2.5e-7f));
    if(!fount || fount_id != F[city].id || !aud_playing(fount)) { if(fount) aud_stop(fount); fount_id = F[city].id; fount = aud_play(drive, fount_id, vol, pan, 256, 0); }
    else { aud_volume(fount, vol); aud_pan(fount, pan); }
}
void sound_bank(const char *fn) { if(!on) return; if(fn) { sound_rail(-1); sound_traffic(0); } aud_bank_free(extra); extra = fn ? bank(fn) : NULL; if(fn && !extra) printf("CT3DC: no %s\n", fn); }
static aud_bank *vox(const char *fn, file_t *f) {       /* stays open: lines are read one by one */
    if((*f = fs_open(fn, O_RDONLY)) == FILEHND_INVALID) return NULL;
    aud_bank *b = aud_vox_open(rd, f);
    if(!b) { fs_close(*f); *f = FILEHND_INVALID; }
    return b;
}
static aud_bank *kept;
static void *voice_room(size_t n) { void *p = ra_claim(n); return p ? p : ra_spare(n, 1536 * 1024); }       /* the streets of the city come first */
static void voice_free(void *p) { if(!ra_lend(p)) free(p); }
void sound_voices(const char *driver, aud_bank **pass, aud_bank **drv) {
    static file_t fp = FILEHND_INVALID, fdrv = FILEHND_INVALID;
    static aud_bank *bp, *bd;
    static const char *now;
    char fn[40];
    if(on && !bp) {
        bp = vox("/cd/pass.vox", &fp);
        kept = bp;
        printf("CT3DC: lines for RAM: %d bytes\n", aud_vox_keep(bp, 0x1010000, 0x103FFFF, voice_room, voice_free));     /* announcer and street: they are said at once or not at all. Read during the countdown of every drive */
    }
    if(on && driver != now) {
        if(bd) { aud_bank_free(bd); fs_close(fdrv); }
        snprintf(fn, sizeof(fn), "/cd/%s", driver); bd = vox(fn, &fdrv); now = driver;
    }
    *pass = bp; *drv = bd;
}
int sound_voices_more(int go) { return on ? aud_vox_more(kept, go) : 0; }
void sound_voices_drop(void) { if(on) aud_vox_drop(kept); }
int sound_low(void) { return on && (first == 2 || song_want != NOTHING || say_want || long_want || load_want || speech_low() || low(0) || low(1) || song_over()); }
int sound_ms(void) { return aud_stream_ms(SONG[cur]); }
int sound_holds(void) { return (int)aud_underruns; }
