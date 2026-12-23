#ifndef SOUND_H
#define SOUND_H
/* Music and effect banks for the viewer, on top of audio.c (docs/AUDIO.md). The PC build has no sound. */
#include "drive.h"
#define SOUND_SHUFFLE 3
#define SOUND_DEMO (-1)
#define SOUND_ENDING (-2)
#ifdef CT3_HOST
#define sound_init() ((void)0)
#define sound_banks() ((void)0)
#define sound_city(c, b) ((void)(c), (void)(b))
#define sound_scene(c) ((void)(c))
#define sound_io(f) ((void)(f))
#define sound_frame(d, h, n) ((void)(d), (void)(h), (void)(n))
#define sound_step(d, w) ((void)(d), (void)(w))
#define sound_place(r, u) ((void)(r), (void)(u))
#define sound_fade(n) ((void)(n))
#define sound_freeze() ((void)0)
#define sound_traffic(n) ((void)(n))
#define sound_at(id, p, e, r) ((void)(id), (void)(p), (void)(e), (void)(r))
#define sound_say_now(id) ((void)(id))
#define sound_low() 0
#define sound_quiet() ((void)0)
#define sound_music(n) ((void)(n))
#define sound_go() ((void)0)
#define sound_mute(n) ((void)(n))
#define sound_volume(m, e, v) ((void)(m), (void)(e), (void)(v))
#define sound_play(id) ((void)(id))
static inline int sound_say(unsigned id) { (void)id; return 0; }
#define sound_long(id) ((void)(id))
#define sound_ready(id) ((void)(id))
#define sound_begin(id) ((void)(id))
#define sound_hush() ((void)0)
#define sound_talking() 0
#define sound_level() 255
#define sound_also(id) ((void)(id))
#define sound_cheer(n) ((void)(n))
#define sound_turn() (-1)
#define sound_spin(n) ((void)(n))
#define sound_result(n) ((void)(n))
#define sound_fountain(c, l, p, r) ((void)(c), (void)(l), (void)(p), (void)(r))
#define sound_bank(fn) ((void)(fn))
#define sound_rail(c) ((void)(c))
#define sound_horn(id, p, e, r, q) ((void)(p), (void)(e), (void)(r))
#define sound_loop(k, id, at, ear, r, q) ((void)(id), (void)(at), (void)(ear), (void)(r))
#define sound_voices_more(go) 0
#define sound_voices_drop() ((void)0)
#define sound_song() ((void)0)
#define sound_traffic_there() 0
#define sound_voices(f, p, d) ((void)(f), *(p) = *(d) = NULL)
#define sound_ms() 0
#define sound_holds() 0
#else
void sound_init(void);
void sound_banks(void);             /* after sound_init, before the first sound: loads the 1.6 MB of effects; without the files the game stays silent */
void sound_scene(int car);          /* engine sounds of car 0..14; -1 = none */
void sound_volume(int music, int effects, int voices);      /* settings of the player, 0..255 each */
void sound_quiet(void);                 /* before a movie and before loading: while nobody calls sound_frame the last 1.4 s of the music would repeat */
/* what plays when, in the original: docs of the calls of 0x831A0.  Title and results: nothing.  Main menu and the lists under it: 0.  Choice of the driver for a city: 1, 6, 11.
   Driving: the song is made ready while loading and begins with the control over the car (0x57509), stops 150 steps after TIME UP (0x57734), is silent but runs on in the pause (0x84630) */
void sound_music(int song);         /* game thread, may be called every frame: that song again and again, -1 = silence. At once silent, the disc thread does the rest */
void sound_go(void);                /* begins what sound_city made ready */
void sound_fade(int ms);            /* the music gets silent in that time and stays so until the next sound_city, sound_quiet or change of sound_music. Go on calling sound_frame */
void sound_freeze(void);            /* before loading, instead of sound_quiet: sound_city(.., SOUND_DEMO) afterwards goes on with the song at the same place (up to 12 s) */
void sound_mute(int on);            /* the music runs on unheard. Every frame */
/* driving music of city 0 ac, 1 lv, 2 sa.  songs = setting of that city (prog_opt()->bgm): 0 THE OFFSPRING, 1 SILVER BULLIT, 2 BAD RELIGION: its three
   songs in turn, again and again; 3 = all nine in random order.  It waits for sound_go. SOUND_DEMO: the song of the city's demonstration, SOUND_ENDING: of its ending (docs/MISC.md B) */
