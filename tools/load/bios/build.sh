#!/bin/bash
# WSL: tools/load/bios/build.sh SRC_DIR_OF_gdrom.c [show]   builds drive_test.c with KallistiOS's cdrom.c and starts it. show = no error at the end, for older programs
H="$(cd "$(dirname "$0")" && pwd)"; D="$(cd "$1" && pwd)"; K=${KOS:-~/dc/kos}/kernel/arch/dreamcast; W=${WORK:-~/dc/load}/bios; rm -rf $W; mkdir -p $W/inc; cd $W
grep '^#define \(CMD\|ERR\|CD\|CDDA\|CDROM\|TOC\|ATA\)_\|^#define \(FAILED\|NO_ACTIVE\|PROCESSING\|COMPLETED\|STREAMING\|BUSY\) ' $K/include/dc/cdrom.h | sed 's:/\*.*::' > inc/cd_defs.h
for f in $(cat $K/hardware/cdrom.c "$D/gdrom.c" "$D/disc.c" | tr -d '\r' | sed -n 's/^#include <\(\(arch\|dc\|kos\)\/.*\)>.*/\1/p' | sort -u); do mkdir -p inc/$(dirname $f); echo '#include <kos.h>' > inc/$f; done
cp "$H/kos.h" inc/
{ cat $K/hardware/cdrom.c; echo 'void drive_test_hook(void) { asic_evt_set_handler(ASIC_EVT_GD_DMA, g1_dma_irq_hnd, NULL); vblank_handler_add(cdrom_vblank, NULL); inited = true; } int drive_test_left(void) { int n = dma_done.count + dma_in_progress; dma_done.count = 0; dma_in_progress = dma_blocking = false; return n != 0; }'; } > cdrom_kos.c
mkdir h; cp "$D"/{gdrom.c,disc.c,disc.h,readahead.h} "$D"/../{crash.h,diag.h} h/
S="-O1 -g -std=gnu11 -fsanitize=address,undefined -Iinc -Ih -D_arch_dreamcast"
gcc $S -w -c cdrom_kos.c && gcc $S -Wall -Wextra -c h/gdrom.c h/disc.c && gcc $S -Wall -Wextra -c "$H/drive_test.c" || exit 1
L=; for s in cdrom_read_toc fs_open fs_read cdrom_read_sectors_ex cdrom_get_status cdrom_reinit; do L="$L,--wrap=$s"; done
grep -q wrap_syscall_gdrom_check h/gdrom.c && L="$L,--wrap=syscall_gdrom_send_command,--wrap=syscall_gdrom_check_command"
echo 'int __real_cdrom_read_sectors_ex(void *, int, int, int); int __wrap_cdrom_read_sectors_ex(void *b, int s, int n, int m) { return __real_cdrom_read_sectors_ex(b, s, n, m); }' > thru.c
gcc $S -w -c thru.c; gcc -fsanitize=address,undefined *.o -Wl${L} -o drive_test || exit 1
timeout 300 ./drive_test $2; e=$?; [ $e = 0 ] || head -5 drive_log.txt; exit $e
