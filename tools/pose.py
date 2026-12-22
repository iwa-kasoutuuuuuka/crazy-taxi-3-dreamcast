"""Pose a character with FCV motion and render it (docs/MOTION.md).
usage: pose.py KIND INDEX FILE OFFSET FRAMES OUT.png [yaw,yaw..] [pitch]
  KIND skin   INDEX 0..11 driver, high-detail skinned model   (0x93520, banks 64/65/66; IK motion ik51/ik57)
       game   same driver from bank06 (in-game table 0x208110)
       rigid  INDEX 1..12 or 45..74 figure type, rigid parts    (0x939D0; IK motion)
       ped    INDEX 25..43 pedestrian type, rigid parts         (0x951C0; FK motion fk39)
  FILE fcv file name, OFFSET hex RAM offset as printed by "fcv.py list", FRAMES comma list
       pose.py bind INDEX OUT.png    skinned model in bind pose (reference)
       pose.py check                 numeric checks of the rig over every motion
Bank slot 6 (types 60..74) depends on the city; CITYBANK=50/51/52 overrides the built-in choice."""
import sys, os, struct, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import fcv, gxmd, gxtx
from xbe import XBE
X = XBE(os.path.join(fcv.ROOT, "extracted", "default.xbe"))
def u(va, n=1, t="I"): return struct.unpack_from("<%d%s" % (n, t), X.d, X.off(va))
NONE = 0xFF000000
HEAD = (4.4849, 0, 0)                                        # 0x9445C / 0x20B680
ARM = [(3.6611, .0560, -1.7876), (3.6611, .0560, 1.7876)]    # 0x94509 / 0x94714
LEG = [(1.1603, .1486, -1.1764), (1.1603, .1486, 1.1764)]    # 0x949AD / 0x94B7C
UPPER, FORE, THIGH, SHIN = 2.508, 2.5145, 4.0510, 4.2466     # 0x20B868 0x20B878 0x20B7E8 0x20B7F8

def bindinv(i):
    """16 inverse bind matrices of driver i. The very last one is filled at start-up by the initialiser 0xEF300."""
    m = np.array(u(0x208650 + i * 0x400, 256, "f"), "f8").reshape(16, 4, 4)
    if i == 11: m[15] = np.array(struct.unpack("<12f", struct.pack("<12I", 0, 0, 0x3F800000, 0xBF7F7CEE, 0xBD872B02, 0, 0x3D872B02, 0xBF7F7CEE, 0, 0x3F9FDF3B, 0x3DD4FDF4, 0xBF96872B))).reshape(4, 3) @ np.eye(3, 4) + np.eye(4)[3] * np.array([[0], [0], [0], [1]])
    return m

# row vectors, v' = v * M, like the game
def T(v): m = np.eye(4); m[3, :3] = v; return m
def Rz(a): m = np.eye(4); c, s = math.cos(a), math.sin(a); m[0, :2] = c, s; m[1, :2] = -s, c; return m
def R(deg):                                                  # 0xA9110: Rx * Ry * Rz
    x, y, z = [fcv.angle(d) * 2 * math.pi / 65536 for d in deg]
    cx, sx, cy, sy, cz, sz = math.cos(x), math.sin(x), math.cos(y), math.sin(y), math.cos(z), math.sin(z); m = np.eye(4)
    m[:3, :3] = [[cy * cz, cy * sz, -sy], [sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy], [cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy]]
    return m
STAT = {"n": 0, "far": 0, "maxfar": 0.0}
def ik(cur, off, target, pole, l1, l2):
    """0x923A0. -> matrices of the upper and lower bone. target / pole are in the figure base frame."""
    inv = np.linalg.inv(T(off) @ cur); tg = (np.append(target, 1) @ inv)[:3]; po = (np.append(pole, 1) @ inv)[:3]
    d = np.linalg.norm(tg); x = tg / d; z = np.cross(x, po); z /= np.linalg.norm(z); m = np.eye(4); m[0, :3], m[1, :3], m[2, :3], m[3, :3] = x, np.cross(z, x), z, off
    def ac(c): return math.acos(c) if -1 <= c <= 1 else 0.0  # NaN -> 0x80000000 & 0xFFFF = 0 in the game
    STAT["n"] += 1
    if d > l1 + l2: STAT["far"] += 1; STAT["maxfar"] = max(STAT["maxfar"], d - l1 - l2)
    a = Rz(ac((d * d + l1 * l1 - l2 * l2) / (2 * l1 * d))) @ m @ cur
    return a, Rz(-ac((d * d - l1 * l1 - l2 * l2) / (2 * l1 * l2))) @ T((l1, 0, 0)) @ a

