"""元の明かりの処理 0x13610 を x86 エミュレーターで動かし、light.py の値と比べる。usage: emu_light.py [街ごとの位置の数]"""
import sys, os
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); sys.path[:0] = [R + "/tools", R + "/tools/look"]
import phys_emu as E, light, numpy as np, struct
E.hooks[0xa6eb0] = lambda a: 4                       # back buffer clear colour
E.hooks[0x130b0] = lambda a: None                    # sends the fog values to D3D; they are read from memory instead
def frame(city, pos, stage=None, cam=None, under=0):
    """-> ambient, diffuse, direction vector, fog colour, fog density as the original leaves them"""
    E.st.clear(); E.S4(0x2ba394, city)
    if stage is not None: E.S4(0x2ba390, stage)
    for k in range(3): E.SF(E.CAR + 0x84 + 4 * k, float(pos[k]))
    E.S1(0x2234e0, under); E.call(0x13610); f = lambda a, n=3: np.array([E.LF(a + 4 * k) for k in range(n)])
    return dict(light=f(0x2c180c, 17), fog=f(0x1bde08, 6), fa=f(0x215630, 2))
if __name__ == "__main__":
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 20; E.S4(0x2ba37c, 1)
    # the view matrix on the stack at 0x215680 (index 0x215e80): identity, so that the vector stays in the world
    E.S4(0x215e80, 0); [E.SF(0x215680 + 4 * i, 1.0 if i % 5 == 0 else 0.0) for i in range(16)]
    for name, c in light.CITY.items():
        S = np.frombuffer(open(f"{R}/build/work_look/scene/{name}.stn", "rb").read(), "<f4").reshape(-1, 24); T = light.table(name); r = np.random.default_rng(3); P = [S[i, :3] for i in np.linspace(0, len(S) - 1, n).astype(int)]
        for z in T[1]: P += [z["c"], z["c"] + [z["r"] * (z["inner"] + .5 * (1 - z["inner"])), 0, 0], z["c"] + [0, 0, z["r"] * 1.01]]
        w = [0.] * 5
        for p in P:
            q = frame(c, p); a, d, L, fc, fd = light.at(T, p); g = q["light"]; e = [np.abs(g[5:8] - a).max(), np.abs(g[0:3] - d).max(), np.abs(g[14:17] - L).max(), 0, 0]; w = np.maximum(w, e)
        print(name, "positions", len(P), "zones", len(T[1]), "largest error: ambient %.6f diffuse %.6f direction %.6f" % tuple(w[:3])); print("   sample", np.round(g, 3).tolist(), "fog", q["fog"].round(5).tolist(), q["fa"].tolist())
    E.S4(0x2ba38c, 0)
    for name, s in light.CX.items():
        q = frame(3, (0, 0, 0), s); T = light.table(name); a, d, L, fc, fd = light.at(T, (0, 0, 0)); g = q["light"]; print(name, "err", np.abs(g[5:8] - a).max().round(6), np.abs(g[0:3] - d).max().round(6), np.abs(g[14:17] - L).max().round(6), "fog", q["fog"].round(6).tolist(), q["fa"].tolist())
