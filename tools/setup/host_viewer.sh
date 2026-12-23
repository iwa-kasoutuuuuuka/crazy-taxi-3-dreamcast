#!/bin/bash
# Builds the viewer for the PC, runs the 3 cities in parallel, leaves TA/VRAM dumps in build/host
P="/mnt/g/Crazy Taxi 3"; W=~/dc/hostview; mkdir -p $W "$P/build/host"; cd $W; F=${1:-3000}; E=${2:-600}
# one flat folder with every module of the viewer's Makefile, as in tools/regress/build.sh; crash, sound, discs and films have stand-ins in src/host
rm -rf f l o; mkdir f l o; cp "$P"/src/dc/viewer/*.[ch] "$P"/src/dc/viewer/Makefile "$P"/src/dc/render_opt/*.[ch] "$P"/src/dc/*.[ch] "$P"/src/reference/*.[ch] f/; cp -r "$P"/src/host/* l/; sed -i 's#"\(\.\./\)*\(reference\|dc\|render_opt\|viewer\)/#"#' f/*.[ch]
C="gcc -O2 -g -std=gnu11 -w -fsanitize=address,undefined -DCT3_HOST -DCT3_COL2 -Il -If"
{ for m in $(sed ':a;/\\$/{N;s/\\\n//;ba}' f/Makefile | sed -n 's/^OBJS *[+:]*= *//p' | tr ' ' '\n' | sed -n 's/\.o$//p'); do case $m in crash|audio|sound|stage_sound|gdrom|movie|diag|fastmath) ;; viewer) echo "$C -Dmain=viewer_main -c f/viewer.c -o o/viewer.o";; *) echo "$C -c f/$m.c -o o/$m.o";; esac; done
  for m in host fakeaud fakevmu movie_stub; do echo "$C -c l/$m.c -o o/l_$m.o"; done; } | xargs -P ${JOBS:-4} -I{} bash -c '{} || exit 255' || exit 1
gcc -fsanitize=address,undefined o/*.o -o vh -lm -lpthread || exit 1
mkdir -p d; cp "$P"/build/data/fx.pak "$P"/build/work_movie/out/{scr_??,load}.ctm "$P"/build/data/replay/*.rpy "$P"/build/data/pass/*.{pak,mot} "$P"/build/data/v2/trafcar.pak "$P"/build/data/vq/{peds.pak,ac.prp,lv.prp,sa.prp} "$P"/build/data/chars/ped.mot "$P"/build/data/v2/{ac,lv,sa}.pak "$P"/build/data/vq/{car??,d??}.pak "$P"/build/data/ui/* "$P"/build/data/ja/*.pak "$P"/build/data/ui2/opt.pak "$P"/build/work_end2/out/{pause,map,tape,cabbie}.pak "$P"/build/work_dest/out/dest.pak "$P"/build/work_end/out/{note?,roll,stage}.pak "$P"/build/work_cx/x??.{pak,sky,cl2,wal,prp} "$P"/build/data/*.{cam,cl2,sky,wal,gam,trf} "$P"/build/data/chars/{chars.map,lite.mot,ride.mot} d/; export ASAN_OPTIONS=detect_leaks=0
printf ac > d/start.txt; rm -rf dm; mkdir -p dm "$P/build/host/menu"; ln -s "$PWD"/d/* dm/; rm dm/start.txt; printf mq > dm/start.txt      # dm: menus and short rounds by themselves
{ timeout 100 ./vh dm "$P/build/host/menu" ac 9000 8900 > menu.log 2>&1; echo "exit $?" >> menu.log; } &
for c in ac lv sa; do { timeout 70 ./vh d "$P/build/host" $c $F $E > $c.log 2>&1; echo "exit $?" >> $c.log; } & done
wait
[ -n "$STAGES" ] && for c in ${RUNS:-x0 x1 x2 x3 x4 x5 x6 x7 x8 x9 xa r0 r1 r2 r3 r4 r5 r9}; do { mkdir -p d$c; rm -f d$c/*; ln -s "$PWD"/d/* d$c/; rm d$c/start.txt; printf $c > d$c/start.txt; timeout 70 ./vh d$c "$P/build/host" $(case $c in r*|ac?|xm|e0|n0) echo ac;; e1) echo lv;; e2) echo sa;; lv?) echo lv;; sa?) echo sa;; *) echo $c;; esac) $F $E > $c.log 2>&1; echo "exit $?" >> $c.log; } & done
wait
[ -n "$STAGES" ] && for c in ${RUNS:-x0 x1 x2 x3 x4 x5 x6 x7 x8 x9 xa r0 r1 r2 r3 r4 r5 r9}; do echo "== $c"; grep "HOST\|exit\|rror\|STAGE\|REPLAY\|RECORD\|loaded\|no /cd" $c.log | head -12 | cut -c1-200; done
for c in ac lv sa; do echo "== $c"; grep -v "^CT3DC: ??\|^CT3DC: ac [ 0-9]\|^STEP" $c.log | tail -12; awk '/pending/{n++; for(i=1;i<=NF;i++){if($i=="pending"){p=$(i+1); s+=p; if(p>m)m=p} if($i=="dropped"&&$(i+1)>0)d++}} END{print "seconds",n,"pending mean",s/n,"max",m,"seconds with dropped meshes",d+0}' $c.log; done
echo "== menu"; grep "MENU start\|RESULT\|HOST\|exit\|rror" menu.log | cut -c1-200
