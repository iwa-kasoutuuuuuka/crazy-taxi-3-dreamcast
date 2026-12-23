/* level_step (tape.c) と元の 0x5BA50..0x5BFA0、0x8D0A0 を比べるための入力と結果を書く。level_test.py が元のコードを動かして照合する。
 * gcc -std=gnu11 -w -DCT3_HOST -Isrc/host -Isrc/dc -Isrc/reference tools/dc/level_test.c -lm -o t && ./t > steps.txt */
#include "kos.h"
#include "../../src/dc/tape.c"
static unsigned s = 5; static unsigned rnd(void) { s = s * 1103515245u + 12345; return s >> 12 & 0xffff; }
int main(void) {
    level_t l; int air = 0, slide = 0, fast = 0, hits = 0, people = 0; level_start(&l);
    for(int i = 0; i < 40000; i++) {
        GameIn in; float v[3], f[3]; unsigned h = 0; memset(&in, 0, sizeof in);
        if(!air && rnd() % 200 == 0) air = rnd() % 120; if(!slide && rnd() % 150 == 0) slide = rnd() % 100; if(rnd() % 400 == 0) fast = rnd() % 3; if(rnd() % 600 == 0) people = rnd() % 5;
        if(!hits && rnd() % 160 == 0) hits = 1 + rnd() % 8;
        in.wheels_air = air > 0 ? 4 : rnd() % 4; in.heading = slide > 0 ? 0x2000 : 0x100; in.velocity = 2; in.speed = fast ? 1.0f + (rnd() % 100) * .02f : .5f; in.near_miss = rnd() % 90 == 0 ? (rnd() % 250 + 1) * .01f : 0;
        if(hits) { static const unsigned H[] = { 2, 0x100, 0x80000000u, 0x8000000, 0x1000000, 0x10000000, 0x80000002u, 0x40000000 }; h = H[rnd() % 8]; hits--; } in.air_contact = (h & 0x80fffffe) != 0;
        for(int k = 0; k < 3; k++) { v[k] = (rnd() % 200 - 100) * .15f; f[k] = k == 2; }
        if(air) air--; if(slide) slide--;
        float a[3]; memcpy(a, l.acc, 12);
        level_step(&l, &in, v, f, h, people);
        printf("%d %d %d %.9g %.9g %u %.9g %d %.9g\n", i, in.wheels_air, in.heading, in.speed, in.near_miss, h, a[2], people, l.level);
    }
}
