/* pads_race_test.c - src/dc/viewer/pads.c on the PC with the controller's interrupt put into every place where it can come: is a held button ever lost?
 * d=$(mktemp -d); mkdir -p $d/dc/maple; touch $d/kos.h $d/dc/maple.h $d/dc/maple/controller.h
 * gcc -O2 -w -D_arch_dreamcast -I$d -Isrc/dc -Isrc/dc/viewer tools/pads_race_test.c -o $d/t && $d/t */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
typedef struct { uint32_t buttons; int ltrig, rtrig, joyx, joyy, joy2x, joy2y; } cont_state_t;
typedef struct { int port, valid, status_valid; struct { uint32_t functions; } info; void *status; } maple_device_t;
typedef int irq_mask_t;
#define MAPLE_PORT_COUNT 4
#define MAPLE_FUNC_CONTROLLER 1
static uint64_t ms = 1000; static int off, places, at; static cont_state_t held = { 4 };
static maple_device_t dv = { 0, 1, 0, { 1 }, &held };
void __wrap_maple_dma_irq_hnd(uint32_t, void *);
void __real_maple_dma_irq_hnd(uint32_t c, void *p) { (void)c; (void)p; dv.status_valid = 1; }
static void place(void) { if(!off && ++places == at) { off = 1; ms++; __wrap_maple_dma_irq_hnd(0, 0); off = 0; } }      /* the interrupt, with the next millisecond */
static uint64_t timer_ms_gettime64(void) { place(); uint64_t t = ms; place(); return t; }
static irq_mask_t irq_disable(void) { place(); int o = off; off = 1; return o; }
static void irq_restore(irq_mask_t o) { off = o; place(); }
static maple_device_t *maple_enum_dev(int p, int u) { return p || u ? NULL : &dv; }
#include "pads.c"
int main(void) {
    int bad = 0;
    for(int f = 0; f < 2; f++) for(at = 1; at < 12; at++) {
        off = 1; ms += 16; __wrap_maple_dma_irq_hnd(0, 0); off = 0; places = 0; used = 0;
        if(f ? pads_lost() : ((cont_state_t *)__wrap_maple_dev_status(&dv))->buttons != 4) { bad++; printf("%s, interrupt at place %d: %s\n", f ? "pads_lost" : "maple_dev_status", at, f ? "controller removed" : "button up"); }
    }
    at = 0; ms += SILENT + 1; dv.status_valid = 0; used = 0;                    /* really silent */
    if(((cont_state_t *)__wrap_maple_dev_status(&dv))->buttons || !pads_lost() || pads_lost()) { bad++; puts("silence not noticed"); }
    printf("%d faults\n", bad); return bad != 0;
}
