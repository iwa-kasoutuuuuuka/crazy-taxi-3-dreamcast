"""A drive of the port in the original code (emulator build/work_rules/cx3_full.py, not in git): orig.py step|free|own STAGE CAR_FILE [N]
STAGE = 0..24 of the original (column "元" in docs/CRAZYX2.md 11), CAR_FILE = written by search.sh with CS_PLAY=runs/xK.txt CS_CAR=file.
step: before every step the car of the port is put into the original, both do the step with the same input; how far are they apart?
free: the car of the port is put in once, at the start signal; then the whole drive in the original with the same input and no help, N times; after the first the stick is one unit off at one random step
own: like free, but nothing is put in: the original makes its countdown itself, so the start is compared too (the first step in state 3, 0x23035, as the main loop has it).  free and own say when the two cars are .001 .01 .1 1 10 apart (0 = never). Rounding alone: .1 after 15 to 40 steps
CARNO = the taxi, 8 is that of start.txt.  Customers are not in the emulator: a stage with customers never ends there."""
import collections, math, os, random, struct, sys, time
W = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "build", "work_rules"); W = os.environ.get("WORK_RULES", os.path.abspath(W))
mode, st, cf, N = sys.argv[1], int(sys.argv[2]), os.path.abspath(sys.argv[3]), int(sys.argv[4]) if len(sys.argv) > 4 else 1
sys.path[:0] = [W, os.path.join(W, "pylib")]; sys.dont_write_bytecode = True; sys.argv = sys.argv[:1]
from cx3_full import *
M.CID.update({5: 0x11, 8: 0x1F, 9: 0x22, 11: 0x1E, 13: 0x2D, 15: 0x15, 16: 0x18, 18: 0x1D, 19: 0x12, 20: 0x19, 21: 0x0E})          # collision numbers of the first 11 stages
d = open(cf, "rb").read(); Z = 28 + 0x450; n = len(d) // Z; rec = [struct.unpack_from("<6iI", d, i * Z) for i in range(n)]; cars = [d[i * Z + 28:i * Z + Z] for i in range(n)]; GO = 172
at = lambda b: struct.unpack_from("<3f", b, 0x84)
def alloc(q):                                                           # the cars that fall in 1-D have 0x170 bytes, cx2_emu.py gives every object 0x100
    p = next(o for o in range(M.POOL, M.POOL + 0x30000, 0x200) if o not in M.objs); E.mem[p:p + 0x200] = bytes(0x200); E.S4(p + 0x14, q(2)); M.objs.append(p); E.r[0] = p; return 8
M.alloc = alloc
a = Orig(st); k = bytearray(a.keep); struct.pack_into("<i", k, 0x2ba380, int(os.environ.get("CARNO", "8"))); a.keep = bytes(k)
def put(c, stuck):
    m = bytearray(c)
    for o in (0x2c, 0x30, 0x74, 0x78, 0x7c, 0x80): m[o:o + 4] = E.mem[CAR + o:CAR + o + 4]
    keep = [bytes(E.mem[0x21CA40 + 0x84 * i:0x21CA4C + 0x84 * i]) for i in range(4)]; fl = bytes(E.mem[0x21cc0c:0x21cc60])
    E.mem[CAR:CAR + 0x450] = bytes(m); E.mem[0x21cc0c:0x21cc60] = fl; E.S4(0x21c7c0, stuck - (stuck >> 31 << 32))
    for i in range(4): E.mem[0x21CA40 + 0x84 * i:0x21CA4C + 0x84 * i] = keep[i]
def end(f): return "step %d of %d state %d why %d time %d value %d left %d | port time %d state %d" % (f + 1, n, a.state, a.why, a.time, s32(0x2c2878), s32(0x2c287c), rec[-1][4], rec[-1][5])
if mode in ("free", "own"):
    for r in range(N):
        random.seed(r); q = random.randrange(GO, min(n, 500)) if r else -1; a.begin(); E.S4(0x21c878, 3 if mode == "own" else 0); L = [.001, .01, .1, 1, 10]; first = [0] * 5
        for f, p in enumerate(rec):
            if f == GO and mode == "free": put(cars[f - 1], rec[f - 1][6])
            a.step(min(255, p[0] + (f == q)), *p[1:4])
            if f >= GO and not first[4]: x = math.dist(at(bytes(E.mem[CAR:CAR + 0x450])), at(cars[f])); first = [k or (x > l) * (f + 1) for k, l in zip(first, L)]
            if a.state >= 2: break
        print("stage", st, "run", r, end(f), "apart at", first, flush=True)
else:
    h = collections.Counter(); far = []; a.begin()
    for f, p in enumerate(rec):
        if f >= GO: put(cars[f - 1], rec[f - 1][6])
        a.step(*p[:4])
        if f >= GO:
            u, v = at(bytes(E.mem[CAR:CAR + 0x450])), at(cars[f]); x = math.dist(u, v); h[0 if x < .01 else 1 if x < .1 else 2 if x < 1 else 3] += 1; far.append((round(x, 3), f + 1))
        if a.state >= 2: break
    print("stage", st, end(f)); print("  apart <.01 <.1 <1 more:", [h[i] for i in range(4)], "largest", sorted(far)[-3:][::-1])
