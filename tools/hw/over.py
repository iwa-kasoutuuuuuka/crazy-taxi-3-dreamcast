import csv,sys
# over.py TAG... scenes after --  : per scene frames over 15.17 (= 16.67 less 1.5 ms the model leaves out) and 16.67, and the worst places (one per 400 units)
i=sys.argv.index("--"); T=sys.argv[1:i]; S=sys.argv[i+1:]; top=5 if "-p" not in T else 0; T=[t for t in T if t[0]!="-"]
def rd(t,s):
    try: r=[x for x in csv.DictReader(open(f"o/{t}_{s}.frames.csv")) if x["ez"] and int(x["ta"])>20000][60:]
    except Exception: return None
    return r
q=lambda v,p: sorted(v)[min(len(v)-1,int(p*len(v)))]
print(f"{'tag':14} scene frames |  mean   p50   p95   p99   max | >15.17        >16.67      | gpu p95 max >16.67")
for s in S:
    for t in T:
        r=rd(t,s)
        if not r: print(t,s,"-"); continue
        c=[float(x["cpu"]) for x in r]; g=[float(x["gmid"]) for x in r if x["gmid"]] or [0]; n=len(c); a=sum(x>15.17 for x in c); b=sum(x>16.667 for x in c)
        print(f"{t:14} {s:5} {n:6} | {sum(c)/n:5.2f} {q(c,.5):5.2f} {q(c,.95):5.2f} {q(c,.99):5.2f} {max(c):5.2f} | {a:4} {100*a/n:5.2f}%  {b:4} {100*b/n:5.2f}% | {q(g,.95):5.1f} {max(g):5.1f} {100*sum(x>16.667 for x in g)/len(g):.1f}%")
        if top and len(T)==1:
            o=sorted(r,key=lambda x:-float(x["cpu"])); p=[]
            for x in o:
                P=[float(x["ex"]),float(x["ez"])]
                if all((P[0]-u)**2+(P[1]-v)**2>400**2 for u,v in p):
                    p.append(P); print(f"     frame {x['frame']} at {P[0]:.0f},{P[1]:.0f}: cpu {x['cpu']} draw {x['draw']} step {x['step']} steps {x['steps']} ifetch {x['st_i']} data {float(x['st_d'])+float(x['st_dw']):.2f} ta {int(x['ta'])//1024}K")
                if len(p)==top: break
