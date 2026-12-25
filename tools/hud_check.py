"""The whole display of a drive, the original against the port: ui_emu.py runs the original's drawing code (with its own blending, light and reflections), hud.dll (tools/hud_build.sh) is our ui.c.
Both go step by step through the same events; at chosen steps both pictures are drawn on the same background and compared in blocks of 8x8 pixels.
usage: hud_check.py DIR [NAME ...] [--png]     DIR = the folder with hud.dll; pictures (original | port | difference) go to DIR/check.  Needs build/data/ui (convert_ui.py).  exit 1 = a difference over the limit"""
import sys, os, ctypes as C; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "dc"))
from ui_emu import *; import ui_emu as U, ui_render
HERE = os.path.abspath(sys.argv[1]); PNG = "--png" in sys.argv; WANT = [a for a in sys.argv[2:] if a[0] != "-"]; UI = os.path.join(ROOT, "build", "data", "ui")
I, F = C.c_int, C.c_float
class S_(C.Structure): _fields_ = [(k, I) for k in "time clock_mode clock_run total money money_count".split()] + [("money_t", F)] + [(k, I) for k in "fare_on fare ranking tip combo tip_kind tip_level tip_count rating cust_on cust_time cust_fast cust_slow cust_near".split()] + \
    [(k, F) for k in "cust_hx cust_hy cust_x cust_y".split()] + [("arrow_on", I), ("arrow_yaw", I), ("arrow_scale", F), ("arrow_rgb", F * 3), ("city", I), ("ndest", I), ("dest", I * 4), ("party", I), ("board", I), ("dist", F * 4)] + \
    [(k, I) for k in "chosen reached hard dest_key gear speed".split()] + [("sun", F * 3), ("sun_amb", F), ("sun_dif", F), ("warn", I), ("msg", I), ("cls", I)]
os.add_dll_directory(HERE); lib = C.CDLL(os.path.join(HERE, "hud.dll")); lib.hud_size.restype = C.c_size_t; assert lib.hud_size() == C.sizeof(S_), "hud_state_t changed"
for k, n in enumerate(("hud.pak", "over.pak")): assert lib.ui_load_file(k, os.path.join(UI, n).encode()), n
PAL = (C.c_uint32 * 1024).in_dll(lib, "pal"); VR = (C.c_uint8 * (8 << 20)).in_dll(lib, "vram")
SUN = (.75, .9, .7, (.28, .7071, .649)); BG = np.zeros((480, 640, 3)); BG[:] = (.35, .45, .55); BG[:, ::2] += .0; BG[240:] = (.75, .72, .6)        # two backgrounds, dark and bright: the blending shows
def state(**k):
    s = S_(time=2700, total=0, tip_kind=-1, rating=-1, gear=1, speed=-1, clock_run=0); s.sun[:] = SUN[3]; s.sun_amb, s.sun_dif = SUN[:2]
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
    for s in S: draw2d(fb, s, EXTRA.get(s["tex"]) if s["i"] < 0 else None)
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
    global bad
    a = original(*rec); b = port(s, step_port); d = np.abs(soft(a) - soft(b)).mean(2)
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
def messages():
    for msg, fn, at in (("TIMEUP", lambda: call(0x56790), 0), ("GAMEOVER", lambda: call(0x552b0), 0), ("HERE", lambda: call(0x54f90, 0x28, 0), 0), ("READY", lambda: call(0x54f90, 0x50, 1), 0)):
        s, _ = settle(); ids = {"HERE": 1, "WE": 2, "READY": 3, "GO": 4, "TIMEUP": 5, "GAMEOVER": 6}; cur = msg; t = 0
        for f in range({"TIMEUP": 60, "GAMEOVER": 70, "HERE": 101, "READY": 40}[msg]):
            r = step(fn if f == 0 else lambda: 0)
            if msg == "HERE": cur = "HERE" if f < 26 else "WE" if f < 40 else "GO" if f < 100 else ""
            s.msg = ids.get(cur, 0)
            if f in (0, 1, 2, 3, 4, 6, 9, 14, 20, 25, 26, 28, 32, 39, 40, 41, 50, 60, 69, 80, 95, 99, 100): compare("message_" + msg, f, r, s, limit=45)
            else: skip(1, s)
if __name__ == "__main__":
    for n, f in SC.items():
        if not WANT or n in WANT: f()
    for n, r in seen.items(): print(f"{n:18s} {r[0]:3d} pictures, worst block {r[1]:4.0f}, worst mean {r[2]:5.1f} of 255{'' if not r[3] else '   DIFFERENT in %d' % r[3]}")
    sys.exit(bad > 0)
