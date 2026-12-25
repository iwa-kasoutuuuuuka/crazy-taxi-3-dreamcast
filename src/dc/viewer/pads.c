/* pads.c - every MAPLE_FOREACH comes here for the state of a controller (-Wl,--wrap=maple_dev_status). KallistiOS 2.2 by itself
 * - waits for ever when a controller is pulled out before its first answer;
 * - never notices that a controller with a memory card in it is gone (vbl_autodet_callback, dev_mask): the buttons held last stay down;
 * - frees the state inside the vertical blank interrupt, also while somebody reads it.
 * cont_reply() sets status_valid with every answer, once a frame. Taking it back shows whether another one comes. */
#ifdef _arch_dreamcast                         /* the PC has empty versions in the header */
#include <stdlib.h>
#include <kos.h>
#include <dc/maple.h>
#include <dc/maple/controller.h>
#include "pads.h"

#define SILENT 300                              /* ms without an answer: the controller is gone */
static struct { uint64_t t; cont_state_t s; } pad[MAPLE_PORT_COUNT];
static int used = -1;                           /* port of the last button */
static PadQ q;
unsigned pads_seen;
static uint32_t down, taps;

/* interrupt off */
static int fetch(maple_device_t *d, uint64_t now) {
    __typeof__(&pad[0]) p = &pad[d->port];
    if(!d->valid || !d->status_valid || !d->status) return 0;
    p->s = *(const cont_state_t *)d->status; p->t = now; d->status_valid = 0;
    if(p->s.buttons || p->s.ltrig > 30 || p->s.rtrig > 30 || abs(p->s.joyx) > 40 || abs(p->s.joyy) > 40) used = d->port;
    return 1;
}
/* the answers of the controllers are here, about once per vertical blank and no matter how long a picture takes */
void card_io_irq(maple_state_t *s);             /* card_io.c */
void __real_maple_dma_irq_hnd(uint32_t code, void *data); void __wrap_maple_dma_irq_hnd(uint32_t code, void *data);
void __wrap_maple_dma_irq_hnd(uint32_t code, void *data) {
    uint64_t now = timer_ms_gettime64();
    cont_state_t s = { 0 };
    int n = 0;
    card_io_irq(data);
    __real_maple_dma_irq_hnd(code, data);
    for(int i = 0; i < MAPLE_PORT_COUNT; i++) {
        maple_device_t *d = maple_enum_dev(i, 0);
        if(d && d->info.functions & MAPLE_FUNC_CONTROLLER) n += fetch(d, now);
    }
    if(!n) return;
    for(int i = 0; i < MAPLE_PORT_COUNT; i++) if(pad[i].t && now - pad[i].t < SILENT) {        /* all together, as in pad_press() */
        const cont_state_t *c = &pad[i].s;
        s.buttons |= c->buttons;
        if(c->ltrig > s.ltrig) s.ltrig = c->ltrig;
        if(c->rtrig > s.rtrig) s.rtrig = c->rtrig;
        if(abs(c->joyx) > abs(s.joyx)) s.joyx = c->joyx;
        if(abs(c->joyy) > abs(s.joyy)) s.joyy = c->joyy;
    }
    taps |= s.buttons & ~down; down = s.buttons;
    padq_put(&q, &s); pads_seen++;
}
int pads_take(cont_state_t *d, int n) { irq_mask_t old = irq_disable(); n = padq_take(&q, d, n); irq_restore(old); return n; }
uint32_t pads_taps(void) {
    static uint64_t last;
    uint64_t now = timer_ms_gettime64();
    irq_mask_t old = irq_disable(); uint32_t t = taps; taps = 0; irq_restore(old);
    if(now - last > 250) t = 0;
    last = now;
    return t;
}
void pads_drop(void) { irq_mask_t old = irq_disable(); padq_drop(&q); irq_restore(old); }

void *__wrap_maple_dev_status(maple_device_t *d);
void *__wrap_maple_dev_status(maple_device_t *d) {
    static cont_state_t none;
    if(!d) return NULL;
    if(!(d->info.functions & MAPLE_FUNC_CONTROLLER) || d->port < 0 || d->port >= MAPLE_PORT_COUNT) return d->valid && d->status_valid ? d->status : NULL;
    __typeof__(&pad[0]) p = &pad[d->port];
    irq_mask_t old = irq_disable();
    uint64_t now = timer_ms_gettime64();                /* not before: an answer coming in between would be later than now, and now - t huge */
    fetch(d, now);
    int here = now - p->t < SILENT;
    irq_restore(old);
    if(here) return &p->s;
    memset(&none, 0, sizeof(none));
    return &none;
}

int pads_lost(void) {
    irq_mask_t old = irq_disable();                     /* as above */
    int lost = used >= 0 && timer_ms_gettime64() - pad[used].t >= SILENT;
    if(lost) used = -1;
    irq_restore(old);
    return lost;
}
#endif