def pose_ik(v):
    """51 channels -> 16 node matrices (0x926E0 / 0x939D0)"""
    c = [v[i:i + 3] for i in range(0, 51, 3)]; M = [None] * 16
    M[0] = R(c[1]) @ T(c[0]); M[1] = R(c[2]) @ M[0]; M[2] = R(c[3]) @ T(HEAD) @ M[1]
    for k, b, j in ((0, 3, 4), (1, 6, 7)):
        M[b], M[b + 1] = ik(M[1], ARM[k], v[15 + 9 * k:18 + 9 * k], v[12 + 9 * k:15 + 9 * k], UPPER, FORE); M[b + 2] = R(v[18 + 9 * k:21 + 9 * k]) @ T((FORE, 0, 0)) @ M[b + 1]
    M[9] = R(v[30:33]) @ M[0]
    for k, b in ((0, 10), (1, 13)):
        M[b], M[b + 1] = ik(M[9], LEG[k], v[36 + 9 * k:39 + 9 * k], v[33 + 9 * k:36 + 9 * k], THIGH, SHIN); M[b + 2] = R(v[39 + 9 * k:42 + 9 * k]) @ T((SHIN, 0, 0)) @ M[b + 1]
    return M
def pose_fk(v):
    """39 channels -> 16 nodes (0x951C0); nodes 5, 8 (hands) do not exist"""
    r = [R(v[i:i + 3]) for i in range(3, 39, 3)]; M = [None] * 16
    M[0] = r[0] @ T(v[:3]); M[1] = r[1] @ M[0]; M[2] = r[2] @ T(HEAD) @ M[1]
    M[3] = r[3] @ T(ARM[0]) @ M[1]; M[4] = r[4] @ T((UPPER, 0, 0)) @ M[3]; M[6] = r[5] @ T(ARM[1]) @ M[1]; M[7] = r[6] @ T((UPPER, 0, 0)) @ M[6]
    M[9] = r[7] @ M[0]; M[10] = r[8] @ T(LEG[0]) @ M[9]; M[11] = r[9] @ T((THIGH, 0, 0)) @ M[10]; M[12] = T((SHIN, 0, 0)) @ M[11]
    M[13] = r[10] @ T(LEG[1]) @ M[9]; M[14] = r[11] @ T((THIGH, 0, 0)) @ M[13]; M[15] = T((SHIN, 0, 0)) @ M[14]
    return M
def hands(v):                                                # channels 53 / 56, 0x93A19..0x93B85
    s = [0, 4]
    if len(v) == 57:
        for i, c in enumerate((53, 56)): s[i] += next((k for k in (1, 2, 3) if k + .9 < v[c] < k + 1.1), 0)
    return s

BANK = {}
def bank(n):
    if n not in BANK:
        p = os.path.join(fcv.MEDIA, "bank%02d" % n); vb, ob, _ = gxmd.parse(open(p + ".mdl", "rb").read()); BANK[n] = (vb, ob, open(p + ".art", "rb").read())
    return BANK[n]
def emit(out, n, obj, slot):
    """append transformed triangles of one object. slot = {bone slot: matrix}"""
    vb, ob, _ = bank(n)
    for m in ob[obj]["meshes"]:
        t = gxmd.tris(m).ravel()
        if not len(t): continue
        v = vb[m["vb"]]; p = np.c_[gxmd.field(v, "pos")[t], np.ones(len(t))]; nr = gxmd.field(v, "nrm")[t] if "nrm" in v["off"] else np.zeros((len(t), 3))
        b = [i for i in range(32) if m["bones"] >> i & 1][:4] or [0]           # 0xAA73E: ascending bits, at most 4
        w = gxmd.field(v, "wgt")[t][:, :len(b) - 1] / 255.0 if len(b) > 1 else np.zeros((len(t), 0))
        w = np.c_[w, 1 - w.sum(1)]                                             # last weight implicit (D3D vertex blending)
        P = sum(w[:, i:i + 1] * (p @ slot[s])[:, :3] for i, s in enumerate(b)); N = sum(w[:, i:i + 1] * (nr @ slot[s][:3, :3]) for i, s in enumerate(b))
        uv = gxmd.field(v, "uv0")[t] if "uv0" in v["off"] else np.zeros((len(t), 2))
        c = [m["diffuse"] >> s & 255 for s in (16, 8, 0)]
        out.append((n, m["tex"][0] if m["tex"] else -1, m["xlu"] != 0, np.c_[P, N, uv, np.tile(np.array(c) / 255.0, (len(t), 1))].astype("f4")))

