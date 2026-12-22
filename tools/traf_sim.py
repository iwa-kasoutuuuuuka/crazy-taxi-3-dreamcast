"""traffic_ref.c だけを60秒走らせて調べる。usage: traf_sim.py DLL [SECONDS] [SPEED]
自車は線の上を走る点で、前方の車には反応しない(near ビット0を、車の前 60×18 の範囲に入った時だけ自分で立てる)。地面は線の高さ。"""
import sys, os, time, traf_check as K
from traf_check import *
def corners(c, m):
    d = {2:(8.5,23,-24),3:(9.5,26,-26),4:(8.5,23,-24),5:(8.5,21.5,-24),6:(9.5,23,-25),1:(7.5,20,-19.5),7:(10,20,-28),8:(11,27,-30),9:(12,34.5,-40),10:(9.5,41,-41),11:(15,43.5,-45),12:(16,111,-24),13:(17,111,-24),14:(14.5,55,-71),15:(14.7,71,-68),16:(15,40,-55)}[c.hit.type]
    fx, fz = c.o.fwd.x, c.o.fwd.z; w = d[0] - m; a, b = d[1] - m, d[2] + m; return [(c.pos.x + fz*x + fx*z, c.pos.z - fx*x + fz*z) for x, z in ((w, a), (-w, a), (-w, b), (w, b))]
def sat(A, B):
    for P in (A, B):
        for i in range(2):
            nx, nz = P[i+1][1] - P[i][1], P[i][0] - P[i+1][0]; a = [x*nx + z*nz for x, z in A]; b = [x*nx + z*nz for x, z in B]
            if max(a) <= min(b) or max(b) <= min(a): return False
    return True
def run(dll, city, sec, speed, line=5, seed=1):
    lib, t = load(dll, city, seed); g = path(lib, t, line, speed); N = sec*60; cf = nan = ov = pairs = most = born = 0; far = []; seen = {}; sp = 0.0; step = 0.0; R = {}; gc = 0; hist = []; v = V(); worst = 0; ev = set(); live = set()
    for f in range(N):
        p, yaw = next(g); vx, vz = math.sin(yaw*math.pi/32768), math.cos(yaw*math.pi/32768)
        for k in range(t.count):
            c = t.car[t.order[k]]; dx, dz = p[0] - c.pos.x, p[2] - c.pos.z; a = dx*c.o.fwd.x + dz*c.o.fwd.z; b = dx*c.o.fwd.z - dz*c.o.fwd.x; c.hit.near = int(-20 < a < 80 and abs(b) < 18)
        t.groundCalls = 0; q = time.perf_counter(); lib.tfStep(C.byref(t), F3(*p), F3(vx*speed, 0, vz*speed), yaw); q = time.perf_counter() - q; step += q; worst = max(worst, q); gc = max(gc, t.groundCalls)
        L = [t.car[t.order[k]] for k in range(t.count)]; most = max(most, len(L)); cf += len(L); hist.append(len(L)); box = []
        for c in L:
            if not all(math.isfinite(x) for w in (c.pos, c.vel, c.o.fwd, c.o.up) for x in (w.x, w.y, w.z)): nan += 1; continue
            if abs(c.o.fwd.x**2 + c.o.fwd.y**2 + c.o.fwd.z**2 - 1) > .01: nan += 1
            live.add(c.serial); sp += abs(c.speed); R[c.reason] = R.get(c.reason, 0) + 1; box.append(corners(c, 1.5))
            if not c.flags & 0x3010 and c.owner < 0 and c.contacts:
                lib.tfPoint(C.byref(t), c.line, c.idx, C.byref(v)); a = (v.x, v.z); d = 1e9
                Z = N_PTS[city][c.line]; W = [(c.line, c.idx + j) for j in (-1, 1) if 0 <= c.idx + j < Z]
                if c.idx > Z - 2: W += [(l, 0) for l in LINK[city][c.line][:2] if l]        # 線と線の間
                if c.idx < 1: W += [(l, N_PTS[city][l] - 1) for l, a in enumerate(LINK[city]) if l and (c.line in a[:2] or l == LINK[city][c.line][2])]
                for l, k in W:
                    if 1:
                        lib.tfPoint(C.byref(t), l, k, C.byref(v)); ex, ez = v.x - a[0], v.z - a[1]; w = ex*ex + ez*ez; s = max(0, min(1, ((c.pos.x - a[0])*ex + (c.pos.z - a[1])*ez)/w)) if w else 0; d = min(d, math.hypot(c.pos.x - a[0] - ex*s, c.pos.z - a[1] - ez*s))
                far.append((d, c.type, c.line, c.idx, f))
        for i in range(len(L)):
            for j in range(i):
                A, B = L[i], L[j]
                if A.owner >= 0 or B.owner >= 0 or abs(A.pos.x - B.pos.x) + abs(A.pos.z - B.pos.z) > 200 or abs(A.pos.y - B.pos.y) > 25: continue
                pairs += 1
                if sat(box[i], box[j]): ov += 1; ev.add((min(A.serial, B.serial), max(A.serial, B.serial)))
    far.sort(); q = lambda k: round(far[int((len(far) - 1)*k)][0], 1)
    print(f"{('ac','lv','sa')[city]} speed {speed} frames {N} cars total {len(live)} max {most} mean {cf/N:.1f}  NaN/broken {nan}  distance from line: 50% {q(.5)} 99% {q(.99)} max {q(1)} {far[-1][1:]}  overlap {ov} car-pair-frames ({100*ov/max(cf,1):.2f}% of car-frames), {len(ev)} pairs  mean speed {sp/cf*21.6:.0f} km/h  reasons {dict(sorted(R.items()))}  ground calls max {gc}  step PC mean {step/N*1e6:.1f}us max {worst*1e6:.0f}us")
N_PTS = []; LINK = []
for n in ("ac", "lv", "sa"):
    d = open(os.path.join(ROOT, "build", "data", n + ".trf"), "rb").read(); k, = struct.unpack_from("<i", d, 12); lo, = struct.unpack_from("<I", d, 20); N_PTS.append([struct.unpack_from("<H", d, lo + 40*i + 36)[0] for i in range(k)]); LINK.append([struct.unpack_from("<4H", d, lo + 40*i + 28) for i in range(k)])
if __name__ == "__main__":
    sec = int(sys.argv[2]) if len(sys.argv) > 2 else 60
    for c in range(3):
        for s in ([float(sys.argv[3])] if len(sys.argv) > 3 else [0.0, 8.0]): run(os.path.abspath(sys.argv[1]), c, sec, s)
