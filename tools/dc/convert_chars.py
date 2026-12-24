"""Crazy Taxi 3 people (rigid parts) and FCV motions -> Dreamcast.  Formats: docs/CHARS.md, C view: src/dc/chars.h
usage: convert_chars.py all [--jobs 5]             every figure pack, chars.map, every motion set -> build/data/chars/
       convert_chars.py figures d00 c45 w25 ...    only these figures (chars.map keeps the others)
       convert_chars.py motions                    motion sets only
       convert_chars.py subset OUT.mot --city ac|lv|sa|none --tags drive,wait,... --types 45,61   custom motion set
       convert_chars.py list                       figure names; situations with their motions
Figures: dNN driver 0..11, cNN passenger type 45..106 (c61a..d = colour variants), wNN pedestrian type 25..44; packs "peds" = w25..w43 together."""
import os, sys
os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); sys.path[:0] = [HERE, os.path.dirname(HERE)]
import argparse, struct, collections, subprocess, math, types
import numpy as np
import fcv
from xbe import XBE
OUT = os.path.join(ROOT, "build", "data", "chars")
X = XBE(os.path.join(ROOT, "extracted", "default.xbe"))
def u(va, n=1, t="I"): return struct.unpack_from("<%d%s" % (n, t), X.d, X.off(va))
def u1(va): return u(va)[0]
NONE = 0xFF000000

# ================================================================ figures
DRV = [30, 31, 32, 33, 34, 35, 36, 37, 60, 61, 62, 63]              # driver -> bank, 0x2447D..0x2449C + 0x5D0F0
CITYBANK = {"ac": 50, "lv": 52, "sa": 51}                            # 0x5CA80 with the city order of 0x2BA394
def city_types():
    """figure types each city's passenger file uses: PasDat byte +0x0C -> u32 table 0x19BFF0"""
    r = {}
    for c, n in (("ac", 1), ("lv", 2), ("sa", 3)):
        s = set()
        for k in (0, 1):
            d = open(os.path.join(fcv.MEDIA, "PasDat", "CT2KC%d_%d.D00" % (n, k)), "rb").read(); s |= {d[i * 28 + 12] for i in range(350)} - {255}
        r[c] = {u1(0x19BFF0 + 4 * k) for k in s}
    return r
def parts(t, var):
    a, h = u(0x1FD778 + t * 32 + var * 8, 2); node = list(u(a, 32)[::2]); hand = list(u(h, 8)) if h else [NONE] * 8
    return node, hand
def figures():
    """-> [(name, type, variant mask, bank, rig, city mask, node objects, hand objects, run motion)]"""
    out = []; CT = city_types(); bit = {"ac": 1, "lv": 2, "sa": 4}
    for i in range(12): out.append(("d%02d" % i, i + 1, 15, DRV[i], 0, 7, *parts(i + 1, 0)))
    for t in range(45, 107):
        cm = sum(bit[c] for c in CT if t in CT[c]); vs = []
        for v in range(4):
            p = parts(t, v)
            if p not in vs: vs.append(p)
        for i, p in enumerate(vs):
            m = sum(1 << v for v in range(4) if parts(t, v) == p); slot = next(x >> 24 for x in p[0] if x != NONE)
            bank = 5 if slot == 5 else next(CITYBANK[c] for c in CT if t in CT[c]); assert slot == 5 or bin(cm).count("1") == 1
            out.append(("c%d%s" % (t, "abcd"[i] if len(vs) > 1 else ""), t, m, bank, 0, cm, *p))
    for t in range(25, 45): out.append(("w%d" % t, t, 15, 0 if t == 44 else 5, 1, 7, *parts(t, 0)))
    return [(*f, u1(0x1B51CC + 4 * f[1]) if 45 <= f[1] <= 118 else 0xFFFFFFFF) for f in out]
