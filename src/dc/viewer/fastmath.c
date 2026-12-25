/* fastmath.c - sqrtf, fabsf and floorf with the SH-4's own instructions; they take the place of the library's functions (software square root, about 290 cycles).
 * Deliberately functions and not inline code: with -ffast-math the compiler regroups calculations around an inlined square root, and the car would take another way
 * (docs/SPEED.md).  fsqrt rounds correctly, as the library does, so every result stays the same.
 * floorf: the library takes the number apart bit by bit (about 60 cycles); from 2^23 on every float is a whole number, below that the conversion to int is exact. */
#ifdef _arch_dreamcast                                         /* the PC build keeps its own */
float sqrtf(float x);
float __ieee754_sqrtf(float x);
float fabsf(float x);
float floorf(float x);
float sqrtf(float x) { __asm__("fsqrt %0" : "+f"(x)); return x; }
float __ieee754_sqrtf(float x) { __asm__("fsqrt %0" : "+f"(x)); return x; }
float fabsf(float x) { __asm__("fabs %0" : "+f"(x)); return x; }
float floorf(float x) {
    union { float f; int i; } b = { x };
    if((b.i & 0x7fffffff) >= 0x4b000000) return x;             /* also NaN and infinity */
    float t = (float)(int)x;
    return t == x ? x : t > x ? t - 1.0f : t;
}
/* KallistiOS starts a thread with FPSCR = 0, only the main thread has the bit DN (numbers below 1.2e-38 count as 0). Without it the first calculation with such a number is an
 * FPU error, which cannot be switched off: the red screen (crash.c). Emulators never raise it.  -Wl,--wrap=irq_create_context, docs/HWSAFE.md */
#include <arch/irq.h>
void __real_irq_create_context(irq_context_t *c, uint32_t sp, uint32_t pc, const uint32_t *args, bool user);
void __wrap_irq_create_context(irq_context_t *c, uint32_t sp, uint32_t pc, const uint32_t *args, bool user);
void __wrap_irq_create_context(irq_context_t *c, uint32_t sp, uint32_t pc, const uint32_t *args, bool user) {
    __real_irq_create_context(c, sp, pc, args, user);
    c->fpscr = 0x00040000;                                      /* DN, as startup.S sets it for main() */
}
#endif
