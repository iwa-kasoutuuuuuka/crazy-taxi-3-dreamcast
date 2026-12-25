/* opt SETS IN OUT SWEEPS SEED: gives units (functions, variables) places in a direct-mapped cache of SETS lines so that a recorded sequence of references misses as rarely as possible.
 * Exact, not an estimate: a unit is taken out, for each of its lines and every set the misses are counted that the line would have and cause there, and the best start is taken; the busiest unit
 * first, all of them again until nothing changes.  (place.sh)
 * IN: u32 units, blocks, references; per unit s32 place now (-1 = none), s32 0 free / 1 fixed / 2 only by half the cache, u32 lines, u32 first block; u32 block of each reference; u8 weights
 * OUT: per unit place, references, what the place saves against the worst one */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <omp.h>
typedef uint32_t u32; typedef int32_t s32; typedef uint8_t u8; typedef int64_t s64;
typedef struct { s32 col, fixed; u32 n, b0; } unit;
static u32 S, nu, nb, nr, *ref, *cnt, *at, *tim, *bu; static u8 *w; static unit *U; static s32 *set;      /* set of a block, -1 = out */
static u32 **ST, *SN, **SB; static u8 **SH;             /* per set: times, blocks, was it a hit */
static void build(u32 s, const u32 *list, int n) {      /* the blocks of a set in the order of time */
    u32 tot = 0; for(int i = 0; i < n; i++) tot += cnt[list[i]];
    free(ST[s]); free(SB[s]); free(SH[s]); u32 *t = ST[s] = malloc(4 * (tot + 2)), *b = SB[s] = malloc(4 * (tot + 2)); u8 *h = SH[s] = malloc(tot + 2); SN[s] = tot;
    typedef struct { u32 *t, *b, n; } run; run *r = malloc(sizeof(run) * (n + 1)); int m = n;
    for(int i = 0; i < n; i++) { u32 k = cnt[list[i]]; r[i].n = k; r[i].t = malloc(4 * k + 4); r[i].b = malloc(4 * k + 4); memcpy(r[i].t, tim + at[list[i]], 4 * k); for(u32 j = 0; j < k; j++) r[i].b[j] = list[i]; }
    while(m > 1) { int o = 0; for(int i = 0; i < m; i += 2) { if(i + 1 == m) { r[o++] = r[i]; break; } run a = r[i], c = r[i + 1], d; d.n = a.n + c.n; d.t = malloc(4 * d.n + 4); d.b = malloc(4 * d.n + 4);
        u32 x = 0, y = 0; for(u32 k = 0; k < d.n; k++) if(y >= c.n || (x < a.n && a.t[x] < c.t[y])) { d.t[k] = a.t[x]; d.b[k] = a.b[x++]; } else { d.t[k] = c.t[y]; d.b[k] = c.b[y++]; } free(a.t); free(a.b); free(c.t); free(c.b); r[o++] = d; } m = o; }
    if(n) { memcpy(t, r[0].t, 4 * tot); memcpy(b, r[0].b, 4 * tot); free(r[0].t); free(r[0].b); } free(r);
    for(u32 i = 0; i < tot; i++) h[i] = i && b[i] == b[i - 1]; t[tot] = ~0u; h[tot] = 0;
}
static void rebuild(u32 s) { static u32 *l[64]; int me = omp_get_thread_num(); if(!l[me]) l[me] = malloc(4 * nb); int n = 0; for(u32 u = 0; u < nu; u++) if(U[u].col >= 0) for(u32 k = (s + S - U[u].col % S) % S; k < U[u].n; k += S) if(cnt[U[u].b0 + k]) l[me][n++] = U[u].b0 + k; build(s, l[me], n); }
static s64 total(void) { s64 c = 0; for(u32 s = 0; s < S; s++) for(u32 i = 0; i < SN[s]; i++) if(!SH[s][i]) c += w[ST[s][i]]; return c; }
static s64 add(u32 b, u32 s) {                          /* what block b costs in set s */
    const u32 *t = ST[s], n = SN[s], *q = tim + at[b], m = cnt[b]; const u8 *h = SH[s]; s64 c = 0; u32 p = 0, last = ~0u;
    for(u32 i = 0; i < m; i++) { u32 x = q[i];
        if(p < n && t[p] < x) { u32 st = 1; while(p + st < n && t[p + st] < x) { p += st; st <<= 1; } while(st) { if(p + st < n && t[p + st] < x) p += st; st >>= 1; } p++; }
        if(p != last) { c += w[x]; if(h[p]) c += w[t[p]]; last = p; } }
    return c;
}
int main(int c, char **v) {
    S = atoi(v[1]); FILE *f = fopen(v[2], "rb"); u32 hd[3]; if(fread(hd, 4, 3, f) != 3) return 1; nu = hd[0]; nb = hd[1]; nr = hd[2]; U = malloc(nu * sizeof(unit)); ref = malloc(4 * nr); w = malloc(nr + 1);
    if(fread(U, sizeof(unit), nu, f) != nu || fread(ref, 4, nr, f) != nr || fread(w, 1, nr, f) != nr) return 1; fclose(f);
    int sweeps = atoi(v[4]); unsigned seed = atoi(v[5]); srand(seed);
    cnt = calloc(nb + 1, 4); at = calloc(nb + 1, 4); tim = malloc(4 * nr); for(u32 i = 0; i < nr; i++) cnt[ref[i]]++; for(u32 i = 0, a = 0; i < nb; i++) { at[i] = a; a += cnt[i]; } u32 *k = calloc(nb, 4); for(u32 i = 0; i < nr; i++) tim[at[ref[i]] + k[ref[i]]++] = i;
    ST = calloc(S, sizeof(*ST)); SB = calloc(S, sizeof(*SB)); SH = calloc(S, sizeof(*SH)); SN = calloc(S, 4);
    s64 *weight = calloc(nu, 8); for(u32 u = 0; u < nu; u++) for(u32 i = 0; i < U[u].n; i++) weight[u] += cnt[U[u].b0 + i];
    u32 *ord = malloc(4 * nu); for(u32 i = 0; i < nu; i++) ord[i] = i; for(u32 i = 1; i < nu; i++) { u32 x = ord[i]; int j = i; for(; j && weight[ord[j - 1]] < weight[x]; j--) ord[j] = ord[j - 1]; ord[j] = x; }
    #pragma omp parallel for schedule(dynamic)
    for(u32 s = 0; s < S; s++) rebuild(s);
    printf("start %lld\n", (long long)total()); fflush(stdout);
    if(seed > 100) { for(u32 u = 0; u < nu; u++) if(!U[u].fixed) U[u].col = -1;      /* from nothing, the busiest first */
        #pragma omp parallel for schedule(dynamic)
        for(u32 s = 0; s < S; s++) rebuild(s); }
    s64 *gain = calloc(nu, 8);
    for(int q = 0; q < sweeps; q++) { int moved = 0;
        for(u32 o = 0; o < nu; o++) { u32 u = ord[o]; if(U[u].fixed == 1 || !weight[u]) continue; int old = U[u].col; U[u].col = -1; u32 n = U[u].n;
            if(old >= 0) {
                #pragma omp parallel for schedule(dynamic)
                for(u32 i = 0; i < (n < S ? n : S); i++) rebuild((old + i) % S); }
            s64 *cost = calloc(S, 8);
            #pragma omp parallel
            { s64 *my = calloc(S, 8);
              #pragma omp for schedule(dynamic)
              for(u32 z = 0; z < n * S; z++) { u32 i = z / S, s = z % S; if(cnt[U[u].b0 + i]) my[(s + S * 64 - i) % S] += add(U[u].b0 + i, s); }
              #pragma omp critical
              for(u32 s = 0; s < S; s++) cost[s] += my[s];
              free(my); }
            if(U[u].fixed == 2) { int o2 = (old + 256) % S; for(u32 s = 0; s < S; s++) if((int)s != old && (int)s != o2) cost[s] = 1ll << 60; } int best = old >= 0 ? old : 0; s64 worst = 0; for(u32 s = 0; s < S; s++) { if(cost[s] < cost[best]) best = s; if(cost[s] > worst && cost[s] < 1ll << 59) worst = cost[s]; } gain[u] = worst - cost[best]; moved += best != old; U[u].col = best; free(cost);
            #pragma omp parallel for schedule(dynamic)
            for(u32 i = 0; i < (n < S ? n : S); i++) rebuild((best + i) % S);
        }
        printf("sweep %d moved %d misses %lld\n", q, moved, (long long)total()); fflush(stdout); f = fopen(v[3], "w"); for(u32 u = 0; u < nu; u++) fprintf(f, "%d %lld %lld\n", U[u].col, (long long)weight[u], (long long)gain[u]); fclose(f); if(!moved) break; }
    return 0;
}
