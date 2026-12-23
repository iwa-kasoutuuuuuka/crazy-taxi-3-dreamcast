#!/bin/bash
# cached.sh COMPILER ARGS...   compiles one file once: the key is the preprocessed text (without the working folder) + the command. Warnings are kept and printed again. CACHE = folder
out=; for a in "$@"; do [ "$p" = -o ] && out=$a; p=$a; done
case " $* " in *" -c "*) ;; *) exec "$@";; esac
E=(); skip=; for a in "$@"; do [ -n "$skip" ] && { skip=; continue; }; case $a in -o) skip=1;; -c) ;; *) E+=("$a");; esac; done
t=$(mktemp "$CACHE/t.XXXXXX"); "${E[@]}" -E > $t 2> $t.e || { cat $t.e >&2; rm -f $t $t.e; exit 1; }
k=$({ printf '%s\n' "${E[@]}"; "$1" -dumpfullversion; grep -v '^# [0-9]* "/.*//"$' $t; } | md5sum | cut -c1-32); rm -f $t $t.e
if [ ! -f "$CACHE/$k.o" ]; then
  "$@" 2> $t.w; r=$?; [ $r = 0 ] || { cat $t.w >&2; rm -f $t.w; exit $r; }
  mv $t.w "$CACHE/$k.w"; cp "$out" $t.o; mv $t.o "$CACHE/$k.o"
else cp "$CACHE/$k.o" "$out"; touch "$CACHE/$k.o"; fi
cat "$CACHE/$k.w" >&2; exit 0
