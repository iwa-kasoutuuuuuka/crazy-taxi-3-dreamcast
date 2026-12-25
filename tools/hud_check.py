"""The whole display of a drive, the original against the port: ui_emu.py runs the original's drawing code (with its own blending, light and reflections), hud.dll (tools/hud_build.sh) is our ui.c.
Both go step by step through the same events; at chosen steps both pictures are drawn on the same background and compared in blocks of 8x8 pixels.
usage: hud_check.py DIR [NAME ...] [--png]     DIR = the folder with hud.dll; pictures (original | port | difference) go to DIR/check.  Needs build/data/ui (convert_ui.py).  exit 1 = a difference over the limit"""
import sys, os, ctypes as C; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "dc"))
from ui_emu import *; import ui_emu as U, ui_render
U.HALF = .5; HERE = os.path.abspath(sys.argv[1]); PNG = "--png" in sys.argv; WANT = [a for a in sys.argv[2:] if a[0] != "-"]; UI = os.path.join(ROOT, "build", "data", "ui")
I, F = C.c_int, C.c_float
class S_(C.Structure): _fields_ = [(k, I) for k in "time clock_mode clock_run total money money_count".split()] + [("money_t", F)] + [(k, I) for k in "fare_on fare ranking tip combo tip_kind tip_level tip_count rating cust_on cust_time cust_fast cust_slow cust_near".split()] + \
    [(k, F) for k in "cust_hx cust_hy cust_x cust_y".split()] + [("arrow_on", I), ("arrow_yaw", I), ("arrow_scale", F), ("arrow_rgb", F * 3), ("city", I), ("ndest", I), ("dest", I * 4), ("party", I), ("board", I), ("dist", F * 4)] + \
    [(k, I) for k in "chosen reached hard dest_key gear speed".split()] + [("sun", F * 3), ("sun_amb", F * 3), ("sun_dif", F * 3), ("warn", I), ("msg", I), ("cls", I)]
os.add_dll_directory(HERE); lib = C.CDLL(os.path.join(HERE, "hud.dll")); lib.hud_size.restype = C.c_size_t; assert lib.hud_size() == C.sizeof(S_), "hud_state_t changed"
for k, n in enumerate(("hud.pak", "over.pak")): assert lib.ui_load_file(k, os.path.join(UI, n).encode()), n
PAL = (C.c_uint32 * 1024).in_dll(lib, "pal"); VR = (C.c_uint8 * (8 << 20)).in_dll(lib, "vram")
SUN = (.75, .9, .7, (.28, .7071, .649)); BG = np.zeros((480, 640, 3)); BG[:] = (.35, .45, .55); BG[:, ::2] += .0; BG[240:] = (.75, .72, .6)        # two backgrounds, dark and bright: the blending shows
def state(**k):
    s = S_(time=2700, total=0, tip_kind=-1, rating=-1, gear=1, speed=-1, clock_run=0); s.sun[:] = SUN[3]; s.sun_amb[:], s.sun_dif[:] = [SUN[0]] * 3, [SUN[1]] * 3
    for a, v in k.items():
        if isinstance(v, (list, tuple)): getattr(s, a)[:len(v)] = v
        else: setattr(s, a, v)
    return s
def port(s, step=True):
    if step: lib.hud_step(C.byref(s))
    lib.hud_begin(); lib.hud_draw(C.byref(s)); n = lib.hud_end();
    buf = C.string_at(lib.host_ta(), n); im, _, _ = ui_render.render(struct.pack("<I", n) + buf + bytes(PAL) + bytes(VR), (BG * 255)); return np.asarray(im).astype(float)
def original(S, L):
    fb = np.zeros((480, 640, 4)); fb[..., :3] = BG; zb = np.zeros((480, 640))
    for o in L: draw3d(fb, zb, dict(o, alpha=o["alpha"] & 255, light=None if o["light"] == "camera" else SUN))
    for s in S:
        if s["i"] >= 0: draw2d(fb, s); continue
        im = EXTRA[s["tex"]]; n = im.shape[0]; u0, v0, u1, v1 = s["uv"]; c = np.array([s["c2"] >> k & 255 for k in (16, 8, 0)]) / 255          # a photo: outside of it the colour of the border
        X, Y = np.meshgrid(np.arange(s["w"]), np.arange(s["h"])); u = (u0 + (u1 - u0) * X / s["w"]) * n; v = (v0 + (v1 - v0) * Y / s["h"]) * n; ok = (u >= 0) & (u < n) & (v >= 0) & (v < n); q = np.where(ok[..., None], im[np.clip(v, 0, n - 1).astype(int), np.clip(u, 0, n - 1).astype(int), :3] / 255.0, c)
        x0 = max(0, -s["x"])
        if x0 < s["w"]: fb[s["y"]:s["y"] + s["h"], s["x"] + x0:s["x"] + s["w"], :3] = q[:, x0:]
    return fb[..., :3] * 255
