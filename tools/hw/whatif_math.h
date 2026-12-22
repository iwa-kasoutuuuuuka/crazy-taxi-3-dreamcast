/* what-if: square root and absolute value as single SH-4 instructions instead of library calls (same results, IEEE rounding) */
#ifndef __ASSEMBLER__
#include <math.h>
#undef sqrtf
#undef fabsf
static inline __attribute__((always_inline)) float hw_sqrtf(float x) { __asm__("fsqrt %0" : "+f"(x)); return x; }
static inline __attribute__((always_inline)) float hw_fabsf(float x) { __asm__("fabs %0" : "+f"(x)); return x; }
#define sqrtf hw_sqrtf
#define fabsf hw_fabsf
#endif
