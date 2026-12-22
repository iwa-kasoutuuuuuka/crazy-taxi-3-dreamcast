#ifndef RUMBLE_H
#define RUMBLE_H
/* Vibration (Purupuru pack), docs/MISC.md chapter A.  The original's requests and envelopes (default.xbe 9FC80, 9FCD0, AEAC0) at 60 steps/s,
   played as eight strengths on the pack.  Never waits, allocates nothing, starts no thread. */
#include <stdint.h>
#ifndef DRIVE_H
#include "drive.h"
#endif
void rumble_on(int on);                                     /* prog_opt()->vibration; 0 also stops the motor */
void rumble_step(const drive_info_t *d, unsigned touch, int placed);    /* after every physics step of the player's own drive; touch = drive_touch(), placed = the car was put somewhere else */
void rumble_extra(int water, float water_y, int dust);        /* just before rumble_step: water_at() and its height, drive_dust() */
void rumble_stop(void);                                     /* pause, results, menus, films, loading: motor off, everything forgotten */
int  rumble_level(void);                                    /* 0..7, what the pack was told last */
#define RUMBLE_SCRAPE 0x80000000u                           /* bit of drive_touch(): another car rubs along the side */
#ifndef _arch_dreamcast
extern void (*rumble_out)(uint32_t raw, int level, int sum);    /* PC test: gets every command */
#endif
#endif
