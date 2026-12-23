#!/bin/bash
# Host test of the room in src/dc/audio.c (docs/AUDIO.md): real audio.c, real sound files, small AICA model. usage: audio_room.sh [SRC_DIR] [OUT.wav]
# Prints the channel commands of one hit, checks times, levels, stopping, voice slots, 200,000 random calls. Real sound hardware is NOT tested.
P="/mnt/g/Crazy Taxi 3"; S="${1:-$P/src}"; T=~/dc/audio/room; mkdir -p $T/dc/sound; cd $T || exit 1; cp "$S"/dc/audio.[ch] . || exit 1
sed 's/^typedef unsigned long/typedef unsigned int/' ~/dc/kos/kernel/arch/dreamcast/include/dc/sound/aica_comm.h > dc/sound/aica_comm.h
sed -n "/^cat > kos.h/,/^X$/p" "$P/tools/setup/audio_test.sh" > k.sh; . ./k.sh
echo '#include <kos.h>' > dc/sound/sound.h; cp dc/sound/sound.h dc/sound/sfxmgr.h
cat > t.c <<'X'
#include <kos.h>
#include <math.h>
#include <dc/sound/aica_comm.h>
#include "audio.h"
#define OUT 44100
static uint8_t ram[2 << 20]; static uint32_t brk_ = 0x30000; static double now; static int nch, fails, show, most; static uint32_t bad;
typedef struct { aica_channel_t c; int on, h, s; double pos; uint32_t p, slotsum; } C; static C ch[64];
static void dec(int *h, int *s, int n) { static const int t[8] = {230,230,230,230,307,409,512,614}; int d = ((1 + 2 * (n & 7)) * *s) >> 3;
    *h += n & 8 ? -d : d; if(*h > 32767) *h = 32767; if(*h < -32768) *h = -32768; *s = (*s * t[n & 7]) >> 8; if(*s < 127) *s = 127; if(*s > 24576) *s = 24576; }
uint64_t timer_ms_gettime64(void) { return (uint64_t)now; } int snd_init(void) { return 0; }
uint32_t snd_mem_malloc(size_t n) { uint32_t a = brk_; brk_ += (n + 31) & ~31; return brk_ > sizeof ram ? 0 : a; } void snd_mem_free(uint32_t a) { (void)a; }
int snd_sfx_chn_alloc(void) { return nch < 64 ? nch++ : -1; } void snd_sfx_chn_free(int c) { (void)c; } void snd_sh4_to_aica_start(void) {} void snd_sh4_to_aica_stop(void) {}
/* data that a sounding channel still reads must not be overwritten */
void spu_memload_sq(uintptr_t d, void *s, size_t n) { if(d < 0x30000 || d + n > sizeof ram) { bad++; return; }
    for(int i = 9; i < 64; i++) if(ch[i].on && ch[i].c.base < d + n && ch[i].c.base + ch[i].c.length / 2 > d) { bad++; printf("  channel %d plays data that is being overwritten\n", i); }
    memcpy(ram + d, s, n); }
uint16_t snd_get_pos(unsigned c) { return ch[c].p; }
int snd_sh4_to_aica(void *p, uint32_t n) { aica_cmd_t *k = p; aica_channel_t *a = (void *)k->cmd_data; (void)n; uint32_t w = a->cmd & 15; C *c = &ch[k->cmd_id & 63]; if(w == 1 && a->cmd & AICA_CH_START_SYNC) return 0;
    if(show && w < 3) printf("  %4.0f ms  %s channel %2u%s", now, w == 1 ? "start" : "stop ", (unsigned)k->cmd_id, w == 1 ? "" : "\n"); if(show && w == 1) printf("  base 0x%06X  %u samples  %u Hz  volume %3u  pan %u\n", a->base, a->length, a->freq, a->vol, a->pan);
    if(w == 1) { c->c = *a; c->pos = 0; c->p = 0; c->h = 0; c->s = 127; c->on = !(a->cmd & AICA_CH_START_DELAY); }
    if(w == 2) c->on = 0;
    if(w == 3) { if(a->cmd & AICA_CH_UPDATE_SET_FREQ) c->c.freq = a->freq; if(a->cmd & AICA_CH_UPDATE_SET_VOL) c->c.vol = a->vol; if(a->cmd & AICA_CH_UPDATE_SET_PAN) c->c.pan = a->pan; }
    if(w == 1 && (c->c.vol > 255 || c->c.pan > 255 || c->c.freq < 1)) bad++;
    return 0; }
