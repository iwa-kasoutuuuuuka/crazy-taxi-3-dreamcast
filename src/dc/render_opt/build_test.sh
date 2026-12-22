#!/bin/bash
# emulator image of one variant -> build/disc/ropt/NAME/ct3dc.gdi
# usage: build_test.sh NAME BASE CITY PADFILE|- [patch_viewer options]     e.g.  build_test.sh new "" ac - --bench ;  BASE "" = the project
P="/mnt/g/Crazy Taxi 3"; N=$1; B="${2:-$P}"; C=$3; PAD=$4; shift 4; R="$P/src/dc/render_opt"; . ~/dc/kos/environ.sh
W=~/dc/work_render/dc_$N; rm -rf $W/src; mkdir -p $W/src $W/root $W/boot; cd $W/src; cp "$B"/src/dc/*.[ch] "$B"/src/dc/viewer/* "$B"/src/reference/*_ref.[ch] "$R"/*.[ch] . 2>/dev/null
python3 "$R/patch_viewer.py" "$B/src/dc/viewer/viewer.c" viewer.c "$@" || exit 1
O=$(sed -n 's/^OBJS *= *//p' Makefile); D="$P/build/data"; case " $* " in *" --old "*|*" --indexed "*) V="$D";; *) V="$P/build/work_render"; O="$O citydraw.o";; esac
make -j4 "OBJS=$O" CPPFLAGS="$CT3_DEFS" 2>&1 | grep -E "rror|(viewer|citydraw).c.*warning"; [ -s viewer.elf ] || exit 1
cd $W; ~/dc/sh-elf/bin/sh-elf-objcopy -O binary src/viewer.elf boot/1ST_READ.BIN; G=$(find ~/dc/host -name genisoimage -type f -perm -u+x | head -1)
cp -u ~/dc/disc/root/* root/ 2>/dev/null; cp -u "$D"/{ac,lv,sa}.{cam,cl2} "$D"/chars/{chars.map,lite.mot,d00.pak} root/; cp "$V"/{ac,lv,sa,car}.pak root/; rm -f root/start.txt root/pad.bin; printf "$C" > root/start.txt; [ "$PAD" = - ] || cp "$PAD" root/pad.bin
O="$P/build/disc/ropt/$N"; mkdir -p "$O"; "$G" -quiet -V CT3BOOT -C 0,45000 -G ~/dc/disc/IP.BIN -joliet -rock -l -o "$O/track03.iso" boot 2>/dev/null && "$G" -quiet -V CT3DC -joliet -rock -l -o "$O/track01.iso" root || exit 1
n=$(( $(stat -c %s "$O/track01.iso") / 2048 )); [ $n -lt 40000 ] || { echo "track 1 too large"; exit 1; }
head -c $((2352*300)) /dev/zero > "$O/track02.raw"; printf '3\n1 0 4 2048 track01.iso 0\n2 42000 0 2352 track02.raw 0\n3 45000 4 2048 track03.iso 0\n' > "$O/ct3dc.gdi"; echo "$N ok"
