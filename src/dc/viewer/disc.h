/* disc.c - the lid is opened or GDEMU changes the image while the game runs */
#ifndef DISC_H
#define DISC_H
#ifdef _arch_dreamcast
/* main thread, after the first file was found. show: one frame with a line of text, NULL = all is well again. leave: to the console's menu, does not return */
void disc_init(void (*show)(const char *), void (*leave)(void));
int  disc_lost(void);
int  disc_give_up(void);        /* 1 = not the main thread, and the disc is away: no more tries, the main thread may be waiting for this one before it can show the message */
void disc_wait(void);           /* main thread, between two scenes: returns when the same disc is back */
#else
static inline void disc_init(void (*show)(const char *), void (*leave)(void)) { (void)show; (void)leave; }
static inline int  disc_lost(void) { return 0; }
static inline void disc_wait(void) { }
#endif
#endif
