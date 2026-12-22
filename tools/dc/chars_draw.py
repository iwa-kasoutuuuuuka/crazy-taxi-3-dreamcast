"""Draws posed people from the converted data only: chars.c (pose, part matrices) + the .pak files.  Back faces are culled as on the PVR2.
usage: chars_draw.py sheets                         -> analysis/preview/chars_{drivers,car,passengers,peds,motions}.png
       chars_draw.py one FIGURE SET MOTION(hex) T,T.. OUT.png [yaw]"""
import os, sys, math
import numpy as np
from chars_test import Lib, ROOT, build
from verify_city import texture
import ctypes, struct
PRE = os.path.join(ROOT, "analysis", "preview")
class Pak:
    def __init__(s, raw):
        s.d = d = raw; u = lambda o, n=1: struct.unpack_from("<%dI" % n, d, o); s.nc, s.co, s.nt, s.to, s.td = u(16, 5); s.tex = {}; s.ch = []
        for i in range(s.nc):
            o = s.co + 64 * i; f = struct.unpack_from("<8f", d, o); off, sz, oid = u(o + 32, 3); nm = struct.unpack_from("<H", d, off + 4)[0]; vo, io = u(off + 12, 2); L = []
            for j in range(nm):
                m = off + 32 + 48 * j; us, vs, fv, fi = struct.unpack_from("<2f2I", d, m + 8); nv, ni, tx = struct.unpack_from("<3H", d, m + 24); lst, sb, db, env, uvm, zb = struct.unpack_from("<6B", d, m + 30); fl = u(m + 40)[0]
                ix = np.frombuffer(d, "<u2", ni, off + io + 2 * fi); v = np.frombuffer(d, "<i2", nv * 8, off + vo + 16 * fv).reshape(-1, 8); T = []; st = []
                for q in ix:
                    st.append(int(q & 0x7FFF))
                    if len(st) > 2: k = len(st); T.append(st[-3:] if k % 2 else [st[-2], st[-3], st[-1]])
                    if q >> 15: st = []
                c = v[:, 3].astype("u2"); rgb = np.c_[(c >> 11) / 31., (c >> 5 & 63) / 63., (c & 31) / 31., (v[:, 6].astype("u2") & 255) / 255.]
                L.append((np.array(T).reshape(-1), np.c_[v[:, :3].astype(float), v[:, 4] * us, v[:, 5] * vs, rgb], tx, lst, env, uvm, fl & 1))
            s.ch.append((oid, np.array(f[:3]), f[3], L))
    def texture(s, i):
        o = s.to + 32 * i; off, sz, tcw = struct.unpack_from("<3I", s.d, o); w, h = struct.unpack_from("<2H", s.d, o + 16); t = texture(s.d[s.td + off:s.td + off + sz], tcw, w, h); return t[0] if isinstance(t, (list, tuple)) else t
