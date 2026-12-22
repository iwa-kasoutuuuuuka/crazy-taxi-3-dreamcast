#!/bin/bash
# WSL: test program + a few movies -> build/work_movie/disc/ct3dc.gdi.  Run: emulator/run.sh movie ../work_movie/disc/ct3dc.gdi 50 25
P="/mnt/g/Crazy Taxi 3"; W=~/dc/work_movie/demo; O="$P/build/work_movie/disc"; mkdir -p $W/boot $W/data "$O"; cd $W || exit 1; . ~/dc/kos/environ.sh
cp "$P"/src/dc/{movie,audio}.[ch] "$P"/src/dc/movie_demo/main.c . && kos-cc -O3 -ffast-math -Wall -Wextra -std=gnu11 -o demo.elf main.c movie.c audio.c -lm || exit 1
~/dc/sh-elf/bin/sh-elf-objcopy -O binary demo.elf boot/1ST_READ.BIN; cp "$P"/build/work_movie/out/{ac,ac1,scr_lv,scr_sa}.ctm data/
H=~/dc/host; export LD_LIBRARY_PATH=$(dirname "$(find $H -name 'libpng*.so*' | head -1)"); G=$(find $H -name genisoimage -type f -perm -u+x | head -1); MI=$(find ~/dc/kos/utils/makeip -name makeip -type f | head -1)
"$MI" -g "CT3 MOVIE" -c HOMEBREW -b 1ST_READ.BIN -f IP.BIN > /dev/null || exit 1
"$G" -quiet -V CT3BOOT -C 0,45000 -G IP.BIN -joliet -rock -l -o "$O/track03.iso" boot 2>/dev/null && "$G" -quiet -V CT3DC -joliet -rock -l -o "$O/track01.iso" data || exit 1
head -c $((2352*300)) /dev/zero > "$O/track02.raw"; printf '3\n1 0 4 2048 track01.iso 0\n2 42000 0 2352 track02.raw 0\n3 45000 4 2048 track03.iso 0\n' > "$O/ct3dc.gdi"; echo "disc ok $(stat -c %s "$O/track01.iso")"
