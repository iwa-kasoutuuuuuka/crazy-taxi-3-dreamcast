#!/bin/bash
# Builds KallistiOS's wav2adpcm from a copy of its source (reference encoder/decoder). usage: audio_kosdec.sh <dir>
# every *.adpcm.wav in <dir> is decoded to *.kos.wav, every *.pcm.wav is encoded to *.enc.wav
mkdir -p ~/dc/audio/w2a && cp ~/dc/kos/utils/wav2adpcm/*.c ~/dc/audio/w2a/ && cd ~/dc/audio/w2a && gcc -O2 -w -o w2a *.c -lm || exit 1
for f in "$1"/*.adpcm.wav; do [ -e "$f" ] && ./w2a -f "$f" "${f%.adpcm.wav}.kos.wav"; done
for f in "$1"/*.pcm.wav; do [ -e "$f" ] && ./w2a -t "$f" "${f%.pcm.wav}.enc.wav"; done
exit 0
