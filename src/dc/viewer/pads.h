/* pads.c - controllers that are pulled out */
#ifndef PADS_H
#define PADS_H
#ifdef _arch_dreamcast
int pads_lost(void);            /* 1 once: the controller used last does not answer any more. Call after MAPLE_FOREACH */
#else
static inline int pads_lost(void) { return 0; }
#endif
#endif
