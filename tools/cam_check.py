"""src/reference/camera_ref.c を元コード(phys_emu.py)の追従カメラと比較する。
準備: gcc -std=c99 -O1 -shared -o build/ref/cam.dll src/reference/camera_ref.c -lm
usage: cam_check.py DLL [FRAMES=240]
各場面で元コードの順番(0x16330 → 0x23850 → 0x4E4E0)を回し、2通りで比べる。
  同期: 毎フレーム元コードの状態を写してからC版を1回動かす      独立: 最初の初期化以後C版の状態だけで走らせる(車の状態だけ元コードから)
場面: replay = 実際のリプレイ入力 / script = リプレイの開始状態から人工の操作(後退・ドリフト・ホップ・ダッシュ・その場旋回)
"""
import ctypes as C, sys, multiprocessing as mp
V3 = lambda n, a: [(n + "xyz"[i], "f", a + 4*i) for i in range(3)]
CAM = [("mode","i",0x21a118)] + V3("eye",0x21a0dc) + V3("eyeVel",0x21a0f4) + V3("eyeGoal",0x21a100) + V3("target",0x21a124) + V3("targetVel",0x21a0a0) + V3("targetGoal",0x21a0d0) + \
    [("roll","a",0x21a14c),("rollVel","i",0x21a0f0),("rollGoal","a",0x21a140),("eyeGain","f",0x21a0c0),("eyeKeep","f",0x21a0b4),("targetGain","f",0x21a10c),("targetKeep","f",0x21a0bc),
     ("rollGain","f",0x21a134),("rollKeep","f",0x21a114),("fov","f",0x21a0b8),("aspect","f",0x21a110),("near","f",0x21a11c),("far","f",0x21a120)] + [(f"view{i}","f",0x21a160+4*i) for i in range(16)]
CHASE = [("pitch","a",0x2b9960),("yaw","a",0x2b9964),("dir","a",0x2b9924),("rate","f",0x2b9938),("rev","i",0x2b9884),("back","i",0x2b9888),("dist","f",0x2b98a8),("distV","f",0x2b9988),("initF","i",0x2b9898)]
def scripts(f):     # (steer, accel, brake, bits)
    return {"reverse": (128, 255, 0, 2) if f < 100 else (200, 255, 0, 2) if f < 160 else (128, 255, 0, 1),
            "drift": (128, 255, 0, 1) if f < 90 else (235, 0, 0, 2) if f % 60 < 4 else (235, 255, 0, 1) if f % 60 < 45 else (30, 255, 0, 1),
            "hop": (128, 255, 0, 1 | (4 if f % 50 < 13 else 0)), "brakeTurn": (128, 255, 0, 1) if f < 60 else (255, 0, 255, 1)}
def job(a):
    dllp, kind, name, k, N = a
    import emu_ext, phys_emu as E, phys_check as P, struct, math
    dll = C.CDLL(dllp); mem = E.mem
    car, f0, inp, _ = E.clip(name, k); w = P.world(); wp = C.byref(w)
    E.hooks[0xa7430] = lambda q: 16; E.hooks[0xa7500] = lambda q: 4
    E.call(0x150a0, 0x3f0000); E.call(0x4f9f0)
    grab = lambda L: bytearray(b"".join(bytes(mem[x:x+4]) for _, _, x in L))
    stat = {}; cov = {}
    def cmp(tag, b, L, f):
        for i, (n, t, x) in enumerate(L):
            u = struct.unpack_from("<f" if t == "f" else "<i", b, 4*i)[0]; v = struct.unpack("<f" if t == "f" else "<i", mem[x:x+4])[0]
            d = abs(u - v) if t != "a" else abs(E.sx((u - v) & 0xffff, 16)); d = 1e30 if d != d else d
            s = stat.setdefault((tag, n), [0.0, 0, 0, 0]); 
            if d > s[0]: s[0:3] = [d, u, v]; s[3] = f
    B = P.buf
    def chase(k1, k2, ini): c, t = P.car(), P.tune(); dll.camChase(B(k1), B(k2), B(c), B(t), wp, ini)
    m1, m2 = grab(CAM), grab(CHASE); chase(m1, m2, 1); E.st.clear(); E.call(0x4e4e0, 1); cmp("独立", m1, CAM, -1); cmp("独立", m2, CHASE, -1)
    for f in range(N):
        s1, s2 = grab(CAM), grab(CHASE)
        dll.camApply(B(m1)); dll.camApply(B(s1)); E.st.clear(); E.call(0x16330)
        E.pad(*(inp(f0 + f) if kind == "replay" else scripts(f)[kind])); E.step()
        cmp("同期", s1, CAM, f); s1 = grab(CAM); chase(m1, m2, 0); chase(s1, s2, 0)
        E.st.clear(); E.call(0x4e4e0, 0)
        cmp("独立", m1, CAM, f); cmp("独立", m2, CHASE, f); cmp("同期", s1, CAM, f); cmp("同期", s2, CHASE, f)
        d = [E.LF(0x21a100 + 4*i) - E.LF(0x21a0d0 + 4*i) for i in range(3)]; free = 60 + E.LF(0x2b98a8) + 17
        for n, v in (("drift", E.LF(0x2b9938) > 0), ("dash", E.ci(0x3d4) == 2), ("back", E.L4(0x2b9888)), ("air", E.ci(0x3e8) == 0), ("fall", E.cf(0x124) < -1), ("wall", math.hypot(d[0], d[2]) < free - 3), ("driftBack", E.LF(0x2b9938) > 0 and E.cf(0x180) < 0)): cov[n] = cov.get(n, 0) + bool(v)
    return a[1:4], stat, cov
def main():
    dllp = __import__("os").path.abspath(sys.argv[1]); N = int(sys.argv[2]) if len(sys.argv) > 2 else 240
    jobs = [(dllp, "replay", f"END_{c}_{i}", k, N) for c in ("AC", "LV", "SA") for i in range(4) for k in (0, 3)] + [(dllp, s, f"END_{c}_1", 1, N) for s in scripts(0) for c in ("AC", "LV")]
    tot, cov, fr = {}, {}, 0
    with mp.Pool(8) as p:
        for a, st, cv in p.imap_unordered(job, jobs):
            fr += N; worst = max((v[0], k) for k, v in st.items() if k[1][:3] in ("eye", "tar") and "Vel" not in k[1])
            print(f"{a[0]:9s} {a[1]} #{a[2]}  位置の最大差 {worst[0]:.4g} {worst[1]}  {cv}", flush=True)
            for k, v in st.items():
                if k not in tot or v[0] > tot[k][0]: tot[k] = v + [a]
            for k, v in cv.items(): cov[k] = cov.get(k, 0) + v
    print(f"\n{len(jobs)}場面 {fr}フレーム  含まれる状態のフレーム数 {cov}")
    for tag in ("同期", "独立"):
        print(tag, " ".join(f"{k[1]}={v[0]:.3g}" for k, v in tot.items() if k[0] == tag))
        for k, v in tot.items():
            if k[0] == tag and v[0] > (2 if k[1] in ("pitch", "yaw", "dir", "roll", "rollGoal", "rollVel") else .01): print("   外れ", k[1], v)
if __name__ == "__main__": main()
