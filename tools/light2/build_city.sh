#!/bin/bash
# Git Bash: 街3つと Crazy X のコースを本当の明かりで作る。usage: build_city.sh PYTHON OUT
cd "$(dirname "$0")/../.." || exit 1; PY="$1"; O="$2"; mkdir -p "$O"
for c in lv sa ac; do "$PY" tools/look/convert_fix.py $c "$O" --jobs 3 > "$O/$c.log" 2>&1 || echo "FAILED $c"; done
bash tools/look/pack_fix.sh "$PY" "$O" > "$O/pack.log" 2>&1 || echo "FAILED pack"
for c in x1{a,b,c,d,e,f,g,h,i,j,k,l} x2{a,b,c,d,e,f,g,h,i,j}; do "$PY" tools/look/convert_fix.py $c "$O" --jobs 3 $([ $c = x2h ] && echo --no-layers) > "$O/$c.log" 2>&1 || echo "FAILED $c"; done     # x2h: 透明な面が多く、足し算の重ね描きを入れると描画が14msを超える
mv "$O/ac.pak" "$O/ac_full.pak" && "$PY" tools/light2/halve_detail.py "$O/ac_full.pak" "$O/ac.pak"
echo CITY_DONE
