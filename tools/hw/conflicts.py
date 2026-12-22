"""Names the lines that throw each other out of the operand cache.  conflicts.py SYMBOLS PREFIX.conf.csv [n]
SYMBOLS: sh-elf-nm -n viewer.elf | awk '{print $1,$3}';  the csv comes from sh4sim ... conf=1.  Output: refetches per frame (each about 20 CPU cycles)."""
import bisect, csv, sys
S = [l.split() for l in open(sys.argv[1]) if len(l.split()) == 2]; S = [(int(a, 16) & 0x1fffffff, n) for a, n in S if a[:2] == "8c"]; A = [a for a, _ in S]; end = max(A)
def name(a):
    a = int(a, 16) & 0x1fffffff | 0xc000000; i = bisect.bisect_right(A, a + 31) - 1
    return "stack" if a > 0xcf00000 else "heap" if a > end else f"{S[i][1]}{a - S[i][0]:+#x}" if i >= 0 else "?"
D = {}
for r in csv.DictReader(open(sys.argv[2])): k = tuple(sorted((name(r["missed"]), name(r["thrown_out_by"])))); D[k] = D.get(k, 0) + float(r["per_frame"])
print(f"{sum(D.values()):8.0f} refetches per frame, about {sum(D.values()) * 20 / 2e5:.2f} ms")
for k, v in sorted(D.items(), key=lambda x: -x[1])[:int(sys.argv[3]) if len(sys.argv) > 3 else 12]: print(f"{v:8.0f}  {k[0]}  <->  {k[1]}")
