#!/bin/bash
# tools/soak/run.sh NAME SCRIPT... [-- KEY=VALUE ...]   runs scripts of build/work_soak/s on ~/dc/soak/NAME/vh, 4 at a time; one line each. TAGX = suffix of the log names
P="/mnt/g/Crazy Taxi 3/build/work_soak"; N=$1; shift; A=(); while [ $# -gt 0 ] && [ "$1" != -- ]; do A+=("$1"); shift; done; shift; export K="$*" N P X="$TAGX"; mkdir -p ~/dc/soak/log
export ASAN_OPTIONS=detect_leaks=0:max_malloc_fill_size=100000000 UBSAN_OPTIONS=print_stacktrace=1
[ "${A[0]}" = all ] && A=($(ls "$P/s" | sed 's/.txt$//'))
one() { L=~/dc/soak/log/$N.$1$X.log; timeout ${T:-900} ~/dc/soak/$N/vh ~/dc/soak/data "$P/s/$1.txt" $K > $L 2>&1; e=$?; echo "$(printf '%-16s exit %3d' $1$X $e) | $(grep -a '^HOST' $L | cut -c12-220) | asan/ubsan $(grep -ac 'runtime error\|ERROR: Add' $L) growth $(grep -ac '^GROWTH' $L)"; }; export -f one
printf '%s\n' "${A[@]}" | xargs -P 4 -I{} bash -c 'one {}'
