#!/bin/bash
# WSL: 渡す物を build/work_look2/deliver に集める。データは tools/setup/build_disc.sh が読む場所と同じ並び。何も上書きしない
P="$(readlink -f "$(dirname "$(readlink -f "$0")")/../..")"; W="$P/build/work_look2"; O="$W/deliver"; rm -rf "$O"; mkdir -p "$O/data"; shopt -s nullglob
L=$(grep -o '"\$P"/build/[^ ]*' "$P/tools/setup/build_disc.sh" | grep -v 'viewer.elf\|/disc/\|data/audio' | sort -u); N="$W/tree/build/data"
while read -r x; do eval "F=($x)"; for f in "${F[@]}"; do b=${f##*/}; [ -f "$f" ] || continue; s=
  for c in "$W/out/$b" "$N/pass/$b" "$N/vq/$b" "$N/v2/$b"; do [ -f "$c" ] && { s="$c"; break; }; done; [ "$b" = trafcar.pak ] && s="$N/v2/$b"
  [ -n "$s" ] && ! cmp -s "$s" "$f" && { d="$O/data/${f#$P/build/}"; mkdir -p "${d%/*}"; cp "$s" "$d"; }; done; done <<< "$L"
cp "$W/zones_agent.diff" "$O/reference_zones_agent.diff"; cd "$W"; diff -ruN --exclude='*.orig' snap/src new/src > "$O/src.diff"
mkdir -p "$O/new_files/src/dc" "$O/new_files/src/reference"; cp keep/light.[ch] "$O/new_files/src/dc/"; cp keep/light_ref.h "$O/new_files/src/reference/"
cd "$P"; diff -ru tools/regress/host tools/regress_look/host > "$O/regress_host.diff"
for f in convert_chars convert_city convert_city2; do diff -u tools/dc/$f.py "$W/tree/tools/dc/$f.py" | sed "s|$W/tree/||"; done > "$O/tools_dc.diff"
cat > "$O/apply.sh" <<'I'
#!/bin/bash
# 取り込み(Git Bash)。apply.sh check = 差を見るだけ / apply.sh go = 元のファイルを build/work_look2/backup に写してから上書き。PY=Python のパス
cd "$(dirname "$0")/../../.." || exit 1; D=build/work_look2/deliver; B=build/work_look2/backup; PY="${PY:-python}"
(cd $D/data && find . -type f) | sed 's|^\./||' | while read -r f; do if [ "$1" = go ]; then mkdir -p "$B/build/$(dirname "$f")"; [ -e "$B/build/$f" ] || cp "build/$f" "$B/build/$f"; cp "$D/data/$f" "build/$f"; else echo "data build/$f"; fi; done
[ "$1" = go ] || exit 0
[ -e $B/src ] || cp -r src $B/src; cp $D/new_files/src/dc/light.[ch] src/dc/; cp $D/new_files/src/reference/light_ref.h src/reference/; "$PY" tools/light2/patch_src.py src || exit 1
cp -r tools/regress $B/tools_regress; mkdir -p $B/tools_dc; cp tools/dc/convert_{chars,city,city2}.py $B/tools_dc/
patch -p0 < $D/regress_host.diff && patch -p0 < $D/tools_dc.diff; grep -q fastmath tools/regress/build.sh || sed -i 's/movie|diag)/movie|diag|fastmath)/' tools/regress/build.sh
I
du -sh "$O" | cut -f1; (cd "$O/data"; find . -type f | sed 's|/[^/]*$||' | sort | uniq -c); wc -l "$O"/*.diff
