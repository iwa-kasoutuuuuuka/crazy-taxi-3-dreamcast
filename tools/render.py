"""Off-screen preview of a bank.  usage: render.py BANKBASE OUT.png [obj index|all] [yaw pitch] [zoom] [cx cy cz]"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, moderngl
from PIL import Image
import gxmd, gxtx
def main(base, out, which="all", yaw=35, pitch=30, zoom=1.0, *c):
    d = open(base + ".mdl", "rb").read(); vbs, obs, _ = gxmd.parse(d); t = open(base + ".art", "rb").read(); eo = gxtx.offsets(t)
    ctx = moderngl.create_standalone_context(); W, H = 1400, 900
    sel = obs if which == "all" else [obs[int(i)] for i in which.split(",")]
    P = {i: gxmd.field(v, "pos") for i, v in enumerate(vbs)}
    pts = np.concatenate([P[m["vb"]][m["idx"]] for o in sel for m in o["meshes"] if len(m["idx"])])
    lo, hi = np.percentile(pts, 1, 0), np.percentile(pts, 99, 0); cen = np.array([float(x) for x in c]) if c else (lo + hi) / 2; r = np.linalg.norm(hi - lo) / 2 / float(zoom)
    a, b = np.radians(float(yaw)), np.radians(float(pitch))
    f = -np.array([np.sin(a) * np.cos(b), np.sin(b), np.cos(a) * np.cos(b)]); s = np.cross(f, [0, 1, 0]); s /= np.linalg.norm(s); u = np.cross(s, f)
    V = np.eye(4); V[0, :3], V[1, :3], V[2, :3] = s, u, f; V[:3, 3] = -V[:3, :3] @ cen
    O = np.diag([1 / (r * W / H), 1 / r, 1 / (r * 8), 1]); M = (O @ V).T.astype("f4")
    pr = ctx.program(vertex_shader="#version 330\nuniform mat4 M;in vec3 p;in vec2 t;in vec4 c;out vec2 T;out vec4 C;void main(){gl_Position=M*vec4(p,1);T=t;C=c;}",
      fragment_shader="#version 330\nuniform sampler2D S;in vec2 T;in vec4 C;out vec4 o;void main(){o=texture(S,T)*C;if(o.a<.35)discard;}")
    pr["M"].write(M.tobytes()); fb = ctx.framebuffer([ctx.texture((W, H), 4)], ctx.depth_renderbuffer((W, H))); fb.use(); fb.clear(.45, .6, .8, 1); ctx.enable(moderngl.DEPTH_TEST)
    white = ctx.texture((1, 1), 4, b"\xff" * 4); TX = {}
    batches = {}
    for o in sel:
        for m in o["meshes"]: batches.setdefault((m["vb"], m["tex"][0] if m["tex"] else -1, m["diffuse"], m["xlu"] != 0), []).append(gxmd.tris(m))
    for (vb, tx, df, x), T in sorted(batches.items(), key=lambda k: k[0][3]):
        T = np.concatenate(T).ravel()
        if not len(T): continue
        v = vbs[vb]; uv = gxmd.field(v, "uv0") if "uv0" in v["off"] else np.zeros((v["n"], 2), "f4")
        col = gxmd.field(v, "col")[:, [2, 1, 0, 3]] / 255. if "col" in v["off"] else np.tile([(df >> 16 & 255) / 255, (df >> 8 & 255) / 255, (df & 255) / 255, 1], (v["n"], 1))
        A = np.concatenate([P[vb], uv, col], 1).astype("f4")[T]
        if tx not in TX and 0 <= tx < len(eo):
            im, _, _ = gxtx.decode(t, eo[tx]); TX[tx] = ctx.texture((im.shape[1], im.shape[0]), 4, im.tobytes()); TX[tx].build_mipmaps()
        TX.get(tx, white).use(); b_ = ctx.buffer(A.tobytes()); ctx.vertex_array(pr, [(b_, "3f 2f 4f", "p", "t", "c")]).render(); b_.release()
    Image.frombytes("RGB", (W, H), fb.read(components=3)).transpose(Image.FLIP_TOP_BOTTOM).save(out); print(out, "bounds", lo.round(), hi.round())
main(*sys.argv[1:])
