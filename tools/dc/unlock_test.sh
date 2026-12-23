#!/bin/bash
# 開放と乗り物の記録を、本物のセーブの経路で試す (ASan/UBSan)。unlock_test.sh [差分を当てた src の親]   既定はプロジェクト
P="/mnt/g/Crazy Taxi 3"; T="${1:-$P}"; W=~/dc/work_end2/unlock; rm -rf $W; mkdir -p $W; cd $W
s() { [ -f "$T/$1" ] && echo "$T/$1" || echo "$P/$1"; }
sed 's/#define PVR_SET(r, v) ((void)(v))/void host_set(uint32_t, uint32_t);\n#define PVR_SET(r, v) host_set(r, v)/' "$P/src/host/kos.h" > kos.h
cp "$P"/src/dc/*.h .; for h in progress ui tape tape_data window window_data cabbie_data msg_data; do cp "$(s src/dc/$h.h)" .; done; cp "$(s src/dc/progress.c)" "$(s src/dc/ui.c)" "$(s src/dc/window.c)" "$(s src/dc/tape.c)" "$P/src/dc/save.c" "$P/src/reference/save_ref.c" "$P/src/reference/game_ref.c" "$P/tools/dc/ui_host.c" "$P/src/host/fakevmu.c" "$P/tools/dc/unlock_test.c" .; [ -f "$P/src/dc/ja_text.c" ] && cp "$P"/src/dc/ja_*.c .
for k in 0 1; do gcc -O1 -g -std=gnu11 -w -DCT3_HOST -DCT3_UNLOCK_ALL=$k -fsanitize=address,undefined -fno-sanitize-recover=undefined -I. -I"$P/src/host" -I"$P/src/reference" *.c -o t$k -lm -lpthread 2>&1 | grep "error\|undefined ref\|multiple" | sort -u | head -20; ASAN_OPTIONS=detect_leaks=0 timeout 250 ./t$k > log$k.txt 2>&1; echo "exit $?" >> log$k.txt; cat log$k.txt | head -40; done
