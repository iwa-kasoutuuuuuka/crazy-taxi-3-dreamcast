#!/bin/bash
# Compiles src/dc/chars.c for the Dreamcast in ~/dc/chars and prints its size
P="/mnt/g/Crazy Taxi 3"; . ~/dc/kos/environ.sh
mkdir -p ~/dc/chars; cp "$P"/src/dc/chars.c "$P"/src/dc/chars.h "$P"/src/dc/ctpack.h ~/dc/chars/; cd ~/dc/chars || exit 1; rm -f chars.o
kos-cc -std=c99 -Wall -Wextra -Werror -Wcast-align=strict -O2 -c chars.c -o chars.o || exit 1
${KOS_CC_BASE:-$HOME/dc/sh-elf}/bin/sh-elf-size chars.o; echo "double precision or missing symbols:"; ${KOS_CC_BASE:-$HOME/dc/sh-elf}/bin/sh-elf-nm -u chars.o
