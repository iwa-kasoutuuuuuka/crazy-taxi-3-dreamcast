#!/bin/bash
# the same comparison on the PC (src/host: 1 MB/s, 0.15 s per read command), 3000 frames = 100 s, address sanitizer on
P="/mnt/g/Crazy Taxi 3"; W=~/dc/work_disc/host; mkdir -p $W/dold $W/dnew $W/out; cd $W || exit 1; export ASAN_OPTIONS=detect_leaks=0
CC() { gcc -O2 -g -std=gnu11 -w -fsanitize=address,undefined -DCT3_COL2 -DCT3_HOST "-I$P/src/host" "-I$P/src/dc" "-I$P/src/dc/viewer" "-I$P/src/reference" "$@"; }
cp "$P/src/dc/viewer/viewer.c" old.c && python3 "$P/tools/dc/patch_stream.py" old.c new.c || exit 1
CC -c "$P/src/dc/viewer/drive.c" -o r.o && CC -c "$P/src/host/host.c" -o h.o && CC -c "$P/src/reference/game_ref.c" -o gm.o && for f in chars scenery fx; do CC -c "$P/src/dc/$f.c" -o $f.o || exit 1; done || exit 1
for v in old new; do CC -Dmain=viewer_main -c $v.c -o $v.o && CC $v.o h.o r.o gm.o chars.o scenery.o fx.o -o v_$v -lm -lpthread || exit 1
  cp -u "$P"/build/data/*.{cam,cl2,sky,wal,gam} "$P"/build/data/{car,fx}.pak "$P"/build/data/chars/{chars.map,lite.mot,d00.pak} d$v/; done
cp "$P"/build/data/{ac,lv,sa}.pak dold/; cp "$P"/build/work_disc/{ac,lv,sa}.pak dnew/
for c in ac lv sa; do for v in old new; do timeout 100 ./v_$v d$v out $c 3000 3000 > $v$c.log 2>&1; echo "$c $v exit $? $(awk '/pending/{n++; for(i=1;i<=NF;i++){if($i=="pending"){s+=$(i+1); if(n<=20)q+=$(i+1)} if($i=="fail")f=$(i+1)}} END{printf "waiting mean %.1f, first 20 s %.1f, failed reads %d",s/n,q/20,f}' $v$c.log) $(grep -a "HOST\|ERROR" $v$c.log | cut -c1-150)"; done; done
