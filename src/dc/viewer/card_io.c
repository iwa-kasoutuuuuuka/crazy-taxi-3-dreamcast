/* card_io.c - reading and writing one block of a memory card, in place of the functions of KallistiOS 2.2 (-Wl,--wrap=vmu_block_read,--wrap=vmu_block_write).
 * The commands on the wire are the same; read in its vmu.c and maple_irq.c, and shown by tools/regress/card_bus_test.c:
 * - the command lies in the buffer the answer comes to. A card that is busy says "again" (MAPLE_RESPONSE_AGAIN), KallistiOS sends the command once more, but its
 *   first word is the answer by now: the card refuses it;
 * - no answer within 100 ms: the frame is marked free but stays in the queue. From then on every reading fails at once and every writing waits for ever, until the
 *   power is off (after "again" for 100 ms in a writing: an assertion, the crash screen);
 * - the answer may come before the thread sleeps, when it lost the processor in between: nobody wakes it, 100 ms are lost, up to 200 times in a save;
 * - one bad reading fails at once; here it is tried four times, as writing always was.
 * Whoever calls this holds the lock of vmufs (save.c, replay_card.c, vmufs.c), so one buffer is enough. */
#ifdef _arch_dreamcast
#include <string.h>
#include <kos.h>
#include <kos/genwait.h>
#include <dc/maple.h>
#include <dc/maple/vmu.h>
#include "progress.h"

#define WAIT_MS 500                             /* a card may say "again" for so long; one that is gone is noticed at once */
static uint32_t cmd[2 + 128 / 4];
static ProgIo io;
void card_io_count(ProgIo *p) { *p = io; }

static void answer(maple_state_t *st, maple_frame_t *f) { (void)st; genwait_wake_all(f); }
/* one command. 0 = no answer, else the answer, valid until the next command */
static const maple_response_t *ask(maple_device_t *d, int command, int words) {
    maple_frame_t *f = &d->frame; int k; irq_mask_t old;
    for(k = 0; maple_frame_lock(f) < 0; k++) { if(k == 50) { io.silent++; return NULL; } thd_sleep(10); }
    maple_frame_init(f);
    f->cmd = command; f->dst_port = d->port; f->dst_unit = d->unit; f->length = words; f->callback = answer; f->send_buf = cmd;
    old = irq_disable();                        /* the answer cannot come before this thread sleeps */
    maple_queue_frame(f);
    genwait_wait(f, "card", WAIT_MS, NULL);
    k = f->state == MAPLE_FRAME_RESPONDED;
    if(!k) maple_queue_remove(f);               /* else it stays there for ever */
    f->state = MAPLE_FRAME_VACANT;
    irq_restore(old);
    if(!k) { io.silent++; return NULL; }
    return (const maple_response_t *)f->recv_buf;
}
static void address(int block, int phase) { cmd[0] = MAPLE_FUNC_MEMCARD; cmd[1] = (uint32_t)(block & 255) << 24 | (uint32_t)(block >> 8) << 16 | (uint32_t)phase << 8; }

int __wrap_vmu_block_read(maple_device_t *d, uint16_t block, uint8_t *to);
int __wrap_vmu_block_read(maple_device_t *d, uint16_t block, uint8_t *to) {
    for(int i = 0; i < 4; i++) {
        if(i) { thd_sleep(20 * i); if(!d->valid) break; }
        address(block, 0);
        const maple_response_t *r = ask(d, MAPLE_COMMAND_BREAD, 2); const uint32_t *w = r ? (const uint32_t *)r->data : NULL;
        if(r && r->response == MAPLE_RESPONSE_DATATRF && r->data_len >= 130 && w[0] == cmd[0] && w[1] == cmd[1]) { memcpy(to, w + 2, 512); return MAPLE_EOK; }
        io.bad_read++; if(r) io.last = r->response;
    }
    return MAPLE_EFAIL;
}
/* four pieces of 128 bytes, then "sync". All of them even after a refusal, as KallistiOS does it */
static int write_once(maple_device_t *d, int block, const uint8_t *from) {
    int good = 1;
    for(int phase = 0; phase < 5; phase++) {
        address(block, phase); if(phase < 4) memcpy(cmd + 2, from + 128 * phase, 128);
        const maple_response_t *r = ask(d, phase < 4 ? MAPLE_COMMAND_BWRITE : MAPLE_COMMAND_BSYNC, phase < 4 ? 34 : 2);
        if(!r) return 0;
        if(phase < 4 && r->response != MAPLE_RESPONSE_OK) { good = 0; io.last = r->response; }      /* KallistiOS does not look at the answer to "sync" either: what was written is read again (save.c, replay_card.c) */
    }
    return good;
}
int __wrap_vmu_block_write(maple_device_t *d, uint16_t block, const uint8_t *from);
int __wrap_vmu_block_write(maple_device_t *d, uint16_t block, const uint8_t *from) {
    for(int i = 0; i < 4; i++) {
        if(i) { thd_sleep(100); if(!d->valid) break; }      /* gone, perhaps another one comes: not on that */
        if(write_once(d, block, from)) return MAPLE_EOK;
        io.bad_write++;
    }
    return MAPLE_EFAIL;
}
#endif
