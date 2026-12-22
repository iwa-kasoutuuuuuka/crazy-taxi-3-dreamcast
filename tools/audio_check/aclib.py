"""Shared part of tools/audio_check: reads the original files and the converted ones. Own parsers; nothing is imported from tools/dc."""
import os, struct, ctypes, subprocess, hashlib, math
import numpy as np
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
WORK = os.path.join(ROOT, "build", "work_audio2"); OUT = os.environ.get("CT3_AUDIO_OUT", os.path.join(ROOT, "build", "data", "audio")); SE = os.path.join(ROOT, "extracted", "Media", "SE"); AFS = os.path.join(ROOT, "extracted", "Media", "ADX", "adx0.afs")
DRV = dict(angel="ang", axel="axl", bixbite="bix", cinnamon="cin", gena="gen", gus="gus", hotd="hot", iceman="ice", bdjoe="joe", slash="sla", venus="ven", zax="zax")
def _lib():
    src = os.path.join(ROOT, "tools", "audio_check", "ac.c"); h = hashlib.md5(open(src, "rb").read()).hexdigest()[:8]; dll = os.path.join(WORK, "ac_%s.dll" % h)
    if not os.path.exists(dll):
        g = "C:/msys64/ucrt64/bin/gcc.exe"; e = dict(os.environ); e["PATH"] = os.path.dirname(g) + os.pathsep + e["PATH"]
        subprocess.run([g if os.path.exists(g) else "gcc", "-O3", "-ffast-math", "-march=x86-64-v3", "-D_USE_MATH_DEFINES", "-shared", "-static", "-o", dll, src, "-lm"], check=True, env=e)
    L = ctypes.CDLL(dll); v, i, q, d = ctypes.c_void_p, ctypes.c_int, ctypes.c_int64, ctypes.c_double
    L.ac_aica.argtypes = [v, q, q, v, v, i]; L.ac_aica.restype = None; L.ac_ima.argtypes = [v, i, v]; L.ac_adx.argtypes = [v, i, q, i, i, v]; L.ac_adx.restype = q; L.ac_rs.argtypes = [v, q, d, d, q, v, q, q]; L.ac_rs.restype = None
    return L
L = _lib(); P = lambda a: a.ctypes.data
def aica(b, n, start=0, st=None, leak=0):
    b = np.frombuffer(b, np.uint8); o = np.empty(n, np.int16); s = np.array(st if st else [0, 127], np.int32); L.ac_aica(P(b), start, n, P(o), P(s), leak); return o, s.tolist()
def resample(x, p0, step, m, ls=-1, le=-1): x = np.ascontiguousarray(x, np.int16); o = np.empty(m, np.float32); L.ac_rs(P(x), len(x), p0, step, m, P(o), ls, le); return o
def tmbr(path):
    """{group<<16 | n: dict}, checks that the sounds lie one after another without gap or overlap"""
    d = open(path, "rb").read(); o = d.index(b"xbhmTMBR") + 32; u = lambda p: struct.unpack_from("<I", d, p)[0]; R = {}; ng = u(o); o += 4
    for g in range(ng):
        voices, n, fl = u(o), u(o + 4), u(o + 44); o += 48
        if fl & 1: o += sum(sz for bit, sz in ((4, 12), (8, 12), (16, 20), (32, 8), (64, 4)) if fl & bit); o += 4 + 4 * u(o) if fl & 128 else 0
        for i in range(n):
            ad, bits, lp, ch = d[o:o + 4]; rate, off, ln, ls, ll = struct.unpack_from("<5I", d, o + 4); vol, = struct.unpack_from("<h", d, o + 24); o += 28; b = d[off + 64:off + 64 + ln]
            if ad: x = np.empty(ln // 36 * 64, np.int16); a = np.frombuffer(b, np.uint8); bad = L.ac_ima(P(a), ln // 36, P(x))
            else: x = np.frombuffer(b, "<i2"); bad = 0
            R[g << 16 | i] = dict(x=x, rate=rate, loop=(ls // 2, (ls + ll) // 2) if lp else None, vol=vol, voices=voices, fl=fl, ima=ad, bad=bad, ch=ch, bits=bits, span=(off, off + ln))
    s = sorted(v["span"] for v in R.values()); gaps = sum(b[0] - a[1] >= 64 or b[0] < a[1] for a, b in zip(s, s[1:])); return R, dict(rest=len(d) - o, gaps=gaps, end=s[-1][1])
def adx(i):
    f = open(AFS, "rb"); f.seek(8 + 8 * i); o, s = struct.unpack("<2I", f.read(8)); f.seek(o); d = f.read(s); co, = struct.unpack_from(">H", d, 2); ch = d[7]; rate, n = struct.unpack_from(">2I", d, 8); hp, = struct.unpack_from(">H", d, 16)
    z = math.cos(2 * math.pi * hp / rate); a, b = math.sqrt(2) - z, math.sqrt(2) - 1; c = (a - math.sqrt((a + b) * (a - b))) / b; x = np.empty((n, ch), np.int16); L.ac_adx(P(np.frombuffer(d, np.uint8)) + co + 4, ch, n, int(c * 8192), int(-c * c * 4096), P(x))
    return x, rate, (struct.unpack_from(">I", d, 0x1C)[0], struct.unpack_from(">I", d, 0x24)[0]) if co > 0x2C and struct.unpack_from(">H", d, 0x16)[0] else None, d
def bank(path):
    b = open(path, "rb").read(); mg, n, da, sz, big, leak = struct.unpack_from("<4s5I", b); R = {}
    for i in range(n):
        k, o, by, ns, ls, rate, cb, lp, vol, vo = struct.unpack_from("<6IhBBI", b, 32 + 32 * i); R[k] = dict(b=b[da + o:da + o + by], n=ns, ls=ls if lp else -1, rate=rate, cb=cb, vol=vol, voices=vo, off=o)
    return R, dict(magic=mg.decode(), leak=leak, short=da + sz - len(b), big=big, order=list(R) == sorted(R))
def strm(path):
    b = open(path, "rb").read(); mg, rate, ch, fr, lp, blk, vol, leak = struct.unpack_from("<4s7I", b); D = [np.frombuffer(b, np.uint8, offset=2048).reshape(fr, ch, 2048)[:, c].tobytes() for c in range(ch)]; return D, dict(rate=rate, ch=ch, frames=fr, loop=lp, blk=blk, vol=vol, leak=leak, short=2048 + fr * ch * 2048 - len(b))
