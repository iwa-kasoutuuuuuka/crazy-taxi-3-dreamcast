/* 偽の VMU 8 枚 */
#include <kos.h>
#include <time.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include <dc/maple/vmu.h>
#include "fakevmu.h"
void (*card_wrote)(int card, int whole);                /* for the tests: the file is on the card */
card_t C[8] = { { .plug = 1, .freeb = 200 } }; int delay_us, nwrite; static maple_device_t M[8] = { {{2}},{{2}},{{2}},{{2}},{{2}},{{2}},{{2}},{{2}} };
static card_t *cd(maple_device_t *m) { return &C[m - M]; }
maple_device_t *maple_enum_dev(int p, int u) { int i = p * 2 + u - 1; return __atomic_load_n(&C[i].plug, __ATOMIC_ACQUIRE) ? &M[i] : NULL; }
static void slow(void) { if(delay_us) usleep((unsigned)delay_us); }
int vmufs_read(maple_device_t *m, const char *f, void **o, int *l) { card_t *c = cd(m); int i = f[9] - 'A'; slow(); *o = 0; *l = 0; if(!c->plug || c->rderr) return -1; if(!c->on[i]) return -2; int n = c->blk[i] * 512; *o = malloc(n); memcpy(*o, c->d[i], n); *l = n; return 0; }
int vmufs_free_blocks(maple_device_t *m) { slow(); return cd(m)->plug ? cd(m)->freeb : -1; }
int vmufs_write(maple_device_t *m, const char *f, void *b, int l, int fl) {
    card_t *c = cd(m); int i = f[9] - 'A', cut = -1, need = (l + 511) / 512, had = c->on[i] ? c->blk[i] : 0; (void)fl; nwrite++; slow(); if(!c->plug) return -1; if(need > 5 || c->freeb + had < need) return -7;
    if(c->wrerr > 0) { c->wrerr--; cut = rand() % l; } if(c->pull) { cut = rand() % l; c->plug = 0; c->pull = 0; }
    c->freeb += had - need; c->blk[i] = need;
    c->on[i] = 1; memcpy(c->d[i], b, cut < 0 ? l : cut); if(card_wrote) card_wrote(m - M, cut < 0); slow(); return cut < 0 ? 0 : -4; }
int vmu_pkg_build(vmu_pkg_t *s, uint8_t **d, int *k) { *k = 640 + s->data_len; *d = calloc(1, *k); memcpy(*d + 128, s->icon_data, 512); memcpy(*d + 640, s->data, s->data_len); return 0; }
/* 同じカードのブロック単位の中身(replay_card.c 用)。上のファイル単位の CT3_SAVE とは別の入れ物で、互いに見えない */
uint8_t card_mem[8][256][512];
static uint8_t *block(maple_device_t *m, unsigned b) {
    uint8_t (*c)[512] = card_mem[m - M];
    if(c[255][0] != 0x55) {
        vmu_root_t *r = (vmu_root_t *)(void *)c[255]; uint16_t *f = (uint16_t *)(void *)c[254]; int i;
        memset(r->magic, 0x55, 16); r->fat_loc = 254; r->fat_size = 1; r->dir_loc = 253; r->dir_size = 13; r->blk_cnt = 200;
        for(i = 0; i < 256; i++) f[i] = 0xfffc;
        for(i = 241; i < 254; i++) f[i] = i == 241 ? 0xfffa : (uint16_t)(i - 1);
        f[254] = f[255] = 0xfffa;
    }
    return c[b & 255];
}
int vmu_block_read(maple_device_t *m, uint16_t b, uint8_t *o) { if(delay_us) usleep((unsigned)delay_us / 20); if(!cd(m)->plug) return -1; memcpy(o, block(m, b), 512); return 0; }
int vmu_block_write(maple_device_t *m, uint16_t b, const uint8_t *i) { if(delay_us) usleep((unsigned)delay_us / 4); if(!cd(m)->plug) return -1; memcpy(block(m, b), i, 512); return 0; }
void vmufs_dir_fill_time(vmu_dir_t *d) { d->timestamp.cent = 0x20; }
int vmufs_mutex_lock(void) { return 0; } int vmufs_mutex_unlock(void) { return 0; }
/* save.c が壊れた見出しを探して消す時に使う。ファイル単位のこの模型には FAT も見出しも無い (fat_size 0) ので、調べずに進み、消すことはできない。本物の vmufs.c での試験は tools/regress/card_test.sh */
int vmufs_root_read(maple_device_t *m, vmu_root_t *r) { (void)m; memset(r, 0, sizeof *r); return 0; } int vmufs_dir_blocks(vmu_root_t *r) { return r->dir_size * 512; }
int vmufs_dir_read(maple_device_t *m, vmu_root_t *r, vmu_dir_t *d) { (void)m; (void)r; (void)d; return -1; } int vmufs_dir_write(maple_device_t *m, vmu_root_t *r, vmu_dir_t *d) { (void)m; (void)r; (void)d; return -1; }
int vmufs_file_read(maple_device_t *m, uint16_t *f, vmu_dir_t *d, void *o) { (void)m; (void)f; (void)d; (void)o; return -1; }
int vmufs_fat_read(maple_device_t *m, vmu_root_t *r, uint16_t *f) { (void)m; (void)r; (void)f; return -1; } int vmufs_dir_find(vmu_root_t *r, vmu_dir_t *d, const char *n) { (void)r; (void)d; (void)n; return -1; }
