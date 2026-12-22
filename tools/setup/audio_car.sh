#!/bin/bash
# Host test of src/dc/carsound.c with the real src/dc/audio.c on a small AICA model, a 10 s mix to build/work_audio/car_mix.wav, then kos-cc.
# Against the original code: python tools/carsound_check.py in; audio_car.sh; python tools/carsound_check.py cmp
# The model plays 4-bit ADPCM without leak, linear pitch steps, volume/255 and 3 dB pan steps. Real sound hardware is NOT tested.
P="/mnt/g/Crazy Taxi 3"; T=~/dc/audio/car; mkdir -p $T/dc/sound "$P/build/work_audio"; cd $T || exit 1; cp "$P"/src/dc/audio.[ch] "$P"/src/dc/carsound.[ch] .
sed 's/^typedef unsigned long/typedef unsigned int/' ~/dc/kos/kernel/arch/dreamcast/include/dc/sound/aica_comm.h > dc/sound/aica_comm.h
sed -n "/^cat > kos.h/,/^X$/p" "$P/tools/setup/audio_test.sh" > k.sh; . ./k.sh
echo '#include <kos.h>' > dc/sound/sound.h; cp dc/sound/sound.h dc/sound/sfxmgr.h
cat > t.c <<'X'
#include <kos.h>
#include <math.h>
#include <dc/sound/aica_comm.h>
#include "audio.h"
#include "carsound.h"
#define OUT 44100
static uint8_t ram[2 << 20]; static uint32_t brk_ = 0x30000; static double now; static int nch, fails, nstart, most; static uint32_t bad;
typedef struct { aica_channel_t c; int on, h, s; double pos; uint32_t p; } C; static C ch[64];
static struct { uint32_t base, freq; int vol; } LOGS[4096]; static int nlog;
static void dec(int *h, int *s, int n) { static const int t[8] = {230,230,230,230,307,409,512,614}; int d = ((1 + 2 * (n & 7)) * *s) >> 3;
    *h += n & 8 ? -d : d; if(*h > 32767) *h = 32767; if(*h < -32768) *h = -32768; *s = (*s * t[n & 7]) >> 8; if(*s < 127) *s = 127; if(*s > 24576) *s = 24576; }
uint64_t timer_ms_gettime64(void) { return (uint64_t)now; } int snd_init(void) { return 0; }
uint32_t snd_mem_malloc(size_t n) { uint32_t a = brk_; brk_ += (n + 31) & ~31; return brk_ > sizeof ram ? 0 : a; } void snd_mem_free(uint32_t a) { (void)a; }
int snd_sfx_chn_alloc(void) { return nch++; } void snd_sfx_chn_free(int c) { (void)c; } void snd_sh4_to_aica_start(void) {} void snd_sh4_to_aica_stop(void) {}
void spu_memload_sq(uintptr_t d, void *s, size_t n) { if(d < 0x30000 || d + n > sizeof ram) { bad++; return; } memcpy(ram + d, s, n); }
uint16_t snd_get_pos(unsigned c) { return ch[c].p; }
int snd_sh4_to_aica(void *p, uint32_t n) { aica_cmd_t *k = p; aica_channel_t *a = (void *)k->cmd_data; (void)n; uint32_t w = a->cmd & 15; C *c = &ch[k->cmd_id & 63]; if(w == 1 && a->cmd & AICA_CH_START_SYNC) return 0;
    if(w == 1) { c->c = *a; c->pos = 0; c->p = 0; c->h = 0; c->s = 127; c->on = !(a->cmd & AICA_CH_START_DELAY); nstart++; if(nlog < 4096) { LOGS[nlog].base = a->base; LOGS[nlog].freq = a->freq; LOGS[nlog++].vol = a->vol; } }
    if(w == 2) c->on = 0;
    if(w == 3) { if(a->cmd & AICA_CH_UPDATE_SET_FREQ) c->c.freq = a->freq; if(a->cmd & AICA_CH_UPDATE_SET_VOL) c->c.vol = a->vol; if(a->cmd & AICA_CH_UPDATE_SET_PAN) c->c.pan = a->pan; }
    if(a->cmd & 15 && w != 2 && (c->c.vol > 255 || c->c.pan > 255 || c->c.freq < 1 || c->c.freq > 200000)) bad++;
    return 0; }
