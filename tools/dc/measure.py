"""The measuring run of diag.c (title screen, L+R+right): its places, what the model predicts for them, and the report of what the console sent. docs/DIAG.md
measure.py make                     writes src/dc/measure_data.h again (places and lines of text below; predictions of places that did not move are kept). Needs Pillow
measure.py predict LOG              takes the predictions out of the log of tools/hw/predict.sh into src/dc/measure_data.h
measure.py report PHOTO|TEXT.txt|-  the QR code of the result page (a photo of the TV, or the letters a phone read from it) -> report in Japanese. For photos as read_qr.py: opencv-python-headless or zxing-cpp
                                    --table FILE: the measure_data.h of that version, when the source has moved on"""
import sys, os, re, struct, zlib
HERE = os.path.dirname(os.path.abspath(__file__)); DATA = os.path.join(HERE, "..", "..", "src", "dc", "measure_data.h")
VERSION = "A"                               # 1: one digit for all PVR errors together; 2: four for each of the six kinds; 3: bits, errors of every place, the tries; 4: the jump of the clock; 5: the two modules of the video memory, how full the buffers were; 6: late pictures counted one by one, false alarms of the tile lists, where errors came, pictures while playing; 7: the test of 0x0200 in place of the tries, pictures and fullest tile of every error, late = the screen turned without a new picture; 8: failed commands of the drive in place of that test; 9: what 0x0200 does to the picture (cache_test()); errors of a place only yes or no, two long pictures. All can be read
TESTED = ()                                 # none since version 7; after the places of these cities: the one with the most PVR errors, drawn in four ways (T_VAR of diag.c). 6 s each
# name, city or -1, stage number or -1, steps until the car is free; then x y z, direction x z. The heaviest places of the sweeps of docs/SPEED.md (processor) and docs/GPU.md (the last one of every city; 1-A = the bottom of the valley)
LEGS = [
    ("SA", 2, -1, 330, [(-3201.3, 6.9, -4906.2, -.5, .866), (-2678.4, .5, -5334.9, 0, 1), (-6650, -208, -2624, 1, 0), (-2510.8, .5, 6655.3, 1, 0), (-5341.1, -200.6, 3411.8, .7071, .7071), (-2987.58, -199, 6693.45, .992, .126)]),
    ("AC", 0, -1, 330, [(12506.9, -1128, 4927.5, .9872, -.1592), (14059, -1200, 5121.5, -.0067, 1), (13336, -1198, 6183.7, .1546, -.988), (-11628.4, -655, -7683.1, .4466, -.8948), (-3051.1, 1451.47, 1356.45, -.998, -.058)]),
    ("LV", 1, -1, 330, [(1592.6, .5, -9532.4, .0434, .9991), (150, .5, 1167.2, .5477, .8367), (-180.8, 38.5, 5232.1, .6341, -.7733), (4181.1, 0, -12160.6, .8906, .4549), (-636.4, -7, -3184.7, .526, -.851)]),
    ("1-F", -1, 5, 200, [(-875.78, 1, -1067.32, .76, .65), (-276.99, 1, -5634.01, .2, -.98), (34.82, 1, -4889.05, .96, .28)]),
    ("1-A", -1, 0, 200, [(-2981.6, -11499, -10188.67, .84, -.54), (2960.27, -11499, -16697.54, -.96, -.28), (-3228.23, -11499, -24273.84, .6, .8)]),
    ("2-I", -1, 20, 200, [(6501.07, -1999, -3172.28, -.82, .57), (-104.71, -1999, 7168.92, -.13, -.99), (-5602.41, -1999, -4011.93, .7, .72), (2261.378, 16.258, 1211.341, 0.1262, -0.992)]),
    ("1-C", -1, 2, 200, [(70.949, 2.26, -104.212, 0.756, -0.6546)]),
    ("1-H", -1, 7, 200, [(25.756, 40.62, 129.379, 0.6031, 0.7977)]),
    ("3-B", -1, 23, 200, [(234.807, 3.973, -2090.49, -0.3226, -0.9465), (234.807, 3.973, -2090.49, -0.3226, -0.9465)]),
]
# places where the car does not drive but hangs in one picture of a recorded drive (tools/clear/runs, step of that drive), with the camera and the clock of the scenery of that picture:
# (name, number of the place in LEGS) -> x y z, pitch yaw roll (65536 = a turn), four springs, on the ground, eye x y z, target x y z, roll of the camera, clock in 1/60 s
HOLD = {
    ("2-I", 3): (2261.378, 16.258, 1211.341, 4531, 31448, -1511, 4.6312, 4.1924, 3.5796, 3.8063, 0, 2272.436, 59.963, 1265.638, 2257.135, 13.339, 1194.195, 6.24992, 62554),  # x9, step 2561: over the edge of the course, leaves in the whole picture
    ("1-C", 0): (70.949, 2.26, -104.212, -20, 23827, -152, 1.465, 1.6661, 1.4114, 1.6008, 1, 19.776, 27.299, -48.18, 77.108, 7.513, -110.719, 6.28242, 60834),       # xd, step 841: long thin triangles
    ("1-H", 0): (25.756, 40.62, 129.379, -984, 6752, 483, 3.5097, 4.0809, 2.4684, 2.716, 0, -21.926, 52.907, 67.38, 36.412, 46.454, 143.174, .00278, 64786),          # xh, step 4793: the flames of the ring over most of the picture; the fire repeats after 60 and runs on from here
    ("3-B", 0): (234.807, 3.973, -2090.49, -1124, 36194, -1687, 2.8629, 5.1145, 0, 0, 1, 256.654, 21.278, -2027.014, 229.199, 8.874, -2106.865, 6.25835, 60198),     # xn, step 205: the start in LV. The second place of 3-B is the same, but the car drives: with the physics
}
# Japanese, English
TEXT = [
    ("RUN", "計測中です。お待ちください。  Bを長押し: 中止", "Measuring, please wait.  Hold B: stop"),
    ("PHOTO", "この画面全体を、1枚撮ってください。", "Please take one photo of the whole screen."),
    ("FAST", "結果: 速さは十分です。", "Result: fast enough."),
    ("ALMOST", "結果: ほぼ十分です。一番重い場所で、ときどき遅れます。", "Result: almost fast enough. Late now and then."),
    ("SLOW", "結果: 一番重い場所では、遅れます。", "Result: too slow in the heaviest places."),
    ("NONE", "結果: まだ何も測れていません。もう一度お願いします。", "Result: nothing measured yet. Please try again."),
    ("ERROR", "エラーの記録があります。この写真で調べられます。", "Errors were recorded. This photo tells which."),
    ("BROKEN", "途中で止めました。測れた分だけです。", "Stopped early. Only what was measured."),
    ("CARD", "カードの読み込みが、予想より遅めです。", "The card reads more slowly than expected."),
    ("BACK", "Bボタン: 戻る", "B: back"),
]
FONT = "C:/Windows/Fonts/BIZ-UDGothicB.ttc"; ROW = 21

