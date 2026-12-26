"""compare.py WORK REF OUT PICS_TOOL TIMES T0 T1 : the result of run.sh against the reference, at most 30 lines; all of it in OUT/report.txt.
compare.py --store WORK NEWREF : makes a reference. Python standard library only."""
import sys, os, re, glob, hashlib, zlib, struct, subprocess, shutil, collections
from concurrent.futures import ThreadPoolExecutor
RAM = 16 * 1024 * 1024 - 65536 - 465536          # below the program and: thread stacks, drivers, sound buffers (estimate)
rd = lambda p: open(p, encoding="utf8", errors="replace").read() if os.path.exists(p) else ""

def png(path, w, h, rgb):
    raw = b"".join(b"\0" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h)); c = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    with open(path, "wb") as f: f.write(b"\x89PNG\r\n\x1a\n" + c(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + c(b"IDAT", zlib.compress(raw, 4)) + c(b"IEND", b""))
def ppm(path): d = open(path, "rb").read(); a, b, c, p = d.split(b"\n", 3); w, h = map(int, b.split()); return w, h, p
def unpng(path, out):                             # only files written by png()
    d = open(path, "rb").read(); i = 8; z = b""
    while i < len(d):
        n, t = struct.unpack(">I4s", d[i:i + 8]); b = d[i + 8:i + 8 + n]; i += n + 12
        if t == b"IHDR": w, h = struct.unpack(">II", b[:8])
        if t == b"IDAT": z += b
    r = zlib.decompress(z); s = w * 3 + 1
    with open(out, "wb") as f: f.write(b"P6\n%d %d\n255\n" % (w, h) + b"".join(r[y * s + 1:(y + 1) * s] for y in range(h)))

def warnings(text):                               # without line numbers, or every inserted line would count
    c = collections.Counter()
    for l in text.splitlines():
        m = re.match(r"(?:\./)?([\w./+-]+?):\d+(?::\d+)?: (warning: .*)", l)
        if m: c[m[1] + ": " + m[2]] += 1
    return c
def errors(text): return [l for l in text.splitlines() if re.search(r"error:|undefined reference|FAILED|No rule|No such file|multiple definition|overflowed", l) and not l.startswith("FAILED")] or [l for l in text.splitlines() if l.startswith(("FAILED", "make"))]

class Run:
    def __init__(s, d, work=None):
        s.dir = d; s.log = rd(d + "/log.txt"); s.st = {k: float(v) for k, v in (l.split() for l in rd(d + "/stat.txt").splitlines())}; s.code = int(rd(d + "/code") or -1)
        s.tr = [tuple(map(float, l.split())) for l in rd(d + "/trace.txt").splitlines() if l.count(" ") == 9]; s.f = []; L = s.log.splitlines()
        for i, l in enumerate(L):                 # faults: (sort, text without numbers that change, text)
            m = re.match(r"(\S+?):(\d+):\d+: (runtime error: .*)", l)
            if m: s.fault("UBSan", f"{os.path.basename(m[1])}:{m[2]} {m[3][15:]}"); continue
            m = re.search(r"ERROR: AddressSanitizer:? (\S+)", l)
            if m:
                w = next((x for x in L[i:i + 25] if re.search(r"#\d+ .* f/", x)), ""); m2 = re.search(r"in (\S+) \S*f/(\S+)", w); s.fault("ASan", f"{m[1]} in {m2[1]} {m2[2]}" if m2 else m[1]); continue
            m = re.match(r"(CHECK|NOMEM|NOVRAM|HANG|GROWTH|SCRIPT|MAIN RETURNED) ?(.*)", l)
            if m: s.fault({"CHECK": "check", "NOMEM": "RAM full", "NOVRAM": "VRAM full", "GROWTH": "leak", "HANG": "hang", "SCRIPT": "script"}.get(m[1], "main() returned"), re.sub(r"^\[[\d.]+\] ", "", m[2]), [x for x in L[i + 1:i + 9] if x.startswith(("  at", "  site"))], work)
        g = lambda k: s.st.get(k, 0)
        if not s.st and not s.f: s.fault("crash", f"exit code {s.code}" + (" (time limit)" if s.code == 124 else ""))
        if s.st and g("overflow"): s.fault("overflow", f"{int(g('overflow'))} frames above {int(g('ta_size'))} bytes, most {int(g('ta_max'))}")
        q = [re.search(r"dropped (\d+) .*pending (\d+) .*fail (\d+)", l) for l in L if "fps" in l]; q = [tuple(map(int, m.groups())) for m in q if m]
        s.st["dropped"] = sum(a for a, _, _ in q); s.st["pending"] = sum(b for _, b, _ in q) / max(1, len(q)); s.st["read_fails"] = max([c for _, _, c in q], default=0)
        s.ev = [re.sub(r"^\[[\d.]+\] ", "", l) for l in L if re.match(r"\[[\d.]+\] (GAME|STAGE|RESULT|MENU|OPTIONS|REPLAY|RECORD|CARD)", l)]
        s.say = collections.Counter(re.sub(r"\d+", "#", re.sub(r"^\[[\d.]+\] ", "", l)) for l in L if re.search(r"CT3DC: .*(\bno\b|cannot|failed|bad |out of|full)|NOFILE (?!pad.bin|x\w\w.cam)|REPLAY no|cannot be", l) and "fps" not in l)
        s.pics = dict(l.split()[::-1] for l in rd(d + "/pics.md5").splitlines()) or {os.path.basename(p)[:-4]: hashlib.md5(open(p, "rb").read()).hexdigest() for p in sorted(glob.glob(d + "/*.ppm"))}
    def fault(s, kind, text, extra=(), work=None):
        if kind == "check" and extra and work and os.path.exists(work + "/vh"):       # where: the first places inside the game
            a = extra[0].split()[1:9]; r = subprocess.run(["addr2line", "-e", work + "/vh", *a], capture_output=True, text=True).stdout.split("\n"); r = [re.sub(r" .*", "", os.path.basename(x)) for x in r if "/f/" in x]; text += " at " + " < ".join(r[:2]) if r else ""
        if kind == "leak" and extra and work and os.path.exists(work + "/vh"):
            r = subprocess.run(["addr2line", "-e", work + "/vh", *["%x" % (int(x.split()[1][:-1], 16) - 1) for x in extra[:3]]], capture_output=True, text=True).stdout.split("\n"); text += " from " + ", ".join(re.sub(r" .*", "", os.path.basename(x)) for x in r if x)
        s.f.append((kind, re.sub(r"0x[0-9a-f]+|\b[0-9a-f]{6,8}\b|\d+", "#", text), text))

def store(work, ref):
    for d in sorted(glob.glob(work + "/out/*")):
        o = ref + "/runs/" + os.path.basename(d); os.makedirs(o)
        for n in ("log.txt", "stat.txt", "trace.txt", "code"): os.path.exists(f"{d}/{n}") and shutil.copy(f"{d}/{n}", o)
        P = sorted(glob.glob(d + "/*.ppm")); open(o + "/pics.md5", "w").writelines(f"{hashlib.md5(open(p, 'rb').read()).hexdigest()} {os.path.basename(p)[:-4]}\n" for p in P)
        with ThreadPoolExecutor(4) as e: list(e.map(lambda p: png(o + "/" + os.path.basename(p)[:-4] + ".png", *ppm(p)), P))
    for n in ("dc.size", "dc.log", "data.md5", "when"): os.path.exists(f"{work}/{n}") and shutil.copy(f"{work}/{n}", ref)
    shutil.copytree(work + "/src", ref + "/src")
if sys.argv[1] == "--store": store(*sys.argv[2:4]); sys.exit(0)

work, refd, out, tool, times, t0, t1 = sys.argv[1:8]; TOL = int(os.environ.get("TOL") or 150); part = os.environ.get("RUNS"); have = os.path.isdir(refd)
fault, change, note, full = [], [], [], []
n_ = lambda x: f"{int(x):,}"; d_ = lambda a, b: f"{n_(a)} -> {n_(b)}"
def some(l, k=4): return ", ".join(l[:k]) + (f" and {len(l) - k} more" if len(l) > k else "")
def sums(p): return dict(l.split(None, 1)[::-1] for l in rd(p).splitlines()) if os.path.exists(p) else {}

# ---- what is different going in
if have:
    a, b = refd + "/src", work + "/src"; fl = lambda r: {os.path.relpath(os.path.join(p, f), r): os.path.join(p, f) for p, _, F in os.walk(r) for f in F}; A, B = fl(a), fl(b)
    ch = sorted(f for f in A.keys() | B.keys() if f not in A or f not in B or open(A[f], "rb").read() != open(B[f], "rb").read()); note.append(f"sources: {len(ch)} files differ from the reference" + (": " + some(ch, 5) if ch else "")); full += ["source " + f for f in ch]
    A, B = sums(refd + "/data.md5"), sums(work + "/data.md5"); ch = sorted(k.strip() for k in A.keys() | B.keys() if A.get(k) != B.get(k))
    if ch: note.append(f"data: {len(ch)} files differ: " + some(ch, 6)); full += ["data " + f for f in ch]
if rd(work + "/moved").strip(): note.append("the tree changed while this ran (not seen here): " + some(rd(work + "/moved").split("\n")[:-1], 5))
for l in rd(work + "/data.log").splitlines():
    if l.startswith("missing"): change.append("disc file " + l)

# ---- compilers
size = [int(x) for x in rd(work + "/dc.size").split()[:3]] if os.path.exists(work + "/dc/viewer.elf") else None; dclog = rd(work + "/dc.log"); nodc = os.environ.get("NODC")
if not nodc and not size: e = errors(dclog); fault.append(("Dreamcast compiler", "", e[0][:200] if e else "no viewer.elf")); full += ["dc " + x for x in e[:40]]
if not os.path.exists(work + "/vh"): e = errors(rd(work + "/host.log")); fault.append(("PC compiler", "", e[0][:200] if e else "no program")); full += ["pc " + x for x in e[:40]]
if have and size and not nodc:
    new = warnings(dclog) - warnings(rd(refd + "/dc.log")); new and change.append(f"{sum(new.values())} new compiler warnings: " + some(list(new), 2)); full += ["warning " + w for w in new]
    o = [int(x) for x in rd(refd + "/dc.size").split()[:3]]
    if o and any(abs(x - y) > 4096 for x, y in zip(o, size)): change.append("program size: code %s, data %s, bss %s" % tuple(d_(x, y) for x, y in zip(o, size)))

# ---- runs
N = {os.path.basename(d): Run(d, work) for d in sorted(glob.glob(work + "/out/*"))}; O = {os.path.basename(d): Run(d) for d in sorted(glob.glob(refd + "/runs/*")) if not part or os.path.basename(d) in N}; known = 0
F = collections.OrderedDict()
for r, x in N.items():
    old = {(k, t) for k, t, _ in O[r].f} if r in O else set()
    for k, t, s in x.f:
        full.append(f"fault {r}: {k}: {s}" + (" (known)" if (k, t) in old else ""))
        if (k, t) in old: known += 1
        else: F.setdefault((k, t), [s, []])[1].append(r)
for (k, t), (s, rs) in F.items(): fault.append((k, some(sorted(set(rs)), 5), s[:170]))
if have:
    gone = sorted(O.keys() - N.keys()); more = sorted(N.keys() - O.keys())
    if gone and N: fault.append(("runs missing", some(gone, 8), ""))
    if more: change.append("new runs without a reference: " + some(more, 12))
# more than 160 translucent triangles in one 32 x 32 tile: the console reports 0x0200 above about 170 (docs/PVR_NOTES.md). A change only if it is new or more than in the reference; the lines TILE of the logs say where
worse, same_ = [], []
for r, x in sorted(N.items(), key=lambda t: -t[1].st.get("tile_max", 0)):
    m, c, k = (int(x.st.get(q, 0)) for q in ("tile_max", "tile_160", "tile_170"))
    if m > 160:
        o = O[r].st if r in O else {}; t = f"{r} {m} ({k} pictures above 170, {c} above 160)"; full += [f"tile {r}: {l}" for l in x.log.splitlines() if l.startswith("TILE")]
        (worse if "tile_max" in o and (o["tile_max"] < m or o["tile_170"] < k) else same_).append(t)
if worse: change.append("too many translucent triangles in one tile (0x0200): " + some(worse, 6))
if same_: note.append("tiles near or above the limit of 0x0200 as before: " + some(same_, 6))
moved = {}; M = collections.defaultdict(list)
#        name in stat.txt, words, least difference, least share
LIM = [("ta_max", "largest vertex buffer", 0, .02), ("verts_mean", "vertices per frame", 50, .02), ("tris_mean", "polygons per frame", 30, .02), ("heap_peak", "most RAM used", 16384, 0), ("heap_end", "RAM in use at the end", 16384, 0), ("vram_free_min", "least free VRAM", 8192, 0),
       ("disc_reads", "disc reads", 5, .05), ("disc_seeks", "disc seeks", 5, .05), ("disc_kb", "KB read", 100, .03), ("dropped", "meshes left out", 0, 0), ("pending", "city pieces still to be read", 1, .2), ("read_fails", "failed city reads", 0, 0), ("files_max", "files open at once", 0, 0), ("frames", "frames until the script ended", 5, .01)]
for r in sorted(N.keys() & O.keys()):
    a, b = O[r], N[r]
    if b.st.get("exit", 1) in (0, 3):
        for k, w, d, s in LIM:
            x, y = a.st.get(k, 0), b.st.get(k, 0)
            if abs(x - y) > max(d, abs(x) * s): M[w].append((abs(y - x) / (abs(x) or 1), f"{r} {d_(x, y)}"))
    far = 0
    for p, q in zip(a.tr, b.tr):
        e = sum((u - v) ** 2 for u, v in zip(p[7:], q[7:])) ** .5
        if e > .1 and r not in moved: moved[r] = int(q[0])
        far = max(far, e)
    if r in moved: M["car path"].append((far, f"{r} from frame {moved[r]}, up to {far / 10:.2f} m away"))
    if a.ev != b.ev:
        i = next((i for i, (u, v) in enumerate(zip(a.ev, b.ev)) if u != v), min(len(a.ev), len(b.ev))); g = lambda e: e[i][:60] if i < len(e) else "(nothing)"; M["course of the game"].append((1, f'{r}: "{g(b.ev)}" instead of "{g(a.ev)}"'))
    s = b.say - a.say
    if s: M["new messages"].append((sum(s.values()), f'{r}: "{list(s)[0][:80]}"'))
for w, l in M.items(): l.sort(reverse=True); l = [t for _, t in l]; k = 2 if w in ("course of the game", "new messages") else 4; change.append(f"{w}: " + some(l, k)); full += [f"{w}: {t}" for t in l]

# ---- pictures
todo = []; total = sum(len(x.pics) for x in N.values()); tmp = work + "/refpics"; shutil.rmtree(tmp, True); os.makedirs(tmp); lost = []
for r in sorted(N.keys() & O.keys()):
    for p, h in N[r].pics.items():
        if p in O[r].pics and O[r].pics[p] != h: unpng(f"{refd}/runs/{r}/{p}.png", f"{tmp}/{r}_{p}.ppm"); todo.append((f"{r}/{p}", f"{tmp}/{r}_{p}.ppm", f"{work}/out/{r}/{p}.ppm"))
    lost += [f"{r}/{p}" for p in O[r].pics if p not in N[r].pics]
if lost: change.append("pictures not reached: " + some(lost, 6))
if todo:
    key = lambda t: (t[0].split("/")[0] in moved, 0); todo.sort(key=key)          # the ones that can be compared fairly come first
    sh = work + "/sheet.ppm"; res = subprocess.run([tool, sh, str(TOL), "14"], input="".join(" ".join(t) + "\n" for t in todo), capture_output=True, text=True).stdout; path = {t[0]: t for t in todo}; same, after, small = [], [], 0
    for l in res.splitlines():
        n, k, *box = l.split(); k = int(k); full.append(f"picture {n}: {k} pixels, box {' '.join(box)}"); r, p = n.split("/")
        if k <= TOL and k >= 0: small += 1; continue
        late = r in moved and (not p.isdigit() or int(p) >= moved[r]); (after if late else same).append((k, f"{n} {k / 3072:.1f}%")); png(f"{out}/{r}_{p}_new.png", *ppm(path[n][2])); shutil.copy(f"{refd}/runs/{r}/{p}.png", f"{out}/{r}_{p}_old.png")
    for l, w in ((same, "pictures differ"), (after, "pictures differ, car elsewhere")):
        l.sort(reverse=True)
        if l: change.append(f"{len(l)} {w}: " + some([t for _, t in l], 6))
    if small: note.append(f"{small} pictures differ by at most {TOL} pixels (tolerated)")
    if same or after: png(out + "/sheet.png", *ppm(sh)); note.append("old | new | difference: build/regress/" + os.path.basename(out) + "/sheet.png")
if os.environ.get("KEEP"):
    q = out + "/pics"; os.makedirs(q, exist_ok=True)
    for r, x in N.items():
        for p in x.pics: png(f"{q}/{r}_{p}.png", *ppm(f"{work}/out/{r}/{p}.ppm"))

# ---- say it
g = lambda k, f: f([x.st[k] for x in N.values() if k in x.st] or [0]); top = g("ta_max", max); sz = g("ta_size", max) or 1
sumry = f"{len(N)} runs, {n_(sum(x.st.get('frames', 0) for x in N.values()))} frames, {total} pictures; vertex buffer at most {n_(top)} ({100 * top / sz:.1f}%), least free VRAM {n_(g('vram_free_min', min))}"
if size:
    left = RAM - sum(size) - g("heap_peak", max); sumry += f", RAM left about {left / 1024:,.0f} KB (program {sum(size) / 1024:,.0f} + heap {g('heap_peak', max) / 1024:,.0f})"
    if N and left < 0: fault.append(("RAM", "", f"program and heap exceed 16 MB by {-left / 1024:,.0f} KB"))
verdict = "FAULT" if fault else "NO REFERENCE YET (accept.sh stores this state)" if not have else "CHANGED - look, then accept.sh if it is meant to be so" if change else "OK, the same as the reference"
L = [f"regression check of {rd(work + '/when').strip()} against {rd(refd + '/when').strip() or 'nothing'}, {int(t1) - int(t0)} s ({times})", sumry] + ["note   " + x for x in note]
if known: L.append(f"note   {known} faults are known from the reference")
L += ["FAULT  " + ": ".join(x for x in f if x) for f in fault] + ["CHANGE " + x for x in change]; L = [x if len(x) < 260 else x[:257] + "..." for x in L]
open(out + "/report.txt", "w", encoding="utf8").write("\n".join(L + [verdict, "", "everything:"] + full) + "\n")
if len(L) > 28: L = L[:27] + [f"... {len(L) - 27} lines more"]
print("\n".join(L)); print(verdict + (f"   (all: build/regress/{os.path.basename(out)}/report.txt)" if fault or change else "")); sys.exit(2 if fault else 1 if change or not have else 0)
