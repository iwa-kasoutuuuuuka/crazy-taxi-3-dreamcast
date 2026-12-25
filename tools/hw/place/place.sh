# place.sh ELF_DIR DATA_DIR OUT [WORK]: makes places.ld for the program in ELF_DIR (viewer.elf + viewer.map of one build) from the pictures of the measuring run that the model draws with it.
# DATA_DIR: the files of the disc as for sh4sim.  Then copy OUT to src/dc/viewer/places.ld, build and compare (docs/SPEED.md).  After functions were added do it twice: the second time their places
# are known.  About 3 minutes; JOBS (4) programs at a time.
E=$(realpath "$1"); D=$(realpath "$2"); O=$(realpath -m "$3"); W=$(realpath -m "${4:-$HOME/dc/place}"); H=$(cd "$(dirname "$0")" && pwd); J=${JOBS:-4}; mkdir -p "$W"; cd "$W" || exit 1; rm -f t.* text.* data.*
gcc -O3 -march=native -w "$H/../sh4sim.c" "$H/../pvrmodel.c" -I"$H/.." -o sim -lm && gcc -O3 -march=native -fopenmp -w "$H/opt.c" -o opt || exit 1
seq 0 8 | xargs -P $J -I{} ./sim "$E/viewer.elf" "$D" "$W/s{}" start=--!mx- frames=8060 gpu=0 seek=0.004 rate=3e6 legs={} trace="$W/t" > sim.log 2>&1
export OMP_NUM_THREADS=$J
p() { python3 "$H/place.py" "$@" || exit 1; }
p text "$E/viewer.map" text t.?.i; ./opt 256 text.bin text.col 12 1 || exit 1
p data "$E/viewer.map" data text t.?.d; ./opt 512 data.bin data.col 8 1 || exit 1
p write "$E/viewer.map" text data "$O"