static void mix(float *o, int n) { int a = 0; for(int i = 0; i < 64; i++) a += ch[i].on; if(a > most) most = a;
    for(int t = 0; t < n; t++) { float l = 0, r = 0; now += 1000.0 / OUT;
        for(int i = 0; i < 64; i++) { C *c = &ch[i]; if(!c->on) continue; c->pos += (double)c->c.freq / OUT; int k = (int)c->pos; c->pos -= k;
            while(k-- && c->on) { dec(&c->h, &c->s, ram[c->c.base + c->p / 2] >> (c->p & 1) * 4 & 15); if(++c->p >= (c->c.loop ? c->c.loopend : c->c.length)) { if(c->c.loop) c->p = c->c.loopstart; else c->on = 0; } }
            float v = c->h * (int)c->c.vol / 255.f; int p = c->c.pan, q = p == 128 ? 0 : p > 128 ? (p - 128) >> 3 : (127 - p) >> 3; float far = powf(10, -.15f * q); l += p > 128 ? v * far : v; r += p < 128 ? v * far : v; }
        if(o) { *o++ = l; *o++ = r; } } }
static int rd(void *u, uint32_t o, void *d, uint32_t n) { memset(d, 0, n); fseek(u, o, 0); return fread(d, 1, n, u) > 0 ? 0 : -1; }
static char dir[256]; static aud_bank *bank(const char *n) { char b[400]; snprintf(b, 400, "%s/%s", dir, n); FILE *f = fopen(b, "rb"); if(!f) { printf("no %s\n", b); exit(1); } aud_bank *k = aud_bank_load(rd, f); fclose(f); return k; }
#define CK(x) do { if(!(x)) { fails++; printf("  FAILED: %s (line %d)\n", #x, __LINE__); } } while(0)
static int on(void) { int a = 0; for(int i = 0; i < 64; i++) a += ch[i].on; return a; }
static carsound_in base(void) { carsound_in i; memset(&i, 0, sizeof i); i.steps = 1; i.gear = 1; i.state = 2; i.rpm = 800; for(int k = 0; k < 4; k++) i.attr[k] = 1; return i; }
static void run(carsound_in *i, int n) { while(n-- > 0) { carsound_frame(i); aud_update(); mix(NULL, OUT / 60 * i->steps); } }
static int began(carsound_in *i) { int n = nstart; run(i, 1); return nstart - n; }
int main(int c, char **v) {
    snprintf(dir, 256, "%s", v[1]); 
    if(c > 3) { FILE *f = fopen(v[2], "rb"), *o = fopen(v[3], "wb"); int32_t q[6];          /* car, rpm bits, dash, frame, state, speed bits -> value; then every layer */
        while(fread(q, 4, 6, f) == 6) { carsound_in i = base(); memcpy(&i.rpm, &q[1], 4); memcpy(&i.speed, &q[5], 4); i.dash = q[2]; i.state = q[4]; int32_t r = carsound_value(q[0], &i, q[3]); fwrite(&r, 4, 1, o); }
        for(int a = 0; a < 15; a++) for(int p = 0; p < 2; p++) for(int l = 0; l < 6; l++) for(int x = 0; x < 128; x++) { int32_t r[4]; r[1] = r[2] = r[3] = 0; r[0] = carsound_layer(a, p, l, x, &r[1], &r[2], &r[3]); fwrite(r, 4, 4, o); }
        fclose(f); fclose(o); return 0; }
    CK(!aud_init()); aud_bank *d = bank("drive.snd"); CK(d); uint32_t keep = brk_; int voices = 0;
    for(int car = 0; car < 15; car++) {                                  /* engine sweep of every car */
        brk_ = keep; aud_bank *e = bank(carsound_bank(car)); CK(e); carsound_init(d, e, car); carsound_in i = base(); i.speed = 1.f; most = 0; nstart = 0; int silent = 0;
        for(int k = 0; k < 900; k++) { i.steps = k % 3 ? 1 : 2; i.rpm = 800 + 11000.f * fabsf(sinf(k * .02f)); run(&i, 1); if(!on()) silent++; }
        printf("%-18s voices at once %2d, starts %4d, silent frames %d\n", carsound_bank(car), most, nstart, silent); if(most > voices) voices = most; CK(silent <= (car == 14 ? 15 : 0)); CK(most <= 10);
        i.paused = 1; run(&i, 1); CK(on() == 0); i.paused = 0; run(&i, 3); CK(on() > 0); carsound_stop(); CK(on() == 0); aud_bank_free(e); }
    carsound_init(d, NULL, 0); carsound_in i = base(); run(&i, 5); CK(on() == 0);
#define SNAP(set, n) do { i = base(); run(&i, 120); set; int g = began(&i); if(g != (n)) { fails++; printf("  FAILED: %s started %d, expected %d\n", #set, g, n); } } while(0)
    SNAP(i.gear = 0, 1); SNAP(i.gear = 4, 0); SNAP(i.hop = 2, 1); i.hop = 4; CK(began(&i) == 1); i.hop = 0; CK(began(&i) == 1); SNAP(i.dash = 2, 1); SNAP(i.dash = 4, 1);
    SNAP((i.brake = 1, i.speed = 6), 1); CK(began(&i) == 0); SNAP((i.brake = 1, i.speed = 3), 1); SNAP((i.brake = 1, i.speed = .5f), 0); SNAP((i.brake = 1, i.speed = 3, i.attr[2] = 9), 2);
    SNAP(i.slipF = .5f, 1); CK(on() == 1); i.slipF = 0; run(&i, 1); CK(on() == 0); SNAP(i.slipR = .39f, 0);
    SNAP((i.attr[0] = 3, i.speed = -4), 1); i.speed = 0; run(&i, 11); CK(on() == 1); run(&i, 2); CK(on() == 0);
    SNAP((i.speed = 3, i.yaw = 0x2000), 1); i.yaw = 0; run(&i, 24); CK(on() == 1); run(&i, 2); CK(on() == 0); SNAP((i.speed = 3, i.yaw = 0x2000, i.roll = 0x2000), 0); SNAP((i.speed = 3, i.yaw = 0xF800), 0); SNAP((i.speed = 3, i.yaw = 0x2000, i.roll = -100), 1);
    SNAP((i.hit = 4, i.speed = 2), 1); int n = nstart; run(&i, 30); CK(nstart == n); i.hit = 0; run(&i, 6); i.hit = 4; CK(began(&i) == 1); SNAP((i.hit = 4), 0); SNAP(i.hit = 0x80000000u, 1); SNAP((i.hit = 0x80, i.speed = -2), 1); SNAP((i.hit = 0x84, i.speed = 2), 1);
    SNAP((i.attr[1] = 23, i.speed = 5), 1); n = nstart; run(&i, 100); CK(nstart - n >= 3 && nstart - n <= 4); SNAP(i.water = 1, 1); SNAP((i.roof = 1, i.speed = 2), 1);
    SNAP((i.attr[0] = 5, i.vel = 1), 2); i.vel = 0; CK(began(&i) == 1); i.vel = 1; CK(began(&i) == 1); i.attr[0] = 1; CK(began(&i) == 1); run(&i, 400); CK(on() == 0); for(int k = 0; k < 64; k++) if(ch[k].on) printf("  still on: 0x%X loop %d vol %d\n", ch[k].c.base, (int)ch[k].c.loop, (int)ch[k].c.vol);
    /* two pictures of 3 steps at 20 fps: a dash, a hop and a knock that begin and end between them are heard only with carsound_step */
    for(int by = 0; by < 2; by++) { carsound_stop(); carsound_init(d, NULL, 0); i = base(); run(&i, 10); int n0 = nstart;
        for(int k = 0; k < 3; k++) { i.dash = k == 1 ? 2 : 0; i.gear = k == 1 ? 0 : 1; i.hit = k == 1 ? 0x80000000u : 0; if(by) { i.steps = 1; carsound_step(&i); } }
        i.steps = 3; if(!by) i.hit = 0x80000000u; carsound_frame(&i); printf("20 fps, %s: %d sounds of 4\n", by ? "every step" : "every picture", nstart - n0); CK(nstart - n0 == (by ? 4 : 1)); }
    brk_ = keep; aud_bank *e = bank("eng_axel.snd"); srand(5);       /* nonsense input must not break anything */
    for(int k = 0; k < 40000; k++) { if(k % 2000 == 0) carsound_init(d, k % 4000 ? e : NULL, k % 6000 ? 8 : (int)rand()); uint32_t w[sizeof(i) / 4]; for(unsigned q = 0; q < sizeof(i) / 4; q++) w[q] = (uint32_t)rand() * 65539u ^ (uint32_t)rand();
        if(k & 1) { static const uint32_t s[6] = {0x7FC00000, 0x7F800000, 0xFF800000, 0x7F7FFFFF, 0, 0x80000001}; for(int q = 2; q < 8; q++) w[q] = s[rand() % 6]; } memcpy(&i, w, sizeof i); if(k & 2) i.steps &= 3; i.paused = k % 50 == 0; carsound_frame(&i); if(k % 5 == 0) { aud_update(); mix(NULL, 50); } }
    carsound_frame(NULL); carsound_stop(); carsound_stop(); for(int k = 0; k < 300; k++) { aud_update(); mix(NULL, OUT / 60); } CK(on() == 0);
    float R[3][3] = {{1,0,0},{0,1,0},{0,0,1}}, o0[3] = {0}, p1[3] = {-30, 0, 0}, p2[3] = {30, 0, 0}, p3[3] = {0, 0, 1000}, p4[3] = {NAN, INFINITY, 3e38f}; int V, Q;
    carsound_3d(p1, o0, R, &V, &Q); printf("3D 30 right: vol %d pan %d", V, Q); CK(V == 198 && Q == 168); carsound_3d(p2, o0, R, &V, &Q); CK(Q == 88); carsound_3d(p3, o0, R, &V, &Q); printf(", 1000 ahead: vol %d pan %d\n", V, Q); CK(Q == 128 && V == 128); carsound_3d(p4, o0, R, &V, &Q); CK(V >= 0 && V <= 255 && Q >= 88 && Q <= 168); carsound_3d(o0, o0, R, &V, &Q); CK(V == 255 && Q == 128);
    /* 10 s: 0-1.5 idle, 1.5-6 full throttle from a dash through 3 gears, 6-8 drift, 8.2 wall, then braking to idle */
    carsound_init(d, e, 8); i = base(); int N = OUT * 10, at = 0; float *m = calloc(N * 2 + 8, 4), pk = 0;
    for(int k = 0; k < 600; k++) { float t = k / 60.f; i.hit = 0; i.brake = 0;
        if(t < 1.5f) { i.rpm = 700; i.speed = 0; i.gear = k < 45 ? 0 : 1; } else if(t < 6) { float u = t - 1.5f; i.gear = u < 1.2f ? 1 : u < 2.7f ? 2 : 3; i.dash = u < 1 ? 2 : 0; i.rpm = 2500 + (u < 1.2f ? u * 4000 : u < 2.7f ? 700 + (u - 1.2f) * 2700 : 900 + (u - 2.7f) * 2000); i.speed = u * .9f; }
        else if(t < 8) { i.dash = 4; i.yaw = 0x2400; i.slipF = i.slipR = .6f; i.rpm = 5200 + 700 * sinf(t * 9); i.speed = 3.4f; if(t > 7.2f) i.attr[2] = 3, i.attr[3] = 3; }
        else { i.dash = i.yaw = 0; i.slipF = i.slipR = 0; i.attr[2] = i.attr[3] = 1; if(t > 8.2f && t < 8.25f) i.hit = 0x80000000u; if(t > 8.8f) i.brake = 1; i.speed = t < 8.2f ? 3.4f : fmaxf(0, 5.5f - (t - 8.2f) * 4); i.rpm = 700 + i.speed * 800; }
        i.vel = i.speed; carsound_frame(&i); aud_update(); mix(m + at * 2, OUT / 60); at += OUT / 60; }
    for(int k = 0; k < at * 2; k++) if(fabsf(m[k]) > pk) pk = fabsf(m[k]); double part[4] = {0}; int L[5] = {0, 90, 360, 480, 600}; for(int s = 0; s < 4; s++) { for(int k = L[s] * 1470; k < L[s + 1] * 1470; k++) part[s] += m[k] * m[k]; part[s] = 10 * log10(part[s] / ((L[s + 1] - L[s]) * 1470.0) / 32768 / 32768); }
    float g = pk > 0 ? 29000 / pk : 1; FILE *w = fopen(v[2], "wb"); uint32_t H[11] = {0x46464952, 36 + at * 4, 0x45564157, 0x20746D66, 16, 0x20001, OUT, OUT * 4, 0x100004, 0x61746164, at * 4}; fwrite(H, 4, 11, w); for(int k = 0; k < at * 2; k++) { int16_t s = lrintf(m[k] * g); fwrite(&s, 2, 1, w); } fclose(w);
    printf("mix: peak %.0f, gain in the WAV %.2f, RMS dBFS idle %.1f, throttle %.1f, drift %.1f, wall and brake %.1f\n", pk, g, part[0], part[1], part[2], part[3]); for(int s = 0; s < 4; s++) CK(part[s] > -60);
    printf("most engine voices %d, model errors %u, failed checks %d\n", voices, bad, fails); return fails || bad; }
