/* PC library for tools/hud_check.py: ui.c, fx.c and what they need, with stand-ins for the parts of the menus that no HUD picture uses. Build: tools/hud_build.sh */
#include "kos.h"
#include "ui.h"
#include "fx.h"
int win_loaded(int s) { return 0; } int cabbie_draw(int c, int s, float *z, pvr_dr_state_t *d) { return 0; } int dest_count(int c) { return 0; } int dest_number(int c, int r) { return 0; }
void dest_draw(int c, int r, int b, float x) {} int fig_draw(int p, float z, pvr_dr_state_t *d) { return 0; } int map_draw(int s, uint32_t o, uint32_t c, int b, float *z, pvr_dr_state_t *d) { return 0; } int map_move(int s, uint32_t p, uint32_t o) { return s; }
int press_draw(int s, pvr_dr_state_t *d) { return 0; } int press_steps; uint32_t li_wet, li_fog = ~0u;
extern size_t tn; extern uint32_t pal[1024]; extern uint8_t vram[8 << 20]; static pvr_dr_state_t dr; size_t hud_size(void) { return sizeof(hud_state_t); }
void hud_begin(void) { tn = 0; ui_begin(&dr, UI_TR); } int hud_end(void) { ui_end(); return (int)tn; }
void hud_solid_now(const hud_state_t *s) { tn = 0; ui_begin(&dr, UI_OP); hud_solid(s); ui_end(); } void hud_more(void) { ui_begin(&dr, UI_TR); }
int fx_now(int room) { tn = 0; fx_draw_solid(&dr, room); fx_draw(&dr, room); return (int)tn; }
