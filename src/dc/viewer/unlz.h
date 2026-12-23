/* unlz.h - unpacks one block of start.lz; the format is described in tools/load/lz.h.  Never writes behind o + cap, never reads behind z + n: 0 = damaged */
#ifndef CT3_UNLZ_H
#define CT3_UNLZ_H
#include <stdint.h>
typedef uint32_t __attribute__((may_alias)) unlz_u32;
typedef uint16_t __attribute__((may_alias)) unlz_u16;
/* out and in on 4 bytes. Returns the unpacked size */
static uint32_t unlz(void *out, uint32_t cap, const void *in, uint32_t n) {
    const uint8_t *z = in, *t, *te = z + n;
    const uint32_t size = ((const unlz_u32 *)in)[0] & 0xffffff, step = z[3], a = ((const unlz_u32 *)in)[1];
    unlz_u16 *o = out, *const oe = (unlz_u16 *)out + size / 2;
    if(n < 12 || size > cap || (size & 1) || a < 10 || a >= n || (a & 1)) return 0;
    const unlz_u16 *w = (const unlz_u16 *)(const void *)(z + 8), *const we = (const unlz_u16 *)(const void *)(z + a);
    t = z + a;
    while(t < te) {
        uint32_t k = *t++, r = k >> 4, l = k & 15, d;
        if(r) {
            if(r == 15) { do { if(t >= te) return 0; d = *t++; r += d; } while(d == 255); }
            if(r >= (uint32_t)(we - w) || r > (uint32_t)(oe - o)) return 0;
            if(r >= 6 && !(((uintptr_t)o ^ (uintptr_t)w) & 2)) {
                if((uintptr_t)o & 2) { *o++ = *w++; r--; }
                unlz_u32 *p = (unlz_u32 *)(void *)o; const unlz_u32 *q = (const unlz_u32 *)(const void *)w;
                w += r & ~1u; o += r & ~1u;
                for(uint32_t c = r >> 1; c; c--) *p++ = *q++;
                r &= 1;
            }
            for(; r; r--) *o++ = *w++;
        }
        if(w >= we) return 0;
        if(!(d = *w++)) {
            if(o != oe) return 0;
            if(step) for(unlz_u16 *p = (unlz_u16 *)out + step; p < oe; p++) *p += p[-(int)step];
            return size;
        }
        if(l == 15) { uint32_t e; do { if(t >= te) return 0; e = *t++; l += e; } while(e == 255); }
        l += 2;
        if(d > (uint32_t)(o - (unlz_u16 *)out) || l > (uint32_t)(oe - o)) return 0;
        const unlz_u16 *f = o - d;
        if(l >= 6 && !(d & 1)) {
            if((uintptr_t)o & 2) { *o++ = *f++; l--; }
            unlz_u32 *p = (unlz_u32 *)(void *)o; const unlz_u32 *q = (const unlz_u32 *)(const void *)f;
            o += l & ~1u; f += l & ~1u;
            for(uint32_t c = l >> 1; c; c--) *p++ = *q++;
            l &= 1;
        }
        for(; l; l--) *o++ = *f++;
    }
    return 0;
}
#endif
