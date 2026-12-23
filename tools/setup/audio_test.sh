#!/bin/bash
# Host test of src/dc/audio.c: a small AICA model (channel commands, position, long-stream ADPCM without leak) replaces KallistiOS.
# The stream's output is compared sample by sample with the file played through its loop. Real sound hardware is NOT tested.
P="/mnt/g/Crazy Taxi 3"; T=~/dc/audio/host; mkdir -p $T/dc/sound; cd $T || exit 1; cp "$P"/src/dc/audio.[ch] .
sed 's/^typedef unsigned long/typedef unsigned int/' ~/dc/kos/kernel/arch/dreamcast/include/dc/sound/aica_comm.h > dc/sound/aica_comm.h
cat > kos.h <<'X'
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
typedef int mutex_t;
#define MUTEX_INITIALIZER 0
static inline int mutex_lock(mutex_t *m) { *m = 1; return 0; }
static inline int mutex_unlock(mutex_t *m) { *m = 0; return 0; }
static inline int mutex_trylock(mutex_t *m) { if(*m) return -1; *m = 1; return 0; }
static inline int irq_disable(void) { return 0; }
static inline void irq_restore(int o) { (void)o; }
static inline void thd_sleep(unsigned ms) { (void)ms; }
uint64_t timer_ms_gettime64(void);
int snd_init(void); uint32_t snd_mem_malloc(size_t n); void snd_mem_free(uint32_t a);
int snd_sfx_chn_alloc(void); void snd_sfx_chn_free(int c);
int snd_sh4_to_aica(void *p, uint32_t n); void snd_sh4_to_aica_start(void); void snd_sh4_to_aica_stop(void);
uint16_t snd_get_pos(unsigned c); void spu_memload_sq(uintptr_t d, void *s, size_t n);
X
echo '#include <kos.h>' > dc/sound/sound.h; cp dc/sound/sound.h dc/sound/sfxmgr.h
cat > t.c <<'X'
#include <kos.h>
#include <dc/sound/aica_comm.h>
#include "audio.h"
static uint8_t ram[2 << 20]; static uint32_t brk_ = 0x30000; static double now; static int nch;
typedef struct { aica_channel_t c; int on, armed, h, s; double pos; uint32_t p; } C; static C ch[64];
static int nstart, nstop; static uint32_t bad;
static int16_t *out[2]; static uint32_t nout[2]; static int cap[2] = {-1, -1}; static uint32_t capn;
static void dec(int *h, int *s, int n) { static const int t[8] = {230,230,230,230,307,409,512,614}; int d = ((1 + 2 * (n & 7)) * *s) >> 3;
    *h += n & 8 ? -d : d; if(*h > 32767) *h = 32767; if(*h < -32768) *h = -32768; *s = (*s * t[n & 7]) >> 8; if(*s < 127) *s = 127; if(*s > 24576) *s = 24576; }
uint64_t timer_ms_gettime64(void) { return (uint64_t)now; }
int snd_init(void) { return 0; }
uint32_t snd_mem_malloc(size_t n) { uint32_t a = brk_; brk_ += (n + 31) & ~31; return brk_ > sizeof ram ? 0 : a; }
void snd_mem_free(uint32_t a) { (void)a; }
int snd_sfx_chn_alloc(void) { return nch++; } void snd_sfx_chn_free(int c) { (void)c; }
void snd_sh4_to_aica_start(void) {} void snd_sh4_to_aica_stop(void) {}
void spu_memload_sq(uintptr_t d, void *s, size_t n) { if(d < 0x30000 || d + n > sizeof ram || (d & 31) || ((uintptr_t)s & 31)) bad++; memcpy(ram + d, s, n); }
uint16_t snd_get_pos(unsigned c) { return ch[c].p; }
static double hz(uint32_t f) { return f < 173 ? 172.27 : f; }
int snd_sh4_to_aica(void *p, uint32_t n) { aica_cmd_t *k = p; aica_channel_t *a = (void *)k->cmd_data; (void)n; uint32_t w = a->cmd & 15; C *c = &ch[k->cmd_id & 63];
    if(w == 1 && a->cmd & AICA_CH_START_SYNC) { for(int i = 0; i < 32; i++) if(k->cmd_id >> i & 1) { if(!ch[i].armed) bad++; ch[i].on = 1; ch[i].armed = 0; } return 0; }
    if(w == 1) { c->c = *a; c->pos = 0; c->p = 0; c->h = 0; c->s = 127; c->on = !(a->cmd & AICA_CH_START_DELAY); c->armed = !c->on; nstart++; if(a->length > 65535 || a->base & 3) bad++; }
    if(w == 2) { c->on = 0; nstop++; }
    if(w == 3) { if(a->cmd & AICA_CH_UPDATE_SET_FREQ) c->c.freq = a->freq; if(a->cmd & AICA_CH_UPDATE_SET_VOL) c->c.vol = a->vol; if(a->cmd & AICA_CH_UPDATE_SET_PAN) c->c.pan = a->pan; }
    return 0; }
