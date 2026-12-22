#!/bin/bash
# WSL: unit test of the customers with ASan/UBSan (seven runs side by side), then kos-cc -Wall. usage: pass_test.sh [FRAMES]
B="/mnt/g/Crazy Taxi 3"; W=~/dc/work_pass; N=${1:-30000}; mkdir -p $W && cd $W || exit 1; S="passenger_ref.c passenger_voice.c game_ref.c prp_ground.c"; D="passenger.c voice.c chars.c carsound.c col2.c"
rm -rf src; mkdir -p src/src/dc src/src/reference src/tools/dc; cp "$B"/src/dc/*.[ch] src/src/dc/; cp "$B"/src/reference/*.[ch] src/src/reference/; cp "$B"/tools/dc/pass_test.c src/tools/dc/; cd src
gcc -std=gnu11 -O1 -g -Wall -Wextra -Wno-misleading-indentation -fsanitize=address,undefined -fno-sanitize-recover=undefined -Isrc/dc -Isrc/reference -o ../pt tools/dc/pass_test.c $(printf 'src/dc/%s ' $D) $(printf 'src/reference/%s ' $S) -lm || exit 1
cd ..; i=0; P=()
export ASAN_OPTIONS=detect_leaks=0     # the test ends without freeing its files
run() { ./pt "$B" "$@" > out$i.txt 2>&1; echo "exit $?" >> out$i.txt; }
for a in "0 1 $N dump0.txt" "1 4 $N dump1.txt" "2 7 $N dump2.txt" "0 5 $N" "1 8 $N vram=140000" "2 3 $N bad" "0 10 $N bad" "1 11 $N bad"; do run $a & i=$((i+1)); done; wait; cat out[0-7].txt; cp dump?.txt "$B/build/work_pass/"
. ~/dc/kos/environ.sh; cd src; for f in src/dc/passenger.c src/dc/voice.c src/reference/passenger_ref.c src/reference/passenger_voice.c; do kos-cc -O3 -ffast-math -fbuiltin -Wall -Wextra -std=gnu11 -Isrc/dc -Isrc/reference -c $f -o ../$(basename $f .c).o || exit 1; done; cd ..; sh-elf-size passenger.o voice.o passenger_ref.o passenger_voice.o; echo kos ok