def objects(f):
    o = lambda x: x & 0xFFFFFF if x != NONE else 0xFFFF
    node, hand = [o(x) for x in f[6]], [o(x) for x in f[7]]
    if hand[0] != 0xFFFF: node[5], node[8] = 0xFFFF, 0xFFFF            # hands come from the hand table
    return node, hand

def pack(name, bank, objs, bones, A):
    """one .pak with only these objects of the bank, made by convert_city.convert() in this process"""
    import convert_city as cc, gxmd, gxtx
    cc.SECTOR = 32; cc.CITY[name] = ("%02d" % bank, 200.0)                # loaded whole into RAM: no disc sector padding between parts
    class Serial:                                                         # convert() starts a Pool twice; here everything stays in this process
        def __init__(s, n=0, init=None, args=()): init and init(*args)
        def __enter__(s): return s
        def __exit__(s, *a): pass
        def imap_unordered(s, f, it, chunk=1): return map(f, it)
    cc.Pool = Serial; keep = set(objs); init, obj, shade, levels = cc.init, cc.convert_object, cc.shade, cc.levels; cur = [None]
    def init2(*a):
        init(*a)
        for i, o in enumerate(cc.O):
            if i not in keep: o["meshes"] = []
    used = set(); d = open(os.path.join(ROOT, "extracted/Media/bank%02d.mdl" % bank), "rb").read()
    for i, o in enumerate(gxmd.parse(d)[1]):
        if i in keep: used |= {t for m in o["meshes"] for t in m["tex"]}
    base = {b: i for i, b in enumerate(gxtx.offsets(open(os.path.join(ROOT, "extracted/Media/bank%02d.art" % bank), "rb").read()))}
    blank = [np.zeros((8, 8, 4), np.uint8)]
    def obj2(i): cur[0] = i; return obj(i)
    def shade2(vb, m, B, st):
        """material ambient + emissive + diffuse * (fixed light from above in the standing pose), so a figure has volume without run-time lighting"""
        n = gxmd.field(vb, "nrm") if "nrm" in vb["off"] else np.zeros((vb["n"], 3)); up = bones[cur[0]][:3, 1]; k = (A.fill + A.top * (n @ up))[:, None]; h = m["hdr"]
        if m["tag"] & 2 and not cc.FIXED: return cc.shade_ac(vb, m, up)
        if m["tag"] & 0x10 and "col" in vb["off"]: return shade(vb, m, B, st)
        di, am, em = cc.rgba(h[11]), cc.rgba(h[12]), cc.rgba(h[14]); return np.clip(np.concatenate([am[:3] + em[:3] + di[:3] * k, np.full((vb["n"], 1), di[3])], 1), 0, 1), n
    cc.init, cc.convert_object, cc.shade = init2, obj2, shade2; cc.levels = lambda art, b: levels(art, b) if base[b] in used else blank
    B = types.SimpleNamespace(out=A.out, sun=(0., 1., 0.), sun_scale=0., ambient_scale=1., emissive_scale=1., lit_baked=0, split_normals=0, pos_scale="auto", merge_radius=600., tex_target=getattr(A, "tex_target", 0), max_tex=A.max_tex, jobs=1)
    try: cc.convert(name, B)
    finally: cc.init, cc.convert_object, cc.shade, cc.levels = init, obj, shade, levels

def standing():
    """node matrices used only to bake the light: waiting pose 0x4BA50, pedestrians the first frame of 0x1AA90"""
    import pose; m = fcv.load("fcvdata.bin"); return pose.pose_ik(m[0x4BA50].eval(0)), pose.pose_fk(m[0x1AA90].eval(0))
def bone_of(f, st):
    node, hand = objects(f); r = {}
    for i, o in enumerate(node):
        if o != 0xFFFF: r[o] = st[f[4]][i]
    for i, o in enumerate(hand):
        if o != 0xFFFF: r[o] = st[0][5 if i < 4 else 8]
    return r
