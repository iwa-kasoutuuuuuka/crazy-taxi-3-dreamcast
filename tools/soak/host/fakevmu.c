/* 偽の VMU 8 枚 */
#include <kos.h>
#include <time.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include "fakevmu.h"
card_t C[8] = { { .plug = 1, .freeb = 200 } }; int delay_us, nwrite; static maple_device_t M[8] = { {{2}},{{2}},{{2}},{{2}},{{2}},{{2}},{{2}},{{2}} };
static card_t *cd(maple_device_t *m) { return &C[m - M]; }
maple_device_t *maple_enum_dev(int p, int u) { int i = p * 2 + u - 1; return __atomic_load_n(&C[i].plug, __ATOMIC_ACQUIRE) ? &M[i] : NULL; }
static void slow(void) { if(delay_us) thd_sleep(delay_us / 1000 + 1); }
int vmufs_read(maple_device_t *m, const char *f, void **o, int *l) { card_t *c = cd(m); int i = f[9] - 'A'; slow(); *o = 0; *l = 0; if(!c->plug || c->rderr) return -1; if(!c->on[i]) return -2; int n = c->blk[i] * 512; *o = malloc(n); memcpy(*o, c->d[i], n); *l = n; return 0; }
int vmufs_free_blocks(maple_device_t *m) { slow(); return cd(m)->plug ? cd(m)->freeb : -1; }
int vmufs_write(maple_device_t *m, const char *f, void *b, int l, int fl) {
    card_t *c = cd(m); int i = f[9] - 'A', cut = -1, need = (l + 511) / 512, had = c->on[i] ? c->blk[i] : 0; (void)fl; nwrite++; slow(); if(!c->plug) return -1; if(need > 5 || c->freeb + had < need) return -7;
    if(c->wrerr > 0) { c->wrerr--; cut = rand() % l; } if(c->pull) { cut = rand() % l; c->plug = 0; c->pull = 0; }
    c->freeb += had - need; c->blk[i] = need;
    c->on[i] = 1; memcpy(c->d[i], b, cut < 0 ? l : cut); slow(); return cut < 0 ? 0 : -4; }
int vmu_pkg_build(vmu_pkg_t *s, uint8_t **d, int *k) { *k = 640 + s->data_len; *d = calloc(1, *k); memcpy(*d + 128, s->icon_data, 512); memcpy(*d + 640, s->data, s->data_len); return 0; }
/* save.c が壊れた見出しを探して消す時に使う。ファイル単位のこの模型には FAT も見出しも無い (fat_size 0) ので、調べずに進み、消すことはできない。本物の vmufs.c での試験は tools/regress/card_test.sh */
int vmufs_root_read(maple_device_t *m, vmu_root_t *r) { (void)m; memset(r, 0, sizeof *r); return 0; } int vmufs_dir_blocks(vmu_root_t *r) { return r->dir_size * 512; }
int vmufs_dir_read(maple_device_t *m, vmu_root_t *r, vmu_dir_t *d) { (void)m; (void)r; (void)d; return -1; } int vmufs_dir_write(maple_device_t *m, vmu_root_t *r, vmu_dir_t *d) { (void)m; (void)r; (void)d; return -1; }
int vmufs_file_read(maple_device_t *m, uint16_t *f, vmu_dir_t *d, void *o) { (void)m; (void)f; (void)d; (void)o; return -1; }
int vmufs_fat_read(maple_device_t *m, vmu_root_t *r, uint16_t *f) { (void)m; (void)r; (void)f; return -1; } int vmufs_dir_find(vmu_root_t *r, vmu_dir_t *d, const char *n) { (void)r; (void)d; (void)n; return -1; }