VS = "#version 330\nuniform mat4 M;in vec3 p;in vec2 t;in vec4 c;out vec2 T;out vec4 C;void main(){gl_Position=M*vec4(p,1);T=t;C=c;}"
FS = "#version 330\nuniform sampler2D S;uniform int tx,env,l;in vec2 T;in vec4 C;out vec4 o;void main(){vec4 t=tx==1?texture(S,T):vec4(1);vec4 r;if(tx==0)r=C;else if(env==0)r=t;else if(env==1)r=vec4(C.rgb*t.rgb,t.a);else if(env==2)r=vec4(mix(C.rgb,t.rgb,t.a),C.a);else r=C*t;if(l==1&&r.a<.5)discard;if(l<2)r.a=1.;o=r;}"
class Draw:
    def __init__(s, W=300, H=420):
        import moderngl as g; s.g = g; s.W, s.H = W, H; s.c = g.create_standalone_context(); s.p = s.c.program(VS, FS); s.fb = s.c.framebuffer([s.c.texture((W, H), 4)], s.c.depth_renderbuffer((W, H))); s.T = {}
    def cell(s, items, yaw, pitch=8, box=None):
        """items = [(Pak, chunk number, 4x3 matrix for stored positions)]"""
        B = []
        for pk, k, m in items:
            for T, v, tx, l, env, uvm, two in pk.ch[k][3]:
                if len(T): q = v[T]; B.append((l, pk, tx, env, uvm, two, np.c_[q[:, :3] @ m[:3] + m[3], q[:, 3:]].astype("f4")))
        pts = np.concatenate([b[6][:, :3] for b in B]) if box is None else np.array(box, float); lo, hi = pts.min(0), pts.max(0); cen = (lo + hi) / 2; r = np.linalg.norm(hi - lo) / 2 * 1.02
        a, b = math.radians(yaw), math.radians(pitch); f = -np.array([math.sin(a) * math.cos(b), math.sin(b), math.cos(a) * math.cos(b)]); x = np.cross(f, [0, 1, 0]); x /= np.linalg.norm(x); V = np.eye(4); V[0, :3], V[1, :3], V[2, :3] = x, np.cross(x, f), f; V[:3, 3] = -V[:3, :3] @ cen
        asp = s.W / s.H; sx, sy = (1 / (r * asp), 1 / r) if asp > 1 else (1 / r / 1., asp / r)
        if asp < 1: sx, sy = 1 / (r * asp), 1 / r
        s.fb.use(); s.fb.clear(.45, .6, .8, 1); c = s.c; g = s.g; c.enable(g.DEPTH_TEST); c.front_face = "ccw"; s.p["M"].write((np.diag([sx, sy, 1 / (r * 4), 1]) @ V).T.astype("f4").tobytes())
        for l, pk, tx, env, uvm, two, A in sorted(B, key=lambda q: q[0]):
            (c.disable if two else c.enable)(g.CULL_FACE); (c.enable if l == 2 else c.disable)(g.BLEND)
            if tx != 0xFFFF:
                k = (pk, tx, uvm)
                if k not in s.T:
                    im = np.ascontiguousarray(np.asarray(pk.texture(tx))); im = im if im.dtype == np.uint8 else np.clip(im * (255 if im.max() <= 1.01 else 1), 0, 255).astype("u1"); im = np.ascontiguousarray(im)
                    if uvm & 4: im = np.r_[im, im[::-1]]
                    if uvm & 8: im = np.concatenate([im, im[:, ::-1]], 1)
                    t = c.texture((im.shape[1], im.shape[0]), 4, im.tobytes()); t.build_mipmaps(); t.repeat_x, t.repeat_y = not uvm & 2, not uvm & 1; s.T[k] = t
                s.T[k].use(); A = A.copy(); A[:, 3] /= 2 if uvm & 8 else 1; A[:, 4] /= 2 if uvm & 4 else 1
            s.p["tx"], s.p["env"], s.p["l"] = int(tx != 0xFFFF), env, l; vb = c.buffer(A.tobytes()); c.vertex_array(s.p, [(vb, "3f 2f 4f", "p", "t", "c")]).render(); vb.release()
        from PIL import Image; return Image.frombytes("RGB", (s.W, s.H), s.fb.read(components=3)).transpose(Image.FLIP_TOP_BOTTOM)
