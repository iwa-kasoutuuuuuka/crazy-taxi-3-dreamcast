"""Adds what the banks of convert_audio.py and convert_ending.py leave out (docs/AUDIO.md): usage convert_sound2.py [OUT]
 hud.snd           + 0x30002 0x3001D 0x3001E 0x3001F (destination list, left and right, end of a value, B)
 traf.snd          0x20013..1D: hits against other cars
 eng_{bicycle,babycar,horse}.snd  + the cheer of the vehicle (0x30000, 0x30005, 0x30007): sound_play looks there too
 result.snd        result screen: 0x40004 0x40005 0x40006 0x4000E 0x40013, from menu.snd
 ride.snd          0x30000 0x30006 0x30007: the vehicles call when they are chosen (0x1CDEA8)
 crazy1d.snd       0x3010003 of crazyx.snd: the tornado of stage 1-D, where traf.snd has to fit too
 say.vox           + the twelve lines of the drivers at the choice (0x1CDF18) and announcer lines of the menus, the countdown, the time bonus, Crazy X, the result screen and the class at the end of a replay; 0x3001B, heard only in the menu
Reads build/data/audio and build/work_end/out/say.vox, writes to OUT (default build/work_snd2/out). A sound that is there already is not changed."""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import convert_audio as A
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); D = R + "/build/data/audio/"
SAY = [*range(0x12, 0x27), 0x28, 0x29, 0x2a, 0x2b, 0x2c, 0x2d, 0x2e, *range(0x30, 0x3a), 0x3b, 0x42, *range(0x4e, 0x52), *range(0x5c, 0x69), 0x70, 0x71, *range(0x75, 0x7b), 0x7c, 0x7e, 0x80, 0x82, *range(0x83, 0x89), 0x90, 0x91, *range(0x9b, 0xad), *range(0xaf, 0xb6)]
def read(p):
    b = open(p, "rb").read(); n, do = struct.unpack_from("<2I", b, 4); E = {}
    for i in range(n): e = b[32 + 32 * i:64 + 32 * i]; k, o, z = struct.unpack_from("<3I", e); E[k] = (e[12:], b[do + o:do + o + z])
    return b[:32], E
def write(p, h, E, magic=None):
    T = b""; B = bytearray()
    for k in sorted(E): e, d = E[k]; T += struct.pack("<3I", k, len(B), len(d)) + e; B += d + bytes(-len(d) % 32)
    open(p, "wb").write((magic or h[:4]) + struct.pack("<4I", len(E), 32 + len(T), len(B), max(len(d) for _, d in E.values())) + h[20:32] + T + B); print(p, len(E), "sounds,", len(B), "bytes")
def main():
    out = (sys.argv[1] if len(sys.argv) > 1 else R + "/build/work_snd2/out") + "/"; os.makedirs(out, exist_ok=True)
    if hasattr(A, "lib"): A.lib()
    J = {j[0]: j for j in A.bank_jobs("taxi0.bin", 0)[0]}
    def new(k): b, q = A.fx(J[k]); return struct.pack("<IIIhBBI", q["n"], max(q["ls"], 0), round(q["rate"]), q["vol"], int(q["ls"] >= 0), max(1, round(255 * 10 ** (q["vol"] / 2000))), q["voices"]), b
    for f, ids in (("hud.snd", (0x30002, 0x3001d, 0x3001e, 0x3001f)), ("eng_bicycle.snd", (0x30000,)), ("eng_babycar.snd", (0x30005,)), ("eng_horse.snd", (0x30007,))):
        h, E = read(D + f); E.update({k: new(k) for k in ids if k not in E}); write(out + f, h, E)
    write(out + "traf.snd", h, {k: new(k) for k in range(0x20013, 0x2001e)})
    for f, g, ids in (("result.snd", "menu.snd", (0x40004, 0x40005, 0x40006, 0x4000e, 0x40013)), ("crazy1d.snd", "crazyx.snd", (0x3010003,)), ("ride.snd", "menu.snd", (0x30000, 0x30006, 0x30007))): h, E = read(D + g); write(out + f, h, {k: E[k] for k in ids})
    _, S = read(D + "speech.vox"); h, E = read(R + "/build/work_end/out/say.vox"); E.update({k: S[k] for k in [0x1000000 + d for d in range(12)] + [0x1010000 + k for k in SAY] if k not in E}); E.setdefault(0x3001b, read(D + "menu.snd")[1][0x3001b]); write(out + "say.vox", h, E)
if __name__ == "__main__": main()
