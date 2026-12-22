#!/bin/bash
# Git Bash: build/data/lv.lit, the colours of LV without the light of the mall (zone 14 of the table at 0x1BDC48 + 4), docs in src/dc/light.h.   usage: mall_light.sh PYTHON WORK_DIR OUT_FILE
# The city is made twice, with and without that zone; only vertices whose colour differs go into the file.  Make it again whenever build/data/v2/lv.pak is made again (mall_light.py refuses other vertices).
cd "$(dirname "$0")/../.." || exit 1; PY="$1"; W="$2"; mkdir -p "$W/with" "$W/without"
for k in with without; do
  [ $k = without ] && export CT3_SKIP_ZONE=lv:14
  "$PY" tools/look/convert_fix.py lv "$W/$k" --jobs 3 > "$W/$k.log" 2>&1 && bash tools/look/pack_fix.sh "$PY" "$W/$k" lv >> "$W/$k.log" 2>&1 || { tail -5 "$W/$k.log"; exit 1; }
done
"$PY" tools/look/mall_light.py "${PAK:-build/data/v2/lv.pak}" "$W/with/lv.pak" "$W/without/lv.pak" "$3"
