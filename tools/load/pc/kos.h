/* PC stand-in for disc_test.c */
#pragma once
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <pthread.h>
#include <time.h>
typedef pthread_mutex_t mutex_t; typedef pthread_cond_t condvar_t; typedef uint32_t uint32;
#define MUTEX_INITIALIZER PTHREAD_MUTEX_INITIALIZER
#define COND_INITIALIZER PTHREAD_COND_INITIALIZER
#define mutex_lock pthread_mutex_lock
#define mutex_unlock pthread_mutex_unlock
#define cond_wait pthread_cond_wait
#define cond_broadcast pthread_cond_broadcast
#define irq_inside_int() 0
enum { ERR_OK = 0, ERR_SYS = 1, CDROM_READ_PIO = 0, CDROM_READ_DMA = 1 };
typedef struct { int x; } CDROM_TOC;
int cdrom_reinit(void); int cdrom_read_toc(CDROM_TOC *t, bool high); uint32 cdrom_locate_data_track(CDROM_TOC *t);
typedef struct { int prio; } kthread_t;
enum { PRIO_DEFAULT = 10 };
static inline kthread_t *thd_get_current(void) { static __thread kthread_t t; return &t; }
static inline int thd_set_prio(kthread_t *t, int p) { t->prio = p; return 0; }
void thd_sleep(int ms); void *thd_create(bool d, void *(*f)(void *), void *a); uint64_t timer_ms_gettime64(void); uint64_t timer_us_gettime64(void);
