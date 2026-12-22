#!/bin/bash
# WSL: 試験用のディスク。今のディスクの中身に、変えたデータとプログラムを重ねる。~/dc/disc は読むだけ。usage: disc.sh START...  -> build/work_look2/disc/look_START/ct3dc.gdi
P="/mnt/g/Crazy Taxi 3"; W=~/dc/work_look/disc; . ~/dc/kos/environ.sh > /dev/null; mkdir -p $W; cd $W || exit 1
H=~/dc/host; export LD_LIBRARY_PATH="$(dirname "$(find $H -name 'libisofs.so*' | head -1)")"; G=$(find $H -name genisoimage -type f -perm -u+x | head -1); [ -x "$G" ] || { echo "no genisoimage"; exit 1; }
rm -rf gd low; cp -r ~/dc/disc/root gd; cp ~/dc/work_look/data_new/* gd/; ~/dc/sh-elf/bin/sh-elf-objcopy -O binary ~/dc/regress/look_new/dc/viewer.elf gd/1ST_READ.BIN || exit 1
cp "$P/build/disc/IP.BIN" .; mkdir low; echo "data in track 3" > low/readme.txt; "$G" -quiet -V CT3LOW -joliet -rock -l -o track01.iso low; head -c $((2352*300)) /dev/zero > track02.raw
for s in "$@"; do printf '%s' "$s" > gd/start.txt; O="$P/build/work_look2/disc/look_$s"; mkdir -p "$O"; "$G" -quiet -V CT3DC -C 0,45000 -G IP.BIN -joliet -rock -l -o gd.iso gd || exit 1; cp gd.iso "$O/track03.iso"; cp track01.iso track02.raw "$O/"
printf '3\n1 0 4 2048 track01.iso 0\n2 42000 0 2352 track02.raw 0\n3 45000 4 2048 track03.iso 0\n' > "$O/ct3dc.gdi"; done; ls "$P/build/work_look2/disc"
