import csv,os,sys
H=os.path.expanduser("~/dc/work_look/hw/")
def L(k,s):
    o={}
    for x in csv.DictReader(open(H+k+"_"+s+".frames.csv")):
        try: r={a:float(v) for a,v in x.items() if a}
        except TypeError: continue
        if r["frame"]>60: o[int(r["frame"])]=r
    return o
m=lambda A,k:sum(r[k] for r in A.values())/len(A)
for s in ("sa","lv","ac","x9","xh"):
    A,B=L("base",s),L(sys.argv[1],s)
    print(s,{k:(round(m(A,k),2),round(m(B,k),2)) for k in ("cpu","draw","step","io","ins","st_i","st_d","heads","tris")})
    ga={f:r for f,r in A.items() if r["gmid"]>0}; gb={f:r for f,r in B.items() if r["gmid"]>0}
    print("  gpu mean",round(m(ga,"gmid"),2),round(m(gb,"gmid"),2),"over 14:",sum(r["gmid"]>14 for r in ga.values()),sum(r["gmid"]>14 for r in gb.values()),"of",len(gb),"frames that were under and are now over:",sum(gb[f]["gmid"]>14>=ga[f]["gmid"] for f in gb if f in ga))
    f=max(gb,key=lambda f:gb[f]["gmid"]); print("  worst",f,{k:(ga[f][k],gb[f][k]) for k in ("gmid","layers","px_pt","px_tr","max_pt","max_tr","g0","g1","g2","g3","g4","g5","g6","g7","ex","ez")})