EXTRA = {}; bad = 0; seen = {}
lib.host_ta.restype = C.c_void_p
def begin(**k): start(); call(0x55630); lib.hud_reset(); hud_state(**k); EXTRA.clear()
def step(each=lambda: 0, **k):               # one step of the original's display: 0x56810, then the objects it made
    st.clear(); flush(); hud_state(**k); each(); call(0x56810)
    for p in list(order):
        if p in order: st.clear(); call(L4(p + 0x14), p)
    return flush()
def soft(a):                                  # the original's sprites lie half a pixel off their texels (0x100d80 adds .53125), ours on them: a 3x3 mean takes that out
    p = np.pad(a, ((1, 1), (1, 1), (0, 0)), 'edge'); return sum(p[y:y + 480, x:x + 640] for y in range(3) for x in range(3)) / 9
def compare(name, f, rec, s, limit=34, step_port=True, box=None):
    """rec = what the original drew. A block may differ by `limit` of 255 on average: edges of pictures fall between pixels on both sides."""
    report(name, f, original(*rec), port(s, step_port), limit, box)
def report(name, f, a, b, limit, box=None):
    global bad; d = np.abs(soft(a) - soft(b)).mean(2)
    if box: m = np.zeros_like(d); m[box[1]:box[3], box[0]:box[2]] = 1; d = d * m
    q = d.reshape(60, 8, 80, 8).mean((1, 3)); y, x = np.unravel_index(q.argmax(), q.shape); used = np.abs(a / 255 - BG).max(2) > .02; ok = q.max() <= limit; bad += not ok; r = seen.setdefault(name, [0, 0.0, 0.0, 0]); r[0] += 1; r[1] = max(r[1], q.max()); r[2] = max(r[2], d[used].mean() if used.any() else 0); r[3] += not ok
    if not ok or PNG: print(f"{'  ' if ok else 'NO'} {name} step {f}: worst block {q.max():.0f} at ({x * 8},{y * 8}), mean over the picture {d[used].mean() if used.any() else 0:.1f}")
    if not ok or PNG: os.makedirs(os.path.join(HERE, "check"), exist_ok=True); Image.fromarray(np.concatenate([a, b, np.repeat(d[..., None], 3, 2) * 2], 1).clip(0, 255).astype(np.uint8)).save(os.path.join(HERE, "check", f"{name}_{f:03d}.png"))
SC = {}
def scenario(f): SC[f.__name__] = f; return f
def skip(n, s):
    for _ in range(n): lib.hud_step(C.byref(s))
BASE = 70                                     # after this many steps the meter has come in
def settle(**k):
    begin(**k); s = state(time=k.get("time", 2700), total=k.get("total", 0), gear=k.get("gear", 1), clock_mode=int(k.get("mode", 0) > 0))
    for _ in range(BASE): rec = step(**k)
    skip(BASE, s); return s, rec
@scenario
def intro():                                  # the meter and the gear come in
    begin(total=1234567); s = state(total=1234567)
    for f in range(130):
        r = step(total=1234567)
        if f in (10, 25, 35, 45, 59, 62, 129): compare("intro", f, r, s, limit=90)          # the black back plate lies deeper than the face; ours turns with the face
        else: skip(1, s)
@scenario
def seconds():                                # the clock of the normal rules, 1 to 4 digits, the change to red and the blinking
    for t in (0, 59, 599, 660, 3599, 5999, 6000, 7380, 59999, 90000):
        s, r = settle(time=t); compare("seconds", t, step(time=t), s)
    s, _ = settle(time=640)
    for t in range(639, 0, -1):
        s.time = t; s.clock_run = 1; r = step(lambda: S4(0x2bb320, 1), time=t)
        if t in (605, 599, 597, 594, 590, 586, 575, 550, 549, 365, 351, 350, 341, 340, 335, 179, 176, 175, 174, 173, 170, 3): compare("seconds_low", t, r, s)
        else: skip(1, s)
