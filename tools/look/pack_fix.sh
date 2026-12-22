#!/bin/bash
# Git Bash: convert_fix.py の出力 OUT/v1/*.pak -> OUT/{ac,lv,sa}.pak(ディスクに載る形)。make_packs.sh と同じ段取り。usage: pack_fix.sh PYTHON OUT [街]
cd "$(dirname "$0")/../.." || exit 1; PY="$1"; O="$2"; C="${3:-ac lv sa}"
for c in $C; do "$PY" - "$O/v1" $c <<'P' || exit 1
import sys, os; sys.path.insert(0, "tools/dc"); import small_vq as s; s.D = os.path.abspath(sys.argv[1]); print(s.run(sys.argv[2] + ".pak"))
P
done
"$PY" tools/dc/convert_city2.py $C --in "$O/v1/vq" --out "$O/v2" --jobs 6 > "$O/v2.log" 2>&1 && "$PY" tools/dc/reorder_pak.py $C --src "$O/v2" --out "$O" > "$O/reorder.log" && for c in $C; do "$PY" tools/dc/reorder_pak.py --check "$O/v2/$c.pak" "$O/$c.pak" || exit 1; done
