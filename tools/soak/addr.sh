#!/bin/bash
# tools/soak/addr.sh NAME < log : replaces "  at ADDR ..." and "site ADDR" by function and line
V=~/dc/soak/$1/vh; while IFS= read -r l; do case "$l" in "  at "*|"  site "*) set -- $l; echo "$l" | sed 's/^  at .*/  at/;s/: /:\n    &/' ; for a in ${l//:/}; do [[ $a =~ ^[0-9a-f]{6}$ ]] && addr2line -fsie $V 0x$a | paste - - | awk '{printf "    %s %s", $1, $2} END{print ""}'; done;; *) echo "$l";; esac; done
