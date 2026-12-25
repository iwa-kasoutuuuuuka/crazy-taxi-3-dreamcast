/* Sound for the Dreamcast port: effect banks (.snd), voice archives (.vox) and music streams (.str).
   Files come from tools/dc/convert_audio.py; formats and design are in docs/AUDIO.md.
   Threads: aud_*_load/open/fill read the disc (I/O thread). Everything else never reads (game thread). */
#ifndef CT3_AUDIO_H
#define CT3_AUDIO_H
#include <stddef.h>
#include <stdint.h>

/* Reads len bytes at file offset off into dst (32-byte aligned). 0 = ok. len is at most AUD_READ_MAX. */
typedef int (*aud_read_fn)(void *user, uint32_t off, void *dst, uint32_t len);
#define AUD_READ_MAX 16384

typedef struct aud_bank aud_bank;
#define AUD_OWN   2             /* volume 0..255 goes to the chip as it is, without aud_effects: the engine has the setting in its own curve */
#define AUD_STEAL 1             /* group is full: cut its oldest sound instead of refusing (the original's 2nd argument) */

int  aud_init(void);            /* after snd_init()/pvr_init(); 0 = ok */
void aud_shutdown(void);
void aud_update(void);          /* once per frame: moves music to sound RAM, ends finished sounds */

aud_bank *aud_bank_load(aud_read_fn rd, void *user);   /* .snd: everything goes to sound RAM */
int  aud_has(const aud_bank *b, uint32_t id);           /* 1 = the bank has that sound */
aud_bank *aud_vox_open(aud_read_fn rd, void *user);    /* .vox: only the table; sounds are loaded one by one */
int  aud_vox_load(aud_bank *b, uint32_t id);           /* I/O thread. Loads one line into sound RAM, over the one not used for the longest time; 0 = ready for aud_play */
int  aud_vox_there(const aud_bank *b, uint32_t id);    /* 1 = such a line is in sound RAM; asking counts as use */
void aud_vox_wide(int on);      /* 1 = lines may also use the ring of AUD_CHEER, 156 KB instead of 96: the normal state. 0 = before a stage with a crowd; stops the lines in there */
typedef void *(*aud_room_fn)(size_t n);     /* memory on 32 bytes, NULL = none to spare */
typedef void (*aud_free_fn)(void *p);
int  aud_vox_keep(aud_bank *b, uint32_t first, uint32_t last, aud_room_fn get, aud_free_fn give);    /* the lines first..last of a .vox shall come to main RAM, in pieces of up to 64 KB: one of 1.1 MB does not exist any more while a city is loaded. Returns the bytes needed, 0 = none */
int  aud_vox_more(aud_bank *b, int go);     /* disc thread: 1 = reads the next piece; 0 = is there more to read? A line counts as kept as soon as it is there. No memory: the rest stays on the disc until aud_vox_drop */
void aud_vox_drop(aud_bank *b);             /* game thread, while the disc thread uses no lines: gives the pieces back; aud_vox_more reads them again */
int  aud_vox_kept(const aud_bank *b, uint32_t id);     /* 1 = such a line: aud_vox_load needs no disc, any thread may call it */
void aud_bank_free(aud_bank *b);

/* id = original id (bank<<24 | group<<16 | number). vol 0..255 (up to 510 where a setting below 255 leaves room), pan 0 left..128..255 right, pitch 256 = normal.
   Returns a handle > 0, or 0. Old handles are harmless: they stop matching when the channel is reused. */
extern int aud_effects, aud_voices;     /* settings of the player, 0..255, on top of every volume of aud_play and aud_volume: banks (.snd), voices (.vox) */
extern int aud_drive;           /* 1 = the balance of a drive: the song is louder than in the original, sounds that begin now make room for it */
int  aud_speaking(void);        /* 1 = the announcer, the driver or a customer is heard */
int  aud_play(aud_bank *b, uint32_t id, int vol, int pan, int pitch, int flags);
void aud_stop(int h);
void aud_volume(int h, int vol);
void aud_pan(int h, int pan);
void aud_pitch(int h, int pitch);
void aud_rate(int h, uint32_t q16);     /* same, 65536 = normal: for the engine, where 1/256 is too coarse */
int  aud_playing(int h);
/* Where the listener is: 0 = in the open, 1 = under a roof or in a tunnel, 2 = under water. Sounds that begin from now on and have a place in the original
   (its reverb takes nothing else: no engine, tyres, music, announcer) get quieter copies of themselves a little later, on channels of their own */
void aud_room(int kind);

/* s = 0: music, s = 1: movies, long loops of the Crazy X stages, s = 2: cheers there, s = 3: every other song. Each takes 60 KB of sound RAM and 64 KB of main RAM */
#define AUD_STREAMS 4
#define AUD_CHEER 2                                          /* opens only after aud_vox_wide(0) */
#define AUD_SONG2 3                                          /* the second stream for songs, so that two can overlap */
int  aud_stream_open(int s, aud_read_fn rd, void *user, int vol); /* I/O thread; starts by itself when enough is buffered */
int  aud_stream_fill(int s);    /* I/O thread: at most one read of <= AUD_READ_MAX. 1 = read, 0 = nothing to do, -1 = error */
int  aud_stream_ms(int s);      /* buffered time in ms; let the city streamer go first only while this is high */
int  aud_stream_turn(int s);    /* place in the part that repeats, 0..65535; -1 = not playing or no such part. By the clock since the last aud_update */
int  aud_stream_left_ms(int s); /* time until the end of the file, 0x7fffffff for one that repeats, 0 = closed */
void aud_stream_volume(int s, int vol);
void aud_stream_pan(int s, int pan);     /* one-channel streams; opening sets the middle */
void aud_stream_close(int s);   /* I/O thread */
int  aud_stream_active(int s);
void aud_stream_wait(int s, int on);     /* after aud_stream_open: 1 = fill the ring but do not begin, 0 = begin */
void aud_stream_freeze(int s, int on);   /* 1 = silent, stays at its place for up to 12 s while nobody calls aud_update (loading), 0 = go on */
int  aud_stream_cut(int s);     /* 1 = the stream did not reach its end: nobody called aud_update for too long, or the loop end was corrected */
extern int aud_loop_end[2];     /* loop end of n samples on this chip, streams and effects, measured in the first seconds: 0 = n, 1 = n-1, -1 = not known (n is used) */
extern unsigned aud_underruns;  /* times a stream had to be held because no data arrived */
#endif
