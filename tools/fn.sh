#!/bin/sh
# print a function's disassembly from START to the first int3/nop padding after ret (max N lines)
awk -v s="$1" -v n="${2:-260}" '$1>=s{print; c++; if(c>=n)exit; if(p ~ /^ret/ && 0)exit; p=$2}' "${3:-dis_text.txt}"
