#!/bin/bash
# OLD: gives the cities without the light of the original. The files of the disc are made by tools/setup/all_data.sh; do not run this over them.
# Git Bash: the city packs, from build/data/*.pak (convert_city.py, convert_traffic.py) -> build/data/v2/, build/data/vq/   usage: make_packs.sh PYTHON
cd "$(dirname "$0")/../.." || exit 1; PY="${1:-python}"; W=build/work_pack; mkdir -p $W build/data/v2
"$PY" tools/dc/small_vq.py & a=$!; "$PY" tools/dc/convert_city2.py --out build/work_render & b=$!; wait $a && wait $b || exit 1
"$PY" tools/dc/graft_vq.py build/work_render $W/v2 && "$PY" tools/dc/reorder_pak.py ac lv sa --src $W/v2 --out $W/v2r > $W/reorder.txt || exit 1
for c in ac lv sa; do "$PY" tools/dc/reorder_pak.py --check $W/v2/$c.pak $W/v2r/$c.pak || exit 1; done
cp $W/v2r/{ac,lv,sa}.pak build/work_render/car.pak build/data/v2/
