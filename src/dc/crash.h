/* crash.h - what went wrong, on the TV screen: CPU exceptions, failed asserts and hangs, with the last stage name.
 * crash_init() after the video mode is set (pvr_init may come before or after); then crash_stage("...") before every step.
 * The screen stays until the console is switched off. The same text goes to the serial port. */
#ifndef CRASH_H
#define CRASH_H
#include <setjmp.h>
#include <stdint.h>

void crash_init(void);
void crash_stage(const char *name);             /* name must stay valid (string constant) */
void crash_watchdog(int seconds);               /* show the crash screen unless called again in time; 0 = off */

/* carry on after a failure instead of stopping: if(!setjmp(j)) { crash_trap(&j); work(); } else puts(crash_why()); crash_trap(NULL);
 * only for the calling thread. A hang always stops. What the failed code had locked or allocated stays that way. */
void crash_trap(jmp_buf *j);
const char *crash_why(void);

/* text straight into the picture shown now (640x480, 16 bit), 12x24 pixels a letter, font kept in RAM */
void crash_clear(uint16_t color);
void crash_text(int x, int y, int scale, uint16_t color, const char *s);
#endif
