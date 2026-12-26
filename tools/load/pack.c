/* pack.c - makes start.lz: everything the game reads ahead (viewer.c ahead_always, ahead_round), packed, in the order in which it is wanted, once for every
 * place: one sweep over the disc without a jump. readahead.c takes from it what it finds there; everything else comes from the files as before.
 * gcc -O2 -o pack pack.c -lpthread; pack DIR_OF_THE_DISC_FILES OUT [JOBS]
 *   sector 0..: "CTZ2", files, entries, sectors of this table; per file: name[24], size; per entry: u16 file, u8 block (of 128 KB) of the file, u8 its sectors,
 *   u32 sector in start.lz << 8 | sectors there (the same number: not packed).  Entries in the order of their places
 *   then "SUM1", number; per part: name[20], from, bytes, sum; the sum of all before: what the fast start reads (readahead.c) */
#include <stdio.h>
#include <pthread.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include "lz.h"
#include "../../src/dc/viewer/unlz.h"
#define SEC 2048
#define BLOCK 64
typedef struct { char name[24]; uint32_t size; uint8_t *mem; } file_t;
typedef struct { uint16_t file; uint8_t unit, n; } ent_t;
typedef struct { uint8_t *z; int k, n; } unit_t;
static file_t F[512]; static int nf;
static ent_t E[4096]; static int ne;
static unit_t *U[512];
static const char *dir;
static int pick(const char *name) {
    for(int i = 0; i < nf; i++) if(!strcmp(F[i].name, name)) return F[i].mem ? i : -1;
    char p[600]; struct stat st;
    file_t *f = &F[nf++]; snprintf(f->name, sizeof(f->name), "%s", name); snprintf(p, sizeof(p), "%s/%s", dir, name);
    if(nf > 500 || stat(p, &st) || !st.st_size) return -1;
    FILE *h = fopen(p, "rb"); f->size = (uint32_t)st.st_size; f->mem = calloc(1, (f->size + SEC - 1) / SEC * SEC + LZ_MAX); U[nf - 1] = calloc(f->size / LZ_MAX + 1, sizeof(unit_t));
    if(!h || fread(f->mem, 1, f->size, h) != f->size) exit(1);
    fclose(h); return nf - 1;
}
static int from;                                        /* first entry of this place: nothing twice in it */
static int want(const char *name, uint32_t off, uint32_t len) {      /* as ra_want */
    int f = pick(name);
    if(f < 0) return 0;
    if(!len || len > F[f].size - off) len = F[f].size - off;
    for(uint32_t u = off / LZ_MAX; u * LZ_MAX < off + len; u++) {
        uint32_t end = (off + len + SEC - 1) / SEC, n = end - u * BLOCK;
        if(n > BLOCK) n = BLOCK;
        int i = from; while(i < ne && !(E[i].file == f && E[i].unit == u)) i++;
        if(i < ne || u > 255) continue;
        if(U[f][u].n < (int)n) U[f][u].n = (int)n;
        E[ne++] = (ent_t){ (uint16_t)f, (uint8_t)u, 0 };
    }
    return 1;
}
static uint32_t le(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static void chunks(const char *pak, const float *at) {     /* as ahead_poll */
    int f = pick(pak);
    if(f < 0) return;
    const uint8_t *m = F[f].mem;
    want(pak, 0, le(m + 32) + le(m + 36));
    for(uint32_t i = 0; at && i < le(m + 16); i++) {
        const uint8_t *d = m + le(m + 20) + 64 * i; float o[8]; memcpy(o, d, 32);
        float dx = (at[0] > o[0] ? at[0] - o[0] : o[0] - at[0]) - o[4], dz = (at[2] > o[2] ? at[2] - o[2] : o[2] - at[2]) - o[6];
        if(dx < 0) dx = 0;
        if(dz < 0) dz = 0;
        if(dx * dx + dz * dz < 2500.0f * 2500.0f) for(uint32_t p = le(d + 32) / LZ_MAX; p * LZ_MAX < le(d + 32) + le(d + 36); p++) want(pak, p * LZ_MAX, LZ_MAX);
    }
}
static void place(const char *c, int town, const float *at, const float (*other)[3]) {
    char fn[40];
    static const char *const first[] = { "ja_load.pak", "chars.map", "man.mot" }, *const stage[] = { "stage.pak", "crazyx.snd", "crazy1d.snd" },
        *const a[] = { "%s.sky", "%s.cam", "%s.pak", "%s.zon", "%s.pvs", "%s.wal", "%s.cl2" }, *const b[] = { "%s.lit", "%s.gam", "trafcar.pak", "%s.trf", "%s.prp", "ped.mot", "peds.pak", "pw.mot", "%s.ral" };
    from = ne;
    for(int i = 0; i < 3; i++) want(first[i], 0, 0);
    if(town) { want("traf.snd", 0, 0); snprintf(fn, sizeof(fn), "rail%s.snd", c); want(fn, 0, 0); } else for(int i = 0; i < 3; i++) if(i < 2 || !strcmp(c, "x1d")) want(stage[i], 0, 0);
    if(!town && c[1] == '1' && c[2] < 'i' && 0xB6 >> (c[2] - 'a') & 1) for(int i = 0; i < 6; i++) { snprintf(fn, sizeof(fn), i < 5 ? "x0304000%d.str" : "x03020000.str", i); want(fn, 0, 0); }      /* the crowd */
    want("hud.pak", 0, 0); want("ja_hud.pak", 0, 0);
    for(int i = 0; i < 7; i++) { snprintf(fn, sizeof(fn), a[i], c); want(fn, 0, i == 2 ? LZ_MAX : 0); }
    snprintf(fn, sizeof(fn), "%s.pak", c); if(town) chunks(fn, at); else want(fn, 0, 0);
    snprintf(fn, sizeof(fn), "scr_%s.ctm", c); want(fn, 0, LZ_MAX);
    for(int i = 0; i < 9; i++) if(town || b[i][0] == '%' || (i == 2 && (!strcmp(c, "x1f") || !strcmp(c, "x1d")))) { snprintf(fn, sizeof(fn), i == 8 && !town ? "%s.run" : b[i], c); want(fn, 0, 0); }
    if(town) want("pass.vox", 0, 84 * 1024);
    snprintf(fn, sizeof(fn), "%s.pak", c); for(int i = 0; other && i < 3; i++) chunks(fn, other[i]);      /* what is new there */
}
static pthread_mutex_t L = PTHREAD_MUTEX_INITIALIZER; static int next_f, next_u;
static void *work(void *p) {
    (void)p;
    for(;;) {
        pthread_mutex_lock(&L);
        while(next_f < nf && (!F[next_f].mem || next_u > (int)((F[next_f].size - 1) / LZ_MAX))) { next_f++; next_u = 0; }
        int f = next_f, u = next_u++;
        pthread_mutex_unlock(&L);
        if(f >= nf) return NULL;
        unit_t *q = &U[f][u];
        if(!q->n) continue;
        const uint8_t *s = F[f].mem + (size_t)u * LZ_MAX;
        static _Thread_local uint32_t o[LZ_MAX / 4 + 256], t[LZ_MAX / 4];
        int k = lz_best(s, q->n * SEC, (uint8_t *)o);
        if(k && unlz(t, sizeof(t), o, (uint32_t)k) != (uint32_t)q->n * SEC) { printf("wrong: %s\n", F[f].name); exit(1); }
        if(k && memcmp(t, s, (size_t)q->n * SEC)) { printf("wrong data: %s\n", F[f].name); exit(1); }
        if(k) memset((uint8_t *)o + k, 0, (size_t)(-k & (SEC - 1)));      /* or what is behind it depends on which thread was how fast */
        k = k ? (k + SEC - 1) / SEC : q->n;
        if(k * 100 > q->n * 97) k = q->n;                                   /* not worth the work */
        q->k = k; q->z = calloc((size_t)k, SEC); memcpy(q->z, k < q->n ? (const void *)o : s, (size_t)k * SEC);
    }
}
int main(int c, char **v) {
    if(c < 3) return 2;
    dir = v[1]; int jobs = c > 3 ? atoi(v[3]) : 4; char fn[600];
    static const char *const menu[] = { "title.pak", "menu.pak", "ja_menu.pak", "map.pak", "tape.pak", "load.ctm", "dest.pak", "select.pak", "hud.pak", "ja_hud.pak", "over.pak", "result.pak", "result.snd" },
        *const eng[15] = { "angel", "bixbite", "venus", "zax", "slash", "iceman", "cinnamon", "hotd", "axel", "bdjoe", "gena", "gus", "bicycle", "babycar", "horse" }, *const town[3] = { "ac", "lv", "sa" };
    static const float begin[3][3] = { { 705, 1504, 1837 }, { 257, 4.6f, -2136 }, { 1390, 3.5f, -4190 } };       /* drivin.h, the ordinary round */
    float extra[3][3][3] = { { { 598, 1504.5f, 1548 }, { 705, 1504, 1837 } }, { { 327.8f, 2.6f, -12833 }, { 253, 4.6f, -2045 } }, { { -3308, 14.65f, -4048 }, { 1390, 3.5f, -4600 } } };       /* ANOTHER DAY (drivin.h); 3-A 3-B S-S, crazyx_tab.h; the route of the test images. A place not in the list is only read the slower way */
    for(int i = 0; i < 13; i++) want(menu[i], 0, 0);
    for(int i = 0; i < 15; i++) { snprintf(fn, sizeof(fn), "car%02d.pak", i); want(fn, 0, 0); snprintf(fn, sizeof(fn), "d%02d.pak", i); want(fn, 0, 0); snprintf(fn, sizeof(fn), "eng_%s.snd", eng[i]); want(fn, 0, 0); snprintf(fn, sizeof(fn), "drv_%s.vox", eng[i]); want(fn, 0, 4096); if(i > 11) want("ride.mot", 0, 0); }
    for(int i = 0; i < 3; i++) { snprintf(fn, sizeof(fn), "%s.cam", town[i]); int f = pick(fn); if(f >= 0) memcpy(extra[i][2], F[f].mem, 12); else memcpy(extra[i][2], begin[i], 12); place(town[i], 1, begin[i], extra[i]); }
    for(int s = 1; s < 3; s++) for(char q = 'a'; q <= 'z'; q++) {           /* own courses: the start is in crazyx_tab.h; they are small, all of the pak */
        char p[8]; snprintf(p, sizeof(p), "x%d%c", s, q); snprintf(fn, sizeof(fn), "%s.pak", p);
        if(pick(fn) < 0) { nf--; continue; }
        place(p, 0, NULL, NULL);
    }
    pthread_t t[16]; for(int i = 0; i < jobs && i < 16; i++) pthread_create(&t[i], NULL, work, NULL); for(int i = 0; i < jobs && i < 16; i++) pthread_join(t[i], NULL);
    /* sums of what the fast start reads before the first picture (readahead.c, right) */
    static const struct { const char *name; uint32_t at, n; } early[] = { { "pad.bin", 0, 0 }, { "pause.pak", 0, 0 }, { "fx.pak", 0, 0 }, { "say.vox", 0, 8192 }, { "logo.ctm", 0, 128 * 1024 }, { "logo.ctm", 128 * 1024, 34 * 1024 }, { "logo.ctm", 162 * 1024, 94 * 1024 }, { "logo.ctm", 256 * 1024, 128 * 1024 } };      /* as they are read, so that each is looked at when it comes */
    uint8_t tail[8 + 12 * 32] = "SUM1"; uint32_t ns = 0;
    for(int i = 0; i < 8; i++) {
        char p[600]; struct stat st; uint32_t n = early[i].n, h = 0; snprintf(p, sizeof(p), "%s/%s", dir, early[i].name);
        FILE *f = stat(p, &st) ? NULL : fopen(p, "rb"); if(!f) continue;
        if(!n) n = (uint32_t)st.st_size;
        uint32_t whole = (n + SEC - 1) / SEC * SEC; uint8_t *m = calloc(1, whole), *q = tail + 8 + ns * 32;
        fseek(f, early[i].at, SEEK_SET); if(early[i].at + n > st.st_size || fread(m, 1, whole, f) < n) { fclose(f); free(m); continue; }
        for(uint32_t k = 0; k < whole / 4; k++) h = (h << 5 | h >> 27) + ((uint32_t *)(void *)m)[k];
        strcpy((char *)q, early[i].name); memcpy(q + 20, &early[i].at, 4); memcpy(q + 24, &whole, 4); memcpy(q + 28, &h, 4); ns++; fclose(f); free(m);
    }
    {                                                   /* the names and sizes of all files, as readahead.c name_sum */
        DIR *d = opendir(dir); struct dirent *e; struct stat st; uint32_t all = 0, h; uint8_t *q = tail + 8 + ns++ * 32; char p[900];
        while(d && (e = readdir(d))) {
            char b[256]; int i = 0; for(; e->d_name[i] && i < 255; i++) b[i] = (char)tolower((unsigned char)e->d_name[i]);
            b[i] = 0; snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
            if(b[0] == '.' || stat(p, &st) || !strcmp(b, "1st_read.bin") || !strcmp(b, "start.txt") || !strcmp(b, "start.lz")) continue;
            h = (uint32_t)st.st_size; for(i = 0; b[i]; i++) h = (h << 5 | h >> 27) + (uint8_t)b[i] * 0x9E3779B1u;
            all += h;
        }
        if(d) closedir(d);
        strcpy((char *)q, "*"); memcpy(q + 28, &all, 4);
    }
    memcpy(tail + 4, &ns, 4);
    int used = 16 + nf * 28 + ne * 8, head = (used + 12 + (int)ns * 32 + SEC - 1) / SEC;
    uint8_t *h = calloc((size_t)head, SEC), *p = h + 16; uint32_t at = (uint32_t)head, x[4] = { 0x325a5443, (uint32_t)nf, (uint32_t)ne, (uint32_t)head };
    memcpy(h, x, 16);
    for(int i = 0; i < nf; i++, p += 28) { memcpy(p, F[i].name, 24); memcpy(p + 24, &F[i].size, 4); }
    FILE *o = fopen(v[2], "wb"); if(!o) return 1;
    fseek(o, (long)head * SEC, SEEK_SET);
    double raw = 0;
    for(int i = 0; i < ne; i++, p += 8) {
        const unit_t *q = &U[E[i].file][E[i].unit]; uint32_t w = at << 8 | (uint32_t)q->k;
        E[i].n = (uint8_t)q->n; memcpy(p, &E[i], 4); memcpy(p + 4, &w, 4);
        if(fwrite(q->z, SEC, (size_t)q->k, o) != (size_t)q->k) return 1;
        at += (uint32_t)q->k; raw += q->n;
    }
    memcpy(h + used, tail, 8 + ns * 32);
    { uint32_t s = 0; for(uint32_t k = 0; k < (used + 8 + ns * 32) / 4; k++) s = (s << 5 | s >> 27) + ((uint32_t *)(void *)h)[k]; memcpy(h + used + 8 + ns * 32, &s, 4); }
    rewind(o); if(fwrite(h, SEC, (size_t)head, o) != (size_t)head || fclose(o)) return 1;
    printf("start.lz: %d files, %d blocks, table %d KB, %.1f MB for %.1f MB\n", nf, ne, head * 2, at / 512.0, raw / 512.0);
    return 0;
}
