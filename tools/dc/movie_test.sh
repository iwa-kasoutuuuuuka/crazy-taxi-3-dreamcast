#!/bin/bash
# WSL: movie_test.sh [MOVIE_DIR]   PC test of src/dc/movie.c (ASan, UBSan), then kos-cc with all warnings. CRC files go to MOVIE_DIR/../crc for movie_test.py
P="/mnt/g/Crazy Taxi 3"; D=${1:-$P/build/work_movie/out}; T=~/dc/work_movie/host; mkdir -p $T/dc "$D/../crc"; cd $T || exit 1; cp "$P"/src/dc/{movie,audio}.h "$P"/src/dc/movie.c "$P"/tools/dc/movie_test.c .
cat > kos.h <<'X'
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <stdbool.h>
#include <pthread.h>
#include <sys/types.h>
typedef int file_t; typedef void *pvr_ptr_t; typedef pthread_t kthread_t;
typedef struct { pthread_mutex_t m; pthread_cond_t c; int n; } semaphore_t;
#define FILEHND_INVALID -1
#define O_RDONLY 0
enum { PVR_LIST_TR_POLY = 2 }; enum { PVR_LIST_OP_POLY, PVR_FILTER_BILINEAR, PVR_CULLING_NONE, PVR_TXRENV_MODULATE, PVR_CMD_VERTEX, PVR_CMD_VERTEX_EOL, PVR_TXRFMT_RGB565 = 1 << 27, PVR_TXRFMT_YUV422 = 3 << 27, PVR_TXRFMT_VQ_ENABLE = 1 << 30, PVR_TXRFMT_TWIDDLED = 0 };
typedef struct { uint32_t flags; float x, y, z, u, v; uint32_t argb, oargb; } pvr_vertex_t; typedef struct { struct { int culling; } gen; struct { int env; } txr; } pvr_poly_cxt_t; typedef struct { int a[8]; } pvr_poly_hdr_t; typedef struct { uint32_t buttons; } cont_state_t;
file_t fs_open(const char *, int); int fs_close(file_t); size_t fs_total(file_t); off_t fs_seek(file_t, off_t, int); ssize_t fs_read(file_t, void *, size_t);
uint64_t timer_us_gettime64(void); pvr_ptr_t pvr_mem_malloc(size_t); void pvr_mem_free(pvr_ptr_t); void pvr_txr_load(const void *, pvr_ptr_t, uint32_t); void pvr_prim(const void *, size_t);
static inline void pvr_poly_cxt_col(pvr_poly_cxt_t *c, int l) { (void)l; memset(c, 0, sizeof(*c)); }
static inline void pvr_poly_cxt_txr(pvr_poly_cxt_t *c, int l, uint32_t f, int w, int h, pvr_ptr_t p, int b) { (void)l; (void)f; (void)w; (void)h; (void)p; (void)b; memset(c, 0, sizeof(*c)); }
static inline void pvr_poly_compile(pvr_poly_hdr_t *h, pvr_poly_cxt_t *c) { (void)c; memset(h, 0, sizeof(*h)); }
int pvr_wait_ready(void); static inline int pvr_wait_render_done(void) { return 0; } static inline void pvr_scene_begin(void) {} static inline void pvr_scene_finish(void) {} static inline void pvr_list_begin(int l) { (void)l; } static inline void pvr_list_finish(void) {}
static inline void sem_init(semaphore_t *s, int n) { pthread_mutex_init(&s->m, NULL); pthread_cond_init(&s->c, NULL); s->n = n; }
static inline void sem_wait(semaphore_t *s) { pthread_mutex_lock(&s->m); while(!s->n) pthread_cond_wait(&s->c, &s->m); s->n--; pthread_mutex_unlock(&s->m); }
static inline void sem_signal(semaphore_t *s) { pthread_mutex_lock(&s->m); s->n++; pthread_cond_signal(&s->c); pthread_mutex_unlock(&s->m); }
static inline void sem_destroy(semaphore_t *s) { pthread_mutex_destroy(&s->m); pthread_cond_destroy(&s->c); }
static inline kthread_t *thd_create(int d, void *(*f)(void *), void *a) { (void)d; pthread_t *t = malloc(sizeof(*t)); pthread_create(t, NULL, f, a); return t; } static inline void thd_join(kthread_t *t, void *r) { (void)r; pthread_join(*t, NULL); free(t); }
extern cont_state_t pad;
#define MAPLE_FUNC_CONTROLLER 1
#define MAPLE_FOREACH_BEGIN(f, t, c) { t *c = &pad;
#define MAPLE_FOREACH_END() }
X
echo '#include <kos.h>' > dc/pvr.h
gcc -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wextra -Wno-misleading-indentation -pthread -I. -o t movie_test.c movie.c && ./t "$D" "$D/../crc" || exit 1
. ~/dc/kos/environ.sh; mkdir -p ../sh && cd ../sh && cp "$P"/src/dc/{movie,audio}.[ch] . && kos-cc -O3 -ffast-math -Wall -Wextra -std=gnu11 -c movie.c -o movie.o && ~/dc/sh-elf/bin/sh-elf-size movie.o && echo "kos-cc ok"
