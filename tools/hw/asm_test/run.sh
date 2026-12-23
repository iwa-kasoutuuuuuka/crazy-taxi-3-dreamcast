#!/bin/bash
# run.sh [ELF] [DATA] [SCALE]   executes the hand-written SH-4 parts of the console program in the model and compares them with their C versions (WSL, about a minute).
# Without ELF: the newest in build/disc/elf.  SEED=1.. : other random numbers.  Result in the last line, exit code 1 = NG.  Description: docs/HWMODEL.md, section 8
H="$(dirname "$(readlink -f "$0")")"; S="$H/../../.."; P="${CT3_ROOT:-/mnt/g/Crazy Taxi 3}"; W="${ASM_OUT:-$HOME/dc/asm_test}"; mkdir -p "$W"
E="${1:-$(ls -t "$P"/build/disc/elf/*.elf | head -1)}"; D="${2:-$([ -d ~/dc/regress/refdata ] && echo ~/dc/regress/refdata || echo "$P/build/data")}"; [ -f "$E" ] || { echo "no ELF"; exit 2; }
I=(-I"$S/src/host" -I"$S/src/dc/render_opt" -I"$S/src/dc" -I"$S/src/dc/viewer" -I"$S/src/reference" -I"$H"); F="-O2 -g -std=gnu11 -w -ffunction-sections -fdata-sections -ffp-contract=off"; T="$W/build"; mkdir -p "$T"
gcc -O2 -g -std=gnu11 -w -c "$H/sim.c" -o "$T/sim.o" & gcc -O2 -w -c "$H/../pvrmodel.c" -o "$T/pvr.o" & gcc $F -c "$H/ops.c" -o "$T/ops.o" & wait
for m in city scenery hit chars; do gcc $F "${I[@]}" -DCT3_HOST -DCT3_COL2 -c "$H/$m.c" -o "$T/$m.o" & done; gcc $F "${I[@]}" -DCT3_HOST -c "$S/src/dc/light.c" -o "$T/light.o" & wait
gcc -Wl,--gc-sections "$T"/{sim,pvr,ops,city,scenery,hit,chars,light}.o -o "$W/asm_test" -lm || exit 2
~/dc/sh-elf/bin/sh-elf-objdump -d "$E" > "$W/dis.txt" || exit 2; echo "$E"
"$W/asm_test" "$E" "$D" "$W/dis.txt" "${3:-1}"