MAPREC = struct.Struct("<8s8sH4BHI16H8H4x"); assert MAPREC.size == 80
def write_map(F):
    b = b""
    for f in F: node, hand = objects(f); b += MAPREC.pack(f[0].encode(), f[0].encode(), f[1], f[2], f[4] * 2, f[5], 0, f[3], f[8], *node, *hand)
    P = [f for f in F if f[0][0] == "w" and f[3] == 5]
    for f in P: node, hand = objects(f); b += MAPREC.pack(("p" + f[0][1:]).encode(), b"peds", f[1], f[2], f[4] * 2, f[5], 0, f[3], f[8], *node, *hand)
    open(os.path.join(OUT, "chars.map"), "wb").write(struct.pack("<4s2H2I", b"CTCH", 1, MAPREC.size, len(F) + len(P), 0) + b)
def do_figures(names, A):
    F = figures(); st = standing()
    for n in names:
        if n == "peds": g = [f for f in F if f[0][0] == "w" and f[3] == 5]
        else: g = [f for f in F if f[0] == n]; assert g, n
        bones = {}
        for f in g: bones.update(bone_of(f, st))
        pack(n, g[0][3], list(bones), bones, A)

# ================================================================ which motion plays when (addresses of the code or table that names them)
DRIVER = [("steer", "states 1/9/12/15 -> motion time = steering", [0x0]), ("reverse", "gear 0 and speed < 0.1", [0x74C]),
          ("idle_wave", "nobody aboard for a while (0x576AE)", [0x27048, 0x279B0]), ("board_look", "someone gets in, by direction", [("t", 0x1B45F0, 8)]),
          ("board_turn", "turning the head after the passenger", [0xA52AC, 0x37E70, 0x3865C, 0x37800, 0x37168]), ("exit_look", "the taxi has arrived, by direction", [("t", 0x1B46D8, 8), ("t", 0x1B46B8, 8)]),
          ("bump", "answer to passenger gesture 3", [0x38E20]), ("timeup", "passenger's time is up", [0x39878]), ("nudge", "passenger leans forward / sits down", [("t", 0x1B4700, 2)]),
          ("farewell", "passenger gets out, by result", [("t", 0x1B5BD4, 6), ("t", 0x1B5BEC, 2), ("t", 0x1B5BFC, 2)])]
SPECIAL = [0xEF4, 0x1758, 0x1E90, 0x2820, 0x2F80, 0x3640, 0x4108, 0x4B80, 0x5710, 0x6110, 0x23FF48, 0x24072C, 0x23F00C, 0x240F10, 0x23F7DC, 0x23DD94, 0x23E508, 0x23EE44, 0x23EF28, 0x23EC7C, 0x23ED60]
PASS = {"wait": [("t", 0x1B5C18, 4), ("t", 0x1B5C28, 3), 0x4CDA0, 0x4DA80, 0x4E280, 0x4E8F0, 0x4EF60, 0x50920, 0x50F90, 0x52470, 0x52AE0, 0x53150, 0x537C0, 0x54E44, 0x51600, 0x51D38, 0x53EE4, 0x545CC, 0x554B4],
        "wave": [("t", 0x1B5C0C, 3)], "evade": [0x58094, 0x5B6B4, 0x5DF78, 0x59B2C, 0x5CB0C, 0x5F4D4, 0x61D70, 0x60A30], "run": [("t", 0x1B5280, 62)],
        "board": [("t", 0x1AF518, 3), ("t", 0x1AF524, 3), ("t", 0x1AF530, 3), ("t", 0x1AF53C, 2), ("t", 0x1AF544, 2), ("t", 0x1AF54C, 3), ("t", 0x1AF558, 1), ("t", 0x1AF55C, 3)],
        "sit": [("t", 0x1B5510, 3)], "point": [("t", 0x1B53B0, 8)], "point_grp": [("t", 0x1B5490, 32)], "scared": [("t", 0x1B5EE0, 8), ("t", 0x1B5F00, 3)], "scared_grp": [("t", 0x1B5EA0, 16)],
        "lookback": [("t", 0x1B5D78, 6)], "gesture": [("t", 0x1B4464, 4)], "seat_move": [0xC063C, 0xC17F4, 0xC20F8, 0xC0F40, 0xC329C, 0xC2998],
        "exit": [("t", 0x1B5B48, 23), ("t", 0x1B5E60, 7)],
        "timeup": [("t", 0x1B5C34, 4), 0xED774, 0xF0A40, ("t", 0x1B5C4C, 8), ("t", 0x1B5C6C, 4), 0xE73C8], "timeup_grp": [("t", 0x1B5C7C, 16), ("t", 0x1B5CC0, 32), ("t", 0x1B5D40, 4)],
        "leave": [0x7B45C, 0x7C418, 0x98894, 0x99800, 0x9A758, 0x9BE94, 0x8D724, 0x8EC08], "gimmick": [0x7A5C, 0x8434]}
