"""Draws a recorded Dreamcast TA stream (build/host/*.ta + .vram) using only what the PVR2 would see: polygon headers, vertices, VRAM.
Not a chip emulation: translucent polygons are drawn in submission order, mip selection is the GPU's.
usage: ta_render.py ac_00600 ... [--cull keep|swap|off]   -> analysis/preview/ta_*.png"""
import os, sys, numpy as np, moderngl
from PIL import Image
H = os.path.dirname(os.path.abspath(__file__)); R = os.path.join(H, "..", ".."); sys.path.insert(0, H)
from verify_city import texture
VS = """#version 330
in vec3 p; in vec2 t; in vec4 c; out vec2 uv; out vec4 col;
void main(){ float w=1.0/p.z; gl_Position=vec4((p.x/320.0-1.0)*w,(1.0-p.y/240.0)*w,(p.z*7.8-1.0)*w,w); uv=t; col=c; }"""
FS = """#version 330
uniform sampler2D s; uniform int tx, env, pt; in vec2 uv; in vec4 col; out vec4 o;
void main(){ vec4 t=tx==1?texture(s,uv):vec4(1); vec4 r;
 if(tx==0) r=col; else if(env==0) r=t; else if(env==1) r=vec4(col.rgb*t.rgb,t.a); else if(env==2) r=vec4(mix(col.rgb,t.rgb,t.a),col.a); else r=col*t;
 if(pt==1){ if(r.a<0.5) discard; r.a=1.0; } if(pt==2) r.a=1.0; o=r; }"""
def main(a):
    cull = a[a.index("--cull") + 1] if "--cull" in a else "keep"; names = [x for x in a if "_" in x]
    g = moderngl.create_standalone_context(); pr = g.program(VS, FS); S = 2; cache = {}
    BL = {0: g.ZERO, 1: g.ONE, 2: g.DST_COLOR, 3: g.ONE_MINUS_DST_COLOR, 4: g.SRC_ALPHA, 5: g.ONE_MINUS_SRC_ALPHA, 6: g.DST_ALPHA, 7: g.ONE_MINUS_DST_ALPHA}
    for n in names:
        B = os.path.join(R, "build", "host"); d = np.fromfile(os.path.join(B, n + ".ta"), "<u4").reshape(-1, 8); vr = open(os.path.join(B, n.split("_")[0] + ".vram"), "rb").read()
        fb = g.framebuffer([g.texture((640 * S, 480 * S), 4)], g.depth_renderbuffer((640 * S, 480 * S))); fb.use(); g.clear(.45, .6, .85, 1, depth=0.0)
        g.enable(g.DEPTH_TEST | g.BLEND); g.depth_func = ">="; hdr = np.nonzero(d[:, 0] >> 29 == 4)[0]; ends = np.r_[hdr[1:], len(d)]; f = d.view("<f4"); cnt = {0: 0, 2: 0, 4: 0}; culled = 0
        for h, e in zip(hdr, ends):
            pcw, isp, tsp, tcw = (int(x) for x in d[h, :4]); L = pcw >> 24 & 7; v = f[h + 1:e]; fl = d[h + 1:e, 0]
            if len(v) < 3: continue
            if v[0, 3] > 100: continue                                    # HUD
            eol = (fl >> 28 & 1).astype(bool); st = np.r_[0, np.nonzero(eol)[0] + 1]; assert eol[-1], "strip not closed"
            k = np.arange(len(v)); pos = k - st[np.searchsorted(st, k, "right") - 1]; i = k[pos >= 2]; odd = pos[i] & 1
            tri = np.stack([np.where(odd, i - 1, i - 2), np.where(odd, i - 2, i - 1), i], 1); q = v[:, 1:3].astype(float)
            a1, a2 = q[tri[:, 1]] - q[tri[:, 0]], q[tri[:, 2]] - q[tri[:, 0]]; A = a1[:, 0] * a2[:, 1] - a1[:, 1] * a2[:, 0]; m = isp >> 27 & 3      # y down: A < 0 = counter-clockwise on screen
            if cull == "swap" and m > 1: m ^= 1
            if cull != "off" and m > 1: keep = A > 0 if m == 2 else A < 0; culled += int((~keep).sum()); tri = tri[keep]
            if not len(tri): continue
            cnt[L] += len(tri); c = d[h + 1:e, 6]; col = np.stack([c >> 16 & 255, c >> 8 & 255, c & 255, c >> 24], 1) / 255
            vb = np.concatenate([v[:, 1:6], col], 1).astype("f4"); tx = bool(pcw & 8); assert tx == bool(isp >> 25 & 1) and isp >> 29 == 6
            if tx:
                key = (n[:2], tcw, tsp & 63)
                if key not in cache:
                    w, hh = 8 << (tsp >> 3 & 7), 8 << (tsp & 7); ad = (tcw & 0x1FFFFF) << 3; mip, vq = tcw >> 31, tcw >> 30 & 1
                    lv = [(w >> i) * (hh >> i) for i in range(w.bit_length())] if mip else [w * hh]
                    if vq: sz = 2048 + sum(max(1, x // 4) for x in lv)
                    else: sz = sum(lv) * 2 + (6 if mip else 0)
                    I = texture(vr[ad:ad + sz], tcw, w, hh); t = g.texture((w, hh), 4, I[0].tobytes())
                    if mip:
                        t.build_mipmaps()
                        for i, l in enumerate(I): t.write(l.tobytes(), level=i)
                        t.filter = (g.LINEAR_MIPMAP_LINEAR, g.LINEAR)
                    cache[key] = t
                t = cache[key]; um = tsp >> 15 & 3; t.repeat_x, t.repeat_y = not um & 2, not um & 1; t.use(0)
            pr["tx"], pr["env"], pr["pt"] = int(tx), tsp >> 6 & 3, {4: 1, 0: 2}.get(L, 0)
            g.blend_func = (BL[tsp >> 29], BL[tsp >> 26 & 7]) if L == 2 else (g.ONE, g.ZERO); fb.depth_mask = L != 2
            b = g.buffer(vb.tobytes()); ib = g.buffer(tri.astype("i4").tobytes()); a_ = g.vertex_array(pr, [(b, "3f 2f 4f", "p", "t", "c")], ib); a_.render(); a_.release(); b.release(); ib.release()
        im = Image.frombytes("RGB", (640 * S, 480 * S), fb.read(components=3)).transpose(Image.FLIP_TOP_BOTTOM).resize((640, 480), Image.LANCZOS)
        im.save(os.path.join(R, "analysis", "preview", f"ta_{n}_{cull}.png")); print(n, "headers", len(hdr), "bytes", d.nbytes, "drawn tris OP/PT/TR", cnt[0], cnt[4], cnt[2], "culled", culled)
main(sys.argv[1:])
