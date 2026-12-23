/* tools/regress: the live src/host/kos.h, plus what the picture checks need. Threads, semaphores, locks, memory and the clock of the
 * live header stay as they are: host.c takes them over with ld --wrap, so new calls added to src/host work here without a change. */
#include_next <kos.h>
#ifndef REGRESS_KOS_H
#define REGRESS_KOS_H
void host_set(uint32_t r, uint32_t v); void host_bg(float r, float g, float b);
cont_state_t *host_pad(int port);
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
#endif