@scenario
def clock():                                  # 3, 5 and 10 minutes
    for t in (0, 30, 610, 3599, 3600, 10800, 17999, 35999, 36000, 59000): s, r = settle(time=t, mode=1); compare("clock", t, step(time=t, mode=1), s)
    s, _ = settle(time=640, mode=1)
    for t in range(639, 0, -1):
        s.time = t; s.clock_run = 1; r = step(lambda: S4(0x2bb320, 1), time=t, mode=1)
        if t in (605, 594, 575, 549, 341, 176, 173): compare("clock_low", t, r, s)
        else: skip(1, s)
@scenario
def rating():                                 # twice in a row: the second plate keeps the blending of the first word
    for mode in (0, 1):
        s, _ = settle(mode=mode)
        for rate in (2, 1, 0, -1):
            for f in range(168):
                s.rating = (rate if rate >= 0 else -2) if f == 0 else -1; r = step((lambda: call(0x53a70, rate & 0xffffffff)) if f == 0 else lambda: 0, mode=mode)
                if f in (0, 1, 3, 8, 15, 16, 31, 32, 33, 35, 38, 40, 60, 152, 153, 155, 160, 163, 164) and (mode == 0 or f in (32, 60)): compare("rating", (rate + 1) * 1000 + mode * 5000 + f, r, s, limit=55)          # 16 colours a picture
                else: skip(1, s)
@scenario
def tips():                                   # both sides draw the coins' speed from the same row of random numbers
    mem[0x8c0000:0x8c0100] = bytes(0x100)
    for n, level, combo, kind in ((1, 1, 1, 0), (1, 2, 2, 1), (3, 3, 9, 2), (2, 4, 12, 3), (4, 1, 99, 3), (1, 1, 5, 3)):
        s, _ = settle()
        for g in range(2 if kind == 3 else 1):        # the same word again does not slide
            for f in range(100):
                def go():
                    S4(0x2d3548, 0x8c0000); S4(0x8c0020, n); S4(0x2ba370, 1); S4(0x2bb160, combo - 1); call(0x553c0, kind, level)
                r = step(go if f == 0 else lambda: 0)
                s.tip = min(99, combo) * level * 25 if f == 0 else 0; s.combo = combo; s.tip_kind = kind; s.tip_level = level; s.tip_count = n
                if f in (0, 1, 2, 5, 12, 20, 30, 40, 79, 81, 83, 84) and (g == 0 or f < 6): compare("tips", kind * 1000 + combo * 10000 + g * 500 + f, r, s)
                else: skip(1, s)
                if f == (30 if g == 0 and kind == 3 else 99): break
@scenario
def money():                                  # the three boards: opening, fare, the money flying to the meter, the total rolling, closing (0x556a0 runs its own states)
    for total, fare, rank in ((999, 1550, 3), (9876543, 204075, 21), (99999000, 123456, 11)):
        s, _ = settle(total=total, rank=rank); s.total = total; s.ranking = rank; seen_ = {}
        for f in range(330):
            def go():
                if f == 0: S4(0x2bb208, 5); mem[0x2bb158:0x2bb15c] = bytes(4); S4(0x2bb34c, 0)
                if f == 130: S4(0x2bb208, 9); S4(0x2bb210, 0); mem[0x2bb158:0x2bb15c] = bytes(4)
            if f == 0: total_, fare_ = total, fare
            r = step(go, total=total_, fare=fare_, rank=rank); rank = L4(0x1cb4d0); total_, fare_ = L4(0x2bb340), L4(0x2bb344); m = L4(0x2bb208); c = L4(0x2bb210)
            s.total, s.fare, s.money, s.ranking = total_, fare_, m, L4(0x1cb4d0); s.money_count = c - 1 if m >= 9 else 0; s.money_t = LF(0x2bb158); s.fare_on = m in (2, 3, 6, 7, 8, 9, 10); k = seen_.setdefault(m, f)
            if f - k in (0, 1, 2, 5, 9, 14) or f % 23 == 0: compare("money", total % 1000 * 1000 + f, r, s, limit=40)
            else: skip(1, s)
        print("   states", seen_)
