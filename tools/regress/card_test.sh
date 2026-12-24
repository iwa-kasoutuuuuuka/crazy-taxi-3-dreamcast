#!/bin/bash
# WSL: tools/regress/card_test.sh     save.c and progress.c against the real vmufs.c of KallistiOS on a card of 256 blocks (save_test.sh knows only whole files):
#   blocks that cannot be read once or always, full cards, the power off before every single block that is written.
#   Then another file saved where the broken entry points, and a card swapped between two reads. Expected: card_test.txt. Exit 1 = different
P="$(cd "$(dirname "$(readlink -f "$0")")/../.." && pwd)"; W="${WORK:-$HOME/dc/card_test}"; K=~/dc/kos/kernel/arch/dreamcast; mkdir -p "$W/shim/dc" "$W/shim/kos" "$W/s"; cd "$W" || exit 3
cp $K/fs/vmufs.c . && cp $K/include/dc/vmufs.h shim/dc/ || exit 3
echo '#include <kos.h>
typedef uint8_t uint8; typedef uint16_t uint16; typedef uint32_t uint32;
#define dbglog(...) ((void)0)' > shim/kos/dbglog.h
printf '#include <kos.h>\n#define MUTEX_TYPE_NORMAL 0\n#define mutex_init(m,t) pthread_mutex_init(m,0)\n#define mutex_destroy pthread_mutex_destroy\n' > shim/kos/mutex.h
sed -i '1i #include <stdint.h>\n#define uint8 uint8_t\n#define uint16 uint16_t\n#define uint32 uint32_t' shim/dc/vmufs.h
cp "$P"/src/dc/*.h "$P"/src/reference/*.h "$P"/src/dc/{save,progress}.c "$P"/src/reference/{save_ref,game_ref}.c s/; sed -i 's#"../reference/#"#' s/*.[ch]
for t in card_test card_read_test card_other_test; do cp "$P/tools/regress/$t.c" .
  gcc -O1 -g -std=gnu11 -w -DCT3_HOST -DNEWV=1 -fsanitize=address,undefined -Ishim -Is -I"$P/src/host" $t.c vmufs.c s/*.c -o $t.x -lm -lpthread || exit 3; done
for t in card_test card_read_test card_other_test; do ASAN_OPTIONS=detect_leaks=0 timeout 200 ./$t.x > $t.out 2>&1 & done; wait
cat card_test.out card_read_test.out card_other_test.out > all.out; diff "$P/tools/regress/card_test.txt" all.out && echo "OK, the card test is as expected" || exit 1