def table(fn=DATA):                         # the header -> legs with tries, id, legs with their places
    s = open(fn, encoding="utf-8").read(); q = lambda n: re.search(r"#define %s\s+\"?(\w+)" % n, s)[1]
    legs = [[m[1], int(m[2])] for m in re.finditer(r'\{ "([\w-]+)", -?\d+, -?\d+, \d+, (\d+) \}', s)]
    spots = [tuple(map(float, m[1].replace("f", "").split(","))) + tuple(int(x) / 100 for x in m[2].split(",")) for m in re.finditer(r"\{ \{ ([-\d.f, ]+) \}, (\d+, \d+, \d+, \d+) \}", s)]
    n = 0
    for l in legs: l.append(spots[n:n + l[1]]); n += l[1]
    assert n == len(spots); return [i for i in range(len(legs)) if "M_TESTED" in s and int(q("M_TESTED")) >> i & 1], int(q("M_ID")), legs, s
def places(pred):                           # C text of legs and places; pred: place -> 4 numbers, 1/100 ms
    o = ["#define M_LEGS  %d" % len(LEGS), "#define M_SPOTS %d" % sum(len(l[4]) for l in LEGS), "static const struct { char name[4]; int8_t city, stage; int16_t wait; uint8_t spots; } M_LEG[M_LEGS] = {"]
    o += ['    { "%s", %d, %d, %d, %d },' % (l[0], l[1], l[2], l[3], len(l[4])) for l in LEGS]
    o += ["};", "/* where, along which way; then the model, 1/100 ms: processor mean and longest, graphics chip mean and longest */", "static const struct { float at[5]; uint16_t cpu, cpumax, gpu, gpumax; } M_SPOT[M_SPOTS] = {"]
    f = lambda v: ("%.6g" % v if "." in "%.6g" % v else "%.6g.0" % v) + "f"
    for l in LEGS: o += ["    { { %s }, %d, %d, %d, %d }," % (", ".join(map(f, p)), *pred.get(k, (0, 0, 0, 0))) for p, k in zip(l[4], keys(l[0], l[4]))]
    names = [(l[0], i) for l in LEGS for i in range(len(l[4]))]; assert set(HOLD) <= set(names), "HOLD names a place that is not there"
    o += ["};", "/* the places where the car hangs still in a recorded picture: number of the place; then DIAG_H_ of diag.h */", "#define M_HOLDS %d" % len(HOLD), "static const struct { int spot; float v[DIAG_H_N]; } M_HOLD[M_HOLDS + 1] = {"]
    o += ["    { %d, { %s } }," % (i, ", ".join(map(f, HOLD[n]))) for i, n in enumerate(names) if n in HOLD]
    o.append("};"); body = "\n".join(o)
    return "#define M_VERSION \"%s\"\n#define M_TESTED %d                               /* bits: legs with tries (diag.c, T_VAR) */\n#define M_TRIES %d\n#define M_ID    %d                             /* of the places and predictions, in every code */\n" % (VERSION, sum(1 << i for i, l in enumerate(LEGS) if l[0] in TESTED), max(len(TESTED), 2), zlib.crc32(body.encode()) % 36 ** 4) + body + "\n"
def keys(leg, P):                            # of every place: leg, x y z and direction, and how many places before it are the same (3-B: held, then driven)
    K = [(leg,) + tuple(float("%.6g" % v) for v in p[:5]) for p in P]; return [k + (K[:i].count(k),) for i, k in enumerate(K)]
def old_pred():
    if not os.path.exists(DATA): return {}
    return {k: tuple(round(x * 100) for x in p[5:]) for l in table()[2] for p, k in zip(l[2], keys(l[0], l[2]))}
ERRS = 3                                    # M_ERRS of diag.c
ROWS = 2                                    # DISC_ROWS
DISC_ERR = ("?", "ディスクが無い(1)", "ディスクが替わった(2)", "そのほか(3)", "中断(4)", "命令が無い(5)", "時間切れ(6)", "7")      # ERR_* of KallistiOS
OVERS = 2                                   # M_OVERS; 3 up to version 8
SITES = 3                                   # M_SITES
MARKS = ("わからない物(印の前)", "背景(水、空、遠くの景色)", "車", "置物(木、看板など)", "人", "街(木の葉、ガラス、柵など)", "輪、影、矢印、タイヤの跡", "水の泡と航跡", "煙と炎", "画面の字と絵")       # diag_mark() of viewer.c
VERDICT = ("試験はしていない(計測が途中で終わった)。", "絵が 0.3 秒で終わらず、試験を止めた。エラーで描画が止まった疑い。", "0200 が出ても、絵は1画素も変わらない。描画も終わった。", "メモリーが足りず、試験はしていない。", "判定できない。", "0200 が出た絵は、正しくない。本当のエラーとして直す。")
CACHE = ("小さい三角形", "大きい三角形(深い重なり)", "4枚ずつの帯"); SIZES = (160, 176, 256, 496)      # cache_test() of diag.c
# isp_test() of diag.c, only version 7, in its order; the last two words: what the shapes are
ISP = ("ばらばらの三角形", "4枚ずつの帯", "画素の無い点、ばらばら", "画素の無い点、4枚ずつの帯", "不透明の面に隠れた三角形", "不透明の面に隠れた、画素の無い点", "タイル全体の四角(1つ = 三角形2枚)", "抜き(パンチスルー)のばらばらの三角形")
def letters(L, S, T): return 8 + (324 + 31 * L + 40 * S + 95 * T + 40 * ROWS + 18 + 40 + 80 + 82 * ERRS + 20 * OVERS + 3 + 44 * SITES + 30) // 31 * 6       # of the code: legs, places, legs with tries. 483 fit into version 13
def make():
    n = letters(len(LEGS), sum(len(l[4]) for l in LEGS), len(TESTED)); assert n <= 483, "%d letters: too many places for one QR code of version 13" % n; print(n, "letters in the QR code, 483 fit")
    from PIL import Image, ImageDraw, ImageFont
    bits, pics = bytearray(), []
    for name, *two in TEXT:
        for t in two:
            size = 18; f = ImageFont.truetype(FONT, size, index=1); w = int(f.getlength(t)) + 4; assert w <= (512 - 48 if name == "RUN" else 576), (t, w)
            im = Image.new("L", (w, ROW)); ImageDraw.Draw(im).text((1, 17), t, font=f, fill=255, anchor="ls"); b = im.point(lambda v: 255 * (v > 110)).convert("1").tobytes()
            pics.append((len(bits), w, t)); bits += b
    o = "/* measure_data.h - the places of the measuring run, what the model says about them, and its lines of text as pictures (the font of the console is not asked). Made by tools/dc/measure.py: do not edit */\n"
    o += places(old_pred()) + "/* begin of the text */\nenum { " + ", ".join("M_P_" + t[0] for t in TEXT) + " };              /* each in Japanese, then in English */\n#define M_PIC_H %d\n" % ROW
    o += "static const struct { uint16_t at, w; } M_PIC[%d] = { %s };\n" % (len(pics), ", ".join("{ %d, %d }" % p[:2] for p in pics))
    o += "static const uint8_t M_BITS[%d] = {\n" % len(bits) + "\n".join("    " + ",".join(map(str, bits[i:i + 48])) + "," for i in range(0, len(bits), 48)) + "\n};\n"
    open(DATA, "w", encoding="utf-8", newline="\n").write(o); print(len(bits), "bytes of text,", sum(len(l[4]) for l in LEGS), "places")