void sound_city(int city, int songs);
void sound_io(void (*between)(void));       /* disc thread, between two city reads. between: called after every 64 KB of a song, for what cannot wait until its buffer is full */
void sound_place(int roof, int under);       /* before sound_step: 0x2234E0 bit 0, something is above the car: its own noise of the road, reverb; under: below the surface of water */
void sound_step(const drive_info_t *d, int water);     /* game thread, after every 1/60 s step: gears, hops, hits, tyres; water: the car is below the surface */
/* game thread, once per frame: car (NULL = not driving), its hit flags of all steps since the last call, number of those steps */
void sound_frame(const drive_info_t *d, unsigned hit, int steps);
void sound_play(unsigned id);       /* original number, not voices */
void sound_traffic(int on);         /* loads or frees traf.snd: hits against other cars, 150 KB: cities and the stages with cars. It does not fit beside crazyx.snd: free that first */
void sound_at(unsigned id, const float pos[3], const float ear[3], float rot[3][3]);    /* one of these at a place; ear and rot: drive_pose */
void sound_horn(unsigned id, const float pos[3], const float ear[3], float rot[3][3], int pitch);      /* of the ship: heard up to 6000 away */
void sound_say_now(unsigned id);    /* the same line, read by this thread: just before loading, while nobody uses the disc */
int  sound_say(unsigned id);        /* announcer line of say.vox, heard as soon as the disc thread has read it. 0 = not one of them */
void sound_long(unsigned id);       /* long line, streamed from x<number>.str on top of the music */
void sound_ready(unsigned id);      /* the class on the result screen: brings the line in (say.vox or x<number>.str) but does not say it */
void sound_begin(unsigned id);      /* says it; without sound_ready a little later */
void sound_hush(void);              /* 0x82360(4): stops the announcer */
int  sound_talking(void);           /* 1 = he speaks or is about to */
int  sound_level(void);             /* volume of vo_noise: the setting of the effects for a sound that is played as a line */
void sound_also(unsigned id);       /* a line sound_ready has brought in, at once and together with another one */
void sound_cheer(int on);           /* loads or frees ride.snd, 51 KB, for sound_play: the calls of the vehicles in the menu. Like sound_result beside traf.snd, in the room of the engine */
int  sound_turn(void);              /* place in the loop of the song, 0..65535, -1 = silence */
void sound_spin(int on);            /* 0x50001, the wheels of TOTAL EARNED: a loop */
void sound_result(int on);          /* loads or frees result.snd, 29 KB, for sound_play. Fits beside traf.snd and any engine */
void sound_fountain(int city, int layer, const float ear[3], float rot[3][3]);     /* every frame: the water of 0 ac, 1 lv, 2 sa near the car; -1 = silence. layer: 0x223590, only sa */
void sound_rail(int city);          /* loads rail<city>.snd, up to 64 KB: trams and trains, -1 = drops it. sound_result() drops it too */
void sound_loop(int k, unsigned id, const float pos[3], const float ear[3], float rot[3][3], int pitch);      /* every frame: loop k = 0..3 of drive.snd or rail<city>.snd at a place, id 0 = silence; pitch 256 = normal */
void sound_bank(const char *fn);    /* one more effect bank for sound_play (menus only: needs the room of the engine sounds); NULL = drop it */
struct aud_bank;
void sound_voices(const char *driver, struct aud_bank **pass, struct aud_bank **drv);     /* opens pass.vox once and the driver's archive; NULL = not on the disc. The disc thread must not be loading a line */
void sound_voices_drop(void);       /* their memory back: between two drives, the disc thread must not be loading any */
int  sound_voices_more(int go);     /* the lines of pass.vox that are kept in RAM: 1 = the disc thread reads 64 KB of them, 0 = asks if there is more to read. Until then they come from the disc one by one */
void sound_song(void);              /* the first song sound_city chose may now be read by the disc thread. sound_go does it, too */
int  sound_traffic_there(void);
int  sound_low(void);               /* the disc thread should call sound_io */
int  sound_ms(void);                /* music buffered, ms */
int  sound_holds(void);             /* times the music ran dry */
#endif
#endif
