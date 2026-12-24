"""src/reference/sea_ref.h(水中の魚 0x361E0、時計台の針 0x30F80、首長竜 0x34100)を元コードと比べる。
準備: sea_check.py shim > d.c ; gcc -O2 -shared -Isrc/reference -o sea.dll d.c
usage: sea_check.py DLL FRAMES      (6000 で約5分)"""
import sys, os, math, ctypes as C
SHIM = r"""#include "sea_ref.h"
Sea S; static int g(void *u, const float *p, float *y) { (void)u; *y = -1200 + 0.01f*p[0]; return 14; }
void sreset(unsigned s) { seaReset(&S); S.seed = s; } unsigned sseed(void) { return S.seed; } void sstep(float *e, float *f, float *r, float w, int k) { seaStep(&S, e, f, r, 60, w, k, g, 0); }
int sfish(int i, float *m) { memcpy(m, S.f[i].m, 48); return S.f[i].state == 2 ? S.f[i].model : -1; } void shand(int h, unsigned t, float *m) { seaHand(h, t, (void *)m); }
Ness Ns; static int g2(void *u, const float *p, float *y) { (void)u; (void)p; *y = -212; return 14; }
void ninit(unsigned s) { memset(&Ns, 0, sizeof Ns); Ns.seed = s; } int nstep(float *e) { return nessStep(&Ns, e, g2, 0); } int nstate(void) { return Ns.state; } float ntime(void) { return Ns.time; } unsigned sseed2(void) { return Ns.seed; }
void nat(float *q) { memcpy(q, Ns.at, 12); } void nclock(void) { nessClock(&Ns); } void nbones(float *ch, float *o) { nessBones(Ns.root, ch, (void *)o); }
"""
if sys.argv[1:] == ["shim"]: print(SHIM); sys.exit()
import emu_ext
from emu_ext import *
L = C.CDLL(os.path.abspath(sys.argv[1])); N = int(sys.argv[2]); seed = [1]; seen = []; M = C.c_float*12; V = C.c_float*3; cam = [[0.]*3 for _ in range(4)]
def rand(a): seed[0] = (seed[0]*0x41c64e6d + 0x3039) & 0xffffffff; r[0] = seed[0] >> 16 & 0x7fff
def draw(a): m = L4(0x2bb300); p = m + ((L4(m + 0x840) + 1) << 6); seen.append((a(1) & 0xffffff, [LF(p + 16*i + 4*j) for i in range(4) for j in range(3)])); return 8
def h_eye(a): q = a(1); [SF(q + 4*i, cam[3][i]) for i in range(3)]; r[0] = q
def h_cam(a): q = a(1); [SF(q + 16*i + 4*j, cam[i][j] if j < 3 else float(i == 3)) for i in range(4) for j in range(4)]; r[0] = q
def h_ground(a): q = a(1); x = LF(q); [SF(0x1020000 + 4*i, LF(q + 4*i)) for i in range(3)]; SF(0x1020004, -1200 + .01*x); S4(0x102001c, 14); r[0] = 0x1020000; return 0
def h_mul(a): x, y = ([LF(a(k) + 4*i) for i in range(16)] for k in (2, 3)); [SF(a(1) + 16*i + 4*j, sum(x[4*i + k]*y[4*k + j] for k in range(4))) for i in range(4) for j in range(4)]; return 12       # D3DXMatrixMultiply
def acos(a): emu_ext.st.append(math.acos(max(-1., min(1., emu_ext.st.pop())))); return 0
hooks.update({0xe4bb9: h_mul, 0xe5bb4: acos, 0xe581f: rand, 0xa5640: draw, 0xa75e0: lambda a: 4, 0x156f0: h_eye, 0x156d0: h_cam, 0x2a2d0: h_ground})
S4(0x2bb300, 0x1000000); S4(0x1000840, 0); S4(0x2bb290, 0x1010000); SF(0x21a0b8, 60.)
for k in range(4): SF(0x20cad0 + 20*k, 1.0)
cam[3][:] = [-1300., 20., -50.]; w = 0.
for t in range(0, 2600000, 51234):
    seen.clear(); st.clear(); S4(0x2bb2fc, t); call(0x30f80, ecx=0); assert [s[0] for s in seen] == [5, 9]
    for h, s in zip((1, 0), seen): m = M(); L.shand(h, t, m); w = max([w] + [abs(a - b) for a, b in zip(s[1], m)])