X
gcc -O2 -g -fsanitize=address,undefined -Wall -Wextra -Wno-unused-parameter -Wno-misleading-indentation -I. -o t t.c audio.c carsound.c -lm || exit 1
export ASAN_OPTIONS=detect_leaks=0; A="$P/build/data/audio"
if [ -f "$P/build/work_audio/car_in.bin" ]; then ./t "$A" "$P/build/work_audio/car_in.bin" "$P/build/work_audio/car_out.bin" x; fi
./t "$A" "$P/build/work_audio/car_mix.wav"; R=$?
. ~/dc/kos/environ.sh; for f in audio carsound; do kos-cc -O2 -Wall -Wextra -std=gnu11 -c $f.c -o $f.o || exit 1; done; echo "kos-cc: no errors"
cat > l.c <<'X'
#include <kos.h>
#include "carsound.h"
int main(void) { carsound_in i = {0}; float a[3] = {0}, r[3][3] = {{0}}; int v, p; carsound_init(NULL, NULL, 0); carsound_frame(&i); carsound_3d(a, a, r, &v, &p); carsound_stop(); return v + p; }
X
kos-cc -O2 -Wall -Wextra -std=gnu11 -o l.elf l.c carsound.o audio.o -lm && ~/dc/sh-elf/bin/sh-elf-size carsound.o; exit $R
