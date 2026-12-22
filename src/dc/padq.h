/* padq.h - what the player did, one state for every step of the game. No KallistiOS in here: tools/pad_test.c runs it on the PC.
 * The original reads the controller 60 times a second and its rules count steps: a dash needs D and then, within 7 steps, the gas pedal.
 * Reading only once per picture makes both arrive together as soon as pictures take longer than a step, and short presses get lost. */
#ifndef PADQ_H
#define PADQ_H
#include <stdint.h>
#include <string.h>
#ifndef PADQ_STATE                              /* the caller has KallistiOS's cont_state_t */
#define PADQ_STATE cont_state_t
#endif
#define PADQ_N 32                               /* half a second */
typedef struct { PADQ_STATE s[PADQ_N]; volatile unsigned in, out; } PadQ;

static inline void padq_put(PadQ *q, const PADQ_STATE *s) { q->s[q->in % PADQ_N] = *s; q->in++; }
static inline void padq_drop(PadQ *q) { q->out = q->in; }
/* n states for n steps from everything that came since the last call; 0 = nothing came. More states than steps: a button that was down in one of them counts */
static inline int padq_take(PadQ *q, PADQ_STATE *d, int n) {
    unsigned in = q->in, m = in - q->out, a = 0;
    if(n <= 0 || !m) return 0;
    if(m > PADQ_N - 2) m = PADQ_N - 2;          /* the oldest two may be written over while we read */
    unsigned from = in - m;
    for(int i = 0; i < n; i++) {
        unsigned b = ((unsigned)(i + 1) * m + (unsigned)n - 1) / (unsigned)n;        /* states a..b-1 belong to step i */
        if(b <= a) { d[i] = d[i - 1]; continue; }                  /* fewer states than steps: the last one goes on */
        d[i] = q->s[(from + b - 1) % PADQ_N];
        for(; a < b; a++) d[i].buttons |= q->s[(from + a) % PADQ_N].buttons;
    }
    q->out = in;
    return n;
}

/* 0xAEE36: the middle 32 of 128 of the stick are nothing, the rest is stretched */
static inline int pad_stick(int v) {
    v = v > 32 ? (v - 32) * 127 / 95 : v < -32 ? (v + 32) * 127 / 95 : 0;
    return v > 127 ? 127 : v < -128 ? -128 : v;
}
/* 0x8596F: the cross steers fully, left before right; the wheel goes a quarter of the way in every step, at least 1 */
static inline int pad_wheel(int wheel, int joyx, int left, int right) {
    int d = (left ? 0 : right ? 255 : pad_stick(joyx) + 128) - wheel;
    return wheel + (d > 0 ? (d + 3) / 4 : -((-d + 3) / 4));
}
#endif