print("clock hands, max difference", round(w, 5))
for kind in (2, 3):
    seed[0] = 5 + kind; L.sreset(seed[0]); S4(0x2234e0, 4); S4(0x223564, kind); S4(0x2234ec, kind); SF(0x223574, -1160.); n = bad = 0; w = 0.
    for f in range(N):
        a = math.sin(f*.004)*3; s, c = math.sin(a), math.cos(a); cam[:] = [[c, 0., -s], [0., 1., 0.], [s, 0., c], [200 + f*.3, -1185., 90 - f*.2]]
        was = [L.sfish(i, M()) for i in range(24)]; seen.clear(); st.clear(); S4(0x22358c, 4 if f else 0); call(0x361e0, ecx=0); m = [M() for _ in range(24)]
        L.sstep(V(*cam[3]), V(-s, 0., -c), V(c, 0., -s), C.c_float(-1160.), kind); mine = [(L.sfish(i, m[i]), m[i], was[i]) for i in range(24)]; k = [q for q in mine if q[2] >= 0 and q[0] >= 0]; n += len(seen)
        L.sseed.restype = C.c_uint; ok = L.sseed() == seed[0]; bad += not ok
        if len(k) == len(seen):
            bad += [s[0] for s in seen] != [q[0] for q in k]; w = max([w] + [abs(a - b) for s, q in zip(seen, k) for a, b in zip(s[1], q[1])])
        if not ok: print("frame", f, "random numbers differ"); break
    print("fish, kind", kind, "frames", f + 1, "drawn", n, "frames with other models or random numbers", bad, "max difference", round(w, 4))
S4(0x2bb300, 0x1000000); S4(0x1000840, 0)
def L_at(): q = V(); L.nat(q); return list(q)
# 首長竜 0x34100: 位置、向き、18 本の骨(0x2D21C0)。モーションは元の計算 0x922C0 をそのまま動かし、こちらへは fcv.py の値を渡す
import fcv
R = fcv.load("fcvdata.bin"); raw = open(os.path.join(fcv.MEDIA, "fcvdata.bin"), "rb").read(); BASE = 0x1100000; emu_ext.mem[BASE:BASE + len(raw)] = raw; S4(0x2d3740, BASE); S4(0x2234c8, 0x181bd8)
def bones_ground(a): q = a(1); [SF(0x1020000 + 4*i, LF(q + 4*i)) for i in range(3)]; SF(0x1020004, -212.); S4(0x102001c, 14); r[0] = 0x1020000; return 0
def fmod(a): y = emu_ext.st.pop(); x = emu_ext.st.pop(); emu_ext.st.append(math.fmod(x, y)); return 0
hooks.update({0xe60f6: fmod, 0x2a2d0: bones_ground, 0xa76b0: lambda a: 8, 0xa5640: lambda a: 8}); cam[3][:] = [-15000., -40., -9000.]; seed[0] = 11; S4(0x224fe0, 0)
L.ninit(11); w = [0.]*3; bad = late = 0; seen_state = set(); d = 0
for f in range(N*4):
    st.clear(); call(0x34100, ecx=0); on = L.nstep(V(*cam[3])); o = 0x224fe0
    if not f: continue
    ch = (C.c_float*75)(); t = L.ntime; t.restype = C.c_float; i = L.nstate(); seen_state.add(i); ch[:] = R[(0x242DA4, 0x243764, 0x2443CC, 0x244F30)[i]].eval(min(t(), 119.)); out = (M*18)(); L.nbones(ch, out); L.sseed2.restype = C.c_uint
    if seed[0] != L.sseed2(): late += 1; bad += 1                                  # a point of the path is passed a frame earlier or later: the original searches the place on the curve in steps
    else: late = 0
    if L4(o + 0xd4) != i or late > 3: print("frame", f, "state", L4(o + 0xd4), i, "timers", L4(o + 4), L4(o + 8)); break
    pos = [LF(o + 0x30 + 4*k) for k in range(3)]; w[0] = max(w[0], math.dist(pos, out[0][9:12]) if 0 else math.dist(pos, L_at()))
    e = max(math.dist([LF(0x2d21c0 + 64*b + 48 + 4*k) - pos[k] for k in range(3)], [out[b][9 + k] - L_at()[k] for k in range(3)]) for b in range(18)); w[1] = max(w[1], e)
    w[2] = max([w[2]] + [abs(LF(0x2d21c0 + 64*b + 16*j + 4*k) - out[b][3*j + k]) for b in range(18) for j in range(3) for k in range(3)]); L.nclock()
print("sea serpent: frames", f, "states seen", sorted(seen_state), "frames with other random numbers", bad, "| max difference: position", round(w[0], 3), " bones from the body", round(w[1], 3), " directions", round(w[2], 4))
