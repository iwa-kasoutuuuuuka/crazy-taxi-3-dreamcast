"""Which waiting customers appear: 0x5AB30 with the parts of the city (0x2E6F0, 0x2DC70) against game_step with game_regions.  docs/GAME.md
gcc -std=c99 -O2 -shared -DREGION_CHECK -Isrc/dc -Isrc/reference -o build/ref/region.dll tools/region_check.c src/reference/{game_ref,peds_ref,props_ref,prp_ground}.c src/dc/col2.c -lm
usage: region_check.py DLL [places=3000]"""
import sys, os, struct, random, ctypes as C
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import peds_check as K, gamedata
lib = C.CDLL(os.path.abspath(sys.argv[1])); N = int(sys.argv[2]) if len(sys.argv) > 2 else 3000
import phys_emu
for n, c in enumerate(("ac", "lv", "sa")):
    E = K.emu(n); E.hooks[0x5a6f0] = lambda a: 0; E.hooks[0x5b180] = lambda a: 0; prp, _ = K.buf(c + ".prp"); d = open(os.path.join(K.DATA, c + ".prp"), "rb").read(128); o, ln = struct.unpack_from("<2I", d, 116); gam, _ = K.buf(c + ".gam")
    for v in (0, 1):
        raw = open(os.path.join(E.ROOT, "extracted", "Media", "PasDat", f"CT2KC{n+1}_{v}.D00"), "rb").read(350 * 28); E.mem[0x2bba80:0x2bba80 + len(raw)] = raw; S = 0x2bf140; E.S4(0x2c1214, 350); E.S4(0x2c1218, S); E.S4(0x2c121c, 0x2bba80); reg = []
        for i in range(350):
            use = raw[28*i + 12] != 255; r = -1
            if use: E.st.clear(); E.call(0x2e2e0, 0x2bba80 + 28*i); r = E.sx(E.r[0], 32)
            E.S4(S + 24*i + 4, r); reg.append(r if use else None)
        assert lib.rc_open(C.byref(prp, o), ln, C.byref(gam), v); m = lib.rc_count(); ids = [i for i in range(350) if reg[i] is not None]; assert m == len(ids)
        bad = [i for k, i in enumerate(ids) if lib.rc_region(k) != reg[i]]
        R = random.Random(5 + v); near = shown = diff = 0; p = [struct.unpack_from("<3f", raw, 28*i) for i in ids]; walk = list(zip(R.sample(p, 40), R.sample(p, 40)))
        for f in range(N):
            a, b = walk[f * 40 // N]; w = (f % (N // 40)) / (N // 40); q = [x + (y - x) * w for x, y in zip(a, b)]; K.putv(0x21c8a4, q)
            for i in range(350): E.S4(S + 24*i, 0 if reg[i] is not None else 0xffffffff)
            E.st.clear(); E.call(0x2e6f0)
            for _ in range(2): E.st.clear(); E.call(0x5ab30)
            x = {i for i in ids if E.L4(S + 24*i) == 1}; lib.rc_at((C.c_float*3)(*q)); y = {i for k, i in enumerate(ids) if lib.rc_shown(k)}
            z = {i for i, e in zip(ids, p) if (e[0]-q[0])**2 + (e[2]-q[2])**2 < 490000}; near += len(z); shown += len(x); diff += x != y
        print(c, v, "customers", m, "in no part", sum(r == -1 for r in reg if r is not None), "wrong part", len(bad), "| places", f + 1, "different", diff, "| within 700:", near, "shown", shown)
