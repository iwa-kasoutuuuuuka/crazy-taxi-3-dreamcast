"""Every sound number the port can ask for against the converted files.  usage: check_ids.py [DIR of new files, looked at first]
 voices: passenger_vtab.h and driver_vtab.h against pass.vox, speech.vox and the file of each driver (rows are persons, files are taxis: ct_person in chars.h)
 others: every number written out in src/dc and src/reference against all banks (.snd, .vox, x*.str). A number made by arithmetic is not seen."""
import glob, os, re, struct, sys
R = os.environ.get("CT3_ROOT") or os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); S = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))) + "/src/"
def ids(p): b = open(p, "rb").read(); n, = struct.unpack_from("<I", b, 4); return {struct.unpack_from("<I", b, 32 + 32 * i)[0] for i in range(n)}
def find(*q):
    for d in q:
        if os.path.exists(d): return d
new = sys.argv[1] if len(sys.argv) > 1 else "-"; A = R + "/build/data/audio/"
F = {os.path.basename(p): p for p in glob.glob(A + "*.snd") + glob.glob(A + "*.vox") + glob.glob(R + "/build/data/rail/*.snd") + [R + "/build/data/pass/pass.vox", R + "/build/work_end/out/say.vox"] if os.path.exists(p)}
F.update({os.path.basename(p): p for p in glob.glob(new + "/*.snd") + glob.glob(new + "/*.vox")}); B = {n: ids(p) for n, p in F.items()}
have = set().union(*B.values()) | {int(os.path.basename(p)[1:9], 16) for p in glob.glob(A + "x*.str")}; bad = 0
seen = {}
for d in ("dc", "dc/viewer", "reference"):
    for p in glob.glob(S + d + "/*.[ch]"):
        if p.endswith("_vtab.h"): continue
        t = re.sub(r"/\*.*?\*/|//[^\n]*", "", open(p, encoding="utf-8").read(), flags=re.S)
        for x in re.findall(r"(?<![0-9A-Za-z])0[xX]([0-9A-Fa-f]{5,7})(?![0-9A-Fa-f])", t):
            v = int(x, 16)
            if (0x10000 <= v < 0xB0000 and v & 0xffff < 0x60) or (v >> 24 in (1, 2, 3) and v >> 16 & 0xff < 8 and v & 0xffff < 0xc00): seen.setdefault(v, set()).add(os.path.basename(p))
for v in sorted(seen):
    if v not in have: print("written in the source, in no file: 0x%X" % v, *sorted(seen[v])); bad += 1
T = {int(x, 16) for f in ("passenger_vtab.h", "driver_vtab.h") for x in re.findall(r"0x[0-9A-Fa-f]{7}\b", open(S + "reference/" + f, encoding="utf-8").read())}
sp = {v for v in T if v >> 24 == 1}; m = sorted(sp - B["pass.vox"]); bad += len(m); print("customer, announcer and street lines in the tables:", len(sp), "not in pass.vox:", [hex(v) for v in m])
dr = {v for v in T if v >> 24 == 2}; al = set().union(*(B[n] for n in B if n.startswith("drv_"))); m = sorted(dr - al); bad += len(m); print("driver lines in the tables:", len(dr), "in no driver's file:", [hex(v) for v in m])
# each driver: his rows against his own file
NAME = "axel bdjoe gena gus slash iceman cinnamon hotd angel bixbite venus zax".split(); V, D = (open(S + "reference/" + f, encoding="utf-8").read() for f in ("passenger_vtab.h", "driver_vtab.h"))
arr = lambda t, n: [int(x, 0) for x in re.findall(r"0x[0-9A-Fa-f]+|\d+", re.search(r"\b%s\[[^=]*= \{(.*?)\};" % n, t, re.S).group(1))]
for t, tabs, I in ((V, re.findall(r"uint16_t (D_\w+)\[", V), arr(V, "VI")), (D, ["DV_SOLO", "DV_PARTY"], arr(D, "DV_ID"))):
    for n in tabs:
        a = arr(t, n); k = len(a) // 24
        for i in range(len(a) // 2):
            for q in I[a[2 * i]:a[2 * i] + a[2 * i + 1]]:
                if q not in B["drv_%s.vox" % NAME[i // k]]: print("driver", NAME[i // k], "table", n, "0x%X" % q); bad += 1
print("numbers in the source:", len(seen), "banks:", len(B), "missing:", bad)
