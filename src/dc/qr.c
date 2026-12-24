/* qr.c - see qr.h. The numbers of the sections are those of ISO/IEC 18004 */
#include <stdint.h>
#include <string.h>
#include "qr.h"

#define SIDE  (17 + 4 * QR_MAX_VER)
#define WORDS ((SIDE + 31) / 32)
#define BYTES 901                               /* all code words of version 18 */
static uint32_t dark[SIDE][WORDS], fixed[SIDE][WORDS];  /* fixed = belongs to a pattern, carries no data */
static uint8_t word[BYTES];
static int side;
int qr_level;

/* table 9: check words of a block and number of blocks; M, Q, H for the versions 1 to 18 */
static const uint8_t CHECK[3][QR_MAX_VER] = {
    { 10, 16, 26, 18, 24, 16, 18, 22, 22, 26, 30, 22, 22, 24, 24, 28, 28, 26 },
    { 13, 22, 18, 26, 18, 24, 18, 22, 20, 24, 28, 26, 24, 20, 30, 24, 28, 28 },
    { 17, 28, 22, 16, 22, 28, 26, 26, 24, 28, 24, 28, 22, 24, 24, 30, 28, 28 } };
static const uint8_t BLOCKS[3][QR_MAX_VER] = {
    { 1, 1, 1, 2, 2, 4, 4, 4, 5, 5, 5, 8, 9, 9, 10, 10, 11, 13 },
    { 1, 1, 2, 2, 4, 4, 6, 6, 8, 8, 8, 10, 12, 16, 12, 17, 16, 18 },
    { 1, 1, 2, 4, 4, 4, 5, 6, 8, 8, 11, 11, 16, 16, 18, 16, 19, 21 } };
/* annex E: centres of the small squares after the first one, which is at 6 */
static const uint8_t ALIGN[QR_MAX_VER][3] = { { 0 }, { 18 }, { 22 }, { 26 }, { 30 }, { 34 }, { 22, 38 }, { 24, 42 }, { 26, 46 }, { 28, 50 }, { 30, 54 }, { 32, 58 }, { 34, 62 }, { 26, 46, 66 }, { 26, 48, 70 }, { 26, 50, 74 }, { 30, 54, 78 }, { 30, 56, 82 } };

static int get(uint32_t m[SIDE][WORDS], int x, int y) { return m[y][x >> 5] >> (x & 31) & 1; }
static void put(int x, int y, int on) {         /* a square of a pattern */
    uint32_t b = 1u << (x & 31);
    if(on) dark[y][x >> 5] |= b; else dark[y][x >> 5] &= ~b;
    fixed[y][x >> 5] |= b;
}
int qr_dark(int x, int y) { return x >= 0 && y >= 0 && x < side && y < side && get(dark, x, y); }

