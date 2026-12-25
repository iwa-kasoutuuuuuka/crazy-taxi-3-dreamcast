/* card_io.c - around the two functions of KallistiOS 2.2 that read and write one block of a memory card (-Wl,--wrap=vmu_block_read,--wrap=vmu_block_write).
 * They work on the console (2026-12-25: saved by hand, still there after the power was off) and stay as they are. Two things its vmu.c and maple_irq.c leave open, shown by
 * tools/regress/card_bus_test.sh, never seen on a console:
 * - a reading is not tried again. A card that is busy says "again" (MAPLE_RESPONSE_AGAIN), KallistiOS sends the command once more, but the answer lies where its first word was;
 *   A card that says it for 100 ms while it is written to stops the program (assert !frame->queued);
 * - after 100 ms without an answer the frame is marked free but stays in the queue: from then on every reading fails at once and every writing waits for ever, also the
 *   second try of the same vmu_block_write.
 * card_io_irq() ends both in the interrupt: "again" counts as a refusal, so the whole block is tried again with its own data, and a frame left behind goes out of the queue.
 * Whoever calls this holds the lock of vmufs (save.c, replay_card.c, vmufs.c). */
#ifdef _arch_dreamcast
#include <kos.h>
#include <dc/maple.h>
#include <dc/maple/vmu.h>
#include "progress.h"

static ProgIo io; static volatile int busy;           /* "again" since the reading began */
void card_io_count(ProgIo *p) { *p = io; }

static void unstick(maple_device_t *d) {
    maple_frame_t *f = &d->frame; irq_mask_t old = irq_disable();
    if(f->queued && f->state == MAPLE_FRAME_VACANT) { maple_queue_remove(f); io.stuck++; }
    irq_restore(old);
}
/* pads.c, in the interrupt, before KallistiOS looks at the answers */
void card_io_irq(maple_state_t *s);
void card_io_irq(maple_state_t *s) {
    maple_frame_t *f, *next;
    TAILQ_FOREACH_SAFE(f, &s->frame_queue, frameq, next) {
        if(f->cmd != MAPLE_COMMAND_BREAD && f->cmd != MAPLE_COMMAND_BWRITE && f->cmd != MAPLE_COMMAND_BSYNC) continue;
        if(f->state == MAPLE_FRAME_VACANT) { maple_queue_remove(f); io.stuck++; }
        else if(f->state == MAPLE_FRAME_SENT && (int8_t)f->recv_buf[0] == MAPLE_RESPONSE_AGAIN) { f->recv_buf[0] = (uint8_t)MAPLE_RESPONSE_FILEERR; busy++; }
    }
}
int __real_vmu_block_read(maple_device_t *d, uint16_t block, uint8_t *to);
int __wrap_vmu_block_read(maple_device_t *d, uint16_t block, uint8_t *to);
int __wrap_vmu_block_read(maple_device_t *d, uint16_t block, uint8_t *to) {
    int r = MAPLE_EFAIL;
    busy = 0;
    for(int i = 0; i < 4 + (busy < 8 ? busy : 8); i++) {        /* a busy card gets up to half a second more */
        if(i) { thd_sleep(i < 3 ? 20 * i : 60); if(!d->valid) break; }
        unstick(d);
        if((r = __real_vmu_block_read(d, block, to)) == MAPLE_EOK) break;
        io.bad_read++;
    }
    return r;
}
int __real_vmu_block_write(maple_device_t *d, uint16_t block, const uint8_t *from);
int __wrap_vmu_block_write(maple_device_t *d, uint16_t block, const uint8_t *from);
int __wrap_vmu_block_write(maple_device_t *d, uint16_t block, const uint8_t *from) {
    unstick(d);
    int r = __real_vmu_block_write(d, block, from);      /* tries four times by itself */
    if(r != MAPLE_EOK) io.bad_write++;
    return r;
}
#endif