PEDS = [0x1AA90, 0x1B2A0, 0x1B9C0, 0x1C07C, 0x1C620, 0x1CB10, 0x1D000, 0x1D4F0, 0x1D9E0, 0x1DED0, 0x1E500, 0x1E9F0, 0x1EEE0, 0x1F3D0, 0x1F8C0, 0x1FDB0, 0x202A0, 0x20948, 0x2152C, 0x220AC, 0x231A4, 0x2429C, 0x254FC, 0x26888]
NOTE = {"wait": "standing at the kerb", "wave": "taxi empty and within 150 units", "evade": "jumping away from the taxi", "run": "to the car and away, one per type (0x1B51CC)", "board": "getting in, by side and seat", "sit": "seated pose by seat",
        "point": "pointing at the destination, 8 directions", "point_grp": "same, group seats 0-3", "scared": "reaction to crazy driving", "scared_grp": "same, group", "lookback": "while reversing", "gesture": "small talk", "seat_move": "changing seats",
        "exit": "getting out, common", "timeup": "last seconds and time up, alone", "timeup_grp": "same, group", "leave": "after getting out", "gimmick": "far-away helper figure 0x47 / 0x5F",
        "after": "after getting out, by result and side", "exit_crazy": "SPEEDY exits shared by all types", "exit_type": "exits that belong to one type", "gesture_type": "group gestures that belong to one type"}
def flat(L):
    r = []
    for x in L: r += list(u(x[1], x[2])) if isinstance(x, tuple) else [x]
    return list(dict.fromkeys(r))
PROPS = {}                                                               # motion -> bank05 object it moves (guitar, case, ...), filled by recs() and gestures()
def recs(a, n):
    """exit records, 20 bytes: passenger motion, driver motion, motions of the other passengers *, props *, sounds *"""
    r = []
    for i in range(n):
        m, d, o, p, _ = u(a + 20 * i, 5); r += [m] + ([d] if d not in (0, 0xFFFFFFFF) else []) + (list(u(o, 3)) if o else [])
        while p:                                                         # 20 bytes: motion, object 0x050002xx, -1, 0, 0x80000000 in the last one
            q = u(p, 5); PROPS[q[0]] = q[1] & 0xFFFFFF; r.append(q[0]); p = 0 if q[4] >> 31 else p + 20
    return r
def exits(t):
    r = []; P, C = u1(0x1F8A70 + 4 * (t - 60)), u1(0x1F8B30 + 4 * (t - 60))
    for s in (0, 1):
        a, c = u1(P + 4 * s), u1(C + 4 * s)
        for seat in range(6):
            if u1(a + 4 * seat): r += recs(u1(a + 4 * seat), u1(c + 4 * seat))
    return r
def gestures(t):
    """0x9C366: for groups of 1..4 a motion per seat, and props as pairs motion, object"""
    r = []; p = u1(0x1F8B48 + 4 * t)
    for n in range(1, 5):
        a, o = u(p + 8 * n - 8, 2)
        if a: r += list(u(a, n))
        while o and u1(o) != 0xFFFFFFFF: m, k = u(o, 2); PROPS[m] = k & 0xFFFFFF; r.append(m); o += 8
    return r
