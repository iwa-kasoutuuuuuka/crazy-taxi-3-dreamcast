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

void *__wrap_maple_dev_status(maple_device_t *d);
void *__wrap_maple_dev_status(maple_device_t *d) {
    static cont_state_t none;
    if(!d) return NULL;
    if(!(d->info.functions & MAPLE_FUNC_CONTROLLER) || d->port < 0 || d->port >= MAPLE_PORT_COUNT) return d->valid && d->status_valid ? d->status : NULL;
    __typeof__(&pad[0]) p = &pad[d->port];
    uint64_t now = timer_ms_gettime64();
    irq_mask_t old = irq_disable();
    if(d->valid && d->status_valid && d->status) {
        p->s = *(const cont_state_t *)d->status; p->t = now; d->status_valid = 0;
        if(p->s.buttons || p->s.ltrig > 30 || p->s.rtrig > 30 || abs(p->s.joyx) > 40 || abs(p->s.joyy) > 40) used = d->port;
    }
    irq_restore(old);
    if(now - p->t < SILENT) return &p->s;
    memset(&none, 0, sizeof(none));
    return &none;
}

int pads_lost(void) {
    if(used < 0 || timer_ms_gettime64() - pad[used].t < SILENT) return 0;
    used = -1;
    return 1;
}
#endif
