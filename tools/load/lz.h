/* lz.h - packer for start.lz (PC only; the unpacker is src/dc/viewer/unlz.h).
 * LZ77 on 16-bit words: whatever is copied lies on even addresses, so the SH-4 moves two or four bytes at a time.
 *   u32 bytes, unpacked (even) | d << 24: every word from the d-th on is the difference to the word d before it (0 = as it is)   u32 a = place of the bytes   u16 words[] = literals and far distances in the order they are used   from a on: bytes
 *   a token is a byte: 2 bits distance, 3 bits literal words before the match, 3 bits words of the match - 1; 7 = further bytes follow and are added, 255 = one more (first those of the literals, then those of the match).
 *   distance, in words: 0 = the last one again, 1 = the one before the last, 2 = a byte + 1 (behind the literals' further bytes), 3 = a u16 behind the literals, 0 = the end.
 * The way through the block: cheapest way to every place from all the ways to the places before it.  LZ_TOKEN: a token costs time in the unpacker, so it counts for a little more than its byte */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define LZ_MAX (128 * 1024)
#define LZ_W   (LZ_MAX / 2)
#ifndef LZ_TOKEN
#define LZ_TOKEN 12                                     /* 1/8 byte */
#endif
static int lz_ext(int v) { return v < 7 ? 0 : 1 + (v - 7) / 255; }
static uint8_t *lz_num(uint8_t *t, int v) { if(v < 7) return t; for(v -= 7; v >= 255; v -= 255) *t++ = 255; *t++ = (uint8_t)v; return t; }
static _Thread_local struct { int cost, from, run, dist; uint16_t d0, d1; uint8_t kind; } lz_s[LZ_W + 1];
static void lz_try(int i, int most, int least, int kind, int bytes, int d) {      /* matches of least to most words at i */
    uint16_t a = (uint16_t)d, b = kind == 0 ? lz_s[i].d1 : lz_s[i].d0;
    for(int l = most; l >= least; l--) {
        if(l > 260 && l < most - 3) l = 260;
        int c = lz_s[i].cost + 8 * (1 + bytes + lz_ext(l - 1)) + LZ_TOKEN;
        if(c < lz_s[i + l].cost) { lz_s[i + l].cost = c; lz_s[i + l].from = i; lz_s[i + l].run = 0; lz_s[i + l].kind = (uint8_t)kind; lz_s[i + l].dist = d; lz_s[i + l].d0 = a; lz_s[i + l].d1 = b; }
    }
}
/* returns the packed size, 0 = no gain; o has room for bytes + 1024 */
static int lz_pack(const void *src, int bytes, uint8_t *o, int most) {      /* most: places looked at per position */
    static _Thread_local int head[1 << 16], prev[LZ_W], way[LZ_W + 1];
    static _Thread_local uint8_t tok[LZ_MAX * 2];
    const uint16_t *s = src;
    const int n = bytes / 2;
    memset(head, -1, sizeof(head));
    for(int i = 1; i <= n; i++) lz_s[i].cost = 1 << 30;
    lz_s[0].cost = 0; lz_s[0].run = 0; lz_s[0].d0 = 1; lz_s[0].d1 = 2;
    for(int i = 0; i < n; i++) {
        int c = lz_s[i].cost + 8 * (2 + lz_ext(lz_s[i].run + 1) - lz_ext(lz_s[i].run)), l;
        if(c < lz_s[i + 1].cost) { lz_s[i + 1].cost = c; lz_s[i + 1].from = i; lz_s[i + 1].run = lz_s[i].run + 1; lz_s[i + 1].kind = 9; lz_s[i + 1].d0 = lz_s[i].d0; lz_s[i + 1].d1 = lz_s[i].d1; }
        for(int k = 0; k < 2; k++) {
            int d = k ? lz_s[i].d1 : lz_s[i].d0;
            if(d > i) continue;
            for(l = 0; i + l < n && s[i + l] == s[i + l - d]; l++) ;
            lz_try(i, l, 1, k, 0, d);
        }
        if(i + 1 >= n) continue;
        int h = (int)((s[i] | (uint32_t)s[i + 1] << 16) * 2654435761u >> 16), best = 1, tries = most;
        for(int p = head[h]; p >= 0 && tries--; p = prev[p]) {
            int d = i - p;
            if(d > 65535) break;
            if(i + best < n && s[p + best] != s[i + best]) continue;
            for(l = 0; i + l < n && s[p + l] == s[i + l]; l++) ;
            if(l > best) { lz_try(i, l, best + 1, d <= 256 ? 2 : 3, d <= 256 ? 1 : 2, d); best = l; }
            if(i + l == n) break;
        }
        prev[i] = head[h]; head[h] = i;
    }
    int nw = 0; for(int i = n; i > 0; i = lz_s[i].from) way[nw++] = i;
    uint16_t *p = (uint16_t *)(void *)(o + 8);
    uint8_t *t = tok;
    int lit = 0, i = 0;
    for(;;) {
        while(nw && lz_s[way[nw - 1]].kind == 9) i = way[--nw];
        int r = i - lit, e = nw ? way[--nw] : i, l = nw || e > i ? e - i : 0, end = e == i, kind = end ? 3 : lz_s[e].kind, d = end ? 0 : lz_s[e].dist;
        if((uint8_t *)(p + r + 2) - o >= bytes) return 0;
        *t++ = (uint8_t)(kind << 6 | (r < 7 ? r : 7) << 3 | (end ? 0 : l - 1 < 7 ? l - 1 : 7));
        t = lz_num(t, r); memcpy(p, s + lit, (size_t)r * 2); p += r;
        if(kind == 2) *t++ = (uint8_t)(d - 1);
        if(kind == 3) *p++ = (uint16_t)d;
        if(end) break;
        t = lz_num(t, l - 1);
        lit = i = e;
    }
    uint32_t a = (uint32_t)((uint8_t *)p - o), u = (uint32_t)n * 2;
    if(a + (uint32_t)(t - tok) >= (uint32_t)bytes) return 0;
    memcpy(o, &u, 4); memcpy(o + 4, &a, 4); memcpy(o + a, tok, (size_t)(t - tok));
    return (int)a + (int)(t - tok);
}
/* the same with the best difference; the choice is made with a short search */
static int lz_best(const void *src, int bytes, uint8_t *o) {
    static const uint8_t D[] = { 0, 1, 2, 3, 4, 5, 6, 8, 10, 12, 16 };
    static _Thread_local uint16_t t[LZ_W];
    const uint16_t *s = src;
    int best = 0, by = 0, r;
    for(unsigned q = 0; q <= sizeof(D); q++) {
        int d = q < sizeof(D) ? D[q] : by;
        for(int i = 0; i < bytes / 2; i++) t[i] = i < d || !d ? s[i] : (uint16_t)(s[i] - s[i - d]);
        if(q == sizeof(D)) { r = lz_pack(t, bytes, o, 512); if(r) o[3] = (uint8_t)d; return r; }
        r = lz_pack(t, bytes, o, 4); if(r && (!best || r < best)) { best = r; by = d; }
    }
    return 0;
}