def skinned(i, M, sel, ingame):
    """0x93520"""
    base = (0x208110 if ingame else 0x207C00) + i * 0x6C; s = u(base, 27); inv = bindinv(i)
    n = 6 if ingame else (64, 65, 66)[i // 4]; F = [inv[k] @ M[k] for k in range(16)]; slot = {}; out = []; ob = lambda k: s[k] & 0xFFFFFF
    for f, k in ((9, 1), (10, 9), (11, 10), (12, 11), (13, 13), (14, 14), (19, 15), (20, 12)): slot[s[f]] = F[k]
    emit(out, n, ob(21), slot)
    slot[0] = F[15]; emit(out, n, ob(25), slot); slot[0] = F[12]; emit(out, n, ob(26), slot)     # feet; slots stay loaded, 0xA7840 replaces slot 0
    slot[s[15]], slot[s[16]] = F[3], F[4]; emit(out, n, ob(22), slot)
    slot[s[17]], slot[s[18]] = F[6], F[7]; emit(out, n, ob(23), slot)
    slot[0] = F[2]; emit(out, n, ob(24), slot)                                 # head (also uses the chest slot)
    slot[0] = F[8]; emit(out, n, ob(1 + sel[1]), slot); slot[0] = F[5]; emit(out, n, ob(1 + sel[0]), slot)
    return out
DRV = [30, 31, 32, 33, 34, 35, 36, 37, 60, 61, 62, 63]                         # driver id -> bank, 0x2447D..0x2449C + 0x5D0F0
CITY = {60: 51, 62: 51, 63: 51, 65: 51, 67: 51, 68: 51, 69: 51, 70: 51, 71: 51, 73: 52, 74: 52}   # default 50. Chosen by looking at the result, not from code
def rigid(t, M, sel):
    a, h = u(0x1FD778 + t * 32, 2); parts = list(u(a, 32)[::2]); out = []
    if h: hs = u(h, 8); parts[5], parts[8] = hs[sel[0]], hs[sel[1]]
    for k, p in enumerate(parts):
        if p == NONE or M[k] is None: continue
        s = p >> 24; n = {3: DRV[(t - 1) % 12], 5: 5, 6: int(os.environ.get("CITYBANK") or CITY.get(t, 50))}[s]; emit(out, n, p & 0xFFFFFF, {0: M[k]})
    return out

def render(cells, out, cols, pitch=8, W=360, H=480):
    """cells = [(triangle batches, yaw)]"""
    import moderngl; from PIL import Image
    ctx = moderngl.create_standalone_context()
    pr = ctx.program(vertex_shader="#version 330\nuniform mat4 M;in vec3 p;in vec3 n;in vec2 t;in vec3 c;out vec2 T;out vec4 C;void main(){gl_Position=M*vec4(p,1);T=t;float l=length(n)>.1?.62+.38*dot(normalize(n),normalize(vec3(.3,.8,-.5))):1.;C=vec4(c*l*1.15,1);}",
      fragment_shader="#version 330\nuniform sampler2D S;in vec2 T;in vec4 C;out vec4 o;void main(){o=texture(S,T)*C;if(o.a<.35)discard;}")
    fb = ctx.framebuffer([ctx.texture((W, H), 4)], ctx.depth_renderbuffer((W, H))); fb.use(); ctx.enable(moderngl.DEPTH_TEST); white = ctx.texture((1, 1), 4, b"\xff" * 4); TX = {}
    rows = -(-len(cells) // cols); sheet = Image.new("RGB", (W * cols, H * rows))
    for i, (tr, yaw) in enumerate(cells):
        fb.clear(.45, .6, .8, 1); pts = np.concatenate([q[3][:, :3] for q in tr]); lo, hi = pts.min(0), pts.max(0); cen = (lo + hi) / 2; r = max(np.linalg.norm(hi - lo) / 2 * 1.02, 1)
        a, b = math.radians(yaw), math.radians(pitch); f = -np.array([math.sin(a) * math.cos(b), math.sin(b), math.cos(a) * math.cos(b)]); s = np.cross(f, [0, 1, 0]); s /= np.linalg.norm(s); V = np.eye(4); V[0, :3], V[1, :3], V[2, :3] = s, np.cross(s, f), f; V[:3, 3] = -V[:3, :3] @ cen
        pr["M"].write((np.diag([1 / (r * W / H), 1 / r, 1 / (r * 4), 1]) @ V).T.astype("f4").tobytes())
        for n, tx, xlu, A in sorted(tr, key=lambda q: q[2]):
            if (n, tx) not in TX:
                TX[n, tx] = white; art = bank(n)[2]; eo = gxtx.offsets(art)
                if 0 <= tx < len(eo): im, _, _ = gxtx.decode(art, eo[tx]); q = ctx.texture((im.shape[1], im.shape[0]), 4, im.tobytes()); q.build_mipmaps(); TX[n, tx] = q
            TX[n, tx].use(); vb = ctx.buffer(A.tobytes()); ctx.vertex_array(pr, [(vb, "3f 3f 2f 3f", "p", "n", "t", "c")]).render(); vb.release()
        sheet.paste(Image.frombytes("RGB", (W, H), fb.read(components=3)).transpose(Image.FLIP_TOP_BOTTOM), (i % cols * W, i // cols * H))
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True); sheet.save(out); print(out)

def figure(kind, i, v):
    if kind == "ped": return rigid(i, pose_fk(v), (0, 4))
    M = pose_ik(v)
    return rigid(i, M, hands(v)) if kind == "rigid" else skinned(i, M, hands(v), kind == "game")

def check():
    for i in range(12):                                      # the inverse bind matrices must describe the same skeleton
        B = [np.linalg.inv(m) for m in bindinv(i)]; rel = lambda a, b: (B[a] @ np.linalg.inv(B[b]))[3, :3]
        e = [np.abs(rel(a, b) - o).max() for a, b, o in ((2, 1, HEAD), (3, 1, ARM[0]), (6, 1, ARM[1]), (4, 3, (UPPER, 0, 0)), (7, 6, (UPPER, 0, 0)), (5, 4, (FORE, 0, 0)), (8, 7, (FORE, 0, 0)), (10, 9, LEG[0]), (13, 9, LEG[1]), (11, 10, (THIGH, 0, 0)), (14, 13, (THIGH, 0, 0)), (12, 11, (SHIN, 0, 0)), (15, 14, (SHIN, 0, 0)))]
        print("driver %2d bind joints vs code constants: max error %.4f" % (i, max(e)))
    for f in fcv.FILES:
        STAT.update(n=0, far=0, maxfar=0.0); n = 0
        for r in fcv.load(f).values():
            if r.kind().startswith("ik"):
                for t in np.linspace(0, r.frames - 1, 7): pose_ik(r.eval(t)); n += 1
        print("%-14s poses %5d  IK solves %6d  out of reach %d (max %.3f units)" % (f, n, STAT["n"], STAT["far"], STAT["maxfar"]))

if __name__ == "__main__":
    a = sys.argv[1:]
    if a[0] == "check": check()
    elif a[0] == "bind":
        i = int(a[1]); M = [np.linalg.inv(m) for m in bindinv(i)]; t = skinned(i, M, (0, 4), False); render([(t, y) for y in (180, 90, 0)], a[2], 3)
    else:
        kind, i, f, o, fr, out = a[:6]; r = fcv.load(f)[int(o, 16)]; yaws = [float(y) for y in a[6].split(",")] if len(a) > 6 else [200, 90]
        cells = [(figure(kind, int(i), r.eval(float(t))), y) for y in yaws for t in fr.split(",")]; render(cells, out, len(fr.split(",")), float(a[7]) if len(a) > 7 else 8)
