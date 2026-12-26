/* tools/regress: the live src/host/kos.h, plus what the picture checks need. Threads, semaphores, locks, memory and the clock of the
 * live header stay as they are: host.c takes them over with ld --wrap, so new calls added to src/host work here without a change. */
#include_next <kos.h>
#ifndef REGRESS_KOS_H
#define REGRESS_KOS_H
void host_set(uint32_t r, uint32_t v); void host_bg(float r, float g, float b);
cont_state_t *host_pad(int port);
#ifdef SOAK
extern int host_demo, host_poke, host_time, host_unlock; void host_stage(const char *); void host_watchdog(int);      /* switches of the script, put into viewer.c by tools/soak/hook.py */
#endif
int host_printf(const char *, ...) __attribute__((format(printf, 1, 2)));
#undef PVR_SET
#define PVR_SET(r, v) host_set(r, v)
#undef pvr_set_bg_color
#define pvr_set_bg_color(r, g, b) host_bg(r, g, b)
#undef MAPLE_FOREACH_BEGIN
#undef MAPLE_FOREACH_END
#define MAPLE_FOREACH_BEGIN(f, t, v) for(int hp_ = 0; hp_ < 4; hp_++) { t *v = host_pad(hp_); if(v) {
#define MAPLE_FOREACH_END() } }
#undef printf
#define printf host_printf
/* fps=: the controller's states between two pictures, sounds and render time (steps.h) take the place of the empty versions of the PC build */
#undef pvr_get_stats
#define pvr_get_stats(s) ((s)->rnd_last_time = host_rnd())
uint64_t host_rnd(void);
#undef vbuf_used
#define vbuf_used() host_vbuf()          /* what the chip has stored of this picture so far */
uint32_t host_vbuf(void);
#include "pads.h"
#include "sound.h"
int host_pads_take(cont_state_t *d, int n); void host_pads_drop(void); uint32_t host_pads_taps(void);
#define pads_take host_pads_take
#define pads_drop host_pads_drop
#define pads_taps host_pads_taps
struct aud_bank;
void host_snd(const char *what, unsigned id); void host_music(int n); void host_voices(struct aud_bank **p, struct aud_bank **d);
#undef sound_music
#undef sound_go
#undef sound_play
#undef sound_long
#undef sound_voices
#define sound_music(n) host_music(n)
#define sound_go() host_snd("go", 0)
#define sound_play(id) host_snd("play", id)
#define sound_long(id) host_snd("long", id)
#define sound_voices(f, p, d) ((void)(f), host_voices(p, d))
#ifdef SOAK                                             /* bot.h: what one would hear */
int host_say(unsigned id); void host_long(unsigned id); void host_go(void); void host_city(int c, int s); void host_volume(int m, int e, int v); void host_mute(int on);
#undef sound_long
#undef sound_go
#undef sound_city
#undef sound_volume
#undef sound_mute
#undef sound_say_now
#define sound_say(id) host_say(id)
#define sound_say_now(id) host_say(id)
#define sound_long(id) host_long(id)
#define sound_go() host_go()
#define sound_city(c, b) host_city(c, b)
#define sound_volume(m, e, v) host_volume(m, e, v)
#define sound_mute(n) host_mute(n)
#undef pads_lost
int host_pads_lost(void);
#define pads_lost host_pads_lost
#include "disc.h"                                       /* set lid=N: open for N seconds */
void host_disc_init(void (*show)(const char *), void (*leave)(void)); int host_disc_lost(void); void host_disc_wait(void);
#define disc_init host_disc_init
#define disc_lost host_disc_lost
#define disc_wait host_disc_wait
#ifdef main                                             /* viewer.c: the real announcer of the stages, stagesnd.c */
#include "stage_sound.h"
#undef stage_sound_load
#undef stage_sound_step
void host_stage_load(int s); void host_stage_step(const CxGame *g, const CxOut *x, const GameOut *o);
#define stage_sound_load(s) host_stage_load(s)
#define stage_sound_step(g, x, o) host_stage_step(g, x, o)
#endif
#endif
#endif
/* The header for a texture as KallistiOS makes it (pvr_poly_cxt_txr, pvr_poly_compile): without it the line of viewer.c (note_draw: LOADING, the card is being written) is in no picture */
#undef pvr_poly_cxt_txr
#undef pvr_poly_compile
#undef PVR_TXRFMT_RGB565
#undef PVR_TXRFMT_NONTWIDDLED
#define PVR_TXRFMT_RGB565 (1u << 27)
#define PVR_TXRFMT_NONTWIDDLED (1u << 26)
static __attribute__((unused)) uint32_t host_txr[4];
#define pvr_poly_cxt_txr(c, list, fmt, tw, th, ptr, filter) ((c)->tex = 0, host_txr[0] = 0x80840008u | (uint32_t)(list) << 24, host_txr[1] = 0x82000000u, \
    host_txr[2] = ((list) ? 0x94100000u | 3u << 6 : 0x20080000u | 1u << 6) | 2u << 22 | 4u << 8 | (uint32_t)(filter) << 12 | (uint32_t)(__builtin_ctz(tw) - 3) << 3 | (uint32_t)(__builtin_ctz(th) - 3), \
    host_txr[3] = (uint32_t)(fmt) | ((uint32_t)(uintptr_t)(ptr) & 0x7fffff) >> 3)
#define pvr_poly_compile(h, c) (memset(h, 0, 32), memcpy(h, host_txr, 16), (void)(c))
