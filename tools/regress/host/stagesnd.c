/* stagesnd.c - only the soak test: src/dc/viewer/stage_sound.c itself, compiled for the PC. Nothing is loaded or heard; its announcer (say_left, say_point) ends in the log (hear=1, bot.h) */
#include <kos.h>
#include "stage_sound.h"
#undef stage_sound_load
#undef stage_sound_step
#undef stage_sound_frame
#undef stage_sound_stop
void stage_sound_load(int s); void stage_sound_step(const CxGame *g, const CxOut *x, const GameOut *o); void stage_sound_stop(void);
#include "audio.h"
/* what of audio.c the other modules of the PC build do not use */
aud_bank *aud_bank_load(aud_read_fn rd, void *u) { (void)rd; (void)u; return NULL; } void aud_bank_free(aud_bank *b) { (void)b; }
int aud_stream_open(int s, aud_read_fn rd, void *u, int v) { (void)s; (void)rd; (void)u; (void)v; return -1; } int aud_stream_fill(int s) { (void)s; return 0; } int aud_stream_active(int s) { (void)s; return 0; }
void aud_stream_volume(int s, int v) { (void)s; (void)v; } void aud_stream_pan(int s, int p) { (void)s; (void)p; } void aud_stream_close(int s) { (void)s; }
void aud_update(void) { } void aud_vox_wide(int on) { (void)on; }
#include "stage_sound.c"
void host_stage_load(int s) { stage_sound_stop(); stage = s; }
void host_stage_step(const CxGame *g, const CxOut *x, const GameOut *o) { stage_sound_step(g, x, o); }
