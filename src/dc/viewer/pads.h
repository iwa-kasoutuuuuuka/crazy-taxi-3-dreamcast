/* pads.c - controllers that are pulled out, and their states between two pictures */
#ifndef PADS_H
#define PADS_H
#include "padq.h"
#ifdef _arch_dreamcast
extern unsigned pads_seen;      /* states since the start, about 45 a second */
int pads_lost(void);            /* 1 once: the controller used last does not answer any more. Call after MAPLE_FOREACH */
int pads_take(cont_state_t *d, int n);  /* all controllers together, for the n steps of this picture (padq.h); 0 = nothing new */
void pads_drop(void);           /* forgets what came until now: pause, menus */
#else
static inline int pads_lost(void) { return 0; }
static inline int pads_take(cont_state_t *d, int n) { (void)d; (void)n; return 0; }
static inline void pads_drop(void) { }
#endif
#endif
