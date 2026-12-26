/* PC stand-in for the KallistiOS calls used by src/dc/viewer/viewer.c.  Records the TA stream and VRAM.
 * Disc: simulated clock, READ_SEEK seconds per seek + READ_RATE bytes/s (assumed CD-R class figures, not measured). */
#ifndef HOST_KOS_H
#define HOST_KOS_H
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <malloc.h>
#include <pthread.h>
#include <semaphore.h>
#include <sched.h>
#include <stdbool.h>
#include <sys/types.h>
#include <fcntl.h>
#include <unistd.h>
#define __asm__(x)
typedef volatile uint32_t vuint32;
#define KOS_INIT_FLAGS(x) extern int host_dummy
#define FILEHND_INVALID (-1)
typedef int file_t;
typedef pthread_mutex_t mutex_t;
#define MUTEX_INITIALIZER PTHREAD_MUTEX_INITIALIZER
#define mutex_lock pthread_mutex_lock
#define mutex_unlock pthread_mutex_unlock
typedef sem_t semaphore_t;
#define sem_init(s, n) sem_init(s, 0, n)
#define sem_signal sem_post
#define thd_pass() thd_sleep(1)            /* the clock of the PC build must go on while the main thread waits for the disc */
void thd_sleep(int ms);
typedef float matrix_t[4][4];
typedef void *pvr_ptr_t;
typedef uint32_t pvr_dr_state_t;
typedef struct { uint32_t flags; float x, y, z, u, v; uint32_t argb, oargb; } pvr_vertex_t;
typedef struct { uint32_t w[8]; } pvr_poly_hdr_t;
typedef struct { int tex; } pvr_poly_cxt_t;
typedef struct { int opb_sizes[5], vertex_buf_size, dma_enabled, fsaa_enabled, autosort_disabled, opb_overflow_count, vbuf_doublebuf_disabled; } pvr_init_params_t;
typedef struct { uint64_t rnd_last_time; } pvr_stats_t;
typedef struct { uint32_t buttons; int ltrig, rtrig, joyx, joyy; } cont_state_t;
enum { PVR_BINSIZE_0 = 0, PVR_BINSIZE_16 = 16, PVR_BINSIZE_32 = 32, PVR_LIST_OP_POLY = 0, PVR_LIST_TR_POLY = 2, PVR_LIST_PT_POLY = 4 };
enum { CONT_A = 4, CONT_START = 8, CONT_Y = 512, CONT_B = 2, CONT_X = 1024, CONT_DPAD_UP = 16, CONT_DPAD_DOWN = 32, CONT_DPAD_LEFT = 64, CONT_DPAD_RIGHT = 128 };
#define PVR_CMD_VERTEX 0xe0000000u
#define PVR_CMD_VERTEX_EOL 0xf0000000u
#define PVR_CMD_USERCLIP 0x20000000u
#define PVR_TXRFMT_RGB565 0
#define PVR_TXRFMT_NONTWIDDLED 0
#define PVR_FILTER_NONE 0
#define pvr_poly_cxt_txr(c, ...) ((c)->tex = 0)
#define pvr_poly_compile(h, c) (memset(h, 0, 32), (h)->w[0] = 0x82840000u, (void)(c))
#define MAPLE_FOREACH_BEGIN(f, t, v) { static t host_st; t *v = &host_st;
#define MAPLE_FOREACH_END() }
#define frsqrt(x) (1.0f / sqrtf(x))
#define fsqrt sqrtf
#define fsin sinf
#define fcos cosf
#define PVR_SET(r, v) ((void)(v))
#define pvr_set_bg_color(r, g, b) ((void)0)
#define vbuf_used() (1u << 30)           /* no such register here */
#define bfont_draw_str_ex(...) ((void)0)
#define pvr_get_stats(s) ((s)->rnd_last_time = 0)
#define pvr_dr_init(s) (*(s) = 0)
#define pvr_dr_finish() ((void)0)
#define pvr_dr_target(s) ((void *)((s) = 0, host_sq))
extern uint8_t host_sq[32];
extern float (*host_m)[4];
#define mat_load(m) memcpy(host_m, m, 64)
#define mat_trans_nodiv(x, y, z, w) do { float a_ = x, b_ = y, c_ = z; \
    x = a_ * host_m[0][0] + b_ * host_m[1][0] + c_ * host_m[2][0] + host_m[3][0]; \
    y = a_ * host_m[0][1] + b_ * host_m[1][1] + c_ * host_m[2][1] + host_m[3][1]; \
    w = a_ * host_m[0][3] + b_ * host_m[1][3] + c_ * host_m[2][3] + host_m[3][3]; } while(0)
file_t fs_open(const char *, int); void fs_close(file_t); off_t fs_seek(file_t, off_t, int); ssize_t fs_read(file_t, void *, size_t); size_t fs_total(file_t);
void pvr_init(pvr_init_params_t *); pvr_ptr_t pvr_mem_malloc(size_t); void pvr_mem_free(pvr_ptr_t); size_t pvr_mem_available(void);
void pvr_txr_load(const void *, pvr_ptr_t, uint32_t); void pvr_dr_commit(void *); void pvr_list_begin(int); void pvr_list_finish(void);
#define pvr_set_zclip(z) ((void)(z))
void pvr_scene_begin(void); void pvr_scene_finish(void); int pvr_wait_ready(void); uint64_t timer_us_gettime64(void);
#define timer_ms_gettime64() (timer_us_gettime64() / 1000)
void *thd_create(bool, void *(*)(void *), void *);
#endif
