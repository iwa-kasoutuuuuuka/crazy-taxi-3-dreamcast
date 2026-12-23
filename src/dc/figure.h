/* figure.h - the driver who stands beside his taxi on the screen where he is chosen (0x7E7B0). docs/UI.md
 * dNN.pak and menu.mot come through the reading ahead (readahead.h), never while the player is still moving from driver to driver.
 * The pak is not read twice: fig_take() hands it to the driver at the wheel when the round is loaded. */
#ifndef FIGURE_H
#define FIGURE_H
#include <kos.h>
#include <stddef.h>
#include <stdint.h>
#include "ui.h"
void fig_menu(const menu_t *m, const void *map, size_t map_size);     /* once per picture, outside the scene. map = chars.map, stays in memory */
void fig_step(const menu_t *m, int turn);                       /* once per 1/60 s, after menu_step. turn = place in the loop of the song, 0..65535, -1 = no song */
int  fig_draw(int person, float zq, pvr_dr_state_t *dr);        /* opaque list. In front of everything with a depth below zq; uses FIG_DEPTH. Returns bytes sent */
#define FIG_DEPTH 120.0f
int  fig_has(int person);                                       /* 1 = his pak is here */
void fig_end(int person);                                       /* the menu is left, no picture uses the textures any more: everything goes but the pak of this person (-1 = that too) */
void *fig_take(int person, size_t *size);                       /* the pak (malloc), now the caller's; NULL = not here */
#endif
