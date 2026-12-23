# hotfunc.py TAG N scenes : time per function, over all frames and in the frames longer than hot=MS (sh4sim ... hot=14). Run in the folder that has o/
import csv,sys
T=sys.argv[1];n=int(sys.argv[2]);S=sys.argv[3:]
D={};H={}
for s in S:
    for r in csv.DictReader(open(f"o/{T}_{s}.func.csv")): D.setdefault(r["function"],{})[s]=r
    try:
        for r in csv.reader(open(f"o/{T}_{s}.hot.csv")):
            if r[0]=="function": print(s,r[1]); continue
            H.setdefault(r[0],{})[s]=float(r[1])
    except Exception as e: print(s,e)
k=sorted(D,key=lambda f:-max(H.get(f,{}).get(s,0)+float(D[f].get(s,{}).get("ms_self",0) or 0)*.01 for s in S))[:n]
print(f"{'function':26} "+"  ".join(f"{s+' self total calls if/data HOT':>38}" for s in S))
for f in k: print(f"{f[:26]:26} "+"  ".join((lambda r: f"{float(r['ms_self']):6.3f} {float(r['ms_total']):6.3f} {float(r['calls']):8.1f} {float(r['ifetch_ms']):.2f}/{float(r['data_ms']):.2f} {H.get(f,{}).get(s,0):6.3f}" if r else " "*38)(D[f].get(s)) for s in S))
