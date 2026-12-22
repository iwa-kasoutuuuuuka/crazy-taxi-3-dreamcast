"""ground.py DATA_DIR CITY X Z... : every surface of the city pack (visual, list 0 OP 1 PT 2 TR) and of xx.sky over a point; to see whether something should be drawn where the car stands."""
import sys, struct
D, C = sys.argv[1:3]; P = [(float(a), float(b)) for a, b in zip(sys.argv[3::2], sys.argv[4::2])]
b = open(f'{D}/{C}.pak', 'rb').read(); H = struct.unpack_from('<IHH4s14I', b); nc, cd = H[5], H[6]
def hit(t, x, z):
    (ax, ay, az), (bx, by, bz), (cx, cy, cz) = t; d = (bz-cz)*(ax-cx) + (cx-bx)*(az-cz)
    if abs(d) < 1e-6: return
    u = ((bz-cz)*(x-cx) + (cx-bx)*(z-cz)) / d; v = ((cz-az)*(x-cx) + (ax-cx)*(z-cz)) / d
    if u >= 0 and v >= 0 and u+v <= 1: return u*ay + v*by + (1-u-v)*cy
for x, z in P:
    print(f'== {x} {z}')
    for i in range(nc):
        e = struct.unpack_from('<8f3I2H4I', b, cd + 64*i); o, s, h = e[:3], e[3], e[4:7]
        if abs(x-o[0]) > h[0]+1 or abs(z-o[2]) > h[2]+1: continue
        q = e[8]; m = struct.unpack_from('<I4H5I', b, q); co, vo = m[5], m[6]; n = 0
        for k in range(m[1]):
            M = struct.unpack_from('<3hHIII2b2B4H', b, q + 32 + 32*k); L = 0 if k < m[2] else 1 if k < m[2]+m[3] else 2; v = M[6]
            for c in range(M[11], M[11]+M[12]):
                K = struct.unpack_from('<3hH3bBHH', b, q + co + 16*c); S = []; ys = []
                for j in range(v, v+K[9]):
                    p = struct.unpack_from('<3hH', b, q + vo + 16*j); S.append([o[a] + p[a]*s for a in range(3)])
                    if len(S) > 2:
                        y = hit(S[-3:], x, z)
                        if y is not None: ys.append(y)
                    if p[3] & 0x1000: S = []
                v += K[9]
                for y in ys: print(f'  chunk {i} id {e[10]:x} mesh {k} list {L} flags {M[9]} y {y:.1f}  cluster normal {[round(a/127,2) for a in K[4:7]]} spread {K[7]} offset {K[8]}')
