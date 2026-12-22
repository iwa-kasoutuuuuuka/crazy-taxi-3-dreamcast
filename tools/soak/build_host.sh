#!/bin/bash
# tools/soak/build_host.sh [SRC_DIR]   SRC_DIR = folder with dc/ and reference/ (default: the live src). Builds ~/dc/soak/NAME/vh; O=NAME (default "live"); PATCHES="a.diff b.diff" applied to the copy (-p1 below src/)
P="/mnt/g/Crazy Taxi 3"; S=${1:-$P/src}; W=~/dc/soak/${O:-live}; rm -rf $W/src; mkdir -p $W/src; cp -r "$S/dc" "$S/reference" $W/src/ || exit 1; cp -r "$P/tools/soak/host" $W/src/; cd $W/src || exit 1
for p in $PATCHES; do patch -p1 --no-backup-if-mismatch < "$p" || exit 1; done
python3 "$P/tools/soak/hook.py" dc/viewer/viewer.c host || exit 1
I="-Ihost -Idc -Idc/render_opt -Ireference -Idc/viewer"; C="gcc -O2 -g -std=gnu11 -w -fno-omit-frame-pointer -fsanitize=address,undefined -DCT3_COL2 -DCT3_HOST $I"
rm -f ../*.o; F=""; for o in $(grep '^OBJS' dc/viewer/Makefile | cut -d= -f2) fakeaud.o fakevmu.o host.o; do n=${o%.o}; case $n in viewer|crash|audio|sound|gdrom|movie|diag) continue;; esac; for d in dc dc/render_opt dc/viewer reference host; do [ -f $d/$n.c ] && { F="$F $d/$n"; break; }; done; done
for f in $F; do echo "$C -c $f.c -o ../$(basename $f).o"; done > ../jobs
echo "$C -Dmain=viewer_main -c dc/viewer/viewer.c -o ../viewer.o" >> ../jobs
xargs -P 4 -I{} bash -c '{} || exit 255' < ../jobs || exit 1
cd ..; gcc -rdynamic -no-pie -fsanitize=address,undefined *.o -Wl,--wrap=malloc,--wrap=calloc,--wrap=memalign,--wrap=free,--wrap=mallinfo -o vh -lm -lpthread && echo built $W/vh
# data: links, start.txt absent = the game as the player gets it
D=~/dc/soak/data; if [ ! -d $D ]; then mkdir -p $D; cp "$P"/build/data/fx.pak "$P"/build/data/replay/*.rpy "$P"/build/data/pass/*.{pak,mot} "$P"/build/data/v2/trafcar.pak "$P"/build/data/vq/{peds.pak,ac.prp,lv.prp,sa.prp} "$P"/build/data/chars/ped.mot "$P"/build/data/v2/{ac,lv,sa}.pak "$P"/build/data/vq/{car??,d??}.pak "$P"/build/data/ui/* "$P"/build/data/ui2/opt.pak "$P"/build/work_cx/x??.{pak,sky,cl2,wal} "$P"/build/data/*.{cam,cl2,sky,wal,gam,trf} "$P"/build/data/chars/{chars.map,lite.mot} $D/; fi