@scenario
def gear():
    for g in (1, 0): s, r = settle(gear=g); compare("gear", g, step(gear=g), s)
@scenario
def messages():
    for msg, fn, at in (("TIMEUP", lambda: call(0x56790), 0), ("GAMEOVER", lambda: call(0x552b0), 0), ("HERE", lambda: call(0x54f90, 0x28, 0), 0), ("READY", lambda: call(0x54f90, 0x50, 1), 0)):
        s, _ = settle(); ids = {"HERE": 1, "WE": 2, "READY": 3, "GO": 4, "TIMEUP": 5, "GAMEOVER": 6}; cur = msg; t = 0
        for f in range({"TIMEUP": 60, "GAMEOVER": 70, "HERE": 101, "READY": 40}[msg]):
            r = step(fn if f == 0 else lambda: 0)
            if msg == "HERE": cur = "HERE" if f < 26 else "WE" if f < 40 else "GO" if f < 100 else ""
            s.msg = ids.get(cur, 0)
            if f in (0, 1, 2, 3, 4, 6, 9, 14, 20, 25, 26, 28, 32, 39, 40, 41, 50, 60, 69, 80, 95, 99, 100): compare("message_" + msg, f, r, s, limit=45)
            else: skip(1, s)
@scenario
def classes():                                # 0x54cc0 of all nine
    for k in range(9):
        s, _ = settle(); s.cls = k; s.msg = 7; S4(0x2ba38c, 0); S4(0x2bb238, k); S4(0x2bb23c, 16 if k < 2 else 8)
        for f in range(18): compare("classes", k * 100 + f, step(lambda: call(0x54cc0)), s, limit=80)          # thin lines, half a pixel
@scenario
def signs():                                  # each function draws its sign while it is called; the blinking (27 of 32 steps) is the caller's, viewer.c
    for fn, w in ((0x53f90, 1), (0x54020, 2), (0x540b0, 3), (0x54140, 4)):
        s, _ = settle(); s.warn = w; compare("signs", w, step(lambda: call(fn)), s, 45)
@scenario
def hard():
    for h in (1, 2, 3): s, _ = settle(); s.hard = h; compare("hard", h, step(lambda: (S4(0x2c16d8, h & 1), S4(0x2bb398, h >> 1))), s)
@scenario
def photos():                                 # 0x5b180 with the events of 0x5afe0: get in, drive off, order changes, hidden after 180 steps, button, arrival, second arrival
    import convert_ui as K
    d = open(os.path.join(MED, "landmark_ac.bin"), "rb").read(); L = open(os.path.join(UI, "land_ac.bin"), "rb").read()
    for ids in ([3], [3, 17, 9], [30, 4], [5, 6, 7, 8]):
        s, _ = settle(); call(0x5af40); EXTRA.clear(); n = len(ids); dist = [4500., 1200., 15000., 99990.][:n]; left = list(range(n)); S4(0x2ba394, 0)
        for i, k in enumerate(ids):
            lib.hud_landmark(i, k, L[6144 * k:6144 * k + 6144]); a = d[10240 * k:10240 * k + 10240]; EXTRA[0xa00000 + i] = K.dxt1(a[8192:], 64, 64); EXTRA[0xb00000 + i] = K.dxt1(a[:8192], 128, 128)
            S4(0x2c1790 + 20 * i, 0xa00000 + i); S2(0x2c1790 + 20 * i + 12, 64); S2(0x2c1790 + 20 * i + 14, 64)
        S4(0x2c17e0, 0xb00000); S2(0x2c17ec, 128); S2(0x2c17ee, 128); s.party = n; s.city = 0; s.board = 1; end = 800 if n > 1 else 560
        for f in range(end):
            key = 300 <= f < 303 or 360 <= f < 420
            def go():
                nonlocal left
                if f == 0: [call(0x5b070, k, i) for i, k in enumerate(ids)]; call(0x5b060, n); S4(0x2c178c, 1); call(0x5afe0, 0)
                if f == 60: call(0x5afe0, 1); s.board = 0
                if f in (500, 660) and left: s.chosen, s.reached = 1, ids[left[0]]; call(0x5b0a0, left[0]); call(0x5afe0, 2); left = left[1:]
                if f in (560, 720): s.chosen = 0; call(0x5afe0, 4)
                S2(0x2ba280, key and f in (300, 360)); S2(0x2ba282, f in (303, 420)); S2(0x2ba27e, key); S4(0x2c178c, 1)
                for i in range(n): call(0x5b090, dist[i], i)
                call(0x5b180)
            if f == 100 and n > 1: dist[0], dist[1] = 900., 2500.
            dist = [q - 3 for q in dist]; r = step(go); s.dest_key = key; s.ndest = len(left)
            for j, i in enumerate(left): s.dest[j] = ids[i]; s.dist[j] = dist[i]
            if f in (1, 3, 7, 8, 9, 60, 99, 101, 105, 110, 239, 240, 245, 250, 301, 305, 330, 365, 419, 422, 425, 501, 510, 516, 530, 545, 561, 575, 585, 600, 670, 690, 730, 760): compare("photos", n * 1000 + f, r, s)
            else: skip(1, s)
