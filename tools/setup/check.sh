#!/bin/bash
for p in build-essential gawk patch bzip2 libgmp-dev libmpfr-dev libmpc-dev gettext wget libelf-dev texinfo bison flex git diffutils curl libjpeg-dev libpng-dev python3 pkg-config cmake meson ninja-build xorriso; do
  dpkg -s $p >/dev/null 2>&1 && echo -n "ok:$p " || echo -n "MISSING:$p "; done; echo
mkdir -p ~/dc && cd ~/dc
[ -d kos ] || git clone -q --depth 1 --branch v2.2.2 https://github.com/KallistiOS/KallistiOS.git kos 2>&1 | tail -2
cd kos && git log -1 --format='%H %ad %s'; ls; ls utils/dc-chain utils/dc-chain/profiles 2>/dev/null; sed -n '1,60p' utils/dc-chain/README.md