static int on(int from) { int a = 0; for(int i = from; i < 64; i++) a += ch[i].on; return a; }
static void mix(float *o, int n) { int a = on(0); if(a > most) most = a;
    for(int t = 0; t < n; t++) { float l = 0, r = 0; now += 1000.0 / OUT;
        for(int i = 0; i < 64; i++) { C *c = &ch[i]; if(!c->on) continue; c->pos += (double)c->c.freq / OUT; int k = (int)c->pos; c->pos -= k;
            while(k-- && c->on) { dec(&c->h, &c->s, ram[c->c.base + c->p / 2] >> (c->p & 1) * 4 & 15); if(++c->p >= (c->c.loop ? c->c.loopend : c->c.length)) { if(c->c.loop) c->p = c->c.loopstart; else c->on = 0; } }
            float v = c->h * (int)c->c.vol / 255.f; int p = c->c.pan, q = p == 128 ? 0 : p > 128 ? (p - 128) >> 3 : (127 - p) >> 3; float far = powf(10, -.15f * q); l += p > 128 ? v * far : v; r += p < 128 ? v * far : v; }
        if(o) { *o++ = l; *o++ = r; } } }
static int rd(void *u, uint32_t o, void *d, uint32_t n) { memset(d, 0, n); fseek(u, o, 0); return fread(d, 1, n, u) > 0 ? 0 : -1; }
static FILE *op(const char *d, const char *n) { char b[400]; snprintf(b, 400, "%s/%s", d, n); FILE *f = fopen(b, "rb"); if(!f) { printf("no %s\n", b); exit(1); } return f; }
#define CK(x) do { if(!(x)) { fails++; printf("  FAILED: %s (line %d)\n", #x, __LINE__); } } while(0)
static void run(int ms) { for(double e = now + ms; now < e; ) { aud_update(); mix(NULL, OUT / 60); } }
static double play(aud_bank *b, uint32_t id, int room, float *o, int frames) { double e = 0; aud_room(room); aud_play(b, id, 255, 128, 256, AUD_STEAL); for(int k = 0; k < frames; k++) { aud_update(); mix(o + k * (OUT / 60) * 2, OUT / 60); } for(int k = 0; k < frames * (OUT / 60) * 2; k++) e += (double)o[k] * o[k]; return e; }
int main(int c, char **v) { (void)c;
    CK(!aud_init()); printf("channels taken %d of 64, sound RAM %u B, of that for the room 0\n", nch, brk_ - 0x30000);
    aud_bank *d = aud_bank_load(rd, op(v[1], "drive.snd")), *x = aud_vox_open(rd, op(v[1], "speech.vox")); CK(d && x); run(5000);
    int F = 120, S = OUT / 60 * 2 * F; float *w = calloc(S * 8, 4); static const char *const N[3] = { "open", "roof", "water" };
    for(int r = 0; r < 3; r++) { aud_update(); now = ceil(now / 10000) * 10000 + .001; show = 1; printf("hit 0x20006, %s\n", N[r]); double e = play(d, 0x20006, r, w + S * r, F); show = 0; static double e0; if(!r) e0 = e; printf("  energy %+.2f dB\n", 10 * log10(e / e0)); CK(on(9) == 0); }
    CK(!aud_vox_load(x, 0x1040000)); for(int r = 0; r < 3; r++) { double e = play(x, 0x1040000, r, w + S * (3 + r), F); static double e0; if(!r) e0 = e; printf("voice 0x1040000, %s: energy %+.2f dB\n", N[r], 10 * log10(e / e0)); run(1500); }
    aud_room(1);                                            /* only sounds with a place, never loops */
    static const uint32_t dry[] = { 2, 0, 7, 0x10005, 0x90001, 0xA0000 }; for(int i = 0; i < 6; i++) { int h = aud_play(d, dry[i], 255, 128, 256, 0), n; CK(h); aud_update(); mix(NULL, OUT / 12); aud_update(); n = on(33); printf("0x%X: taps after 83 ms %d\n", dry[i], n); CK((n > 0) == (i == 5)); aud_stop(h); run(1000); CK(on(9) == 0); }
    int h = aud_play(d, 0x20006, 255, 128, 256, 0); run(60); aud_stop(h); CK(!aud_playing(h)); run(20); CK(on(33) >= 1); run(290); CK(on(9) == 0);         /* broken off: the taps too, each later by its delay */
    h = aud_play(d, 0x20006, 255, 128, 256, 0); aud_room(0); run(100); CK(on(33) > 0); run(3000); CK(on(9) == 0); aud_room(1);
    /* three slots: a line that only taps still use must not keep the next one out */
    uint32_t id = 0x1040000; int got = 0; for(int k = 0; k < 40; k++) { id++; int r = aud_vox_load(x, id); CK(!r); h = aud_play(x, id, 255, 128, 256, 0); if(h) got++; run(20); int n = 0; while(aud_playing(h) && n++ < 400) run(16); }
    printf("lines one after the other under a roof: %d of 40 played\n", got); CK(got == 40); run(2000); CK(on(9) == 0);
    srand(3); most = 0; int H[8] = {0}; static const uint32_t ids[8] = { 0x20006, 0x2000C, 0xA0000, 0xA001E, 0x10001, 0x90001, 2, 0xA0009 };
    for(int k = 0; k < 200000; k++) { int q = rand() & 7; switch(rand() % 9) { case 0: case 1: H[q] = aud_play(d, ids[q], rand() % 300, rand() & 255, 200 + rand() % 100, rand() & 1); break; case 2: aud_stop(H[q]); break; case 3: aud_volume(H[q], rand() & 255); break; case 4: aud_room(rand() % 3); break;
        case 5: { uint32_t l = 0x1040000 + rand() % 60; if(!aud_vox_load(x, l)) aud_play(x, l, 255, 128, 256, rand() & 1); break; } case 6: aud_rate(H[q], 30000 + rand() % 60000); break; default: aud_update(); mix(NULL, 1 + rand() % 30); if(rand() % 500 == 0) now += 700; } }
    printf("random calls: most channels at once %d\n", most); for(int i = 0; i < 8; i++) aud_stop(H[i]); aud_room(1); aud_play(x, 0x1040001, 255, 128, 256, 1); aud_play(d, 0x20006, 255, 128, 256, 1); run(100); aud_bank_free(x); aud_bank_free(d); CK(on(9) == 0); aud_update(); CK(on(9) == 0); aud_shutdown();
    float pk = 1; for(int k = 0; k < S * 6; k++) if(fabsf(w[k]) > pk) pk = fabsf(w[k]); FILE *f = fopen(v[2], "wb"); uint32_t z = S * 6 * 2, Q[11] = {0x46464952, 36 + z, 0x45564157, 0x20746D66, 16, 0x20001, OUT, OUT * 4, 0x100004, 0x61746164, z}; fwrite(Q, 4, 11, f); for(int k = 0; k < S * 6; k++) { int16_t s = lrintf(w[k] * 29000 / pk); fwrite(&s, 2, 1, f); } fclose(f);
    printf("peak %.0f, model errors %u, failed checks %d\n", pk, bad, fails); return fails || bad; }
X
gcc -O2 -g -fsanitize=address,undefined -Wall -Wextra -Wno-unused-parameter -Wno-misleading-indentation -I. -o t t.c audio.c -lm && ASAN_OPTIONS=detect_leaks=0 ./t "$P/build/data/audio" "${2:-$T/room.wav}"
