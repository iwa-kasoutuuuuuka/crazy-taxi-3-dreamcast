#!/bin/bash
# WSL: tools/regress/card_bus_test.sh     card_io.c against the real maple_queue.c, maple_irq.c and vmu.c of KallistiOS on a model of the bus (card_bus_test.c).
#   Expected: card_bus_test.txt, first KallistiOS by itself, then with card_io.c. Exit 1 = different
P="$(cd "$(dirname "$(readlink -f "$0")")/../.." && pwd)"; W="${WORK:-$HOME/dc/card_bus_test}"; K=~/dc/kos/kernel/arch/dreamcast; rm -rf "$W"; mkdir -p "$W"/s/{dc/maple,kos,arch,sys}; cd "$W" || exit 3
cp $K/hardware/maple/{maple_queue,maple_irq,vmu}.c . && cp $K/include/dc/maple.h s/dc/ && cp $K/include/dc/maple/vmu.h s/dc/maple/ && cp ~/dc/kos/include/kos/regfield.h s/kos/ || exit 3
cat > s/kos.h <<'X'
#pragma once
#define _GNU_SOURCE
#include <pthread.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sched.h>
#include <sys/queue.h>
#ifndef TAILQ_FOREACH_SAFE
#define TAILQ_FOREACH_SAFE(v, h, f, t) for((v) = TAILQ_FIRST(h); (v) && ((t) = TAILQ_NEXT(v, f), 1); (v) = (t))
#endif
typedef uint8_t uint8; typedef uint16_t uint16; typedef uint32_t uint32; typedef int8_t int8; typedef int16_t int16; typedef int32_t int32; typedef uint32_t irq_mask_t;
#define __BEGIN_DECLS
#define __END_DECLS
#define __depr(x)
#define __is_defined(x) 0
#define KOS_PLATFORM_IS_NAOMI 0
#define dbglog(...) ((void)0)
#define MEM_AREA_CACHE_MASK 0xffffffffu
#define MEM_AREA_P2_BASE 0
#define PVR_GET(x) 0
#define VMU_SCREEN_DUMMY 0
uint32_t irq_disable(void); void irq_restore(uint32_t); int irq_inside_int(void); int malloc_irq_safe(void); void thd_sleep(int);
#define thd_pass() usleep(200)
int genwait_wait(void *, const char *, int, void *); void genwait_wake_all(void *);
void fail_assert(const char *);
X
for h in arch/types arch/irq arch/memory arch/timer dc/asic dc/pvr dc/math dc/vmufs dc/biosfont kos/dbglog kos/thread kos/genwait kos/platform kos/cdefs; do echo '#include <kos.h>' > s/$h.h; done
echo 'typedef struct { uint16_t blk_cnt, icon_shape; uint8_t use_custom, custom_color[4]; } vmu_root_t; int vmufs_root_read(void *, void *); int vmufs_root_write(void *, void *);' >> s/dc/vmufs.h
echo 'enum { BFONT_ICON_VMUICON = 5, BFONT_ICON_EMBROIDERY = 128 }; static inline uint32_t bit_reverse(uint32_t x) { return x; }' >> s/dc/biosfont.h
printf '#undef assert\n#include <kos.h>\n#define assert(e) ((e) ? (void)0 : fail_assert(#e))\n#define assert_msg(e, m) assert(e)\n' > s/assert.h
printf 'int vmufs_root_read(void *a, void *b) { return -1; } int vmufs_root_write(void *a, void *b) { return -1; } int maple_dev_valid(int p, int u) { return 0; }\n' > rest.c
cp "$P/src/dc/viewer/card_io.c" "$P/src/dc/progress.h" "$P"/src/reference/{save_ref,game_ref}.h "$P/tools/regress/card_bus_test.c" .; sed -i 's#"../reference/#"#' progress.h
C="gcc -O1 -g -std=gnu11 -w -no-pie -fno-pie -fwrapv -Uunix -Is -I."
for f in maple_queue maple_irq vmu rest; do $C -include kos.h -c $f.c -o $f.o || exit 3; done
$C -D_arch_dreamcast -c card_io.c -o card_io.o || exit 3
$C card_bus_test.c maple_queue.o maple_irq.o vmu.o rest.o -o theirs -lpthread && $C card_bus_test.c maple_queue.o maple_irq.o vmu.o rest.o card_io.o -Wl,--wrap=vmu_block_read,--wrap=vmu_block_write -o ours -lpthread || exit 3
for w in theirs ours; do for k in 0 1; do for c in 0 1 2 3 4 5 6 7 8; do timeout 20 ./$w $c $k > $w.$k.$c 2>&1 & done; wait; done; done
for w in theirs ours; do echo "== $w"; for k in 0 1; do for c in 0 1 2 3 4 5 6 7 8; do cat $w.$k.$c; done; done; done > all.out
diff "$P/tools/regress/card_bus_test.txt" all.out && echo "OK, the test of the bus is as expected" || exit 1