SETS = [("com", "fcvdata.bin"), ("ac", "fcvdataac.bin"), ("lv", "fcvdatalv.bin"), ("sa", "fcvdatasa.bin"), ("sel", "fcvsel.bin")]
_R = {}
def rec(s):
    if s not in _R: _R[s] = fcv.load(dict(SETS)[s])
    return _R[s]
def situations():
    """{tag: [motion id]}; ids are the game's own offsets in its motion RAM"""
    T = {"drive": [i for _, _, L in DRIVER for i in flat(L)], "special": SPECIAL, "ped": PEDS}
    T.update({k: flat(v) for k, v in PASS.items()}); C = rec("com"); ex = []; af = []
    for s in (0, 1):
        a, c = u1(0x1F8C24 + 4 * s), u1(0x1F8C2C + 4 * s)
        for r in range(3): af += recs(u1(a + 4 * r), u1(c + 4 * r))
        for P, Q in ((0x1F8BFC, 0x1F8C04), (0x1F8BEC, 0x1F8BF4)):
            a, c = u1(P + 4 * s), u1(Q + 4 * s)
            for seat in range(6):
                if u1(a + 4 * seat): ex += recs(u1(a + 4 * seat), u1(c + 4 * seat))
        ex += [x for seat in range(6) if u1(u1(0x20BE64 + 4 * s) + 4 * seat) for x in u(u1(u1(0x20BE64 + 4 * s) + 4 * seat), u1(u1(0x20BE6C + 4 * s) + 4 * seat))]
    T["after"] = [i for i in dict.fromkeys(af) if i in C]; T["exit_crazy"] = [i for i in dict.fromkeys(ex) if i in C and i not in T["exit"]]
    for t, k in T.items():
        for i in k: assert i in C, (t, hex(i))
    return T
LV95 = [0x2E34C4, 0x2E3F30, 0x2E2BBC, 0x2E318C, 0x2E2EA4]                  # lv street performer (type 95) and two props, 0x98CC5, 0x9E96C; other cities use type 71 with "gimmick"
def type_motions(t, city):
    if t < 60 or t > 106: return []
    ok = set(rec("com")) | set(rec(city)); return [i for i in dict.fromkeys(exits(t) + gestures(t) + (LV95 if t == 95 else [])) if i in ok]

# ---------------------------------------------------------------- quantisation
TOL = {1: .004, 2: .04, 4: .004}                                        # largest error of the curve from 8-bit tangents: units / degrees
KIND = {"ik51": 0, "ik57": 1, "fk39": 2}
def exp_for(m, top): return int(np.clip(math.floor(math.log2(top / max(m, 1e-9))), 0, 14))
def channel(typ, keys, k):
    """n u8 | type:2, tangent8:1, value exponent:5 | tangent exponent u8 | 0 ; s16 value[n+1] ; s16/s8 tangent[n][2] ; u8 time[n+1] ; pad to 2.   constant: 0 | type, exponent | s16 value"""
    k = np.array(k); h = np.diff(keys); a, b, c, d = k.T; end = ((a * h + b) * h + c) * h + d; T = np.stack([c * h, ((3 * a * h + 2 * b) * h + c) * h], 1); code = {1: 1, 2: 2, 4: 3}[typ]
    if typ == 2:                                                        # remove 360 degree jumps at the joins, centre around zero
        o = np.round(np.concatenate([[0], np.cumsum(end[:-1] - d[1:])]) / 360) * 360; mid = np.round((d + o).mean() / 360) * 360; d = d + o - mid; end = end + o - mid
    v = np.append(d, end[-1])
    if np.abs(T).max() < 1e-4 and np.ptp(v) < 1e-4: e = exp_for(abs(v[0]), 32767); return struct.pack("<2Bh", 0, code | e << 3, round(v[0] * 2 ** e))
    e = exp_for(np.abs(v).max(), 32767); q = np.round(v * 2. ** e).astype("<i2"); n = len(h); m = np.abs(T).max(); assert n < 256 and keys[-1] < 256
    f8 = 14 if m == 0 else int(np.clip(math.floor(math.log2(127.4 / m)), -16, 14)); s = np.linspace(0, 1, 17)[:, None]; w0, w1 = s * (1 - s) ** 2, s * s * (s - 1)
    E = np.round(T * 2. ** f8) * 2. ** -f8 - T; small = np.abs(w0 * E[:, 0] + w1 * E[:, 1]).max() <= TOL[typ]
    f = f8 if small else (14 if m == 0 else int(np.clip(math.floor(math.log2(32767 / m)), -16, 14)))
    return struct.pack("<4B", n, code | 4 * small | e << 3, f + 16, 0) + q.tobytes() + np.round(T * 2. ** f).astype("i1" if small else "<i2").tobytes() + bytes(int(x) for x in keys) + b"\0" * (~n & 1)
