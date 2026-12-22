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
#define sound_io() ((void)0)
#define sound_frame(d, h, n) ((void)(d), (void)(h), (void)(n))
#define sound_low() 0
#define sound_quiet() ((void)0)
#define sound_volume(m, e, v) ((void)(m), (void)(e), (void)(v))
#define sound_play(id) ((void)(id))
static inline int sound_say(unsigned id) { (void)id; return 0; }
#define sound_long(id) ((void)(id))
#define sound_bank(fn) ((void)(fn))
#define sound_voices(f, p, d) ((void)(f), *(p) = *(d) = NULL)
#define sound_ms() 0
#define sound_holds() 0
#else
void sound_init(void);
void sound_banks(void);                          /* after sound_init, before the first sound: 1.6 MB of effects */              /* loads the driving banks; without the files the game stays silent */
void sound_scene(int car);          /* engine sounds of car 0..11; -1 = menus: music of the menus, no engine */
void sound_volume(int music, int effects, int voices);      /* settings of the player, 0..255 each */
void sound_quiet(void);                 /* before a movie and before loading: while nobody calls sound_frame the last 1.4 s of the music would repeat */
/* driving music of city 0 ac, 1 lv, 2 sa.  songs = setting of that city (prog_opt()->bgm): 0 THE OFFSPRING, 1 SILVER BULLIT, 2 BAD RELIGION: its three
   songs in turn, again and again; 3 = all nine in random order.  SOUND_DEMO: the song of the city's demonstration, SOUND_ENDING: of its ending (docs/MISC.md B) */
void sound_city(int city, int songs);
void sound_io(void);                /* disc thread, between two city reads */
/* game thread, once per frame: car (NULL = not driving), its hit flags of all steps since the last call, number of those steps */
void sound_frame(const drive_info_t *d, unsigned hit, int steps);
void sound_play(unsigned id);       /* original number; voices (0x101....) are not on the disc yet */
int  sound_say(unsigned id);        /* announcer line of say.vox, heard as soon as the disc thread has read it. 0 = not one of them */
void sound_long(unsigned id);       /* long line, streamed from x<number>.str on top of the music */
void sound_bank(const char *fn);    /* one more effect bank for sound_play (menus only: needs the room of the engine sounds); NULL = drop it */
struct aud_bank;
void sound_voices(const char *driver, struct aud_bank **pass, struct aud_bank **drv);     /* opens pass.vox once and the driver's archive; NULL = not on the disc. The disc thread must not be loading a line */
int  sound_low(void);               /* the disc thread should call sound_io */
int  sound_ms(void);                /* music buffered, ms */
int  sound_holds(void);             /* times the music ran dry */
#endif
#endif
