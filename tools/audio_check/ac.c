/* Helpers of tools/audio_check, written separately from tools/dc/convert_audio.py. Decoders: AICA ADPCM, Xbox IMA, ADX; band-limited resampler. */
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#ifdef _WIN32
#define X __declspec(dllexport)
#else
#define X
#endif
static int lim(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
/* as in Flycast's sgc_if.cpp / ffmpeg yamaha: no leak. st = {predictor, step}; sticks = samples at the rail */
X void ac_aica(const uint8_t *b, int64_t from, int64_t n, int16_t *o, int *st, int leak) {
    static const int q[8] = {230, 230, 230, 230, 307, 409, 512, 614}, d[8] = {1, 3, 5, 7, 9, 11, 13, 15};
    for (int64_t i = 0; i < n; i++) { int64_t k = from + i; int c = b[k >> 1]; c = k & 1 ? c >> 4 : c & 15; if (leak) st[0] = st[0] * 254 / 256; int e = lim(st[1] * d[c & 7] / 8, 0, 32767);
        st[0] = lim(st[0] + (c & 8 ? -e : e), -32768, 32767); st[1] = lim((st[1] * q[c & 7]) >> 8, 127, 24576); o[i] = st[0]; } }
X int ac_ima(const uint8_t *b, int blocks, int16_t *o) {
    static int T[89]; static const int I[16] = {-1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8}; int bad = 0;
    static const int16_t S[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
    for (int i = 0; i < 89; i++) T[i] = S[i];
    for (int k = 0; k < blocks; k++, b += 36) { int p = (int16_t)(b[0] | b[1] << 8), x = b[2]; if (x > 88 || b[3]) bad++; x = lim(x, 0, 88); *o++ = p;
        for (int i = 0; i < 63; i++) { int c = b[4 + i / 2] >> (i & 1) * 4 & 15, s = T[x], e = s >> 3; if (c & 1) e += s >> 2; if (c & 2) e += s >> 1; if (c & 4) e += s; p = lim(p + (c & 8 ? -e : e), -32768, 32767); x = lim(x + I[c], 0, 88); *o++ = p; } }
    return bad; }
/* game's rounding (0xBE8CB): scale + 1, coefficients in 1/4096 */
X int64_t ac_adx(const uint8_t *b, int ch, int64_t n, int c1, int c2, int16_t *o) { int h[2][2] = {{0}}; int64_t clip = 0;
    for (int64_t f = 0; f * 32 < n; f++) for (int c = 0; c < ch; c++, b += 18) { int s = ((b[0] & 31) << 8 | b[1]) + 1; for (int i = 0; i < 32; i++) { int v = b[2 + i / 2]; v = i & 1 ? v & 15 : v >> 4; if (v > 7) v -= 16;
        int r = v * s + ((c1 * h[c][0] + c2 * h[c][1]) >> 12), y = lim(r, -32768, 32767); clip += r != y; h[c][1] = h[c][0]; h[c][0] = y; if (f * 32 + i < n) o[(f * 32 + i) * ch + c] = y; } }
    return clip; }
/* o[i] = x(p0 + i*step); loop end le >= 0: positions at or after it wrap back to ls. 64 taps (more when going down), Blackman-Harris, 2048 phases with interpolation */
X void ac_rs(const int16_t *x, int64_t n, double p0, double step, int64_t m, float *o, int64_t ls, int64_t le) { double fc = step > 1 ? 1 / step : 1; int W = (int)ceil(32 / fc), N = 2048, K = 2 * W; float *T = malloc(sizeof(float) * (size_t)(N + 1) * K);
    for (int f = 0; f <= N; f++) { double g = 0; for (int k = 0; k < K; k++) { double t = k - W + 1 - (double)f / N, u = t / W, a = M_PI * t * fc, w = fabs(u) >= 1 ? 0 : (.35875 + .48829 * cos(M_PI * u) + .14128 * cos(2 * M_PI * u) + .01168 * cos(3 * M_PI * u)) * (fabs(a) < 1e-9 ? 1 : sin(a) / a); T[(size_t)f * K + k] = w; g += w; } for (int k = 0; k < K; k++) T[(size_t)f * K + k] /= g; }
    for (int64_t i = 0; i < m; i++) { double p = p0 + i * step; if (le >= 0 && p >= le) p = ls + fmod(p - ls, (double)(le - ls)); int64_t b = (int64_t)floor(p); double fr = (p - b) * N; if (fr == 0 && step == 1) { o[i] = b >= 0 && b < n ? x[b] : 0; continue; }
        int f = (int)fr; float r = fr - f, s = 0, q = 0; const float *A = T + (size_t)f * K, *B = A + K; b -= W - 1;
        if (b >= 0 && b + K <= (le >= 0 ? le : n)) { const int16_t *y = x + b; for (int k = 0; k < K; k++) { s += A[k] * y[k]; q += B[k] * y[k]; } }
        else for (int k = 0; k < K; k++) { int64_t j = b + k; if (le >= 0 && j >= le) j = ls + (j - ls) % (le - ls); if (j >= 0 && j < n) { s += A[k] * x[j]; q += B[k] * x[j]; } }
        o[i] = s + (q - s) * r; }
    free(T); }
