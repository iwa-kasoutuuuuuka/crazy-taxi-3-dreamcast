#!/bin/bash
# evenclock_test.sh [FILE]   WSL: evenclock_test.c with FILE (src/dc/viewer/evenclock.c) and the reading functions of the installed KallistiOS; also checks that the numbers in timer.c are still the ones it was made for
H="$(cd "$(dirname "$0")" && pwd)"; F="${1:-$H/../../src/dc/viewer/evenclock.c}"; K=${KOS:-~/dc/kos}/kernel/arch/dreamcast/kernel/timer.c; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT; mkdir "$W/arch"
grep -q 'TIMER_PCK *(199499520 / 4)' "$K" && grep -q 'TIMER_TPSC *PCK_DIV_4' "$K" && grep -q 'timer_prime(TMU2, 1, 1)' "$K" || { echo "FAILED: timer.c has changed"; exit 1; }
cat > "$W/kos.h" <<'C'
#pragma once
#include <stdint.h>
typedef int irq_t; typedef int irq_context_t; typedef void (*irq_handler)(irq_t, irq_context_t *, void *);
#define EXC_TMU2_TUNI2 0x440
uint32_t rd32(uint32_t); uint16_t rd16(uint32_t); void timer_ns_gettime(uint32_t *, uint32_t *);
C
echo '#include <kos.h>' > "$W/arch/timer.h"
{ echo '#define TIMER32(o) rd32(0xffd80000u + (o))
#define TIMER16(o) rd16(0xffd80000u + (o))
#define TMU2 2
#define __unlikely(x) __builtin_expect(!!(x), 0)
#define BIT(n) (1u << (n))
#define GENMASK(h, l) ((2u << (h)) - (1u << (l)))'
  grep -E '^#define (TCOR|TCNT|TCR)[012] |^#define (UNF|TPSC) ' "$K"; grep -E '^static const unsigned (tcnts|tcrs)' "$K"
  sed -n '/^typedef struct timer_value/,/^}/p; /^static timer_val_t timer_getticks/,/^}/p; /^static const uint32_t tns_values_[mun]s/,/^}/p; /^void timer_ns_gettime(/,/^}/p; /^uint64_t timer_[mu]s_gettime64/,/^}/p' "$K"; } > "$W/kos_part.h"
sed -E 's/\(\*\(volatile uint(32|16)_t \*\)(0x[0-9a-f]+)\)/rd\1(\2u)/' "$F" > "$W/e.c"; grep -q __wrap_irq_set_handler "$F" && O=-DHOOK
gcc -O2 -Wall -Wextra -fsanitize=address,undefined -D_arch_dreamcast $O -I"$W" "$H/evenclock_test.c" "$W/e.c" -o "$W/t" -lm || exit 1
"$W/t" 0; a=$?; "$W/t" 1; b=$?; exit $((a | b))
