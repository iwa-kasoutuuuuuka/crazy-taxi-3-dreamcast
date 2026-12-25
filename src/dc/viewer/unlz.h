/* unlz.h - unpacks one block of start.lz; the format is described in tools/load/lz.h.  Never writes behind o + cap, never reads behind z + n: 0 = damaged.
 * After the choice of a city nearly all waiting is this (docs/LOAD.md): on the SH-4 the short tokens, 6 literals and 7 words of match at most, are done by hand-written code, everything
 * else and the last ones of a block by the C below, which alone does the work on the PC. 11.0 MB of AC in the model of the processor: C 0.53 s, with the loop 0.35 s */
#ifndef CT3_UNLZ_H
#define CT3_UNLZ_H
#include <stdint.h>
typedef uint32_t __attribute__((may_alias)) unlz_u32;
typedef uint16_t __attribute__((may_alias)) unlz_u16;
#ifdef __sh__
/* n tokens at most, none of which can reach an end. Returns 0 = all done, 1 = a token with many literals comes next, 2 = everything but the copying of a long match is done, 3 = the end mark, 4 = damaged.
 * b0, b1: 2 - 2 * distance. The copying jumps into a row of 8 bytes of code for each word */
static inline int unlz_run(unlz_u16 **oo, const unlz_u16 **ww, const uint8_t **tt, int n, int32_t *bb0, int32_t *bb1, const void *base) {
    register uint32_t r0 __asm__("r0");
    uint8_t *o = (uint8_t *)*oo - 2; const unlz_u16 *w = *ww; const uint8_t *t = *tt; int32_t b0 = *bb0, b1 = *bb1; uint32_t k, x; const uint8_t *f;
#define W1(from) "mov.w @" from "+,%[x]\n add #2,%[o]\n mov.w %[x],@%[o]\n nop\n"
    __asm__ __volatile__(
        "bra 1f\n nop\n .balign 4\n"
    "1:  mov.b @%[t]+,r0\n mov r0,%[k]\n xor #0x38,r0\n and #0x38,r0\n braf r0\n mov %[k],r0\n"
        "bra 11f\n nop\n nop\n nop\n"                   /* 7: more than six literals */
        W1("%[w]") W1("%[w]") W1("%[w]") W1("%[w]") W1("%[w]") W1("%[w]")
        "tst #0xc0,r0\n bf 3f\n"
    "2:  mov %[o],%[f]\n add %[b0],%[f]\n"
    "22: xor #7,r0\n and #7,r0\n shll2 r0\n add r0,r0\n braf r0\n dt %[n]\n"
        "bra 12f\n nop\n nop\n nop\n"                   /* 7: more than seven words */
        W1("%[f]") W1("%[f]") W1("%[f]") W1("%[f]") W1("%[f]") W1("%[f]") W1("%[f]")
        "bf 1b\n bra 9f\n mov #0,%[k]\n"
    "3:  cmp/pz r0\n bt 4f\n tst #0x40,r0\n bf 5f\n"
        "mov.b @%[t]+,%[x]\n mov %[b0],%[b1]\n extu.b %[x],%[x]\n not %[x],%[b0]\n add %[b0],%[b0]\n"      /* a byte: -(x + 1) */
    "33: add #2,%[b0]\n"
    "34: mov %[o],%[f]\n add %[b0],%[f]\n cmp/hs %[base],%[f]\n bt 22b\n"
        "bra 9f\n mov #4,%[k]\n"
    "4:  mov %[b0],%[x]\n mov %[b1],%[b0]\n bra 34b\n mov %[x],%[b1]\n"
    "5:  mov.w @%[w]+,%[x]\n mov %[b0],%[b1]\n extu.w %[x],%[x]\n tst %[x],%[x]\n neg %[x],%[b0]\n bf.s 33b\n add %[b0],%[b0]\n"
        "bra 9f\n mov #3,%[k]\n"
    "11: add #-1,%[t]\n bra 9f\n mov #1,%[k]\n"
    "12: mov #2,%[k]\n"
    "9:\n"
        : [o] "+r"(o), [w] "+r"(w), [t] "+r"(t), [n] "+r"(n), [b0] "+r"(b0), [b1] "+r"(b1), [k] "=&r"(k), [x] "=&r"(x), [f] "=&r"(f), "=&z"(r0) : [base] "r"(base) : "t", "memory");
#undef W1
    *oo = (unlz_u16 *)(void *)(o + 2); *ww = w; *tt = t; *bb0 = b0; *bb1 = b1;
    return (int)k;
}
#endif
/* n words from s to o, two at a time: s must be 4 words or more before o, or not in the same piece at all */
static inline void unlz_copy(unlz_u16 *o, const unlz_u16 *s, uint32_t n) {
    if((uintptr_t)o & 2 && n) { *o++ = *s++; n--; }
    unlz_u32 *p = (unlz_u32 *)(void *)o;
    if(!((uintptr_t)s & 2)) {
        const unlz_u32 *q = (const unlz_u32 *)(const void *)s;
        for(; n >= 8; n -= 8, p += 4, q += 4) { uint32_t x = q[0], y = q[1]; p[0] = x; p[1] = y; x = q[2]; y = q[3]; p[2] = x; p[3] = y; }
        for(; n >= 2; n -= 2) *p++ = *q++;
        s = (const unlz_u16 *)(const void *)q;
    } else if(n >= 6) {                                 /* never a word more than the n: what q points at lies within them */
        const unlz_u32 *q = (const unlz_u32 *)(const void *)(s + 1); uint32_t x = (uint32_t)*s << 16;
        for(; n >= 5; n -= 4, p += 2, q += 2) { uint32_t y = q[0]; p[0] = x >> 16 | y << 16; x = q[1]; p[1] = y >> 16 | x << 16; }
        s = (const unlz_u16 *)(const void *)q - 1;
    }
    o = (unlz_u16 *)(void *)p;
    for(; n; n--) *o++ = *s++;
}
/* out and in on 4 bytes. Returns the unpacked size */
static uint32_t unlz(void *out, uint32_t cap, const void *in, uint32_t n) {
    const uint8_t *z = in, *t, *te = z + n;
    if(n < 12) return 0;
    const uint32_t size = ((const unlz_u32 *)in)[0] & 0xffffff, step = z[3], a = ((const unlz_u32 *)in)[1];
    unlz_u16 *o = out, *const oe = (unlz_u16 *)out + size / 2;
    if(size > cap || (size & 1) || a < 10 || a >= n || (a & 1)) return 0;
    const unlz_u16 *w = (const unlz_u16 *)(const void *)(z + 8), *const we = (const unlz_u16 *)(const void *)(z + a);
    uint32_t d0 = 1, d1 = 2;
#ifdef __sh__
    uint8_t *line = out, *const last = (uint8_t *)out + size - 32;      /* everything before it is written or in the cache */
#endif
    t = z + a;
    while(t < te) {
        uint32_t k, r, l, d;
#ifdef __sh__
        if(o != (unlz_u16 *)out) {                      /* a distance is only looked at when it is new: the first token must have been one with literals */
            int m = (int)(oe - o) >> 4, q = (int)(we - w) >> 3;
            if(m > q) m = q;
            q = (int)(te - t) >> 1; if(m > q) m = q;
            if(m > 32) m = 32;                          /* 1 KB at most: the lines of the cache it is written to need not be fetched from memory first, all of them are written to the end */
            if(line < (uint8_t *)o) line = (uint8_t *)(((uintptr_t)o + 31) & ~31u);
            while(line <= last && line < (uint8_t *)o + 1024) { __asm__ __volatile__("movca.l r0,@%0" : : "r"(line) : "memory"); line += 32; }
            if(m > 0) {
                int32_t b0 = 2 - 2 * (int32_t)d0, b1 = 2 - 2 * (int32_t)d1;
                q = unlz_run(&o, &w, &t, m, &b0, &b1, out);
                d0 = (uint32_t)(2 - b0) >> 1; d1 = (uint32_t)(2 - b1) >> 1;
                if(q == 4) return 0;
                if(q == 3) goto end;
                if(q == 2) { l = 7; goto match; }
                if(!q) continue;
            }
        }
#endif
        k = *t++; r = k >> 3 & 7; l = k & 7;
        if(r) {
            if(r == 7) { do { if(t >= te) return 0; d = *t++; r += d; } while(d == 255); }
            if(r > (uint32_t)(we - w) || r > (uint32_t)(oe - o)) return 0;
            if(r >= 6) { unlz_copy(o, w, r); o += r; w += r; }
            else for(; r; r--) *o++ = *w++;
        }
        if(k >= 64) {
            if(k < 128) d = d1;
            else if(k < 192) { if(t >= te) return 0; d = *t++ + 1u; }
            else {
                if(w >= we) return 0;
                if(!(d = *w++)) goto end;
            }
            d1 = d0; d0 = d;
        }
#ifdef __sh__
match:
#endif
        if(l == 7) { do { if(t >= te) return 0; d = *t++; l += d; } while(d == 255); }
        l++; d = d0;
        if(d > (uint32_t)(o - (unlz_u16 *)out) || l > (uint32_t)(oe - o)) return 0;
        const unlz_u16 *f = o - d;
        if(l >= 6 && d >= 4) { unlz_copy(o, f, l); o += l; }
        else for(; l; l--) *o++ = *f++;
    }
    return 0;
end:
    if(o != oe) return 0;
    if(step) {
        unlz_u16 *p = (unlz_u16 *)out + step; const unlz_u16 *q = out;
        if(step > 1) for(; oe - p >= 2; p += 2, q += 2) { uint32_t x = q[0], y = p[0], u = q[1], v = p[1]; p[0] = (unlz_u16)(x + y); p[1] = (unlz_u16)(u + v); }
        for(; p < oe; p++, q++) *p = (unlz_u16)(*p + *q);
    }
    return size;
}
#endif
