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
#endif