def motion(r): return b"".join(channel(*c) for c in r.ch)
def write_motions(path, items):
    """header 32, directory 16 each sorted by id, data"""
    items = sorted(dict.fromkeys(items)); do = 32; o = do + 16 * len(items); D = b""; B = b""
    for i, s in items:
        r = rec(s)[i]; b = motion(r); b += b"\0" * (-len(b) % 4); D += struct.pack("<2IH2BI", i, o + len(B), r.frames, r.nch, KIND.get(r.kind(), 3), len(b)); B += b
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    open(path, "wb").write(struct.pack("<4s2H3I12x", b"CTMO", 1, len(items), o + len(B), do, o) + D + B); return o + len(B)
def gather(tags, city=None, ts=()):
    T = situations(); L = [(i, "com") for t in tags for i in T[t]]
    for t in ts: L += [(i, "com" if i in rec("com") else city) for i in type_motions(t, city or "ac")]
    return L
SOLO = ["drive", "wait", "wave", "evade", "run", "board", "sit", "point", "scared", "lookback", "gesture", "exit", "after", "timeup", "leave"]
GROUP = ["point_grp", "scared_grp", "timeup_grp", "seat_move", "exit_crazy"]
def lite(T):
    """smallest set in which every situation still has a motion: first of each table"""
    r = T["drive"][:2] + [0x27048] + T["drive"][4:]                          # driver complete
    for k, n in (("wait", 3), ("wave", 1), ("evade", 1), ("run", 6), ("board", 20), ("sit", 3), ("point", 8), ("scared", 2), ("lookback", 1), ("gesture", 1), ("exit", 0), ("after", 6), ("timeup", 5), ("leave", 2)): r += T[k][:n]
    return r + [0x1955D8, 0x1968F0, 0x202A0, 0x20948]
def select_motions():
    """choice of the driver: the dance (0x1D1030, stride 8) and the gesture after the choice (0x1A3C84), by figure type 13..24. menu.mot, src/dc/figure.c"""
    return [u1(0x1D1030 + 8 * t) for t in range(13, 25)] + [u1(0x1A3C84 + 4 * t) for t in range(13, 25)]