def sheet(cells, cols, out):
    from PIL import Image, ImageDraw; W, H = cells[0][0].size; im = Image.new("RGB", (W * cols, H * -(-len(cells) // cols)))
    for i, (c, t) in enumerate(cells): im.paste(c, (i % cols * W, i // cols * H)); ImageDraw.Draw(im).text((i % cols * W + 5, i // cols * H + 4), t, fill=(0, 0, 0))
    im.save(os.path.join(PRE, out)); print(out, im.size)
class Fig:
    def __init__(s, L, name): s.L = L; s.c = L.figure(name); s.pk = Pak(ctypes.string_at(s.c.keep.p, s.c.keep.n)); s.name = name
    def items(s, v, root=None): return [(s.pk, k, m) for k, _, m in s.L.parts(s.c, s.L.pose(v, s.c.rig, root), s.L.hands(v))]
def sheets():
    build(); L = Lib(); D = Draw(); com = L.motions("all_com"); ev = lambda i, t: L.eval(com, i, t)[0]
    figs = [Fig(L, "d%02d" % i) for i in range(12)]; sheet([(D.cell(f.items(ev(0x4BA50, 0)), y), f.name) for y in (200, 20) for f in figs], 6, "chars_drivers.png")
    import convert_chars as C
    names = [f[0] for f in C.figures() if f[0][0] == "c" and f[1] < 107]; D2 = Draw(180, 260); sheet([(D2.cell(Fig(L, n).items(ev(0x4BA50, 0)), 200), n) for n in names], 12, "chars_passengers.png")
    sheet([(D2.cell(Fig(L, "p%d" % t).items(ev(0x1AA90, 0)), 200), "p%d" % t) for t in range(25, 44)] + [(D2.cell(Fig(L, "w44").items(ev(0x1AA90, 0)), 200), "w44")] + [(D2.cell(Fig(L, "p25").items(ev(i, 8)), 200), "%X" % i) for i in C.PEDS], 10, "chars_peds.png")
    car = Pak(open(os.path.join(ROOT, "build/data/car.pak"), "rb").read()); k = [c[0] for c in car.ch].index(0x7001); body = lambda: [(car, k, np.r_[np.eye(3) * car.ch[k][2], [car.ch[k][1]]])]
    D3 = Draw(560, 400); cells = []; seat = L.seat("driver", 0, 0); f = figs[0]; steer = lambda s: ev(0, L.L.ct_steer_time(s, 0))
    pas = [(Fig(L, "c%d" % t), st) for t, st in ((45, 1), (46, 2), (50, 0))]; sit = lambda s: ev([0x8D1C, 0xBD094, 0xBD704][s % 3], 0); P = [i for g, st in pas for i in g.items(sit(st), L.seat("passenger", 0, st))]
    for y, p, t in ((150, 25, "front right"), (215, 25, "front left"), (90, 10, "side"), (270, 10, "other side"), (0, 40, "rear"), (180, 89, "top")): cells.append((D3.cell(body() + f.items(steer(0), seat) + P, y, p), "car 0, driver 0, rear seats 0-2, " + t))
    b = [(-9, -1, -14), (9, 13, 6)]
    for s in (-4352, 0, 4352): cells.append((D3.cell(body() + f.items(steer(s), seat), 160, 35, b), "steer %d, t=%.1f" % (s, L.L.ct_steer_time(s, 0))))
    for t in (.1, 30, 58.9): cells.append((D3.cell(body() + f.items(ev(0x74C, t), seat), 160, 35, b), "reverse t=%.1f" % t))
    sheet(cells, 3, "chars_car.png")
    G = [("d00", i, n) for i, n in ((0x27048, "idle_wave"), (0x38E20, "bump"), (0x39878, "timeup"), (0x37E70, "board_turn"))] + [("c45", i, n) for i, n in ((0x55E44, "wave"), (0x58094, "evade"), (0x47434, "run"), (0xC3BA0, "point"), (0xE73C8, "timeup"), (0x66708, "timeup"), (0x7B45C, "leave"), (0x9C04, "scared"))]
    cells = []; F = {n: Fig(L, n) for n in ("d00", "c45")}
    for n, i, t in G: fr = C.rec("com")[i].frames; cells += [(D2.cell(F[n].items(ev(i, fr * q / 5)), 215), "%X %s %d/%d" % (i, t, fr * q // 5, fr)) for q in range(5)]
    sheet(cells, 10, "chars_motions.png")
if __name__ == "__main__":
    a = sys.argv[1:] or ["sheets"]
    if a[0] == "sheets": sheets()
    else: build(); L = Lib(); f = Fig(L, a[1]); ms = L.motions(a[2]); D = Draw(); sheet([(D.cell(f.items(L.eval(ms, int(a[3], 16), float(t))[0]), float(a[6]) if len(a) > 6 else 200), "%s %s t=%s" % (a[1], a[3], t)) for t in a[4].split(",")], len(a[4].split(",")), os.path.basename(a[5]))
