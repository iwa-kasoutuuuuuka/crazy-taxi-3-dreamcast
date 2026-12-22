#!/bin/bash
# Compiles src/dc/audio.c with kos-cc and links a small program that calls every function (link check only, nothing is run)
P="/mnt/g/Crazy Taxi 3"; . ~/dc/kos/environ.sh; mkdir -p ~/dc/audio; cd ~/dc/audio || exit 1; cp "$P"/src/dc/audio.[ch] .
kos-cc -O2 -Wall -Wextra -std=gnu11 -c audio.c -o audio.o || exit 1
cat > link.c <<'X'
#include <kos.h>
#include "audio.h"
KOS_INIT_FLAGS(INIT_DEFAULT);
static int rd(void *u, uint32_t o, void *d, uint32_t n) { file_t f = *(file_t *)u; return fs_seek(f, o, SEEK_SET) == (off_t)o && fs_read(f, d, n) == (ssize_t)n ? 0 : -1; }
static file_t f, g, v;
int main(void) {
    f = fs_open("/cd/bgm02.str", O_RDONLY); g = fs_open("/cd/drive.snd", O_RDONLY); v = fs_open("/cd/speech.vox", O_RDONLY);
    if(aud_init()) return 1;
    aud_bank *b = aud_bank_load(rd, &g), *x = aud_vox_open(rd, &v); int h = aud_play(b, 0x10002, 200, 128, 256, 0);
    aud_vox_load(x, 0x1040000); aud_play(x, 0x1040000, 255, 128, 256, AUD_STEAL); aud_stream_open(0, rd, &f, 200);
    while(aud_stream_active(0)) { if(aud_stream_ms(0) < 2000) aud_stream_fill(0); aud_update(); aud_pitch(h, 300); aud_pan(h, 0); aud_volume(h, 99); aud_stream_volume(0, 180); thd_sleep(16); }
    aud_stop(h); if(aud_playing(h)) return 2; aud_bank_free(b); aud_bank_free(x); aud_shutdown(); return 0; }
X
kos-cc -O2 -Wall -std=gnu11 -o link.elf link.c audio.o -lm && ~/dc/sh-elf/bin/sh-elf-size audio.o link.elf