@scenario
def arrow():                                  # 0x59180 for Crazy X (0x66671, 0x66abe) as for the cities: place, size, colour, light; the text of the goal lies over it
    hooks[0x587d0] = nul(0); hooks[0x54020] = nul(0); hooks[0x54140] = nul(0); hooks[0x540b0] = nul(0)
    for n, (dist, cam) in enumerate(((3000., 0), (1500., 70), (900., 200), (300., 310), (1900., 20))):
        for rel in range(0, 360, 45):
            s, _ = settle(); S4(0x1cb4c8, 1); h = math.radians(cam); f = np.array([math.sin(h) * .98, -.199, math.cos(h) * .98]); r_ = np.cross(f, [0, 1, 0]); r_ /= np.linalg.norm(r_); V = np.eye(4); V[:3, 0] = r_; V[:3, 1] = np.cross(r_, f); V[:3, 2] = -f; put(0x8b0000 + 0x105590, V)
            yaw = int((cam + rel) / 360 * 65536) & 0xffff; S4(0x2c16dc, 0); s.arrow_yaw = rel * 65536 // 360; s.ndest = 0
            def go(): b = 0x8a0000 + 0xf000; mem[b:b+64] = bytes(64); call(0x59180, yaw, dist, 0)
            r = step(go); o = [q for q in r[1] if q["id"] == 164][0]; s.arrow_on = 1; s.arrow_scale = float(np.linalg.norm(o["world"][0, :3])); lib.hud_arrow_color(F(dist), s.arrow_rgb); compare("arrow", n * 1000 + rel, r, s, limit=55)
            lib.hud_begin(); lib.hud_draw(C.byref(s)); z = np.frombuffer(C.string_at(lib.host_ta(), lib.hud_end()), "<f4").reshape(-1, 8); k = np.frombuffer(z.tobytes(), "<u4").reshape(-1, 8)[:, 0] >> 29 == 7; z = z[k, 3]; assert (z < 900).sum() > 8 and not ((z >= 900) & (z < 990)).any(), "the arrow must lie behind the text of the goal (ending.c begins at 900)"
@scenario
def customer():                               # 0x98290 (flight from the hip to the head, following, pulse, colours) and 0x52430 (one to three figures). The projection is handed through: points are given on the screen
    def h(a): mem[a(1):a(1)+12] = struct.pack("<3I", a(4), a(5), a(6)); r[0] = a(1)
    hooks[0x72260] = h; O = 0x8a0000 + 0xe000
    for n, (time0, fast, slow, at) in enumerate(((7300, 6000, 5000, (300, 200)), (1260, 900, 640, (420, 260)), (500, 300, 240, (150, 300)), (400, 350, 300, (590, 60)))):
        s, _ = settle(); s.cust_fast, s.cust_slow = fast, slow; S4(0x2bb370, fast); S4(0x2bb36c, slow); S4(0x2bb220, 0); call(0x98200)
        s.cust_on = s.cust_near = 0; call(0x98290, O)
        for f in range(620 if n else 260):
            left = time0 - f * (1 if n else 6); x, y = at[0] + 30 * math.sin(f / 40), at[1] + 12 * math.cos(f / 25); mem[O + 0x40:O + 0x58] = struct.pack("<6f", x, y, 1, x - 60, y + 90, 1)
            q = step(lambda: call(0x98290, O), cust=left); s.cust_on = s.cust_near = 1; s.cust_time = left; s.cust_x, s.cust_y, s.cust_hx, s.cust_hy = x, y, x - 60, y + 90
            if left < -30: break
            if f < 40 and f % 3 == 0 or f % 23 == 0 or -12 < left < 12: compare("customer", n * 1000 + f, q, s, limit=50)
            else: skip(1, s)
