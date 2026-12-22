"""Street-level perspective render + visible-triangle budget.
usage: street.py OUTPREFIX SPLINE NVIEWS BANKBASE..."""
import sys, os, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, moderngl
from PIL import Image
import gxmd, gxtx
out, spl, nv, bases = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4:]
W, H = 640, 480
FAR = (1500, 3000, 4000, 6000)
ctx = moderngl.create_standalone_context()
pr = ctx.program(vertex_shader="#version 330\nuniform mat4 M;in vec3 p;in vec2 t;in vec4 c;out vec2 T;out vec4 C;void main(){gl_Position=M*vec4(p,1);T=t;C=c;}",
  fragment_shader="#version 330\nuniform sampler2D S;in vec2 T;in vec4 C;out vec4 o;void main(){o=texture(S,T)*C;if(o.a<.35)discard;}")
fb = ctx.framebuffer([ctx.texture((W, H), 4)], ctx.depth_renderbuffer((W, H))); ctx.enable(moderngl.DEPTH_TEST)
white = ctx.texture((1, 1), 4, b"\xff" * 4)
draw = []; C = []; R = []; N = []; TXK = []; VBK = []; VBS = []; texsz = {}
for bi, b in enumerate(bases):
    d = open(b + ".mdl", "rb").read(); vbs, obs, _ = gxmd.parse(d); t = open(b + ".art", "rb").read(); eo = gxtx.offsets(t); TX = {}
    for o in obs:
        for m in o["meshes"]:
            T = gxmd.tris(m)
            if not len(T): continue
            v = vbs[m["vb"]]; P = gxmd.field(v, "pos"); q = T.ravel(); tx = m["tex"][0] if m["tex"] else -1
            uv = gxmd.field(v, "uv0")[q] if "uv0" in v["off"] else np.zeros((len(q), 2), "f4"); df = m["diffuse"]
            col = gxmd.field(v, "col")[q][:, [2, 1, 0, 3]] / 255. if "col" in v["off"] else np.tile([(df >> 16 & 255) / 255, (df >> 8 & 255) / 255, (df & 255) / 255, 1], (len(q), 1))
            if not m["tag"] & 0x10:            # no baked colours: runtime lit -> approximate sun + ambient
                L = np.array([.4, .8, .45]); k = np.clip(gxmd.field(v, "nrm")[q] @ L, 0, 1)[:, None] if "nrm" in v["off"] else 1
                am, di = m["hdr"][12], df; f3 = lambda c: np.array([c >> 24 & 255, c >> 16 & 255, c >> 8 & 255]) / 255
                col = np.concatenate([np.clip(f3(am) + f3(di) * k * .7, 0, 1) * np.ones((len(q), 1)), np.ones((len(q), 1))], 1)
            if m["xlu"] == 0: col = np.concatenate([col[:, :3], np.ones((len(col), 1))], 1)   # opaque pass ignores vertex alpha
            if tx not in TX and 0 <= tx < len(eo):
                im, _, _ = gxtx.decode(t, eo[tx]); TX[tx] = ctx.texture((im.shape[1], im.shape[0]), 4, im.tobytes()); TX[tx].build_mipmaps(); texsz[(bi, tx)] = im.shape[0] * im.shape[1]
            pp = P[q]; lo, hi = pp.min(0), pp.max(0)
            bf = ctx.buffer(np.concatenate([pp, uv, col], 1).astype("f4").tobytes())
            draw.append((m["xlu"] != 0, TX.get(tx, white), ctx.vertex_array(pr, [(bf, "3f 2f 4f", "p", "t", "c")])))
            C.append((lo + hi) / 2); R.append(np.linalg.norm(hi - lo) / 2); N.append((len(T), len(np.unique(q)))); TXK.append((bi, tx))
C, R, N = np.array(C), np.array(R), np.array(N)
import col                                   # cameras stand on up-facing collision quads
cd = open(spl, "rb").read(); qs = np.array([struct.unpack_from("<17f", cd, q) for q in col.parse(cd)[3]]); rng = np.random.default_rng(3)
qs = qs[qs[:, 1] > .97]; qs = qs[rng.choice(len(qs), nv, replace=False)]
S = np.repeat(qs[:, 5:17].reshape(-1, 4, 3).mean(1), 2, 0); th = rng.uniform(0, 6.283, nv); S[1::2] += np.stack([np.sin(th), 0 * th, np.cos(th)], 1) * 100
ks = np.arange(0, nv * 2, 2)
order = sorted(range(len(draw)), key=lambda i: draw[i][0]); res = []
for n, k in enumerate(ks):
    e = S[k] + [0, 25, 0]; f = S[k + 1] - S[k]
    L = np.linalg.norm(f)
    if not 1 < L < 2000: continue
    f = f / L;  s = np.cross(f, [0, 1, 0]); s /= np.linalg.norm(s); u = np.cross(s, f)
    c = (C - e) @ np.stack([s, u, f], 1); hx, hy = np.tan(np.radians(32)), np.tan(np.radians(25)); row = []
    vis0 = (c[:, 2] > -R) & (np.abs(c[:, 0]) * np.cos(np.arctan(hx)) - c[:, 2] * np.sin(np.arctan(hx)) < R) & (np.abs(c[:, 1]) * np.cos(np.arctan(hy)) - c[:, 2] * np.sin(np.arctan(hy)) < R)
    for far in FAR:
        v = vis0 & (c[:, 2] - R < far); row += [N[v, 0].sum(), v.sum(), sum(texsz.get(x, 0) for x in {TXK[i] for i in np.nonzero(v)[0]}) / 1e6]
    res.append(row)
    if n % max(1, len(ks) // 6) == 0:
        V = np.eye(4); V[0, :3], V[1, :3], V[2, :3] = s, u, -f; V[:3, 3] = -V[:3, :3] @ e
        a, z = 5., 6000.; Pm = np.array([[1 / hx, 0, 0, 0], [0, 1 / hy, 0, 0], [0, 0, -(z + a) / (z - a), -2 * z * a / (z - a)], [0, 0, -1, 0]]); pr["M"].write((Pm @ V).T.astype("f4").tobytes())
        fb.use(); fb.clear(.45, .6, .85, 1)
        for i in order:
            if vis0[i]: draw[i][1].use(); draw[i][2].render()
        Image.frombytes("RGB", (W, H), fb.read(components=3)).transpose(Image.FLIP_TOP_BOTTOM).save(f"{out}_{n:03d}.png")
r = np.array(res, float)
print(out, "views", len(r)); print("far(units)  tris p50/p90/max   meshes p50/max   Mtexel p50/max")
for i, far in enumerate(FAR): x = r[:, i * 3:]; print(f"{far!s:>8}  {np.percentile(x[:,0],50):.0f}/{np.percentile(x[:,0],90):.0f}/{x[:,0].max():.0f}   {np.percentile(x[:,1],50):.0f}/{x[:,1].max():.0f}   {np.percentile(x[:,2],50):.2f}/{x[:,2].max():.2f}")