def predict(fns):
    P = {}; names = [k for l in LEGS for k in keys(l[0], l[4])]
    for fn in fns:
        for m in re.finditer(r"MEAS spot (\d+) cpu (\d+) max (\d+) gpu (\d+) max (\d+)", open(fn, errors="replace").read()): P[names[int(m[1])]] = tuple(round(int(x) / 10) for x in m.groups()[1:])
    miss = [n for n in names if n not in P]
    if miss: sys.exit("no numbers in the log for %s" % miss)
    s = open(DATA, encoding="utf-8").read(); a, b = s.index("#define M_VERSION"), s.index("/* begin of the text */")
    open(DATA, "w", encoding="utf-8", newline="\n").write(s[:a] + places(P) + s[b:]); print(len(P), "places predicted")

# ---------------------------------------------------------------- report
PVR = ("0200 ISP のメモリー不足", "0201 帯の処理の停止", "0202 頂点バッファが一杯", "0203 タイルの表が一杯", "0204 不正なデータ", "0205 入力のあふれ")
MEAN = ("絵は正しいことが多いと考えられる(推定)", "帯の一時停止。全画面の描き方では意味がないはず(推定)", "形が欠ける。頂点バッファを広げるか、量を減らす", "形が欠ける。タイルの表の予備を広げる", "送ったデータに、チップが受け付けない物がある", "送るのが速すぎて、データが欠けた可能性がある")
def decode(t, legs, tested):
    t = re.sub(r"\s", "", t); assert t.startswith("CT3M"), "これは計測のコードではありません"
    n = 0
    for c in t[:-3]: n = (n * 37 + ord(c)) % 46649
    if n != int(t[-3:], 36): raise ValueError("文字の写し間違いがあります(検査の数が合わない)")
    if t[4] in "3456789A": return decode3(t, legs, tested)
    if t[4] not in "12": raise ValueError("コードの版が違います: %s" % t[4])
    at = 5
    def g(k):
        nonlocal at
        v = int(t[at:at + k], 36); at += k; return v
    d = {}
    y = g(1); y = [v for v in range(2020, 2056) if v % 36 == y][0]; mo, da, s = g(1), g(1), g(4); d["build"] = "%s %2d %d %02d:%02d:%02d" % ("Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split()[mo - 1], da, y, s // 3600, s // 60 % 60, s % 60)
    for k, w in (("id", 4), ("state", 1), ("cable", 1), ("region", 1), ("ja", 1), ("cards", 1), ("blocks", 2), ("packs", 1), ("secs", 2), ("boot", 2), ("seq", 3), ("seek", 3), ("seekmax", 3), ("kbs", 3), ("next", 2), ("jump", 3), ("ram", 3), ("vram", 3)): d[k] = g(w)
    d["pvr"] = [g(4) for _ in range(6)] if t[4] == "2" else None
    d["err"] = ([sum(d["pvr"])] if d["pvr"] else [g(1)]) + [g(1) for _ in range(7)]
    d["legs"] = [(g(3) * 10, g(2) * 16, g(2) * 10) for _ in legs]
    d["spots"] = [[(g(2) * .02, g(2) * .05, g(2) * .02, g(2) * .05, g(1)) for _ in l[2]] for l in legs]
    assert at == len(t) - 3, "長さが合わない"; return d
def late(m, d):                             # the code rounds down to 1/14 (up to version 2: 1/34): the share of late pictures, % from, to
    if "play" in d: return (100 * (m[4] - 1) / 90,) * 2      # counted, of 90 pictures
    k = 14 if "tries" in d else 34; c = round((m[4] - 1) * k / 34); return (100 * c // k, -(-100 * (c + 1) // k)) if c < k else (100, 100)
def late_text(m, d):
    if "play" in d: return "%d 枚" % (m[4] - 1)
    a, b = late(m, d); return "100%" if a == 100 else "%d〜%d%%" % (a, b)
RATE = lambda c: 2 ** ((c - 1) / 3) / 90 if c else 0        # m_rate() of diag.c: errors per picture
def decode3(t, legs, tested):
    body = t[5:-3]; bits = "".join("{:031b}".format(int(body[i:i + 6], 36)) for i in range(0, len(body), 6)); at = 0
    def g(k):
        nonlocal at
        v = int(bits[at:at + k], 2); at += k; return v
    def fl(): v = g(10); return (v & 63) << (v >> 6)
    y, mo, da, s = g(5) + 2020, g(4), g(5), g(17); d = {"ver": int(t[4], 36), "build": "%s %2d %d %02d:%02d:%02d" % ("Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split()[mo - 1], da, y, s // 3600, s // 60 % 60, s % 60)}
    for k, w in (("id", 21), ("state", 2), ("cable", 2), ("region", 2), ("ja", 1), ("cards", 4), ("blocks", 8), ("packs", 3), ("secs", 9), ("boot", 10), ("seq", 13), ("seek", 12), ("seekmax", 14), ("kbs", 13), ("next", 10), ("jump", 12), ("ram", 14), ("vram", 13), ("burst0", 10), ("burst1", 10), ("sound", 10)) + ((("clock", 5),) if t[4] in "456789A" else ()): d[k] = g(w)
    d["pvr"] = [fl() for _ in range(6)]; d["err"] = [sum(d["pvr"])] + [g(5) for _ in range(7)]
    d["legs"] = [(g(12) * 10, g(11) * 16, g(8) * 10) for _ in legs]; d["spots"] = []; d["rate"] = []
    for l in legs:
        d["spots"].append([]); d["rate"].append([])
        for _ in l[2]:
            a, b, c, e, n, q = g(10) * .025, g(6) * .15, g(10) * .025, g(6) * .15, g(7 if t[4] in "6789A" else 4), g(1 if t[4] in "9A" else 5)
            d["spots"][-1].append((a, a + b, c, c + e, n if t[4] in "6789A" else 1 + round((n - 1) * 34 / 14) if n else 0)); d["rate"][-1].append(RATE(q) if n else None)
    d["tries"] = []
    if t[4] in "6789A":
        if t[4] == "7": d["isp"] = [(g(5) * 16, g(5)) for _ in ISP]
        if t[4] in "89A": d["rows"] = [r for r in ((g(4), g(3), g(20), g(8), g(5)) for _ in range(ROWS)) if r[0]]
        if t[4] == "9": d["cache"] = (g(2), g(4), g(1), [(g(1), g(1)), (g(1), g(1))], g(16), [[(n, g(4), g(1), g(8) / 10 if n in (160, 496) else None) for n in SIZES] for _ in CACHE])
        if t[4] == "A": d["verdict"] = g(3); d["sites"] = [k for k in ([g(4), g(4), g(6) * 4, g(4), g(7) * 4, g(5), (g(7) - 64) * 256, (g(7) - 64) * 256] for _ in range(SITES)) if k[0]]
        d["tries"] = [(i, g(3), [(g(8) - 1, RATE(g(5)), RATE(g(5)), RATE(g(5))) for _ in WAYS6]) for i in tested]; d["vbuf"], d["opb"] = g(10) * 2048, g(8) * 1024
        d["false"], d["left"], d["us"] = fl(), g(8), g(8); k = [g(1) for _ in range(4)] + [g(8)]; d["real3"] = k[1:] if k[0] else None
        d["play"] = [(n, fl(), fl()) for n in ("AC", "LV", "SA", "クレイジーX")]; d["at"] = []
        for _ in range(ERRS):
            k = [g(3), g(4), g(5), fl(), g(8) * 4, g(8), g(8)]
            if t[4] in "789A": k += [fl(), g(9), g(9), g(8)]
            if k[0]: d["at"].append((k[0] - 1, k[1], k[2], k[3], k[4], (k[5] - 128) * 128, (k[6] - 128) * 128) + tuple(k[7:]))
        d["over"] = [k for k in ([g(5), g(5) / 4, g(5) / 4, g(5) / 4] for _ in range(OVERS if t[4] in "9A" else 3)) if k[0]]
        tested = []
    for i in tested:
        k, a, b = g(3), g(3), g(3); d["tries"].append((i, k, a, b, [(g(8) - 1, RATE(g(5)), RATE(g(5)), RATE(g(5))) for _ in WAYS]))
    if t[4] == "5": d["vbuf"], d["opb"] = g(10) * 2048, g(8) * 1024; d["swap"] = [(i, g(3), [(g(10) * .025, g(10) * .025, g(2)) for _ in range(4)]) for i in tested]
    if (at + 30) // 31 * 6 != len(body): raise ValueError("長さが合わない(--table の版が違う)")
    return d
# T_VAR of diag.c, in its order: what is shown; what is asked; answer when the errors go away with it, when they stay
WAYS = [("ふつう", None, None, None),
        ("半透明なし", "半透明の物", "半透明の物を描くと出る", "半透明の物は関係ない"),
        ("抜き(パンチスルー)なし", "抜きの物", "抜きの物を描くと出る", "抜きの物は関係ない"),
        ("半透明を並べ替えない", "半透明の自動の並べ替え(ISP の作業)", "自動の並べ替えが原因", "並べ替えは関係ない"),
        ("画面の外 1000 で切る", "画面から遠く離れた頂点", "遠い座標が原因。切れば直る", "遠い座標は関係ない"),
        ("見える距離 150 m", "形の量", "遠くの物、つまり量が関係する", "遠くの物の量は関係ない"),
        ("不透明なし", "不透明の物", "不透明の物を描くと出る", "不透明の物は関係ない"),
        ("何も描かない", "描く物の全部", "描いた物が原因(KallistiOS の手順や空のリストではない)", "何も描かなくても出る。描く物ではなく、手順か本体の側")]
# version 6
WAYS6 = ("ふつう", "半透明なし", "先に位置を戻す", "何も描かない")
STAGE = ("そのほか(起動など)", "運転", "デモ、リプレイ、結末、一時停止", "計測", "読み込み", "メニュー", "映画", "設定", "リプレイのカード画面", "結果", "ステージの結果", "お知らせ", "GAME OVER", "街を出る所")      # ERR_STAGE of diag.c
def place(k): return "" if not k else " " + (("AC", "LV", "SA")[k - 1] if k < 4 else "%d-%s" % (1 + (k - 4) // 12, "ABCDEFGHIJKL"[(k - 4) % 12]) if k < 28 else ("3-A", "3-B", "S-S")[k - 28] if k < 31 else "?")
def cache(c):                                # does 0x0200 spoil the picture? cache_test() of diag.c
    p = print; state, seen, part, C, reg, K = c; px = lambda v: "0" if not v else "1" if v == 1 else "%d〜%d" % (2 ** (v - 1), 2 ** v - 1)
    low = [k[0] for k in K]; high = [s for k in K for s in k[1:]]
    p("\n### 0200 の時、絵は正しいか\n8つのタイルに同じ枚数の半透明の三角形を置いた絵を、枚数が境より少ない4枚の絵(タイルの4分の1ずつ)と、画素で比べた。\n")
    if state != 2: p("**%s**" % ("試験はしていない(計測が途中で終わった)。" if not state else "絵が 0.3 秒で終わらず、試験を止めた。エラーで描画が止まった疑い。" if state == 1 else "メモリーが足りず、試験はしていない。"))
    elif not seen: p("**判定できない。** 三角形を1枚抜いた絵との違いが見えなかった(画素を読めていない)。")
    elif part or any(s[1] or s[2] for s in low): p("**判定できない。** 境より少ないはずの絵で、エラーか違いが出た。")
    elif not all(s[2] for s in high): p("**判定できない。** 境より多い絵の一部で、エラーが出なかった(出なかった枚数は下の表)。")
    elif any(s[1] for s in high): p("**0200 が出た絵は、正しくない。** 本当のエラーとして直す。")
    else: p("**0200 が出ても、絵は1画素も変わらない。描画も終わった。**")
    if state:
        p("\n三角形を1枚ずつ抜いた絵との違い: %s 画素(0 なら、この試験は使えない)\n\n| 置いた物 | 1つのタイルの三角形 | 0200 | 違う画素(8192 のうち) | 描く時間 ms |\n|---|---|---|---|---|" % px(seen))
        for n, k in zip(CACHE, K):
            for s, w, e, ms in k: p("| %s | %d | %s | %s | %s |" % (n, s, "出た" if e else "-", px(w), "-" if not ms else "25.5 以上" if ms > 25.4 else "%.1f" % ms))
    if state:
        if seen: p("\n見えない三角形を数えるか(160 枚に 336 枚足した絵。0200 が出なければ、数えない): " + "、".join("%s = %s%s" % (n, "**数える**" if e else "数えない", "、**絵が変わった**" if w else "") for n, (e, w) in zip(("小さすぎて捨てる物", "裏向きで捨てる物"), C)))
        p("\nFPU_CULL_VAL(捨てる小ささの境、0x005F8078): %g(上の16ビットから。1 とみて模型を作った)" % struct.unpack(">f", struct.pack(">HH", reg, 0)))
def errors6(d, legs):
    p = print; real = sum(d["pvr"]); about = lambda n: "%s%d" % ("約 " if n > 63 else "", n)
    p("\n## 描画のエラー\n- **本物: %s**(電源を入れてから)" % (about(real) + " 回" if real else "なし"))
    p("- 害のない知らせ(0203。タイルの表の置き場を、上の 4 MB から下の 4 MB へ替えた直後): %s 回。替えた回数との差 %s、替えてから割り込みまで最長 %s マイクロ秒" % (about(d["false"]), "247 以上" if d["left"] == 255 else "8 以上(知らせの方が多い)" if not d["left"] else "%+d" % (d["left"] - 8), "255 以上" if d["us"] == 255 else d["us"]))
    W = [t[2] for t in d["tries"] if t[2][0][0] >= 0 and t[2][2][0] >= 0]
    if d["ver"] < 7: p("- 確かめ(「先に位置を戻す」描き方で、知らせが消えるか): " + ("試していない" if not W else "**消えた。置き場を替える手順が原因と確かめられた**" if all(w[0][1] > .3 and w[2][1] == 0 for w in W) else "ふつうの描き方で、知らせが出ていない。比べられない" if any(w[0][1] <= .3 for w in W) else "**消えない。説明が間違っている**"))
    if d["left"] == 255 and not d["false"]: p("- **害のない知らせが1回も無い。0203 の説明が間違っているか、もう出ていない。** 下の本物の 0203 を見る。")
    if d["real3"]: p("- **説明できない 0203**、初めの1回: %sの 4 MB、置き場を替えた%s、前の絵の表は%s、表の初めから %d KB" % ("下" if d["real3"][0] else "上", "直後" if d["real3"][1] else "直後ではない", "一杯だった" if d["real3"][2] else "一杯ではない", d["real3"][3]))
    if d["at"]:
        p("\n| 本物のエラーが出た所(初めの1回の所、続けて多い順) | 種類 | 回数 | 初めの時刻(電源から) | 位置 x、z |\n|---|---|---|---|---|")
        for k, st, pl, n, sec, x, z, *_ in d["at"]: p("| %s%s | %s | %s | %s | %s |" % (STAGE[st] if st < len(STAGE) else "?", place(pl), PVR[k], about(n), "1020 秒以後" if sec == 1020 else "約 %d 秒" % sec, "%d、%d" % (x, z) if pl else "-"))
        rest = real - sum(a[3] for a in d["at"])
        if rest > real * .05: p("\nこの表に無い所で、ほかに約 %d 回。" % rest)
    V = [("%s %d" % (l[0], i + 1), q) for l, r in zip(legs, d["rate"]) for i, q in enumerate(r) if q]
    p("\n- 計測の場所での本物%s: " % ("" if d["ver"] > 8 else "(1コマあたり)") + ("、".join(v[0] if d["ver"] > 8 else "%s %.2f" % v for v in V) if V else "なし"))
    if d["ver"] > 6 and d["at"]:
        p("\n| 出た所 | 出たコマ | 初めの1回の時、半透明の三角形が一番多かったタイル(左から、上から) | 三角形 | 帯のかけら |\n|---|---|---|---|---|")
        for k, st, pl, n, sec, x, z, pics, tile, tris, pcs in d["at"]: p("| %s%s | %s | %d、%d | %s | %s |" % (STAGE[st] if st < len(STAGE) else "?", place(pl), about(pics), tile % 20, tile // 20, "511 以上" if tris == 511 else tris, "255 以上" if pcs == 255 else pcs))
    if "sites" in d:
        p("\n### 0200 を出した絵\n一番混んだタイルの中身。1秒に1回まで、電源を入れてから12回まで調べる。\n")
        if not d["sites"]: p("記録なし(0200 が出ていないか、印の無い場面)。")
        else:
            p("| 一番多い物 | その三角形 | 次に多い物 | 全部の三角形 | 場所 | カメラの位置 x、z | 調べた回数 |\n|---|---|---|---|---|---|---|")
            for n, k, a, k2, t, pl, x, z in d["sites"]: p("| **%s** | 約 %d%s | %s | 約 %d%s | %s | %d、%d | %d%s |" % (MARKS[k] if k < len(MARKS) else "?", a, " 以上" if a == 252 else "", MARKS[k2] if k2 else "-", t, " 以上" if t == 508 else "", place(pl).strip() or "-", x, z, n, " 以上" if n == 15 else ""))
        p("\n### 0200 の時、絵は正しいか\n**%s**(試験の細かい数は、版9のコードまで)" % VERDICT[min(d["verdict"], 5)])
    if "cache" in d: cache(d["cache"])
    if "isp" in d:
        p("\n### 0200 の試験\n1つのタイルに 16、32 … 496 枚の三角形を置いた31枚の絵。初めて出た枚数と、出た絵の数。エラーは1枚後の絵で数えられていたので、直してある(この試験の待ち方は、描き始めまでしか待たない)。\n\n| 置いた物 | 初めて出た枚数 | 出た絵(31 のうち) |\n|---|---|---|")
        # isp_test() waited only until a picture BEGAN to be drawn: every error was heard one picture late, that of the last picture of a kind (496 triangles) in the first picture of the next kind
        I = d["isp"]; late = [i > 0 and I[i - 1][1] > 0 and a == 16 and b < 31 for i, (a, b) in enumerate(I)] + [False]
        for i, (n, (a, b)) in enumerate(zip(ISP, I)):
            b += late[i + 1] - late[i]; f = 16 * (32 - b) if b else 0         # as many pictures as raised it, up to 496
            p("| %s | %s | %d%s |" % (n, f or "出ない", b, "(途中で出なくなる)" if a > 16 and a - 16 != f else ""))
    if d["tries"]: p("\n| 描き方(1コマあたり) | 害のない知らせ | %s | ほかの本物 | GPU ms |\n|---|---|---|---|---|" % PVR[0])
    for leg, k, T in d["tries"]:
        for n, w in zip(WAYS6, T): p("| %s %d %s | " % (legs[leg][0], k + 1, n) + ("試していない ||||" if w[0] < 0 else "%.2f | %.2f | %.2f | %.1f |" % (w[1], w[2], w[3], w[0] / 10)))
    p("\n- 一番多く使った量: 頂点バッファ %d KB、タイルの表の予備 %d KB(予備は 150 KB)" % (d["vbuf"] >> 10, d["opb"] >> 10))
    if d["over"]:
        name = ["%s %d" % (l[0], i + 1) for l in legs for i in range(l[1])]; mean = [s[0] for l in d["spots"] for s in l]; x = lambda v: "%.2f" % v if v < 7.75 else "7.75 以上"
        p("\n## その場所の平均から一番長く飛び出したコマ(CPU、ミリ秒、0.25 刻み)\n\n| 場所 | そのコマの CPU | 平均より長い分 | ディスクのスレッド | ゲームの計算 | ディスクで説明できない分 |\n|---|---|---|---|---|---|")
        for s, o, di, st in d["over"]: p("| %s | %s%.2f | %s | %s | %s | %s |" % (name[s - 1], "" if o < 7.75 else "≧ ", mean[s - 1] + o, x(o), x(di), x(st), "%.2f" % max(0, o - di) if o < 7.75 and di < 7.75 else "?"))
    p("\n## 遊んだ時の遅れたコマ(電源を入れてから。計測は除く。デモも入る)\n\n| 場所 | コマ | 遅れたコマ(%s) |\n|---|---|---|" % ("画面の書きかえに間に合わなかった。場面の切り替わり、映画、読み込みの直後は除く" if d["ver"] > 6 else "17.5 ms より長い。間に合ったコマも多く入る"))
    for n, a, b in d["play"]: p("| %s | %s | %s |" % (n, about(a) if a else "-", "%s(%.2f%%)" % (about(b), 100 * b / a) if a else "-"))
def errors(d, legs):                        # version 3: which places, which way of drawing
    p = print; V = [(q, s[2], "%s %d" % (l[0], i + 1)) for l, r, m in zip(legs, d["rate"], d["spots"]) for i, (q, s) in enumerate(zip(r, m)) if q is not None]
    p("\n## 描画のエラーの原因調べ\n1コマあたりの回数。0.01 から 11 まで、目盛りは約 26% 刻み(1つの値の誤差は約 12%)。\n")
    if V:
        p("- 場所ごと: " + "、".join("%s %.2f" % (n, q) for q, _, n in V))
        x, y = [v[1] for v in V], [v[0] for v in V]; mx, my = sum(x) / len(x), sum(y) / len(y); sx, sy = sum((a - mx) ** 2 for a in x), sum((a - my) ** 2 for a in y)
        got, tried = 90 * sum(y), 78 * sum(sum(w[1:]) for t in d["tries"] for w in t[4] if w[0] >= 0); total = sum(d["pvr"]); rest = max(0, total - got - tried)
        p("- どこで出たか: 電源を入れてから約 %d 回。うち計測の場所で約 %d、描き方の試験で約 %d、残り約 %d(読み込み、題名、メニュー、各場所の初めの 20 コマなど)" % (total, got, tried, rest))
        if total > 9 and got + tried < .1 * total: p("- **ほとんどが計測の場所の外で出ている。街の描き方ではなく、読み込み、題名、メニューを先に調べる。**")
        if sx and sy: c = sum((a - mx) * (b - my) for a, b in zip(x, y)) / (sx * sy) ** .5; p("- GPU の時間との相関 %.2f(1 = 重い場所ほど多い、0 = 関係ない)%s" % (c, "" if len(V) > 9 else "。場所が少なく、参考だけ"))
    say = {}; full = []
    for leg, k, a, b, W in d["tries"]:
        l = legs[leg]
        if W[0][0] < 0: p("\n### %s: 試していない" % l[0]); continue
        base = sum(W[0][1:]); p("\n### %s %d(その町で一番多かった場所)\n\n| 描き方 | %s | %s | ほかの4種 | 合計 | ふつうとの比 | GPU ms |\n|---|---|---|---|---|---|---|" % (l[0], k + 1, PVR[a], PVR[b]))
        for w, r in zip(WAYS, W):
            if r[0] < 0: p("| %s | 試していない |||||" % w[0]); continue
            if max(r[1:]) >= RATE(31): full.append(w[0])
            q = sum(r[1:]); p("| %s | %.2f | %.2f | %.2f | %.2f | %s | %.1f |" % (w[0], *r[1:], q, "%.2f" % (q / base) if base else "-", r[0] / 10))
            if w[1]:
                for n, z, v in zip((PVR[a], PVR[b], "ほかの4種"), W[0][1:], r[1:]):         # every kind for itself: two causes may be at work
                    if (z or v) and min(z, v) < RATE(31): say.setdefault(n, {}).setdefault(w, []).append((v / z if z else None, l[0], z))
    if full: p("\n**注意: %s で、1コマ 11 回の上限に達した。本当の数はもっと多いことがある。**" % "、".join(dict.fromkeys(full)))
    p("\n### 結論")
    if not d["tries"] or all(t[4][0][0] < 0 for t in d["tries"]): p("- 描き方を変える試験まで進んでいない。判定できない。"); return
    if not any(d["pvr"]): p("- 描画のエラーは、電源を入れてから1回も出ていない。"); return
    big = max(range(6), key=lambda i: d["pvr"][i]); p("- 一番多い種類: %s(全体の %.0f%%)。%s" % (PVR[big], 100 * d["pvr"][big] / sum(d["pvr"]), MEAN[big]))
    if not say:
        p("- 多すぎて数の上限に達し、比べられない。" if full else "- 試した場所では出なかった。原因は判定できない。")
        if not full and V and max(V)[0]: p("- ただし、ほかの場所では出た: " + "、".join("%s 1コマ %.2f 回" % (n, q) for q, _, n in sorted(V, reverse=True)[:5] if q) + "。その場所だけの物を調べる。")
        return
    f = lambda w, q: w[2] if q < .25 else w[3] if .7 < q < 1.4 else "減るが、残る。一部だけ関係する" if q < 1 else "かえって増える"
    for n in sorted(say, key=lambda n: -max(v[2] for L in say[n].values() for v in L)):
        p("\n**%s**%s\n" % (n, "(ふつうの描き方では 0.1 回未満。弱い証拠)" if max(v[2] for L in say[n].values() for v in L) < .1 else ""))
        for w, L in say[n].items():
            A = [v for v in L if v[0] is not None]
            if not A: p("- %s: ふつうの描き方では出ず、「%s」の時だけ出た" % (w[1], w[0])); continue
            S = {f(w, v[0]) for v in A}; slow = w is WAYS[4] and min(v[0] for v in A) < .7      # the cut is computed on the slow way
            p("- %s: %s" % (w[1], "%s(比 %s)" % (S.pop(), "、".join("%.2f" % v[0] for v in A)) if len(S) == 1 else "場所で違う: " + "、".join("%s は%s(比 %.2f)" % (v[1], f(w, v[0]), v[0]) for v in A)))
            if slow: p("  - 注意: この描き方だけ CPU が 1 コマ 42〜49 ms かかる(模型)ので、送る速さと、描画との重なり方も変わる。「遠い座標が原因」の証明にはならない。同じ遅さで切らない描き方と比べるまで、直しを決めない。")
def modules(d, legs):                       # version 5: normal, swapped, swapped, normal
    p = print; p("\n## 映像メモリーの2つの 4 MB\n- 一番多く使った量: 頂点バッファ %d KB、タイルの表の予備 %d KB(%s)" % (d["vbuf"] >> 10, d["opb"] >> 10, "0 は、実機でその番地が読めないという意味かもしれない" if not d["opb"] else "予備は 150 KB")); good = []
    for leg, k, W in d["swap"]:
        n = "%s %d" % (legs[leg][0], k + 1)
        if any(not w[1] for w in W): p("- %s: 試していない、または途中まで" % n); continue
        if [w[2] for w in W] != [0, 1, 1, 0]: p("- %s: 入れ替えが効いていない(印 %s)。数字は使わない" % (n, " ".join(str(w[2]) for w in W))); continue
        c, g = [(W[1][i] + W[2][i] - W[0][i] - W[3][i]) / 2 for i in (0, 1)]; e, f = [max(abs(W[0][i] - W[3][i]), abs(W[1][i] - W[2][i]), .025) for i in (0, 1)]
        p("- %s: 入れ替えると CPU %+.2f ms(同じ設定2回の差 %.2f)、GPU %+.2f ms(同 %.2f)" % (n, c, e, g, f)); good.append((c, e, g, f))
    if good:
        gain = all(g < -max(.1, 2 * f) and c < max(.1, 2 * e) for c, e, g, f in good); loss = all(g > max(.1, 2 * f) or c > max(.1, 2 * e) for c, e, g, f in good)
        p("- 結論: " + ("**入れ替えた方が速い。採用を考える**" if gain else "今の置き方の方が速い。変えない" if loss else "はっきりした差はない。変えない"))
def report(t, fn):
    tested, ident, legs, _ = table(fn); d = decode(t, legs, tested); p = print
    mean = lambda L: sum(L) / len(L) if L else 0
    p("# 実機の計測結果\n"); p("プログラム: %s  計測: %s、%d 秒" % (d["build"], {2: "途中で中止", 3: "最後まで"}.get(d["state"], "?"), d["secs"]))
    if d["id"] != ident: p("**注意: 予測の表が、このプログラムの物と違います。** その版の src/dc/measure_data.h を --table で渡してください。下の比較は使えません。")
    p("\n## 速さ(ミリ秒。1コマは 16.67 まで)\n一番重い場所だけを選んで測った値。「予測」は PC の模型(tools/hw)。\n")
    p("| 場所 | CPU 平均 | 予測 | 比 | CPU 最大 | 予測 | GPU 平均 | 予測 | 比 | GPU 最大 | 予測 | 遅れたコマ%s |\n|---|---|---|---|---|---|---|---|---|---|---|---|" % (" (90 のうち)" if "play" in d else ""))
    S, worst = {}, {}; over = lambda m, i: " 以上" if "tries" in d and m[i] - m[i - 1] > 9.44 else ""         # the largest that the code holds
    allc, alld, allg, allh = [], [], [], []
    for l, q in zip(legs, d["spots"]):
        rows = [(i, m, s[5:]) for i, (m, s) in enumerate(zip(q, l[2])) if m[4]]
        for i, m, e in rows: p("| %s %d | %.2f | %.2f | %.2f | %.1f%s | %.1f | %.2f | %.2f | %.2f | %.1f%s | %.1f | %s |" % (l[0], i + 1, m[0], e[0], m[0] / max(e[0], .01), m[1], over(m, 1), e[1], m[2], e[2], m[2] / max(e[2], .01), m[3], over(m, 3), e[3], late_text(m, d)))
        if len(rows) < len(q): p("| %s | %d か所は測っていない |||||||||||" % (l[0], len(q) - len(rows)))
        worst[l[0]] = max([late(m, d) for _, m, e in rows], default=(0, 0))
        a, b, g, h = ([m[0] for _, m, e in rows], [e[0] for _, m, e in rows], [m[2] for _, m, e in rows], [e[2] for _, m, e in rows]); S[l[0]] = (mean(a), mean(b), len(rows) == len(q)); allc += a; alld += b; allg += g; allh += h
    if allc and mean(alld) and mean(allh): p("\n全体: CPU は予測の %.2f 倍、GPU は %.2f 倍。" % (mean(allc) / mean(alld), mean(allg) / mean(allh)))
    if "clock" not in d or d["clock"] > 15:             # up to version 3 it was always the one of KallistiOS
        p("\n時計: KallistiOS の時計(1秒ごとに 2.5 ms 飛ぶ%s)。**CPU と GPU の「最大」は 2.5 ms まで長すぎることがあり、遅れたコマも多めに出る。** 平均は使える。" % ("。今回の飛び %.1f ms" % (d["clock"] / 10) if "clock" in d else ""))
    else: p("\n時計: 飛ばない時計(1秒の変わり目の飛び %.1f ms)。最大も使える。前の版の最大とは比べない。" % (d["clock"] / 10))
    p("\n## 判定")
    a, b, full = S.get("SA", (0, 0, False))
    if not a or not b or d["id"] != ident: p("- SMALL APPLE の駐車中の車: 判定できない(数字か、合う予測が無い)")
    else: p("- SMALL APPLE の駐車中の車: CPU の平均は予測の %.2f 倍、遅れたコマは一番多い所で **%s**(目安は 5%% 以内)→ **%s**%s" % (a / b, "%d〜%d%%" % worst["SA"] if "play" not in d else "%.0f%%" % worst["SA"][0], "このまま出す" if worst["SA"][1] <= 5 else "減らすことを考える" if worst["SA"][0] >= 5 else "ほぼこのまま出せる(0 か 7% 近くかは、このコードからは分からない)", "" if full else "  ただし一部の場所だけの値"))
    p("\n## ディスク(カード)\n- 続けて読む速さ %d KB/s、別の場所へ飛ぶ時間 平均 %.1f ms、最大 %.1f ms" % (d["seq"], d["seek"] / 10, d["seekmax"] / 10))
    p("- 全部の命令から: %d KB/s、続きの命令 +%.1f ms、飛ぶ命令 +%.1f ms(docs/LOAD.md の仮定は 1500 KB/s、1 ms、10 ms)" % (d["kbs"], d["next"] / 10, d["jump"] / 10))
    p("- 電源から題名の準備が終わるまで %.1f 秒" % (d["boot"] / 10)); p("\n| 読み込み | 秒 | 読んだ KB | 一番長い命令 ms |\n|---|---|---|---|")
    for l, q in zip(legs, d["legs"]): p("| %s | %.2f | %d | %d |" % (l[0], q[0] / 1000, q[1], q[2]) if q[0] else "| %s | - | - | - |" % l[0])
    p("\n## 本体と付けた物"); p("- ケーブル %s、地域 %s、言語 %s" % ({0: "VGA", 2: "RGB", 3: "コンポジット"}.get(d["cable"], "不明"), {1: "日本", 2: "北米", 3: "欧州"}.get(d["region"], "不明"), "日本語" if d["ja"] else "日本語以外"))
    if "burst0" in d: p("- グラフィックスへ 32 バイト送る時間: 画面の外の頂点 %.1f、画面の中の帯 %.1f(CPU のサイクル。頂点を作る計算も含む)。音のメモリーへ 2 KB: %.1f マイクロ秒" % (d["burst0"] / 10, d["burst1"] / 10, d["sound"] / 10))
    p("- メモリーカード %s、振動パック %s" % ("%d 枚(1枚目の空き %d ブロック)" % (d["cards"], d["blocks"]) if d["cards"] else "なし", "%d 個" % d["packs"] if d["packs"] else "なし")); p("- 空きの最小: 主メモリー %d KB、映像メモリー %d KB" % (d["ram"], d["vram"]))
    e = [(n, v) for n, v in zip(("描画", "描画の時間切れ", "描かなかった物", "ディスク", "読み直し", "曲の途切れ", "無いファイル", "メモリー不足"), d["err"]) if v]
    p("- エラー: " + ("、".join("%s %d%s" % (n, v, " 以上" if v == (31 if "tries" in d else 35) and not (d["pvr"] and n == "描画") else "") for n, v in e) if e else "なし"))
    if d.get("rows"):
        p("\n| 失敗したディスクの命令(同じ所で続けて) | 回数 | 種類 | 初めのセクター | セクター数 | 一番長い1回 |\n|---|---|---|---|---|---|")
        for i, (n, e, q, c, u) in enumerate(d["rows"]): p("| %s | %d%s | %s | %d | %d | %s |" % ("初めの所" if not i else "ほかで一番多い所", n, " 以上" if n == 15 else "", DISC_ERR[e], q, c, "0.1 ms より短い" if not u else "%g〜%g ms" % (2 ** (u - 1) / 10, 2 ** u / 10)))
        p("\nどのファイルかは、その版の track03 の目次と比べる(セクターは LBA。FAD なら 150 多い)。\n")
    if d["pvr"] and any(d["pvr"]): p("- 描画のエラーの種類(電源を入れてからの割り込みの回数): " + "、".join("%s %d%s" % (n, v, " 以上" if v == 36 ** 4 - 1 else " 前後" if v > 63 and "tries" in d else "") for n, v in zip(PVR, d["pvr"]) if v) + (" (害のない知らせは入っていない)" if "play" in d else ""))
    if "play" in d: errors6(d, legs)
    elif "tries" in d: errors(d, legs)
    if "swap" in d: modules(d, legs)
def main():
    a = sys.argv[1:]; fn = DATA
    if "--table" in a: i = a.index("--table"); fn = a[i + 1]; del a[i:i + 2]
    if a == ["make"]: return make()
    if a[:1] == ["predict"] and a[1:]: return predict(a[1:])
    if a[:1] != ["report"] or len(a) < 2: sys.exit(__doc__)
    if hasattr(sys.stdout, "reconfigure"): sys.stdout.reconfigure(encoding="utf-8")
    sys.path.insert(0, HERE); import read_qr
    seen = {}
    for x in a[1:]:
        if x == "-" or x.lower().endswith(".txt"): got = re.findall(r"CT3M[0-9A-Z]+", re.sub(r"[ \t]", "", sys.stdin.read() if x == "-" else open(x, encoding="utf-8", errors="replace").read()))
        else:
            R = read_qr.readers()
            if not R: sys.exit("pip install opencv-python-headless zxing-cpp   (または、tools/dc/qr_plain.py か、スマートフォンで読んだ文字を .txt で渡す)")
            got = read_qr.codes_of(x, R, "CT3M")
        if not got: print("%s: 計測のコードが見つかりません" % x, file=sys.stderr)
        for t in got: seen[t] = 1
    bad = not seen
    for t in seen:
        try: report(t, fn); print()
        except (ValueError, AssertionError) as e: print("読めません: %s%s" % (e, "(--table の版が違うかもしれない)" if "literal" in str(e) else ""), file=sys.stderr); bad = 1
    return int(bad)
if __name__ == "__main__": sys.exit(main())
