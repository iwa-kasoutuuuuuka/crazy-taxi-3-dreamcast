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
#endif
