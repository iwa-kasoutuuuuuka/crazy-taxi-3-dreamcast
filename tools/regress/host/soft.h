#ifndef SOFT_H
#define SOFT_H
#include <stdint.h>
#include <stddef.h>
/* TA stream + VRAM + palette -> 640 x 480 RGB, the way the PVR2 would draw it (HUD and menus too). Same input = same bytes. */
void soft_render(const uint8_t *ta, size_t n, const uint8_t *vram, const uint32_t *pal, int pt_ref, const float bg[3], uint8_t *rgb);
#endif
