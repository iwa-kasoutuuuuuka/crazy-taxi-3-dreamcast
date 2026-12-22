/* fastmath.c - sqrtf and fabsf with the SH-4's own instructions; they take the place of the library's functions (software square root, about 290 cycles).
 * Deliberately functions and not inline code: with -ffast-math the compiler regroups calculations around an inlined square root, and the car would take another way
 * (docs/SPEED.md).  fsqrt rounds correctly, as the library does, so every result stays the same. */
#ifdef _arch_dreamcast                                         /* the PC build keeps its own */
float sqrtf(float x);
float __ieee754_sqrtf(float x);
float fabsf(float x);
float sqrtf(float x) { __asm__("fsqrt %0" : "+f"(x)); return x; }
float __ieee754_sqrtf(float x) { __asm__("fsqrt %0" : "+f"(x)); return x; }
float fabsf(float x) { __asm__("fabs %0" : "+f"(x)); return x; }
#endif
