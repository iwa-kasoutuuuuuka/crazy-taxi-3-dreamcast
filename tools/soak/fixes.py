"""fixes.py SRC_DIR OUT_DIR : the proposed fixes (docs/SOAK.md) as unified diffs against SRC_DIR (paths below src/). One file per bug; '-- NAME' says which no longer fit."""
import sys, os, difflib
S, O = sys.argv[1:3]; os.makedirs(O, exist_ok=True); FIX = {}
def fix(name, *ed): FIX[name] = ed
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'fixes_list.py'), encoding='utf8').read())
for n, ed in FIX.items():
    t = {}; bad = ''
    for f, a, b in ed:
        t.setdefault(f, [open(os.path.join(S, f), encoding='utf8', newline='').read()] * 2)
        if t[f][1].count(a) != 1: bad = f'{f}: {t[f][1].count(a)} x {a[:60]!r}'; break
        t[f] = [t[f][0], t[f][1].replace(a, b)]
    p = os.path.join(O, n + '.diff')
    if bad: print('--', n, bad); os.path.exists(p) and os.remove(p); continue
    with open(p, 'w', encoding='utf8', newline='') as g:
        for f, (a, b) in t.items(): g.writelines(difflib.unified_diff(a.splitlines(True), b.splitlines(True), 'a/' + f, 'b/' + f))
    print('ok', n)