static int centres(int v) { int n = 0; while(n < 3 && ALIGN[v - 1][n]) n++; return n ? n + 1 : 0; }
static int all_words(int v) {                   /* squares that are left for data, in bytes */
    int s = 17 + 4 * v, n = centres(v), t = s * s - 3 * 64 - 2 * (s - 16) - 31;    /* corners, dotted lines, format */
    if(n) t -= 25 * (n * n - 3) - 10 * (n - 2);                                     /* those on the dotted lines share 5 squares */
    if(v >= 7) t -= 36;
    return t / 8;
}
static int data_words(int v, int l) { return all_words(v) - CHECK[l][v - 1] * BLOCKS[l][v - 1]; }
static int head_bits(int v) { return v < 10 ? 12 : 20; }        /* mode and length */
static int room(int v, int l) { return data_words(v, l) - (head_bits(v) + 7) / 8; }
int qr_room(int v) { return room(v, 0); }
/* capital letters, digits and a few signs only (8.4.3): two of them in 11 bits instead of 16 */
static int small(char c) { static const char set[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:"; const char *p = c ? strchr(set, c) : 0; return p ? (int)(p - set) : -1; }
static int fits(int v, int l, int len, int dense) { return dense ? 4 + (v < 10 ? 9 : 11) + len / 2 * 11 + (len & 1) * 6 <= data_words(v, l) * 8 : len <= room(v, l); }

/* ---- check words (8.5): GF(256) with 0x11d */
static uint8_t mul(uint8_t a, uint8_t b) { int r = 0; for(int i = 7; i >= 0; i--) { r = r << 1 ^ (r >> 7) * 0x11d; if(b >> i & 1) r ^= a; } return (uint8_t)r; }
static void checks(const uint8_t *d, int n, const uint8_t *gen, uint8_t *out, int k) {
    memset(out, 0, (size_t)k);
    for(int i = 0; i < n; i++) {
        uint8_t f = d[i] ^ out[0];
        memmove(out, out + 1, (size_t)k - 1); out[k - 1] = 0;
        if(f) for(int j = 0; j < k; j++) out[j] ^= mul(gen[j], f);
    }
}

/* ---- patterns (6.3), format and version (8.9, 8.10) */
static void corner(int cx, int cy) {
    for(int y = -4; y <= 4; y++) for(int x = -4; x <= 4; x++) {
        int d = (x < 0 ? -x : x) > (y < 0 ? -y : y) ? (x < 0 ? -x : x) : (y < 0 ? -y : y), a = cx + x, b = cy + y;
        if(a >= 0 && b >= 0 && a < side && b < side) put(a, b, d != 2 && d != 4);
    }
}
static void format(int l, int mask) {
    static const uint8_t code[3] = { 0, 3, 2 };                         /* M, Q, H */
    int d = code[l] << 3 | mask, r = d;
    for(int i = 0; i < 10; i++) r = r << 1 ^ (r >> 9) * 0x537;
    int b = (d << 10 | r) ^ 0x5412;
    for(int i = 0; i < 15; i++) {                                       /* bit 0 is the last one of the standard's figure 25 */
        int on = b >> i & 1;
        if(i < 6) put(8, i, on); else if(i < 8) put(8, i + 1, on); else if(i == 8) put(7, 8, on); else put(14 - i, 8, on);
        if(i < 8) put(side - 1 - i, 8, on); else put(8, side - 15 + i, on);
    }
    put(8, side - 8, 1);
}
static void patterns(int v) {
    memset(dark, 0, sizeof(dark)); memset(fixed, 0, sizeof(fixed));
    for(int i = 0; i < side; i++) { put(6, i, !(i & 1)); put(i, 6, !(i & 1)); }
    corner(3, 3); corner(side - 4, 3); corner(3, side - 4);
    int n = centres(v), at[4] = { 6, ALIGN[v - 1][0], ALIGN[v - 1][1], ALIGN[v - 1][2] };
    for(int i = 0; i < n; i++) for(int j = 0; j < n; j++) {
        if((!i && !j) || (!i && j == n - 1) || (i == n - 1 && !j)) continue;
        for(int y = -2; y <= 2; y++) for(int x = -2; x <= 2; x++) put(at[i] + x, at[j] + y, x == 2 || x == -2 || y == 2 || y == -2 || (!x && !y));
    }
    format(0, 0);                                                       /* only keeps the place */
    if(v >= 7) {
        int r = v;
        for(int i = 0; i < 12; i++) r = r << 1 ^ (r >> 11) * 0x1f25;
        int b = v << 12 | r;
        for(int i = 0; i < 18; i++) { put(side - 11 + i % 3, i / 3, b >> i & 1); put(i / 3, side - 11 + i % 3, b >> i & 1); }
    }
}

/* ---- masks (8.8) */
static int masked(int m, int x, int y) {
    switch(m) {
        case 0: return !((x + y) & 1);
        case 1: return !(y & 1);
        case 2: return !(x % 3);
        case 3: return !((x + y) % 3);
        case 4: return !((y / 2 + x / 3) & 1);
        case 5: return !(x * y % 2 + x * y % 3);
        case 6: return !((x * y % 2 + x * y % 3) & 1);
        default: return !(((x + y) % 2 + x * y % 3) & 1);
    }
}
static void turn(int m) { for(int y = 0; y < side; y++) for(int x = 0; x < side; x++) if(!get(fixed, x, y) && masked(m, x, y)) dark[y][x >> 5] ^= 1u << (x & 31); }
static int penalty(void) {
    int p = 0, black = 0;
    for(int way = 0; way < 2; way++) for(int a = 0; a < side; a++) {
        int run = 0, last = -1; uint32_t seen = 0;                      /* the last 11 squares; what is outside counts as white */
        for(int b = 0; b < side + 4; b++) {
            int on = b < side ? (way ? get(dark, a, b) : get(dark, b, a)) : 0;
            if(b < side) {
                if(on == last) { if(++run == 5) p += 3; else if(run > 5) p++; } else { run = 1; last = on; }
                if(!way) black += on;
            }
            seen = (seen << 1 | (uint32_t)on) & 0x7ff;
            if((b >= 10 && seen == 0x05d) || (b >= 6 && seen == 0x5d0)) p += 40;
        }
    }
    for(int y = 0; y + 1 < side; y++) for(int x = 0; x + 1 < side; x++) { int c = get(dark, x, y); if(c == get(dark, x + 1, y) && c == get(dark, x, y + 1) && c == get(dark, x + 1, y + 1)) p += 3; }
    int off = black * 20 - side * side * 10; if(off < 0) off = -off;
    return p + off / (side * side) * 10;
}

int qr_make(const char *text, int len, int max_ver) {
    static uint8_t data[BYTES], gen[30], chk[30];
    int v = 1, l = 0, n = 0, dense = len > 0;
    side = 0;
    for(int i = 0; i < len && dense; i++) dense = small(text[i]) >= 0;
    if(max_ver > QR_MAX_VER) max_ver = QR_MAX_VER;
    if(len < 0) return 0;
    while(v <= max_ver && !fits(v, 0, len, dense)) v++;
    if(v > max_ver) return 0;
    while(l < 2 && fits(v, l + 1, len, dense)) l++;                          /* what is left over makes it stronger */
    qr_level = l + 1; side = 17 + 4 * v;
    /* mode 4 or 2, length, text, end, filling (8.4) */
    int total = data_words(v, l), k = CHECK[l][v - 1], blocks = BLOCKS[l][v - 1];
    memset(data, 0, sizeof(data));
#define BIT(on) do { if(on) data[n >> 3] |= (uint8_t)(0x80 >> (n & 7)); n++; } while(0)
    for(int i = 3; i >= 0; i--) BIT((dense ? 2 : 4) >> i & 1);
    for(int i = dense ? v < 10 ? 8 : 10 : head_bits(v) - 5; i >= 0; i--) BIT(len >> i & 1);
    if(dense) for(int c = 0; c < len; c += 2) { int two = c + 1 < len, w = two ? small(text[c]) * 45 + small(text[c + 1]) : small(text[c]); for(int i = two ? 10 : 5; i >= 0; i--) BIT(w >> i & 1); }
    else for(int c = 0; c < len; c++) for(int i = 7; i >= 0; i--) BIT((uint8_t)text[c] >> i & 1);
#undef BIT
    n = (n + 4 + 7) >> 3; if(n > total) n = total;
    for(int i = 0; n < total; i++) data[n++] = i & 1 ? 0x11 : 0xec;
    /* generator: (x - 1)(x - 2)(x - 4)... without its first 1 */
    memset(gen, 0, sizeof(gen)); gen[k - 1] = 1;
    uint8_t root = 1;
    for(int i = 0; i < k; i++) { for(int j = 0; j < k; j++) { gen[j] = mul(gen[j], root); if(j + 1 < k) gen[j] ^= gen[j + 1]; } root = mul(root, 2); }
    /* blocks, the shorter ones first, then one word of each in turn (8.6) */
    int little = total / blocks, big = total % blocks, at = 0;
    for(int b = 0; b < blocks; b++) {
        int m = little + (b >= blocks - big);
        checks(data + at, m, gen, chk, k);
        for(int i = 0; i < m; i++) word[i < little ? i * blocks + b : little * blocks + b - (blocks - big)] = data[at + i];
        for(int i = 0; i < k; i++) word[total + i * blocks + b] = chk[i];
        at += m;
    }
    /* two columns at a time, from the right, up and down in turn (8.7.3) */
    patterns(v);
    int bits = all_words(v) * 8, i = 0, up = 1;
    for(int x = side - 1; x > 0; x -= 2, up = !up) {
        if(x == 6) x--;
        for(int s = 0; s < side; s++) for(int c = 0; c < 2; c++) {
            int y = up ? side - 1 - s : s, q = x - c;
            if(get(fixed, q, y)) continue;
            if(i < bits && word[i >> 3] >> (7 - (i & 7)) & 1) dark[y][q >> 5] |= 1u << (q & 31);
            i++;
        }
    }
    int best = 0, low = 1 << 30;
    for(int m = 0; m < 8; m++) { turn(m); format(l, m); int p = penalty(); if(p < low) { low = p; best = m; } turn(m); }
    turn(best); format(l, best);
    return side;
}
