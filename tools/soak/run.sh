#!/bin/bash
# tools/soak/run.sh NAME SCRIPT... [-- KEY=VALUE ...]   runs scripts of build/work_soak/s on ~/dc/soak/NAME/vh; one line each. JOBS=4   TAGX = suffix of the log names   DATA = data files (default: those of tools/regress, refreshed there)   SCRIPTS = folder of the scripts
P="${SCRIPTS:-/mnt/g/Crazy Taxi 3/build/work_soak/s}"; N=$1; shift; A=(); while [ $# -gt 0 ] && [ "$1" != -- ]; do A+=("$1"); shift; done; shift; export K="$*" N P X="$TAGX" DATA=${DATA:-~/dc/regress/data}; mkdir -p ~/dc/soak/log
export ASAN_OPTIONS=detect_leaks=0:detect_odr_violation=0:max_malloc_fill_size=100000000 UBSAN_OPTIONS=print_stacktrace=1
[ "${A[0]}" = all ] && A=($(ls -S "$P" | sed 's/.txt$//'))
one() { L=~/dc/soak/log/$N.$1$X.log; O=~/dc/soak/$N/out/$1$X; mkdir -p $O; timeout ${T:-900} ~/dc/soak/$N/vh $DATA $O "$P/$1.txt" ram=14416000 until=40000 $K > $L 2>&1; e=$?; rm -f $O/trace.txt
  echo "$(printf '%-16s exit %3d' $1$X $e) | $(grep -a '^HOST' $L | cut -c12-300) | asan/ubsan $(grep -ac 'runtime error\|ERROR: Add' $L) growth $(grep -ac '^GROWTH' $L)"; }; export -f one
printf '%s\n' "${A[@]}" | xargs -P ${JOBS:-4} -I{} bash -c 'one {}'
