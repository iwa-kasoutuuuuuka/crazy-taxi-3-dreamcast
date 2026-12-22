#!/bin/bash
# Git Bash: 車・一般車・人・小物のパックを、本当の明かりで TREE(tools の写し)の中に作る。usage: build_things.sh PYTHON TREE
PY="$1"; T="$2"; cd "$T" || exit 1; D=build/data; mkdir -p $D/{chars,pass,v2,vq} build/work_cars
"$PY" tools/dc/convert_cars.py; "$PY" tools/dc/convert_cars12.py > cars12.log; cp build/work_cars12/out/v2/car1?.pak $D/v2/; mkdir -p $D/vq; 
"$PY" tools/dc/convert_traffic.py pak > traffic.log; "$PY" tools/dc/convert_props.py all > props.log
"$PY" tools/dc/convert_chars.py all --jobs 3 > chars.log 2>&1
"$PY" "$(dirname "$T")/../../tools/light2/graft_tex.py" $D/chars "$(dirname "$T")/../../build/data/chars" > graft.log
"$PY" tools/dc/small_vq.py trafcar.pak ac.prp lv.prp sa.prp chars/peds.pak $(cd $D; ls v2/car??.pak chars/d??.pak) > vq.log 2>&1
"$PY" tools/dc/convert_parts2.py > parts2.log 2>&1
"$PY" tools/dc/convert_pass.py > pass.log 2>&1; "$PY" tools/dc/convert_hold.py > hold.log 2>&1
echo THINGS_DONE
