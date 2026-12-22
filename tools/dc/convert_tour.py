"""3-B と S-S で助手席に座る芸人 (0x9E8D0) の動きを、変換済みの build/data/chars/all_*.mot から抜き出す。先に convert_chars.py。
usage: convert_tour.py [--out DIR=build/data/pass]
  s71.mot  種別71 (S-S): 出す 0x7A5C、最後 0x8434      s95.mot  種別95 (3-B): 出す 0x2E34C4、最後 0x2E3F30、手に持つ物 0x2E2BBC 0x2E318C 0x2E2EA4"""
import argparse, os, struct
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SETS = {"s71": ("all_com", (0x7A5C, 0x8434)), "s95": ("all_lv", (0x2E2BBC, 0x2E2EA4, 0x2E318C, 0x2E34C4, 0x2E3F30))}
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--src", default=os.path.join(R, "build", "data", "chars")); ap.add_argument("--out", default=os.path.join(R, "build", "data", "pass")); a = ap.parse_args(); os.makedirs(a.out, exist_ok=True)
    for name, (src, ids) in SETS.items():
        d = open(os.path.join(a.src, src + ".mot"), "rb").read(); magic, ver, n, size, at, data = struct.unpack_from("<IHHIII", d)
        T = {}
        for i in range(n): e = struct.unpack_from("<IIHBBI", d, at + 16 * i); T[e[0]] = e
        rows = b""; body = b""; base = 32 + 16 * len(ids)
        for i in ids: _, off, fr, ch, rig, sz = T[i]; rows += struct.pack("<IIHBBI", i, base + len(body), fr, ch, rig, sz); body += d[off:off + sz] + bytes(-sz % 4)
        out = struct.pack("<IHHIII12x", magic, ver, len(ids), base + len(body), 32, base) + rows + body
        open(os.path.join(a.out, name + ".mot"), "wb").write(out); print(name, len(out), "B,", len(ids), "motions")
if __name__ == "__main__": main()
