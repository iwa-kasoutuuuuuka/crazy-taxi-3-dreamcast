#!/bin/bash
# Builds KallistiOS and the smoke test. Log: ~/dc/kos.log
K=~/dc/kos
[ -x ~/dc/sh-elf/bin/sh-elf-gcc ] || { echo 'toolchain missing'; exit 1; }
sed -e "s#/opt/toolchains/dc#$HOME/dc#" $K/doc/environ.sh.sample > $K/environ.sh
. $K/environ.sh
cd $K; mkdir -p lib/dreamcast addons/lib/dreamcast
for u in bin2c genromfs scramble wav2adpcm dcbumpgen; do make -C utils/$u; done > ~/dc/kos_utils.log 2>&1
(make -j16 -C kernel && make -j16 -C addons) > ~/dc/kos.log 2>&1
grep -nE 'error:|Error [0-9]' ~/dc/kos.log | head; ls -la $K/lib/dreamcast/*.a 2>/dev/null
rm -rf ~/dc/hello; cp -r "/mnt/g/Crazy Taxi 3/src/dc/hello" ~/dc/hello; cd ~/dc/hello && make && sh-elf-size hello.elf 2>/dev/null || ~/dc/sh-elf/bin/sh-elf-size ~/dc/hello/hello.elf