static void adv(double ms) { now += ms; for(int i = 0; i < 64; i++) { C *c = &ch[i]; if(!c->on) continue; c->pos += hz(c->c.freq) * ms / 1000; int k = (int)c->pos; c->pos -= k;
    while(k-- && c->on) { dec(&c->h, &c->s, ram[c->c.base + c->p / 2] >> (c->p & 1) * 4 & 15); for(int q = 0; q < 2; q++) if(cap[q] == i && nout[q] < capn) out[q][nout[q]++] = c->h;
        if(++c->p >= (c->c.loop ? c->c.loopend : c->c.length)) { if(c->c.loop) c->p = c->c.loopstart; else c->on = 0; } } } }
typedef struct { FILE *f; uint32_t max, n, bytes; int fail; } F;
static int rd(void *u, uint32_t o, void *d, uint32_t n) { F *f = u; if(f->fail) return -1; if(n > f->max) f->max = n; f->n++; f->bytes += n; if(n > AUD_READ_MAX || (uintptr_t)d & 31) bad++; memset(d, 0, n); fseek(f->f, o, 0); return fread(d, 1, n, f->f) > 0 ? 0 : -1; }
static F op(const char *dir, const char *n) { char b[512]; snprintf(b, 512, "%s/%s", dir, n); F f = {fopen(b, "rb"), 0, 0, 0, 0}; if(!f.f) { printf("cannot open %s\n", b); exit(1); } return f; }
/* reference: the file decoded in order, through the loop */
static int16_t *ref(F *f, uint32_t want, int c, uint32_t *tot) { uint32_t h[9]; fseek(f->f, 0, 0); if(fread(h, 4, 9, f->f) != 9) exit(1); uint32_t fr = 0, n = 0; int16_t *o = malloc(2 * (want + 4096)); int a = 0, s = 127; uint8_t b[2048];
    while(n < want) { if(fr == h[3]) { if(h[4] == 0xFFFFFFFF) break; fr = h[4]; } fseek(f->f, 2048 + (fr * h[2] + c) * 2048, 0); if(fread(b, 1, 2048, f->f) != 2048) exit(1); for(int i = 0; i < 4096; i++) { dec(&a, &s, b[i / 2] >> (i & 1) * 4 & 15); o[n++] = a; } fr++; } *tot = n; return o; }
static int fails; 
#define CK(x) do { if(!(x)) { fails++; printf("  FAILED: %s (line %d)\n", #x, __LINE__); } } while(0)
static void song(const char *dir, const char *n, double sec, double stall_at, double stall) {
    F f = op(dir, n); uint32_t h[9]; if(fread(h, 4, 9, f.f) != 9) exit(1); capn = sec * h[1]; for(int q = 0; q < 2; q++) { out[q] = realloc(out[q], 2 * capn + 2); nout[q] = 0; cap[q] = q < (int)h[2] ? q : -1; }
    unsigned u0 = aud_underruns; double t0 = now, heldvol = 0; int lo = 1 << 30, warm = 0; CK(!aud_stream_open(0, rd, &f, 200)); f.n = f.bytes = 0;
    for(int k = 0; now - t0 < sec * 1000 + stall && aud_stream_active(0); k++) { double t = now - t0; int blocked = stall > 0 && t > stall_at && t < stall_at + stall;
        if(!blocked && k % 3 == 0) CK(aud_stream_fill(0) >= 0); aud_update(); int m = aud_stream_ms(0); if(t > 1500 && !warm) warm = 1; if(warm && m < lo && now - t0 < sec * 1000 - 3000) lo = m; if(ch[0].c.vol == 0 && ch[0].on) heldvol += 16.7; adv(16.7); }
    int diff = 0; uint32_t got = nout[0], tot = 0;
    for(uint32_t q = 0; q < h[2]; q++) { int16_t *r = ref(&f, nout[q], q, &tot); uint32_t k = nout[q] < tot ? nout[q] : tot; for(uint32_t i = 0; i < k; i++) diff += r[i] != out[q][i]; free(r); }
    printf("%-14s ch %u: %u samples (%.1f s), differing %d, underruns %u, held %.0f ms, lowest buffer %d ms, reads %u, avg %u B/s, active %d\n", n, h[2], got, (double)got / h[1], diff, aud_underruns - u0, heldvol, lo, f.n, (unsigned)(f.bytes / ((now - t0) / 1000)), aud_stream_active(0));
    CK(!diff); CK(got > 0); if(stall == 0) CK(aud_underruns == u0); if(h[4] == 0xFFFFFFFF && sec * h[1] > h[3] * 4096.0 + 9000) { CK(!aud_stream_active(0)); CK(got >= h[3] * 4096); } aud_stream_close(0); cap[0] = cap[1] = -1; adv(50); fclose(f.f); }
