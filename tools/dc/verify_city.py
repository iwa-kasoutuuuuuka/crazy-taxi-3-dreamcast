"""Independent check of a Dreamcast city pack: own decoder written from docs/DCPACK.md (nothing imported from convert_city.py),
structure + geometry checks against the source bank, budgets, and image comparison from identical viewpoints.
usage: verify_city.py ac|lv|sa|all [--pak DIR] [--views 8] [--noimg]"""
import os
os.environ.setdefault("OPENBLAS_NUM_THREADS", "2")
import sys, struct, argparse, subprocess, collections
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); sys.path.insert(0, os.path.dirname(HERE))
import numpy as np
from PIL import Image
CITY = {"ac": (10, "AC", 6000), "lv": (11, "LV", 4000), "sa": (12, "SA", 5000)}
VRAM_BUDGET = 4.5e6

# ---------------------------------------------------------------- pack decoder
def zcurve(n):                       # index of texel (x,y) in an n*n twiddled block, y in the even bits
    t = np.zeros((1, 1), np.int64)
    while t.shape[0] < n: s = t.size; t = np.block([[t, t + 2 * s], [t + s, t + 3 * s]])
    return t
def twmap(w, h):
    s = min(w, h); z = zcurve(s); return np.concatenate([z + i * s * s for i in range(max(w, h) // s)], 1 if w > h else 0)
def rgba16(v, fmt):
    v = v.astype(np.uint32); e = lambda x, b: (x * 255 + ((1 << b) - 1) // 2) // ((1 << b) - 1)
    if fmt == 1: r = [e(v >> 11, 5), e(v >> 5 & 63, 6), e(v & 31, 5), v * 0 + 255]
    elif fmt == 0: r = [e(v >> 10 & 31, 5), e(v >> 5 & 31, 5), e(v & 31, 5), (v >> 15) * 255]
    elif fmt == 2: r = [e(v >> 8 & 15, 4), e(v >> 4 & 15, 4), e(v & 15, 4), e(v >> 12, 4)]
    else: raise ValueError(fmt)
    return np.stack(r, -1).astype(np.uint8)
def texture(d, tcw, w, h):
    """decode purely from the TCW bits and size, as the hardware would; returns levels, largest first"""
    mip, vq, fmt = tcw >> 31, tcw >> 30 & 1, tcw >> 27 & 7; assert not tcw >> 25 & 3; assert w in SIZES and h in SIZES and (not mip or w == h); out = []; used = 0
    dims = [(w >> i, h >> i) for i in range(w.bit_length())] if mip else [(w, h)]
    for lw, lh in dims:
        if vq:
            cb = np.frombuffer(d, "<u2", 1024).reshape(256, 4); o = 2048
            if mip: o += 0 if lw == 1 else 1 + (lw * lw // 4 - 1) // 3        # 1x1 at +0, 2x2 at +1, 4x4 at +2, 8x8 at +6 ...
            bw, bh = max(1, lw // 2), max(1, lh // 2); ix = np.frombuffer(d, np.uint8, bw * bh, o)[twmap(bw, bh)]; b = cb[ix]; px = np.zeros((bh * 2, bw * 2), np.uint16)
            px[0::2, 0::2], px[1::2, 0::2], px[0::2, 1::2], px[1::2, 1::2] = b[..., 0], b[..., 1], b[..., 2], b[..., 3]; px = px[:lh, :lw]; used = max(used, o + bw * bh)
        else:
            o = 6 + 2 * ((lw * lw - 1) // 3) if mip else 0                    # bytes: 1x1 at 6, 2x2 at 8, 4x4 at 16, 8x8 at 48 ...
            px = np.frombuffer(d, "<u2", lw * lh, o)[twmap(lw, lh)]; used = max(used, o + lw * lh * 2)
        out.append(rgba16(px, fmt))
    assert used == len(d), ("texture size", used, len(d)); return out
SIZES = {8, 16, 32, 64, 128, 256, 512, 1024}

def load(path):
    f = open(path, "rb").read(); mg, ver, hs, cid = struct.unpack_from("<4sHH4s", f); assert mg == b"CTPK" and ver == 1 and hs == 128
    size, nc, dof, nt, tof, txo, txs, cho, mxc, mxm, ptref, tds, dds = struct.unpack_from("<13I", f, 12); fl = struct.unpack_from("<13f", f, 64)
    assert size == len(f) and not txo % 2048 and not cho % 2048 and not size % 2048 and tds == nt * 32 and dds == nc * 64; T, C = [], []; end = 0
    for i in range(nt):
        o, s, tcw, _, w, h, src, fmt, vq, mip, adj, _ = struct.unpack_from("<4I4H2BHI", f, tof + i * 32); assert 1 <= adj <= 15 and o % 32 == 0 and o >= end and tcw == mip << 31 | vq << 30 | fmt << 27; end = o + s
        T.append(dict(levels=texture(f[txo + o:txo + o + s], tcw, w, h), src=src, adj=adj / 4, w=w, h=h, bytes=(s + 31) // 32 * 32, vq=vq))
    assert (end + 31) // 32 * 32 == txs and txo + txs <= cho; pos = cho
    for i in range(nc):
        r = struct.unpack_from("<8f3I2H4I", f, dof + i * 64); org, sc, half, rad = np.array(r[:3], float), r[3], np.array(r[4:7], float), r[7]; off, sz, oid, nm, oi, nv, ni, ntri, _ = r[8:]
        assert off == pos and sz <= mxc; pos += (sz + 2047) // 2048 * 2048; b = f[off:off + sz]; m0, m1, a, p, t, vo, io, v1, i1, s1 = struct.unpack_from("<4s4H5I", b)
        assert (m0, m1, a + p + t, v1, i1, s1) == (b"CHNK", nm, nm, nv, ni, sz) and not vo % 32 and io == vo + nv * 16 and (io + ni * 2 + 31) // 32 * 32 == sz and nm <= mxm
        V = np.frombuffer(b, np.dtype("<i2,<i2,<i2,<u2,<i2,<i2,u1,i1,i1,i1"), nv, vo); I = np.frombuffer(b, "<u2", ni, io); P = np.stack([V[k] for k in ("f0", "f1", "f2")], 1); M = []; lst0 = 0; vn = inn = 0
        c = V["f3"].astype(int); col = np.stack([(c >> 11) / 31, (c >> 5 & 63) / 63, (c & 31) / 31, V["f6"] / 255.0], 1); uv = np.stack([V["f4"], V["f5"]], 1).astype(float)
        for k in range(nm):
            q = struct.unpack_from("<3hH2f2I2HH6B2H2I", b, 32 + k * 48); cs, cr, us, fv, fi, mv, mi, tx = np.array(q[:3]), q[3], np.array(q[4:6]), *q[6:11]; lst, src, dst, env, am, zb, ns, nt_, two = q[11:20]; assert two < 2
            assert lst >= lst0 and fv == vn and fi == inn and (tx == 0xFFFF or tx < nt); lst0 = lst; vn += mv; inn += mi; ix = I[fi:fi + mi]; id_ = (ix & 0x7FFF).astype(np.int64); eos = (ix >> 15).astype(np.int64); assert id_.max() < mv and eos[-1] and eos.sum() == ns
            start = np.concatenate([[0], np.nonzero(eos)[0] + 1])[:-1]; k0 = np.arange(mi); s0 = start[np.concatenate([[0], np.cumsum(eos)[:-1]])]; ok = (np.arange(mi) - s0) >= 2; e = k0[ok]; odd = (e - s0[ok]) & 1
            tr = np.stack([id_[e - 2 + odd], id_[e - 1 - odd], id_[e]], 1); assert len(tr) == nt_; pp = P[fv:fv + mv]; assert np.linalg.norm(pp - cs, axis=1).max() <= cr + 1e-3
            M.append(dict(tri=tr + fv, uvs=us, tex=tx, list=lst, src=src, dst=dst, env=env, am=am, zb=zb, c=cs * sc + org, r=cr * sc, nidx=mi, two=two))
        assert vn == nv and inn == ni and sum(len(m["tri"]) for m in M) == ntri; W = P * float(sc) + org; assert (np.abs(W - org) <= half + sc).all() and np.linalg.norm(W - org, axis=1).max() <= rad + sc
        C.append(dict(org=org, half=half, sc=sc, size=sz, P=W, q=P, col=col, uv=uv, M=M, obj=oi, ntri=ntri))
    assert pos == size; return dict(T=T, C=C, far=fl[0], sun=np.array(fl[7:10]), k=fl[10:13], ptref=ptref, size=size, vram=txs, tex_off=txo)

def srclevels(gxtx, art, b):
    """authored mip chain for the DXT formats (95% of the textures); others get generated mips"""
    im, f, n = gxtx.decode(art, b); out = [im]; h, w = im.shape[:2]; o = b + 16
    while f in (10, 11, 12) and len(out) < n and max(w, h) > 1: o += ((w + 3) // 4) * ((h + 3) // 4) * (8 if f == 10 else 16); w, h = max(1, w // 2), max(1, h // 2); out.append(gxtx.dxt(art, o, w, h, f))
    return out
# ---------------------------------------------------------------- reference scene straight from the source bank
def source(bank, pk):
    import gxmd, gxtx
    vb, ob, _ = gxmd.parse(open(f"{ROOT}/extracted/Media/bank{bank}.mdl", "rb").read()); art = open(f"{ROOT}/extracted/Media/bank{bank}.art", "rb").read(); off = gxtx.offsets(art); tx = {}; dr = []; tint = {}; sunk, ambk, emk = pk["k"]
    f3 = lambda w: np.array([w >> 24, w >> 16 & 255, w >> 8 & 255]) / 255
    for oi, o in enumerate(ob):
        for m in o["meshes"]:
            T = gxmd.tris(m); B = vb[m["vb"]]; h = m["hdr"]
            if not len(T): continue
            q = T.ravel(); N = gxmd.field(B, "nrm")[q] if "nrm" in B["off"] else None
            if m["tag"] & 16 and "col" in B["off"]: c = gxmd.field(B, "col")[q][:, [2, 1, 0, 3]] / 255.
            else: c = np.ones((len(q), 4)); c[:, :3] = np.clip(f3(h[12]) * ambk + f3(h[14]) * emk + f3(h[11]) * (np.clip(N @ pk["sun"], 0, None)[:, None] if N is not None else 1) * sunk, 0, 1); c[:, 3] = (h[11] & 255) / 255
            tid, mode, skip, op = -1, 0x66, 0, None; units = []
            for w in m["stages"]:
                if skip: skip -= 1; continue
                if w >> 31:
                    f = w >> 20 & 0x7FF; skip = 1 + (not f & 0x400 and not (f & 2 or f & 32) or not f & 0x400 and not (f & 4 or f & 64))
                    if tid < 0 and w & 0xFFFFF != 0xFFFFF: tid, mode = w & 0xFFFFF, f
                    units.append((w, []))
                elif w >> 29 == 1:
                    op = w if op is None else op
                    if units: units[-1][1].append(w & 0xFFF)
            cop, aop = (op & 0xFFF, op >> 12 & 0xFFF) if op else (2, 2)
            if tid >= 0 and cop == 0: c[:, :3] = 1
            if cop == 1: tid = -1
            if tid >= 0 and len(units) > 1 and units[1][1][:1] == [2] and not units[1][0] >> 30 & 1 and units[1][0] & 0xFFFFF != 0xFFFFF:       # 2nd texture: mean colour only
                k2 = units[1][0] & 0xFFFFF; tint[k2] = tint[k2] if k2 in tint else srclevels(gxtx, art, off[k2])[0][..., :3].astype(float).mean((0, 1)) / 255; c = c.copy(); c[:, :3] *= tint[k2]
            env = 0
            if tid >= 0: env = {0: 1, 1: 4}.get(aop, 3)          # 1 texture alpha, 3 both, 4 vertex alpha
            if tid >= 0 and cop == 0x10: env = 2
            if env == 1: c[:, 3] = 1
            uv = gxmd.field(B, "uv0")[q].astype(float) if tid >= 0 and "uv0" in B["off"] else np.zeros((len(q), 2)); uv = np.where(np.isfinite(uv), uv, 0)
            if mode & 0x400 and tid >= 0: uv = np.stack([.5 + .5 * N[:, 0], .5 - .5 * N[:, 1]], 1); mode = 0x66
            u0 = uv.reshape(-1, 3, 2).min(1); uv -= np.repeat(np.floor(u0 / 2) * 2 * [bool(mode & 2), bool(mode & 4)], 3, 0)   # keep float32 honest in GL
            if tid >= 0 and tid not in tx: tx[tid] = srclevels(gxtx, art, off[tid])
            bl = bool(m["tag"] & 0x6000); s, d = h[8] & 127, h[8] >> 8 & 127; lm = lambda i, b, r: 2 if not mode & b else 1 if mode & r else 0
            zb = h[9] & 31 if m["tag"] & 0x1000 else 0; P = gxmd.field(B, "pos")[q]
            dr.append(dict(v=np.concatenate([P, uv, c], 1).astype("f4"), tex=tid, env=env, wu=lm(0, 2, 8), wv=lm(1, 4, 16), zb=zb, blend=bl, src=s, dst=d, ref=m["xlu"] if bl else 0, obj=oi, two=int(m["tag"] >> 6 & 1)))
    return tx, dr, ob, vb
def packed(pk):
    dr = []
    for c in pk["C"]:
        for m in c["M"]:
            q = m["tri"].ravel(); v = np.concatenate([c["P"][q], c["uv"][q] * m["uvs"], c["col"][q]], 1).astype("f4"); am = m["am"]; md = lambda cl, fl: 2 if am & cl else 1 if am & fl else 0
            dr.append(dict(v=v, tex=m["tex"] if m["tex"] != 0xFFFF else -1, env=0 if m["tex"] == 0xFFFF else m["env"], wu=md(2, 8), wv=md(1, 4), zb=m["zb"], blend=m["list"] == 2, src=m["src"], dst=m["dst"], ref=pk["ptref"] if m["list"] == 1 else 0, two=m["two"]))
    return {i: t["levels"] for i, t in enumerate(pk["T"])}, dr

# ---------------------------------------------------------------- renderer: opaque + alpha test, then per-pixel back-to-front peeling like the PVR2 autosort
W, H = 640, 480
VS = "#version 330\nuniform mat4 M;uniform float zb;in vec3 p;in vec2 t;in vec4 c;out vec2 T;out vec4 C;void main(){gl_Position=M*vec4(p,1);gl_Position.z-=zb*3e-6*gl_Position.w;T=t;C=c;}"
FS = """#version 330
uniform sampler2D S,OZ,PZ;uniform int env,wu,wv,pass_;uniform float ref,lod;in vec2 T;in vec4 C;layout(location=0) out vec4 o;layout(location=1) out float zo;
float w(float x,int m){if(m==2)return clamp(x,.002,.998);if(m==1){x=mod(x,2.);return clamp(x>1.?2.-x:x,.002,.998);}return x;}
void main(){vec4 t=env==0?vec4(1):textureGrad(S,vec2(w(T.x,wu),w(T.y,wv)),dFdx(T)*lod,dFdy(T)*lod);o=t*C;if(env==1)o.a=t.a;if(env==4)o.a=C.a;if(env==2){o.rgb=mix(C.rgb,t.rgb,t.a);o.a=C.a;}
float z=gl_FragCoord.z;zo=z;ivec2 q=ivec2(gl_FragCoord.xy);if(pass_==0){if(ref>0.&&o.a<ref)discard;o.a=1.;return;}
if(o.a<.004||o.a<ref)discard;float a=texelFetch(OZ,q,0).r,b=texelFetch(PZ,q,0).r;
if(pass_==1){if(z>=a||z>=b-1.2e-7)discard;o=vec4(z);}else if(abs(z-b)>1.2e-7)discard;}"""
class GL:
    def __init__(s):
        import moderngl; s.m = moderngl; s.c = moderngl.create_standalone_context(); s.p = s.c.program(vertex_shader=VS, fragment_shader=FS); c = s.c
        s.col = c.texture((W, H), 4); s.oz = c.texture((W, H), 1, dtype="f4"); s.pz = [c.texture((W, H), 1, dtype="f4") for _ in "ab"]; [setattr(t, "filter", (moderngl.NEAREST,) * 2) for t in (s.oz, *s.pz)]
        s.fb = c.framebuffer([s.col, s.oz], c.depth_renderbuffer((W, H))); s.fc = c.framebuffer([s.col]); s.fp = [c.framebuffer([t]) for t in s.pz]; s.adj = {}; s.p["S"], s.p["OZ"], s.p["PZ"] = 0, 1, 2
    def scene(s, tx, dr):
        g = []; key = lambda d: (d["blend"], d["tex"], d["env"], d["wu"], d["wv"], d["zb"], d["src"], d["dst"], d["ref"], d["two"])      # keep file order: coplanar layers rely on it
        for d in sorted(dr, key=lambda d: (d["blend"], d["zb"])):
            if g and g[-1][0] == key(d): g[-1][1].append(d["v"])
            else: g.append((key(d), [d["v"]]))
        out = []; T = {}
        for i, l in tx.items():
            t = s.c.texture((l[0].shape[1], l[0].shape[0]), 4, l[0].tobytes()); t.build_mipmaps()
            for k, x in enumerate(l[1:], 1): t.write(x.tobytes(), level=k)
            if len(l) == 1 and i in s.nomip: t.filter = (s.m.LINEAR, s.m.LINEAR)
            else: t.filter = (s.m.LINEAR_MIPMAP_LINEAR, s.m.LINEAR)
            T[i] = t
        for k, vs in g: out.append((k, T.get(k[1]), s.c.vertex_array(s.p, [(s.c.buffer(np.concatenate(vs).tobytes()), "3f 2f 4f", "p", "t", "c")])))
        return out
    def draw(s, sc, trans, blend):
        for k, t, va in sc:
            if k[0] != trans: continue
            for n, x in zip(("env", "wu", "wv", "zb"), k[2:6]): s.p[n] = x
            s.p["ref"] = k[8] / 255
            (s.c.disable if k[9] else s.c.enable)(s.m.CULL_FACE)
            s.p["lod"] = s.adj.get((id(sc), k[1]), 1.)
            if t: t.use(0)
            if blend: f = {0: 0, 1: 1, 2: 0x306, 3: 0x307, 4: 0x302, 5: 0x303, 6: 0x304, 7: 0x305, 8: 0x306, 9: 0x307}; s.c.blend_func = f[k[6]], f[k[7]]
            va.render()
    def view(s, sc, M, layers=10):
        c, m = s.c, s.m; s.p["M"].write(M); s.fb.use(); c.disable(m.BLEND); s.fb.clear(.45, .6, .85, 1); s.oz.write(np.ones((H, W), "f4").tobytes()); c.enable(m.DEPTH_TEST); c.depth_func = "<="; s.p["pass_"] = 0; s.draw(sc, False, False); c.disable(m.DEPTH_TEST)
        s.pz[1].write(np.full((H, W), 2, "f4").tobytes()); s.oz.use(1)
        for i in range(layers):
            cur, prev = i & 1, 1 - (i & 1); s.fp[cur].use(); s.fp[cur].clear(0, 0, 0, 0); s.pz[prev].use(2); s.p["pass_"] = 1; c.enable(m.BLEND); c.blend_func = m.ONE, m.ONE; c.blend_equation = m.MAX; s.draw(sc, True, False)
            c.blend_equation = m.FUNC_ADD; s.fc.use(); s.pz[cur].use(2); s.p["pass_"] = 2; s.draw(sc, True, True)
        c.disable(m.BLEND); return np.frombuffer(s.fc.read(components=3), np.uint8).reshape(H, W, 3)[::-1].astype(int)

def cameras(code, n, seed):
    """standing points on up-facing collision faces. Record +0x48 = vertex count; for 3 the face is v1,v2,v3 and v0 is only the bounding circle centre"""
    import col; d = open(f"{ROOT}/extracted/Media/Collision/COL_{code}.bin", "rb").read(); at = col.parse(d)[3]; q = np.array([struct.unpack_from("<17f", d, x) for x in at]); nv = np.array([struct.unpack_from("<I", d, x + 72)[0] for x in at]); assert set(nv) <= {3, 4}
    v = q[:, 5:17].reshape(-1, 4, 3); mid = np.where((nv == 3)[:, None], v[:, 1:].mean(1), v.mean(1))[q[:, 1] > .97]; r = np.random.default_rng(seed)
    p = mid[r.choice(len(mid), n, replace=False)]; th = r.uniform(0, 2 * np.pi, n); return p + [0, 25, 0], np.stack([np.sin(th), 0 * th, np.cos(th)], 1), mid
def basis(f): r = np.cross(f, [0, 1, 0]); r = r / np.linalg.norm(r); return np.stack([r, np.cross(r, f), f])
HX, HY = np.tan(np.radians(32)), np.tan(np.radians(25))

def main(city, A):
    bank, code, far = CITY[city]; pk = load(f"{A.pak}/{city}.pak"); C = pk["C"]; say = lambda *a: print(f"[{city}]", *a); sz = np.array([c["size"] for c in C]); sec = (sz + 2047) // 2048 * 2048
    say(f"structure OK: {pk['size']/1e6:.2f} MB, {len(C)} chunks {sz.sum()/1e6:.2f} MB, chunk max {sz.max()/1024:.1f} KB median {np.median(sz)/1024:.1f} KB, meshes {sum(len(c['M']) for c in C)}, tris {sum(c['ntri'] for c in C)}, textures {len(pk['T'])}")
    say(f"VRAM textures {pk['vram']/1e6:.2f} MB of {VRAM_BUDGET/1e6} MB -> {'OK' if pk['vram'] <= VRAM_BUDGET else 'OVER'}, {(VRAM_BUDGET-pk['vram'])/1e6:.2f} MB left")
    tx, dr, ob, vb = source(bank, pk)
    # every source vertex must sit on a pack vertex of the same chunk, and surface area must agree
    by = {c["obj"]: c for c in C}; miss = tot = 0; err = 0.; ar = lambda p: np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1).sum() / 2; a0 = a1 = 0.
    so = collections.defaultdict(list)
    for d in dr: so[d["obj"]].append(d["v"][:, :3].astype(float))
    for i, l in so.items():
        c = by[i]; S = np.concatenate(l); a0 += ar(S.reshape(-1, 3, 3)); a1 += sum(ar(c["P"][m["tri"]]) for m in c["M"]); q = np.round((S - c["org"]) / c["sc"]).astype(np.int64); err = max(err, np.abs(q * c["sc"] + c["org"] - S).max()); k = lambda a: ((a[:, 0] + 32768) << 32) + ((a[:, 1] + 32768) << 16) + a[:, 2] + 32768
        u = np.unique(k(q)); miss += (~np.isin(u, k(c["q"].astype(np.int64)))).sum(); tot += len(u)
    say(f"geometry: source tris {sum(len(d['v'])//3 for d in dr)}, max position error {err:.4f} units/axis, source vertices without counterpart {miss}/{tot}, area ratio {a1/a0:.5f}")
    n1 = lambda p: np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]); g0 = sum(n1(d["v"][:, :3].reshape(-1, 3, 3).astype(float)).sum(0) for d in dr); g1 = sum(n1(c["P"][m["tri"]]).sum(0) for c in C for m in c["M"]); ab = lambda s: np.abs(s).sum()
    w0 = sum(ab(n1(d["v"][:, :3].reshape(-1, 3, 3).astype(float)) @ np.array([.31, .77, .55])) for d in dr); say(f"winding: signed face sum differs by {np.abs(g0-g1).max()/w0:.1e} of total area; two-sided meshes {sum(m['two'] for c in C for m in c['M'])}")
    cam, fw, quads = cameras(code, 600, 5); lo = np.array([c["org"] - c["half"] for c in C]); hi = np.array([c["org"] + c["half"] for c in C]); S = quads[::15]; g = np.maximum(np.maximum(lo[None] - S[:, None], S[:, None] - hi[None]), 0)[..., [0, 2]]; near = np.hypot(g[..., 0], g[..., 1]) < far
    x = (near * sec).sum(1); say(f"resident geometry within {far}: p50 {np.percentile(x,50)/1e6:.2f} p90 {np.percentile(x,90)/1e6:.2f} max {x.max()/1e6:.2f} MB (sector padded), chunks max {near.sum(1).max()}")
    M = [m for c in C for m in c["M"]]; mc, mr = np.array([m["c"] for m in M]), np.array([m["r"] for m in M]); nt, ni = np.array([len(m["tri"]) for m in M]), np.array([m["nidx"] for m in M]); R = []; cl = lambda a, z, h: np.abs(a) * np.cos(np.arctan(h)) - z * np.sin(np.arctan(h)) < mr
    for e, f in zip(cam, fw): q = (mc - e) @ basis(f).T; v = (q[:, 2] > -mr) & cl(q[:, 0], q[:, 2], HX) & cl(q[:, 1], q[:, 2], HY) & (q[:, 2] - mr < far); R.append((nt[v].sum(), ni[v].sum(), v.sum()))
    R = np.array(R); f3 = lambda c: "/".join(str(int(np.percentile(R[:, c], p))) for p in (50, 90, 100)); say(f"600 views p50/p90/max: tris {f3(0)}, TA vertices {f3(1)}, mesh headers {f3(2)}; TA vertex data max {(R[:,1].max()+R[:,2].max())*32/1e6:.2f} MB per frame")
    if A.noimg: return
    gl = GL(); gl.nomip = set(); a = gl.scene(tx, dr); t2, d2 = packed(pk); gl.nomip = {i for i, l in t2.items() if len(l) == 1}; b = gl.scene(t2, d2); gl.adj = {(id(b), i): t["adj"] for i, t in enumerate(pk["T"])}; cam, fw, _ = cameras(code, A.views, 3); rows = []; big = 1.05 * far
    for n, (e, f) in enumerate(zip(cam, fw)):
        Vw = np.eye(4); Vw[:3, :3] = basis(f) * [[1], [1], [-1]]; Vw[:3, 3] = -Vw[:3, :3] @ e; Pm = np.array([[1 / HX, 0, 0, 0], [0, 1 / HY, 0, 0], [0, 0, -(big + 5) / (big - 5), -10 * big / (big - 5)], [0, 0, -1, 0]]); Mx = (Pm @ Vw).T.astype("f4").tobytes()
        i0, i1 = gl.view(a, Mx), gl.view(b, Mx); df = np.abs(i0 - i1); mse = ((i0 - i1) ** 2).mean(); rows.append((df.mean(), 10 * np.log10(65025 / max(mse, 1e-9)), (df.max(2) > 48).mean() * 100))
        s = np.concatenate([i0, i1, np.clip(df * 4, 0, 255)], 1).astype(np.uint8); Image.fromarray(s).save(f"{ROOT}/analysis/preview/dc_{city}_{n}.png"); say(f"view {n}: mean abs diff {rows[-1][0]:.2f}/255, PSNR {rows[-1][1]:.1f} dB, pixels differing >48: {rows[-1][2]:.2f}%")
    r = np.array(rows); say(f"images (left source, middle pack, right diff x4): mean abs {r[:,0].mean():.2f}, PSNR mean {r[:,1].mean():.1f} min {r[:,1].min():.1f} dB, >48: {r[:,2].mean():.2f}%")

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("city", choices=[*CITY, "all"]); ap.add_argument("--pak", default=f"{ROOT}/build/data"); ap.add_argument("--views", type=int, default=8); ap.add_argument("--noimg", action="store_true"); A = ap.parse_args()
    if A.city == "all":
        rest = [a for a in sys.argv[1:] if a != "all"]; ps = [subprocess.Popen([sys.executable, __file__, c, *rest], stdin=subprocess.DEVNULL) for c in CITY]; sys.exit(max(p.wait() for p in ps))
    main(A.city, A)
