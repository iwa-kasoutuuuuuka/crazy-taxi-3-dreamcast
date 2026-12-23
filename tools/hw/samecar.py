# samecar.py TAGA TAGB scenes: same car? the eye after the same number of physics steps, two versions
import csv,sys
A,B=sys.argv[1:3]
for s in sys.argv[3:]:
    M=[]
    for t in(A,B):
        d={};n=0
        for r in csv.DictReader(open(f"o/{t}_{s}.frames.csv")): n+=int(r["steps"]); d.setdefault(n,(r["ex"],r["ey"],r["ez"]))
        M.append(d)
    k=[n for n in M[0] if n in M[1]]; bad=[n for n in k if M[0][n]!=M[1][n]]; print(s,"compared at",len(k),"step counts, different",len(bad),bad[:4],[ (M[0][n],M[1][n]) for n in bad[:2]])