def do_motions():
    T = situations(); rows = []; w = lambda n, L, src: rows.append((n, len(set(L)), sum(rec(s)[i].end - rec(s)[i].off for i, s in set(L)), write_motions(os.path.join(OUT, n + ".mot"), L)))
    for s, f in SETS: w("all_" + s, [(i, s) for i in rec(s)], f)
    w("menu", [(0, "com")] + [(i, "sel") for i in select_motions()], 0)         # motion 0: a new figure begins with it (0x7EAC0)
    w("lite", [(i, "com") for i in lite(T)], 0); w("solo", gather(SOLO + ["ped"]), 0); w("drive", gather(SOLO + GROUP + ["ped"]), 0)
    have = {i for i, _ in gather(SOLO + GROUP + ["ped"])}; CT = city_types(); tz = []
    for c in CT:                                                         # tNN.mot: what passenger type NN needs on top of drive.mot
        for t in sorted(CT[c]):
            L = [(i, "com" if i in rec("com") else c) for i in type_motions(t, c) if i not in have]
            if L: tz.append(write_motions(os.path.join(OUT, "t%d.mot" % t), L))
    print("%-10s %6s %10s %10s" % ("set", "count", "original", "bytes")); [print("%-10s %6d %10d %10d" % r) for r in rows]
    size = lambda L: sum(len(motion(rec(s)[i])) + 16 for i, s in set(L))
    print("\nsituation    count  bytes"); [print("%-12s %5d %6d" % (k, len(set(v)), size([(i, "com") for i in v]))) for k, v in T.items()]
    print('type sets tNN.mot: %d files, median %d, max %d, sum %d bytes' % (len(tz), sorted(tz)[len(tz) // 2], max(tz), sum(tz)))
    for c in CT:
        z = [size([(i, c) for i in type_motions(t, c) if i in rec(c)]) for t in sorted(CT[c]) if 60 <= t < 107]; print("city %s: %d own types, motions per type min/median/max %d/%d/%d bytes; types cover %d of %d records" % (c, len(z), min(z), sorted(z)[len(z) // 2], max(z), len({i for t in CT[c] for i in type_motions(t, c)} & set(rec(c))), len(rec(c))))
    left = set(rec("com")) - {i for v in T.values() for i in v} - {i for c in CT for t in CT[c] for i in type_motions(t, c)}; print("common records without a situation:", len(left), " ".join("%X" % i for i in sorted(left)))

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); ap.add_argument("cmd", choices=["all", "figures", "motions", "subset", "list"]); ap.add_argument("names", nargs="*")
    ap.add_argument("--out", default=OUT); ap.add_argument("--jobs", type=int, default=5); ap.add_argument("--max-tex", type=int, default=128); ap.add_argument("--fill", type=float, default=.32); ap.add_argument("--top", type=float, default=.2)
    ap.add_argument("--city", default="none"); ap.add_argument("--tags", default=""); ap.add_argument("--types", default=""); A = ap.parse_args(); os.makedirs(A.out, exist_ok=True); F = figures()
    if A.cmd == "list":
        print(" ".join(f[0] for f in F)); print("\ndriver:"); [print("  %-11s %-55s %s" % (n, d, " ".join("%X" % i for i in flat(L)))) for n, d, L in DRIVER]; print("others:")
        for k, v in situations().items(): print("  %-11s %-55s %s" % (k, NOTE.get(k, ""), " ".join("%X" % i for i in v[:40])))
        for c, ts in city_types().items():
            for t in sorted(ts): L = type_motions(t, c); print("  %s type %d: %d motions; props %s" % (c, t, len(L), " ".join("%X->%d" % (i, PROPS[i]) for i in L if i in PROPS)))
    elif A.cmd == "subset": print(write_motions(A.names[0], gather([t for t in A.tags.split(",") if t], None if A.city == "none" else A.city, [int(t) for t in A.types.split(",") if t])), "bytes")
    elif A.cmd == "motions": do_motions()
    elif A.cmd == "figures": write_map(F); do_figures(A.names, A)
    else:
        write_map(F); n = [f[0] for f in F] + ["peds"]; J = max(1, min(A.jobs, 6)); opt = [x for x in sys.argv[2:]]
        ps = [subprocess.Popen([sys.executable, __file__, "figures", *n[i::J], *opt], stdin=subprocess.DEVNULL, stdout=open(os.path.join(A.out, "log%d.txt" % i), "w"), stderr=subprocess.STDOUT) for i in range(J)]
        do_motions(); r = max(p.wait() for p in ps); print("figures exit", r, "packs", len(n)); sys.exit(r)
if __name__ == "__main__": main()
