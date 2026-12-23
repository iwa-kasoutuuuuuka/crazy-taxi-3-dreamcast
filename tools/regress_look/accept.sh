#!/bin/bash
# tools/regress/accept.sh      the state seen by the last run.sh (whole tree, not a part) becomes the reference. FORCE=1 also with faults (they count as known from then on)
{   # read as a whole before it starts: the file may be replaced while it runs
if ! grep -qi microsoft /proc/version 2>/dev/null || [ -n "$MSYSTEM" ]; then
  export MSYS_NO_PATHCONV=1; D="$(cd "$(dirname "$0")" && pwd)"; exec wsl -d Ubuntu-24.04 -- env "FORCE=$FORCE" bash "/mnt$D/accept.sh"; fi
R="$(dirname "$(readlink -f "$0")")"; P="$(readlink -f "$R/../..")"; B=~/dc/regress; W=$B/live; F="$P/build/regress/ref"; exec 9> $B/lock; flock 9
[ -f $W/state ] || { flock -u 9; echo "no complete run yet: running one"; bash "$R/run.sh"; flock 9; }
s=$(cat $W/state 2>/dev/null); [ -n "$s" ] && [ "$s" -le 2 ] || { echo "no result to accept"; exit 3; }
[ "$s" = 2 ] && [ -z "$FORCE" ] && { echo "not accepted: the last run found faults (build/regress/last/report.txt). FORCE=1 accepts them as known"; exit 2; }
N="$F.new"; rm -rf "$N"; mkdir -p "$N"; python3 -I "$R/compare.py" --store "$W" "$N" || { echo "could not store"; exit 3; }
rm -rf "$F.prev"; [ -d "$F" ] && mv "$F" "$F.prev"; mv "$N" "$F"; rm -rf $B/refdata; cp -al $B/data $B/refdata        # links: data.sh replaces files, it never writes into them
echo "reference = state of $(cat $W/when): $(ls "$F/runs" | wc -l) runs, $(ls "$F"/runs/*/*.png | wc -l) pictures (the one before: build/regress/ref.prev)"
m=$(rsync -rtcn --delete --exclude '*.orig' --out-format=%n "$P/src/" $W/src/ | grep -v '/$'); [ -z "$m" ] || echo "note: src has changed since that run, not part of the reference: $(echo $m | cut -c1-200)"
exit
}
