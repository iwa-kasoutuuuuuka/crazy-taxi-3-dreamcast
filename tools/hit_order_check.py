"""hitFrame before and after the sort by type: same random crowds, every byte of the result must match.
usage: hit_order_check.py OLD.dll NEW.dll [scenes=3000]   (gcc -std=c99 -O1 -shared -o X.dll X.c -lm)"""
import ctypes as C, random, sys
class V3(C.Structure): _fields_ = [(n, C.c_float) for n in "xyz"]
class Orient(C.Structure): _fields_ = [("fwd", V3), ("up", V3), ("angVel", V3), ("near50", C.c_int32), ("closing", C.c_float), ("lateral", C.c_float)]
class Obj(C.Structure): _fields_ = [("pos", V3), ("disp", V3), ("dist", C.c_float), ("push", C.c_float), ("hit", C.c_uint32), ("near", C.c_uint32), ("group", C.c_uint32), ("o", C.POINTER(Orient)), ("type", C.c_int32)]
D = [C.CDLL(x) for x in sys.argv[1:3]]; N = int(sys.argv[3]) if len(sys.argv) > 3 else 3000
for d in D: d.hitInit(8)
R = random.Random(5); bad = hits = objs = 0
import math
for s in range(N):
    n = R.randint(2, 180); size = R.choice((60, 200, 800)); spec = []
    for i in range(n):
        a = R.uniform(0, 6.2832); t = 0 if i == 0 else R.choice((R.randint(1, 23), R.randint(24, 29), R.randint(24, 28)))
        spec.append((t, [R.uniform(-size, size), R.uniform(-5, 5), R.uniform(-size, size)], [R.uniform(-8, 8) for _ in range(3)], a, R.choice((0, 0, 1, 2, 4))))
    R.shuffle(spec); out = []
    for d in D:
        O = (Orient * n)(); H = (Obj * n)(); P = (C.POINTER(Obj) * n)()
        for i, (t, p, v, a, g) in enumerate(spec):
            O[i].fwd = V3(math.sin(a), 0, math.cos(a)); O[i].up = V3(0, 1, 0); H[i].pos = V3(*p); H[i].disp = V3(*v); H[i].group = g; H[i].type = t; H[i].o = C.pointer(O[i]); P[i] = C.pointer(H[i])
        d.hitFrame(None, P, n)
        out.append(b"".join(bytes(H[i])[:44] + bytes(O[i]) for i in range(n)))
    hits += sum(1 for i in range(n) if H[i].hit); objs += n; bad += out[0] != out[1]
print("%d scenes, %d objects, %d hit something, %d scenes differ" % (N, objs, hits, bad)); sys.exit(bad != 0)
