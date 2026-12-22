#!/bin/bash
# viewer with joined reads + reordered packs -> build/disc/stream_CITY (GDI).   usage: stream_test.sh CITY [old]   (old = unpatched viewer, packs from build/data)
P="/mnt/g/Crazy Taxi 3"; C=${1:-sa}; V=$2; N=stream${V}_$C; . ~/dc/kos/environ.sh; W=~/dc/work_disc/$N; rm -rf $W; mkdir -p $W/src $W/root; cd $W/src || exit 1
cp "$P"/src/dc/viewer/* "$P"/src/dc/*.[ch] "$P"/src/reference/game_ref.[ch] .; D="$P/build/work_disc"; [ "$V" = old ] && D="$P/build/data"
[ "$V" = old ] || { python3 "$P/tools/dc/patch_stream.py" "$P/src/dc/viewer/viewer.c" viewer.c || exit 1; }
make 2>&1 | grep -v "^kos-cc"; [ -s viewer.elf ] || exit 1; B="$P/build/data"
cp "$D/$C.pak" "$B/$C.cam" "$B/$C".{cl2,sky,wal,gam} "$B"/{car,fx}.pak "$B"/audio/{drive.snd,hud.snd,eng_axel.snd,bgm02.str,bgm07.str,bgm12.str} "$B"/chars/{chars.map,lite.mot,d00.pak} ../root/ || exit 1; printf $C > ../root/start.txt; bash "$P/src/dc/disc_images.sh" $N viewer.elf ../root "CT3 STREAM" $3