int main(int c, char **v) { const char *d = v[c - 1]; CK(!aud_init()); 
    song(d, "bgm00.str", 60, 0, 0); song(d, "bgm11.str", 45, 0, 0); song(d, "bgm06.str", 40, 0, 0); song(d, "x03010000.str", 25, 0, 0); song(d, "x03020000.str", 25, 0, 0); song(d, "x01010000.str", 12, 0, 0);
    song(d, "bgm03.str", 100, 0, 0); song(d, "bgm00.str", 40, 10000, 1500); song(d, "bgm00.str", 40, 10000, 6000);
    F hf = op(d, "hud.snd"), g = op(d, "drive.snd"), e = op(d, "eng_venus.snd"), s = op(d, "speech.vox"); aud_bank *b = aud_bank_load(rd, &g), *en = aud_bank_load(rd, &e), *hu = NULL, *x = aud_vox_open(rd, &s); hu = aud_bank_load(rd, &hf); CK(b && en && x && hu); CK(aud_play(hu, 0x30019, 255, 128, 256, 0));
    printf("sound RAM used up to 0x%X, largest read %u\n", brk_, g.max > s.max ? g.max : s.max);
    CK(!aud_play(b, 0x7777777, 255, 128, 256, 0)); int h[9]; for(int i = 0; i < 5; i++) h[i] = aud_play(b, 2, 255, 128, 256, 0); CK(h[0] && h[1] && h[2] && !h[3] && !h[4]); /* group 0: 3 voices */
    h[5] = aud_play(b, 2, 255, 128, 256, AUD_STEAL); CK(h[5] && !aud_playing(h[0]) && aud_playing(h[1])); aud_stop(h[0]); CK(aud_playing(h[5]));
    int l = aud_play(en, 3, 255, 0, 512, 0); CK(l); int lp = aud_play(b, 0x10002, 128, 255, 256, 0); CK(lp); aud_pitch(lp, 128); aud_pan(lp, 10); aud_volume(lp, 0);
    int cc = 4 + (lp & 255) - 1; CK(ch[cc].c.freq == 16016 / 2 && ch[cc].c.pan == 10 && ch[cc].c.vol == 0 && ch[cc].c.loop);
    for(int i = 0; i < 300; i++) { adv(16.7); aud_update(); } CK(!aud_playing(h[1]) && !aud_playing(h[5]) && aud_playing(lp) && aud_playing(l)); aud_stop(lp); CK(!aud_playing(lp) && !ch[cc].on);
    CK(!aud_play(x, 0x1040000, 255, 128, 256, 0)); CK(!aud_vox_load(x, 0x1040000)); int a = aud_play(x, 0x1040000, 255, 128, 256, 0); CK(a);
    for(int i = 1; i < 8; i++) CK(!aud_vox_load(x, 0x1040000 + i)); CK(aud_playing(a)); int slotsafe = aud_play(x, 0x1040007, 255, 128, 256, 0); CK(slotsafe);
    CK(aud_vox_load(x, 0x1040fff) == -1); aud_bank_free(x); CK(!aud_playing(a) && aud_playing(l)); aud_bank_free(b); aud_bank_free(en); s.fail = 1; CK(!aud_bank_load(rd, &s)); aud_shutdown();
    printf("model errors %u, failed checks %d\n", bad, fails); return fails || bad; }
X
gcc -O2 -g -fsanitize=address,undefined -Wall -Wextra -Wno-unused-parameter -Wno-misleading-indentation -I. -o t t.c audio.c && ASAN_OPTIONS=detect_leaks=0 ./t "$P/build/data/audio"
