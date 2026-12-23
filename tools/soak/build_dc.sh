#!/bin/bash
# tools/soak/build_dc.sh TAG=SCRIPT ...   Dreamcast program with the pad script, one image OUT/TAG/ct3dc.gdi for each script of SCRIPTS (default build/disc, build/work_soak/s; work folder WORK, default ~/dc/soak/dc). SRC_DIR (default live src), PATCHES as build_host.sh. NOBUILD=1: only images
P="$(readlink -f "$(dirname "$0")/../..")"; S=${SRC_DIR:-$P/src}; SCRIPTS="$(readlink -f "${SCRIPTS:-$P/build/work_soak/s}")"; OUT="${OUT:-$P/build/disc}"; mkdir -p "$OUT"; OUT="$(readlink -f "$OUT")"; . ~/dc/kos/environ.sh; W=${WORK:-$HOME/dc/soak/dc}; H=~/dc/host
if [ -z "$NOBUILD" ]; then
rm -rf $W/src $W/v; mkdir -p $W/src $W/v; cp -r "$S/dc" "$S/reference" $W/src/ || exit 1; cd $W/src; for p in $PATCHES; do patch -p1 --no-backup-if-mismatch < "$p" || exit 1; done
R=$W/src; cp $R/dc/viewer/* $R/dc/ctpack.h $R/dc/render_opt/{citydraw.c,citydraw.h,ctpack2.h} $R/dc/*.[ch] $R/reference/*.[ch] "$P"/tools/soak/dc/dcscript.h "$P"/tools/regress/host/{script,mapgo}.h $W/v/
sed -i 's#"../reference/#"#; s#"render_opt/#"#' $W/v/*.[ch]; cd $W/v; python3 "$P/tools/soak/hook.py" viewer.c dc || exit 1; make 2>&1 | grep -v '^kos-cc'; [ -f viewer.elf ] || exit 1; fi
cd $W; D=$W/root; if [ ! -d $D ]; then cp -r ~/dc/disc/root $D; rm -f $D/start.txt $D/pad.bin; for i in $(seq 1 1250); do echo "===============" ; done | head -c 20000 > $D/soak.txt; printf -- '--SOAK-MARK-----' | dd of=$D/soak.txt conv=notrunc 2>/dev/null; fi
~/dc/sh-elf/bin/sh-elf-objcopy -O binary v/viewer.elf $D/1ST_READ.BIN
G=$(find $H -name genisoimage -type f -perm -u+x | head -1); M=$(find ~/dc/kos/utils/makeip -name makeip -type f | head -1); export LD_LIBRARY_PATH="$(dirname "$(find $H -name 'libpng*.so*' | head -1)"):$(dirname "$(find $H -name 'libisofs.so*' | head -1)")"
"$M" -g "CT3 SOAK" -c "HOMEBREW" -b 1ST_READ.BIN -f IP.BIN > /dev/null || exit 1
"$G" -quiet -V CT3DC -C 0,45000 -G IP.BIN -joliet -rock -l -o gd.iso $D 2>/dev/null || exit 1
rm -rf low; mkdir low; echo data > low/readme.txt; "$G" -quiet -V CT3LOW -joliet -rock -l -o track01.iso low 2>/dev/null; head -c $((2352*300)) /dev/zero > track02.raw
A=$(LC_ALL=C grep -abo -m1 -- "--SOAK-MARK-----" gd.iso | head -1 | cut -d: -f1); [ -n "$A" ] || { echo "no mark"; exit 1; }
for x in "$@"; do T=${x%%=*}; F="$SCRIPTS/${x#*=}.txt"; n=$(stat -c %s "$F"); [ $n -lt 19900 ] || { echo "$F too long"; exit 1; }; O="$OUT/$T"; mkdir -p "$O"; cp gd.iso "$O/track03.iso"; cp track01.iso track02.raw "$O/"
{ cat "$F"; echo; echo "=========="; } | dd of="$O/track03.iso" bs=1 seek=$A conv=notrunc 2>/dev/null
printf '3\n1 0 4 2048 track01.iso 0\n2 42000 0 2352 track02.raw 0\n3 45000 4 2048 track03.iso 0\n' > "$O/ct3dc.gdi"; echo "$T ok"; done
