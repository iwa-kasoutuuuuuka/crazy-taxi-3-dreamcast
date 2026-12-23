#!/bin/bash
# break.sh [ELF] [JOBS]   tests the test: replaces one instruction after the other by a nop and counts how often asm_test notices (after run.sh; about 20 minutes)
W="${ASM_OUT:-$HOME/dc/asm_test}"; P="${CT3_ROOT:-/mnt/g/Crazy Taxi 3}"; export W E="${1:-$(ls -t "$P"/build/disc/elf/*.elf | head -1)}"; export D; D=$([ -d ~/dc/regress/refdata ] && echo ~/dc/regress/refdata || echo "$P/build/data")
LIST=1 "$W/asm_test" "$E" "$D" "$W/dis.txt" 0.02 2>/dev/null | sed -n 's/^@ //p' | sort -u -k1,1 > "$W/break.list"
one() { BREAK=$1 timeout 240 "$W/asm_test" "$E" "$D" "$W/dis.txt" $S > /dev/null 2>&1; case $? in 0) echo "missed $1 $2 $(grep -m1 "^$1:" "$W/dis.txt" | cut -f3-)";; 124) echo "missed $1 $2 (too slow, not known)";; *) echo "noticed $1 $2";; esac; }; export -f one
J=${2:-4}; S=0.1 xargs -P $J -L1 bash -c 'one "$0" "$1"' < "$W/break.list" > "$W/break1.txt"      # quick, then those that were missed with all cases
grep ^missed "$W/break1.txt" | cut -d' ' -f2,3 | S=1 xargs -r -P $J -L1 bash -c 'one "$0" "$1"' > "$W/break2.txt"; { grep ^noticed "$W/break1.txt"; cat "$W/break2.txt"; } > "$W/break.txt"
grep ^missed "$W/break.txt" | sort; echo "$(grep -c ^noticed "$W/break.txt") of $(wc -l < "$W/break.list") noticed"
