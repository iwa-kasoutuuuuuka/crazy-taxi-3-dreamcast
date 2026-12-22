#!/bin/bash
# libpng/zlib/libjpeg/libisofs headers+libs unpacked under ~/dc/host (no root)
mkdir -p ~/dc/debs ~/dc/host; cd ~/dc/debs
for p in libpng-dev libjpeg-turbo8-dev zlib1g-dev libjpeg-turbo8 libisofs-dev libisofs6t64 xorriso libisoburn1t64 libburn4t64 libjte2t64 libjte2 genisoimage meson ninja-build; do apt-get download $p >/dev/null 2>&1 || echo "skip $p"; done
for f in *.deb; do dpkg -x $f ~/dc/host; done; ls; ls ~/dc/host/usr/lib/x86_64-linux-gnu | head -40