@scenario
def coins():                                  # 0x97ca0: the sign over a waiting customer; colour and light, turn, size with somebody aboard, flat ring from 450 on
    O = 0x8a0000 + 0xe000; hooks[0xa75e0] = lambda a: setattr(St, "world", mtx(L4(0x2bb300) + (L4(L4(0x2bb300) + 0x840) + 1) * 64)) or 4; foc = 320 / math.tan(math.radians(30))
    lib.fx_coin.argtypes = [C.c_void_p, I, C.c_uint32, C.c_uint32, F]; col = ((1, 0, 0), (1, .4, 0), (1, 1, 0), (.7, 1, .1), (0, 1, .35), (.1, .2, 1), (.4, .9, 1))
    for n, (dist, h) in enumerate(((150, 30), (150, 200), (300, 100), (600, 300))):
        for k, turn in enumerate((0, 0x1800, 0x3800, 0x6000, 0x9000, 0xc800, 0xf000)):
            settle(); flush(); c = col[k]; h_ = math.radians(h); f = np.array([math.sin(h_) * .98, -.199, math.cos(h_) * .98]); x = np.cross(f, [0, 1, 0]); x /= np.linalg.norm(x); u = np.cross(x, f); eye = -f * dist + [0, 60, 0]
            V = np.eye(4); V[:3, 0] = x; V[:3, 1] = u; V[:3, 2] = -f; V[3, :3] = -eye @ V[:3, :3]; put(0x8b0000 + 0x105590, V); St.view = V; aboard = k % 2
            SF(0x21a0dc, eye[0]); SF(0x21a0e0, eye[1]); SF(0x21a0e4, eye[2]); S4(0x1cbb48, 1); S4(0x21c87c, aboard); mem[O:O+128] = bytes(128); S4(O + 0x78, 0x40); mem[O+0x64:O+0x70] = struct.pack("<3f", *c); mem[O+0x58:O+0x64] = struct.pack("<3f", 0, 20, 0); SF(O + 0x34, 40.0); S4(O + 0x3c, turn); S4(O + 0x20, k % 4 + 1)
            St.world = np.eye(4); st.clear(); call(0x97ca0, esi=O); _, L = flush(); W = np.eye(4); fb = np.zeros((480, 640, 4)); fb[..., :3] = BG; zb = np.zeros((480, 640))
            for q in L:
                w = q["world"] if q["id"] in (0x2e, 0x2f, 0x30, 0x31) else q["world"] @ V
                draw3d(fb, zb, dict(q, world=w - np.array([[0]*4]*3 + [[0, 0, -1, 0]]), proj=[60, 1.33333, .1, 1e4], light=None))              # the camera's own matrix: w = -z, without the 1 of the display's
            a = fb[..., :3] * 255; M = np.zeros((4, 4)); M[:3, 0] = x * foc + f * 320; M[:3, 1] = -u * foc + f * 240; M[:3, 2] = 0; M[:3, 3] = f; M[3] = -eye @ M[:3]; M[3, 2] = 1; f3 = F * 3
            lib.fx_begin((F * 16)(*M.ravel()), f3(*eye), f3(*x), f3(*u)); lib.fx_coin(f3(0, 60, 0), k % 4 + 1, sum(int(v * 255) << s_ for v, s_ in zip(c, (16, 8, 0))), turn, .5 if aboard else 1)
            m = lib.fx_now(20000); buf = C.string_at(lib.host_ta(), m); im, _, _ = ui_render.render(struct.pack("<I", m) + buf + bytes(PAL) + bytes(VR), BG * 255); b = np.asarray(im).astype(float); report("coins", n * 100 + k, a, b, 25)
if __name__ == "__main__":
    for n, f in SC.items():
        if not WANT or n in WANT: f()
    for n, r in seen.items(): print(f"{n:18s} {r[0]:3d} pictures, worst block {r[1]:4.0f}, worst mean {r[2]:5.1f} of 255{'' if not r[3] else '   DIFFERENT in %d' % r[3]}")
    sys.exit(bad > 0)
