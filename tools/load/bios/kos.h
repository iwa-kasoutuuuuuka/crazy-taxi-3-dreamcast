/* PC stand-in for the parts of KallistiOS that hardware/cdrom.c, gdrom.c and disc.c need; drive_test.c has the functions */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include "cd_defs.h"                                    /* constants out of KallistiOS's own dc/cdrom.h, made by test.sh */
typedef uint32_t uint32;
typedef void (*cdrom_stream_callback_t)(void *);
typedef struct { uint32_t entry[99], first, last, leadout_sector; } CDROM_TOC;
typedef struct { int id; } kthread_t;
typedef struct { int count; } mutex_t;
typedef struct { int count; } semaphore_t;
extern kthread_t *thd_current;
#define thd_get_current() thd_current
#define MUTEX_INITIALIZER { 0 }
#define RECURSIVE_MUTEX_INITIALIZER { 0 }
#define SEM_INITIALIZER(n) { n }
int mutex_lock(mutex_t *), mutex_unlock(mutex_t *), mutex_lock_irqsafe(mutex_t *), mutex_unlock_as_thread(mutex_t *, kthread_t *), sem_wait(semaphore_t *), sem_signal(semaphore_t *);
static inline void mx_un(mutex_t **m) { mutex_unlock(*m); }
#define mutex_lock_scoped(m) mutex_t *scoped_ __attribute__((cleanup(mx_un))) = (mutex_lock(m), (m))
#define sem_count(s) ((s)->count)
typedef void (*asic_evt_handler)(uint32_t, void *);
typedef struct { asic_evt_handler hdl; void *data; } asic_evt_handler_entry_t;
enum { ASIC_EVT_GD_DMA, ASIC_EVT_GD_DMA_OVERRUN, ASIC_EVT_GD_DMA_ILLADDR, ASIC_IRQB = 0, DBG_ERROR = 0 };
asic_evt_handler_entry_t asic_evt_set_handler(int, asic_evt_handler, void *);
#define asic_evt_enable(a, b)
#define asic_evt_disable(a, b)
#define asic_evt_remove_handler(a)
int vblank_handler_add(void (*)(uint32_t, void *), void *);
#define vblank_handler_remove(h)
#define thd_schedule(a, b)
void thd_pass(void), thd_sleep(int), irq_restore(int);
int irq_inside_int(void), irq_disable(void);
uint64_t timer_ms_gettime64(void);
#define timer_us_gettime64() (timer_ms_gettime64() * 1000)
#define MEM_AREA_CACHE_MASK 0x1fffffffffffffffull
#define MEM_AREA_P2_BASE 0xa0000000u
#define MEM_AREA_P1_BASE 0x80000000u
#define G1_ATA_DMA_PROTECTION 0
#define G1_ATA_DMA_UNLOCK_SYSMEM 0
#define G1_ATA_DMA_UNLOCK_ALLMEM 0
#define G1_ATA_BUS_PROTECTION 0
#define G1_ATA_BUS_PROTECTION_STATUS 0
#define G1_ATA_BUS_PROTECTION_STATUS_PASSED 0
#define CPU_CACHE_BLOCK_SIZE 32
#define icache_flush_range(a, b)
#define dcache_inval_range(a, b) ((void)(a))
#define __noreturn __attribute__((noreturn))
typedef int pvr_dr_state_t;
static inline void thd_set_label(kthread_t *t, const char *n) { (void)t; (void)n; }
#define dbglog(l, ...) printf(__VA_ARGS__)
uint32_t syscall_gdrom_send_command(uint32_t, void *);
int syscall_gdrom_check_command(uint32_t, int32_t *), syscall_gdrom_abort_command(uint32_t), syscall_gdrom_check_drive(uint32_t *), syscall_gdrom_sector_mode(uint32_t *);
int syscall_gdrom_dma_transfer(uint32_t, const int32_t *), syscall_gdrom_dma_check(uint32_t, size_t *), syscall_gdrom_pio_transfer(uint32_t, const int32_t *), syscall_gdrom_pio_check(uint32_t, size_t *);
void syscall_gdrom_exec_server(void), syscall_gdrom_init(void), syscall_gdrom_reset(void), syscall_gdrom_dma_callback(uintptr_t, void *), syscall_gdrom_pio_callback(uintptr_t, void *);
int cdrom_read_toc(CDROM_TOC *, bool), cdrom_get_status(int *, int *), cdrom_reinit(void), cdrom_reinit_ex(int, int, int), cdrom_change_datatype(int, int, int), cdrom_exec_cmd(int, void *), cdrom_exec_cmd_timed(int, void *, uint32_t);
int cdrom_abort_cmd(uint32_t, bool), cdrom_stream_stop(bool), cdrom_stream_progress(size_t *), cdrom_read_sectors_ex(void *, int, int, int);
void cdrom_stream_set_callback(cdrom_stream_callback_t, void *);
uint32 cdrom_locate_data_track(CDROM_TOC *);
typedef int file_t;
typedef struct { uint32_t buttons; } cont_state_t;
#define CONT_START 1
#define CONT_X 2
#define MAPLE_FOREACH_BEGIN(f, t, v) { t *v = NULL;
#define MAPLE_FOREACH_END() }
