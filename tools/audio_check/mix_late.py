"""mix_late.py NAME [NAME2 ...] [--each]   lines, horns and close passes of mix.sh: how many were asked for, began late, never began, were cut off, by kind; and the peaks of the sum.
Reads OUT/NAME/<scene>.ev and .log (env OUT, default build/audiocheck/mix). Times count from the moment the line could begin: for the queue of the customers its turn, else the wish.
A line the game itself takes back (PG_EV_STOP, a newer line of the announcer) is neither dropped nor cut. Cuts below 0.1 s are left out."""
import sys, os, re, glob, collections
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); OUT = os.environ.get("OUT", ROOT + "/build/audiocheck/mix")
KINDS = ["horn", "close pass", "street", "announcer", "customers", "driver"]; LATE = .1
def kind(i): return "driver" if i >> 24 == 2 else {0x101: "announcer", 0x103: "street", 0x102: "horn" if i > 0x1020004 else "close pass"}.get(i >> 16, "customers")
def who(k): return {"driver": 1, "customers": 2, "announcer": 4, "street": 8}.get(k, 16)
def scene(f):
    ev = []
    for l in open(f, encoding="utf8", errors="replace"):
        m = re.match(r"([\d.]+) (.+)", l)
        if m: ev.append([float(m[1]), m[2]])
        elif l.startswith(" cut ") and ev: ev[-1][1] += l.rstrip()         # the line before, broken in two
    R = {k: collections.Counter() for k in KINDS}; L = {k: [] for k in KINDS}; wait = []; D = [0, 0.]; loads = collections.Counter(); why = collections.Counter(); end = ev[-1][0]
    ready = {}; busyrd = []
    stops = collections.defaultdict(int)
    for t, w in ev:
        if w.startswith("STOP "): stops[round(t, 3)] |= int(w[5:])
    for n, (t, w) in enumerate(ev):
        a = w.split()
        for x in [x for x in wait if x[1] in ('street', 'noise') and t - x[3] > 1.6]: wait.remove(x); R[kind(x[0])]['dropped'] += 1
        if a[0] == "ASK":
            i = int(a[2], 16); k = kind(i); R[k]["asked"] += 1
            if a[1] == "info":
                for x in [x for x in wait if x[1] == "info"]: wait.remove(x); R[kind(x[0])]["back"] += 1
            wait.append([i, a[1], t if a[1] != "queue" else None, t])
        elif a[0] == "STOP":
            for x in [x for x in wait if who(kind(x[0])) & int(a[1]) or (x[1] == "queue" and int(a[1]) & 3)]: wait.remove(x); R[kind(x[0])]["back"] += 1
        elif a[0] == "LOAD":
            loads[a[2] + " " + a[3]] += 1
            if a[3] == "done" and (int(a[1], 16) not in ready or float(a[4]) > .001): ready[int(a[1], 16)] = t
            if a[2] == "disc": D[0] += 1; D[1] += float(a[4])
        elif a[-1] in ("ok", "REFUSED") and " vol " in w:
            m = re.match(r"\S+ ([0-9a-f]{7}) vol", w); i = m and int(m[1], 16)
            x = i and next((x for x in wait if x[0] == i), None)
            if x:
                if x[2] is None: x[2] = t
                if a[-1] == "ok": wait.remove(x); k = kind(i); R[k]["begun"] += 1; L[k].append(t - x[2]); turn = t - ready.get(i, t) > .07; R[k]["turn" if turn else "late"] += t - x[2] >= LATE
        elif " cut " in w and a[0] == "stop":
            m = re.search(r"([0-9a-f]{7}) after ([\d.]+) cut ([\d.]+)", w); i = int(m[1], 16)
            if i >> 24 not in (1, 2) or float(m[3]) < .1: continue
            k = kind(i); game = stops[round(t, 3)] & who(k) or (k == "announcer" and any(e[0] == t and e[1].startswith("announcer") and e[1].endswith("ok") for e in ev[n + 1:n + 4]))
            R[k]["cut by the game" if game else "cut"] += 1; R[k]["cut s"] += 0 if game else float(m[3])
    for x in wait:
        if x[3] < end - 3: R[kind(x[0])]["dropped"] += 1
    log = open(f[:-3] + ".log", encoding="utf8", errors="replace").read(); m = re.search(r"sum peak (\d+).*limited samples (\d+).*most channels (\d+).*between two pictures (\d+)", log); u = re.search(r"streams held (\d+)", log); bad = re.search(r"outside sound RAM (\d+), errors (\d+)", log)
    return R, L, D, loads, (int(m[1]), int(m[2]), int(m[3]), int(m[4]), int(u[1]), int(bad[1]) + int(bad[2]))
def show(t, R, L, D, loads, S, n):
    print(f"{t}: peak {S[0] / 32768:.2f} of full scale, samples over 16 bits {S[1]}, most channels {S[2]}, music held {S[4]}, errors {S[5]}; loads {dict(loads)}, disc {D[0]} lines, {D[1] / max(D[0], 1):.3f} s each")
    print("   %-11s %6s %6s %6s %7s %6s %8s %14s" % ("", "asked", "begun", "late", "dropped", "cut", "cut s", "wait med/max"))
    for k in KINDS:
        r = R[k]; l = sorted(L[k]) or [0]
        if r["asked"]: print("   %-11s %6d %6d %6d %7d %6d %8.1f %8.2f /%5.2f   taken back %d, cut by the game %d, waited for the voice before %d" % (k, r["asked"], r["begun"], r["late"], r["dropped"], r["cut"], r["cut s"], l[len(l) // 2], l[-1], r["back"], r["cut by the game"], r["turn"]))
if __name__ == "__main__":
    A = [a for a in sys.argv[1:] if a[0] != "-"]
    for name in A:
        T = None
        for f in sorted(glob.glob(f"{OUT}/{name}/*.ev")):
            r = scene(f)
            if "--each" in sys.argv: show(f"{name}/{os.path.basename(f)[:-3]}", *r, 1)
            if T is None: T = r; continue
            for k in KINDS: T[0][k].update(r[0][k]); T[1][k].extend(r[1][k])
            T[2][0] += r[2][0]; T[2][1] += r[2][1]; T[3].update(r[3]); T = T[:4] + (tuple(max(a, b) if n in (0, 2, 3) else a + b for n, (a, b) in enumerate(zip(T[4], r[4]))),)
        if T: show(f"{name}, all scenes", *T, 1)
