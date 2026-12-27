/* crash.h - what went wrong, on the TV screen: CPU exceptions, failed asserts and hangs, with the last stage name.
 * crash_init() after the video mode is set (pvr_init may come before or after); then crash_stage("...") before every step.
 * The screen stays until the console is switched off. The same text goes to the serial port. */
#ifndef CRASH_H
#define CRASH_H
#include <setjmp.h>
#include <stdint.h>

void crash_init(void);
void crash_stage(const char *name);             /* name must stay valid (string constant) */
extern const char *crash_hint;          /* second line of the screen after a hang */
const char *crash_now(void);                    /* the last one */
void crash_watchdog(int seconds);               /* show the crash screen unless called again in time; 0 = off */
void crash_patience(int seconds);                /* not before these seconds are over, if it is on */

/* carry on after a failure instead of stopping: if(!setjmp(j)) { crash_trap(&j); work(); } else puts(crash_why()); crash_trap(NULL);
 * only for the calling thread. A hang always stops. What the failed code had locked or allocated stays that way. */
void crash_trap(jmp_buf *j);
const char *crash_why(void);

/* text straight into the picture shown now (640x480, 16 bit), 12x24 pixels a letter, font kept in RAM */
void crash_clear(uint16_t color);
void crash_text(int x, int y, int scale, uint16_t color, const char *s);
void crash_box(int x, int y, int w, int h, uint16_t color);
const uint8_t *crash_glyph(int c);              /* 24 rows of 12 bits, 36 bytes */

void crash_stop(const char *title, const char *detail) __attribute__((noreturn));       /* cannot go on: the same screen */
/* more pages: called with 0 before the first picture, then with 1 after every showing of the registers; interrupts are off */
extern void (*crash_words)(void);        /* if set: this and nothing else is on the screen when the program cannot go on (final.c) */
struct irq_context;
extern void (*crash_more)(int step, const struct irq_context *c);
void crash_tell(void (*say)(const char *fmt, ...));     /* the first page once more, line by line, short: for the QR code of diag.c. After the first showing */
#endif
