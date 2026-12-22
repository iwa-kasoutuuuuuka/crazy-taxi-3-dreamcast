"""変換の写し(TREE/tools/dc)に、動く物の明かりの変更を入れる。元の tools/dc は変えない。usage: patch_tree.py TREE
 - 明かりを受ける面に印を付ける(版1 flags の 2、版2 flags の 16)
 - 焼き込む明るさを ARCADE CITY の本当の明かり(環境 .75、光 .9、高さ45度。向きは車体が回るので一周の平均)にする"""
import os, sys
T = sys.argv[1]; D = T + "/tools/dc/"
def edit(f, *p):
    s = open(D + f, encoding="utf-8").read()
    for a, b, n in p: assert s.count(a) == n, (f, a, s.count(a)); s = s.replace(a, b)
    open(D + f, "w", encoding="utf-8").write(s)
s = open(D + "convert_city.py", encoding="utf-8").read(); i = s.index("def shade("); j = s.index("\ndef ", i + 5)
new = '''def ndl45(ny):
    """max(0, N.L) for a light 45 degrees high, averaged over all headings of the thing"""
    f = np.linspace(0, np.pi, 33)[:, None]; ny = np.clip(np.asarray(ny, float), -1, 1); h = np.sqrt(1 - ny * ny); return np.maximum(0, .70710678 * (ny + h * np.cos(f))).mean(0)
def lit(m):
    e = rgba(m["hdr"][14])[:3].mean(); return bool(m["tag"] & 2) and e <= .5 * (e + .75 * rgba(m["hdr"][12])[:3].mean() + .3 * rgba(m["hdr"][11])[:3].mean())
def shade_ac(vb, m, up=None):
    n = vb["n"]; h = m["hdr"]; nrm = gxmd.field(vb, "nrm") if "nrm" in vb["off"] else np.zeros((n, 3)); vc = bool(m["tag"] & 0x10); one = np.ones((n, 4)); col = lambda k: gxmd.field(vb, k)[:, [2, 1, 0, 3]] / 255.
    def pick(k, x0, mc):
        x = h[16] >> 8 * k & 255; x = x0 if x == 255 else x; f = {1: "col", 2: "col2"}.get(x); return one * mc if not vc or f is None else col(f) if f in vb["off"] else one * [0, 0, 0, 1]
    am, di = pick(2, 2, rgba(h[12])), pick(1, 1, rgba(h[11])); k = ndl45(nrm @ up if up is not None else nrm[:, 1])[:, None]
    return np.clip(np.concatenate([rgba(h[14])[:3] + am[:, :3] * .75 + di[:, :3] * .9 * k, di[:, 3:]], 1), 0, 1), nrm
'''
open(D + "convert_city.py", "w", encoding="utf-8").write(s[:i] + new + s[i:])
s = open(D + "convert_city.py", encoding="utf-8").read(); k = s.index("def shade("); e = s.index("\n", s.index('"""', s.index('"""', k) + 3)) if '"""' in s[k:k + 400] else s.index("\n", k)
open(D + "convert_city.py", "w", encoding="utf-8").write(s[:e + 1] + '    if m["tag"] & 2: return shade_ac(vb, m)\n' + s[e + 1:])
edit("convert_city.py", ('int(bool(m["tag"] & 0x40)))', 'int(bool(m["tag"] & 0x40)) | (2 if lit(m) else 0))', 1))
edit("convert_city2.py", ("fl = int(two) | int(t) << 1", "fl = int(two) | int(t) << 1 | (int(m['fl']) & 2) << 3", 1))
edit("convert_chars.py", ('        if m["tag"] & 0x10 and "col" in vb["off"]: return shade(vb, m, B, st)\n', '        if m["tag"] & 2: return cc.shade_ac(vb, m, up)\n        if m["tag"] & 0x10 and "col" in vb["off"]: return shade(vb, m, B, st)\n', 1))
print("ok")
