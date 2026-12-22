#!/bin/bash
# addresses of a crash photo -> functions and source lines (docs/DIAG.md).  WSL: where.sh BUILD ADDRESS...
# BUILD as on the photo, "Dec 22 2026 16:56:46", or a .elf file; without a kept file of that build the answer would be wrong, so there is none
P="/mnt/g/Crazy Taxi 3"; B=$1; shift; F=$B; [ -f "$F" ] || F="$P/build/disc/elf/$(echo "$B" | tr -s ' :' '__').elf"
[ -f "$F" ] || { echo "no $F; there are:"; ls "$P/build/disc/elf"; exit 1; }
for a in "$@"; do echo "$a  $(~/dc/sh-elf/bin/sh-elf-addr2line -pfie "$F" "$a" | sed 's#/home/[^ ]*/##g')"; done
