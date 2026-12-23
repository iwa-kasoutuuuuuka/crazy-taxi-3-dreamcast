#!/bin/bash
# data.sh DIR   DIR = copy of the disc's data files (without sound, movies, program), the list is taken from tools/setup/build_disc.sh
P="${DATA_ROOT:-/mnt/g/Crazy Taxi 3}"; D=$1; mkdir -p $D; shopt -s nullglob
L=$(grep -o '"\$P"/build/[^ ]*' "$P/tools/setup/build_disc.sh" | grep -v 'viewer.elf\|/disc/\|data/audio' | sort -u); [ -n "$L" ] || { echo "no file list in build_disc.sh"; exit 1; }
F=(); while read -r x; do eval "F+=($x)"; done <<< "$L"; G=(); for f in "${F[@]}"; do case $f in */scr_*.ctm|*/load.ctm) ;; *.ctm|*.vox|*.str|*.snd) continue;; esac; if [ -f "$f" ]; then G+=("$f"); else echo "missing: ${f#$P/}"; fi; done
for n in 1 2 3 4; do rsync -t --out-format=%n "${G[@]}" $D/ > $D.log 2>&1 || cat $D.log; [ -s $D.log ] || break; done      # again until nothing changes any more
printf '%s\n' "${G[@]##*/}" | sort > $D.list; ls $D | sort | comm -23 - $D.list | while read -r x; do rm -f "$D/$x"; done
