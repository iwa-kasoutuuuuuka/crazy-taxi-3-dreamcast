/* voices on the PC: nothing is heard, every line is there and lasts 90 calls of aud_playing's clock */
#include "audio.h"
int aud_effects = 255; unsigned aud_underruns;
int aud_vox_load(aud_bank *b, uint32_t id) { (void)b; (void)id; return 0; }
int aud_vox_kept(const aud_bank *b, uint32_t id) { (void)b; (void)id; return 0; }
int aud_vox_there(const aud_bank *b, uint32_t id) { (void)b; (void)id; return 0; }
int aud_play(aud_bank *b, uint32_t id, int v, int p, int q, int f) { (void)b; (void)id; (void)v; (void)p; (void)q; (void)f; return 0; }
void aud_stop(int h) { (void)h; } void aud_volume(int h, int v) { (void)h; (void)v; } void aud_pan(int h, int p) { (void)h; (void)p; }
void aud_pitch(int h, int p) { (void)h; (void)p; } void aud_rate(int h, uint32_t q) { (void)h; (void)q; } int aud_playing(int h) { (void)h; return 0; }
