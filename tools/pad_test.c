/* pad_test.c - src/dc/padq.h on the PC: how often does a dash (D and gas pressed at about the same time) succeed at several picture rates?
 * gcc -O2 -Wall -Isrc/dc tools/pad_test.c -o /tmp/pad_test && /tmp/pad_test */
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
typedef struct { unsigned buttons; int ltrig, rtrig, joyx, joyy; } St;
#define PADQ_STATE St
#include "padq.h"
enum { D = 2, Y = 4 };
static float rnd(void) { return rand() / (float)RAND_MAX; }
/* the player at time t (steps): gas goes down within two steps from t0+lag, D is held for 5 steps from t0 */
static St at(float t, float t0, float lag) { float g = (t - t0 - lag) / 2; St s = { t >= t0 && t < t0 + 5 ? D : 0, 0, g <= 0 ? 0 : g >= 1 ? 255 : (int)(g * 255), 0, 0 }; return s; }
static int dash, dashT, od; static float shift, gas[3];
static void step(const St *s, int ease) {        /* tricks(), states 0, 1, 2 */
    float a = s->rtrig / 255.f * 1.2f - .2f; int d = (s->buttons & D) != 0; if(a < 0) a = 0;
    if(!dash && d && !od) { dash = 1; dashT = 10; shift = a; if(ease) for(int i = 0; i < 3; i++) if(gas[i] < shift) shift = gas[i]; }
    else if(dash == 1) { if(dashT <= 0) dash = 0; else if(dashT > 2 && a - shift > .8f) dash = 2; else dashT--; }
    od = d; gas[2] = gas[1]; gas[1] = gas[0]; gas[0] = a;
}
static int run(int per, int queue, float lag) {        /* per = steps per picture */
    static PadQ q; St e[16], now = { 0 }; int ph = rand() % 4; float t0 = 40 + rnd() * 12, jit = rnd();
    memset(&q, 0, sizeof q); dash = od = 0; gas[0] = gas[1] = gas[2] = 0;
    for(int v = 0; v < 120; v++) {
        if((v + ph) % 4) { now = at(v + jit, t0, lag); padq_put(&q, &now); }        /* 3 of 4 vertical blanks bring an answer */
        if(v % per == per - 1) { int n = queue ? padq_take(&q, e, per) : 0; for(int i = 0; i < per; i++) step(n ? &e[i] : &now, queue); }
        if(dash == 2) return 1;
    }
    return 0;
}
int main(void) {
    PadQ q = { 0 }; St e[16], s = { 0 };
    assert(padq_take(&q, e, 3) == 0);
    for(int i = 0; i < 6; i++) { s.rtrig = i; s.buttons = i == 2 ? Y : 0; padq_put(&q, &s); }
    assert(padq_take(&q, e, 2) == 2 && e[0].rtrig == 2 && e[1].rtrig == 5 && e[0].buttons == Y && !e[1].buttons);
    s.rtrig = 9; padq_put(&q, &s); assert(padq_take(&q, e, 4) == 4 && e[0].rtrig == 9 && e[3].rtrig == 9);
    for(int i = 0; i < 100; i++) { s.rtrig = i; padq_put(&q, &s); } assert(padq_take(&q, e, 1) == 1 && e[0].rtrig == 99);
    padq_put(&q, &s); padq_drop(&q); assert(!padq_take(&q, e, 1));
    assert(pad_stick(32) == 0 && pad_stick(-32) == 0 && pad_stick(127) == 127 && pad_stick(-128) == -128);
    int w = 128, n = 0; while(w != 255) { w = pad_wheel(w, 0, 0, 1); n++; } printf("wheel to the right stop: %d steps\n", n);
    while(w != 128) w = pad_wheel(w, 0, 0, 0);
    while(w) w = pad_wheel(w, 0, 1, 1);
    while(w != 255) w = pad_wheel(w, 127, 0, 0);
    printf("dashes of 20000 tries, %%. lag = gas after D, in 1/60 s\nlag     "); for(int l = -3; l <= 5; l++) printf("%5d", l);
    for(int per = 1; per <= 5; per++) for(int k = 0; k < 2; k++) {
        if(per == 1 && !k) printf("\n");
        printf("%2d fps %s", 60 / per, k ? "new" : "old");
        for(int l = -3; l <= 5; l++) { int c = 0; for(int i = 0; i < 20000; i++) c += run(per, k, l); printf("%5.0f", c / 200.0); }
        printf("\n");
    }
    return 0;
}
