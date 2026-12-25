/* ui.c の確認用: KOS の代わり。src/host/kos.h の宣言を使い、送信列と VRAM と色表を書き出す */
#include "kos.h"
#undef __asm__
#undef PVR_SET
#include <fcntl.h>
uint8_t host_sq[32] __attribute__((aligned(32))); static float mtx_[4][4]; float (*host_m)[4] = mtx_;
uint8_t vram[8 << 20]; uint32_t pal[1024], palcfg; static size_t vtop; static uint8_t ta[4 << 20]; size_t tn; int bad, live; void *host_ta(void) { return ta; }
void host_set(uint32_t r, uint32_t v) { if(r >= 0x1000 && r < 0x2000) pal[(r - 0x1000) / 4] = v; else if(r == 0x108) palcfg = v; }
file_t fs_open(const char *n, int f) { return open(n, f); } void fs_close(file_t f) { close(f); } off_t fs_seek(file_t f, off_t o, int w) { return lseek(f, o, w); } ssize_t fs_read(file_t f, void *b, size_t n) { return read(f, b, n); }
size_t fs_total(file_t f) { off_t e = lseek(f, 0, 2); lseek(f, 0, 0); return e; }
size_t vram_limit = 8 << 20; static size_t sz[256]; static size_t at[256]; static int na;
pvr_ptr_t pvr_mem_malloc(size_t n) { n = (n + 31) & ~31u; if(vtop + n > vram_limit || na == 256) return NULL; at[na] = vtop; sz[na++] = n; vtop += n; live++; return (void *)(uintptr_t)(0xa4000000u + vtop - n); }
void pvr_mem_free(pvr_ptr_t p) { size_t o = (uintptr_t)p & 0x7fffff; int ok = 0; for(int i = 0; i < na; i++) if(sz[i] && at[i] == o) { sz[i] = 0; ok = 1; } if(!ok) { printf("BAD FREE\n"); bad++; } live--; while(na && !sz[na - 1]) { na--; vtop = at[na]; } }
void pvr_txr_load(const void *s, pvr_ptr_t d, uint32_t n) { memcpy(vram + ((uintptr_t)d & 0x7fffff), s, n); }
void pvr_dr_commit(void *p) { uint32_t *w = p; float *f = p; if(w[0] >> 29 == 7) { for(int i = 1; i < 6; i++) if(!(fabsf(f[i]) < 1e5f) || (i == 3 && f[i] <= 0)) { if(!bad++) printf("BAD VERTEX word %d %g\n", i, f[i]); } } else if(!w[0]) { bad++; printf("ZERO HEADER\n"); } if(tn + 32 <= sizeof(ta)) memcpy(ta + tn, p, 32); tn += 32; }
void dump(const char *fn) { FILE *f = fopen(fn, "wb"); uint32_t n = (uint32_t)tn; fwrite(&n, 4, 1, f); fwrite(ta, 1, tn, f); fwrite(pal, 4, 1024, f); fwrite(vram, 1, sizeof(vram), f); fclose(f); }
