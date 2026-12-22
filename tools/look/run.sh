#!/bin/bash
# WSL: run.sh OUTDIR CITIES LIST      3 本ずつ並べて走らせる。環境変数 PAK_DIR, SKY_DIR, STN_DIR でデータを差し替えられる
P="/mnt/g/Crazy Taxi 3"; L=~/dc/work_look; O=$L/out/$1; mkdir -p $O $L/in; cd $L; N=${N:-3}
for c in $2; do
  case $c in x*) K="$P/build/work_cx"; Y=$K;; *) K="$P/build/data/v2"; Y="$P/build/data";; esac
  [ -f "$PAK_DIR/$c.pak" ] && K="$PAK_DIR"; [ -f "$SKY_DIR/$c.sky" ] && Y="$SKY_DIR"
  cp "$K/$c.pak" in/$1.$c.pak; cp "$Y/$c.sky" in/$1.$c.sky; cp -u "$P/build/work_look/scene/$c.org" in/; cp "${STN_DIR:-$P/build/work_look/scene}/$c.stn" in/$1.$c.stn
  for i in $(seq 0 $((N-1))); do ./${LOOK:-look} in/$1.$c.pak in/$1.$c.sky in/$c.org in/$1.$c.stn $O $c $i $N ${3:--} > $O/$c.$i.log 2>&1 & done; wait
  cat $O/$c.*.log | head -5; rm in/$1.$c.*
done
mkdir -p "$P/build/work_look/run/$1"; cp $O/*.csv $O/*.acc "$P/build/work_look/run/$1/"; ls $O/*.ppm > /dev/null 2>&1 && mv $O/*.ppm "$P/build/work_look/run/$1/"; exit 0
