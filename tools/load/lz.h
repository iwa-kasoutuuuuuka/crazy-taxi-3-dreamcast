/* lz.h - packer for start.lz (PC only; the unpacker is src/dc/viewer/unlz.h).
 * LZ77 on 16-bit words: whatever is copied lies on even addresses, so the SH-4 moves two or four bytes at a time.
 *   u32 bytes, unpacked (even) | d << 24: every word from the d-th on is the difference to the word d before it (0 = as it is)   u32 a = place of the token bytes   u16 words[] = literals and distances in the order they are used   from a on: tokens
 *   token: high 4 bits = literal words before the match, low 4 bits = words of the match - 2; 15 = further bytes follow and are added, 255 = one more.
 *   the distance (in words, u16) is taken after the literals; 0 = the end.  Best way through the block: every length of the longest match at every place */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define LZ_MAX (128 * 1024)
#define LZ_W   (LZ_MAX / 2)
static int lz_ext(int v) { return v < 15 ? 0 : 1 + (v - 15) / 255; }
static uint8_t *lz_num(uint8_t *t, int v) { if(v < 15) return t; for(v -= 15; v >= 255; v -= 255) *t++ = 255; *t++ = (uint8_t)v; return t; }
/* returns the packed size, 0 = no gain; o has room for bytes + 1024 */
static int lz_pack(const void *src, int bytes, uint8_t *o, int most) {      /* most: places looked at per position */
    static _Thread_local int head[1 << 16], prev[LZ_W], cost[LZ_W + 1], len[LZ_W + 1], dist[LZ_W + 1], ml[LZ_W + 1], md[LZ_W + 1], run[LZ_W + 1];
    static _Thread_local uint8_t tok[LZ_MAX];
    const uint16_t *s = src;
    int n = bytes / 2;
    memset(head, -1, sizeof(head)); memset(ml, 0, sizeof(ml));
    for(int i = 0; i + 1 < n; i++) {
        uint32_t w = s[i] | (uint32_t)s[i + 1] << 16;
        int h = (int)(w * 2654435761u >> 16), lim = n - i, best = 1, at = 0, tries = most;
        for(int c = head[h]; c >= 0 && tries--; c = prev[c]) {
            if(i + best < n && s[c + best] != s[i + best]) continue;
            int l = 0; while(l < lim && s[c + l] == s[i + l]) l++;
            if(l > best) { best = l; at = i - c; if(l == lim) break; }
        }
        prev[i] = head[h]; head[h] = i;
        if(at && at < 65536) { ml[i] = best; md[i] = at; }
    }
    cost[n] = 0; run[n] = 0; len[n] = 0;
    for(int i = n - 1; i >= 0; i--) {
        run[i] = run[i + 1] + 1; len[i] = 0;
        cost[i] = cost[i + 1] + 2 + lz_ext(run[i]) - lz_ext(run[i] - 1);
        for(int l = ml[i]; l >= 2; l--) {
            if(l > 64 && l < ml[i] - 300) l = 64;
            int c = cost[i + l] + 3 + lz_ext(l - 2);
            if(c < cost[i]) { cost[i] = c; len[i] = l; dist[i] = md[i]; run[i] = 0; }
        }
    }
    uint16_t *p = (uint16_t *)(void *)(o + 8);
    uint8_t *t = tok;
    for(int i = 0, lit = 0; ; ) {
        while(i < n && !len[i]) i++;
        int r = i - lit, l = i < n ? len[i] : 2;
        if((uint8_t *)(p + r + 2) - o >= bytes) return 0;
        *t++ = (uint8_t)((r < 15 ? r : 15) << 4 | (l - 2 < 15 ? l - 2 : 15));
        t = lz_num(t, r); memcpy(p, s + lit, (size_t)r * 2); p += r;
        *p++ = i < n ? (uint16_t)dist[i] : 0;
        if(i >= n) break;
        t = lz_num(t, l - 2);
        i += l; lit = i;
    }
    uint32_t a = (uint32_t)((uint8_t *)p - o), u = (uint32_t)n * 2;
    if(a + (uint32_t)(t - tok) >= (uint32_t)bytes) return 0;
    memcpy(o, &u, 4); memcpy(o + 4, &a, 4); memcpy(o + a, tok, (size_t)(t - tok));
    return (int)a + (int)(t - tok);
}
/* the same with the best difference; the choice is made with a short search */
static int lz_best(const void *src, int bytes, uint8_t *o) {
    static const uint8_t D[] = { 0, 1, 2, 3, 5, 6, 8 };
    static _Thread_local uint16_t t[LZ_W];
    const uint16_t *s = src;
    int best = 0, by = 0, r;
    for(unsigned q = 0; q <= sizeof(D); q++) {
        int d = q < sizeof(D) ? D[q] : by;
        for(int i = 0; i < bytes / 2; i++) t[i] = i < d || !d ? s[i] : (uint16_t)(s[i] - s[i - d]);
        if(q == sizeof(D)) { r = lz_pack(t, bytes, o, 4096); o[3] = (uint8_t)d; return r; }
        r = lz_pack(t, bytes, o, 32); if(r && (!best || r < best)) { best = r; by = d; }
    }
    return 0;
}
