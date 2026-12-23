# ta_same.py TAGA TAGB: vertex by vertex with a tolerance; pieces missing on one side are listed with their place on the screen
import array,glob,sys,os,struct,difflib
A,B=sys.argv[1:3]; lim=float(sys.argv[3]) if len(sys.argv)>3 else .05
def rd(f):
    a=array.array('I',open(f,'rb').read()); F=array.array('f',a.tobytes()); return a,F
tot=0;mx=0;hist=[0]*5
for f in sorted(glob.glob(f"o/{A}_*.ta")):
    g=f.replace(A,B,1)
    if not os.path.exists(g): continue
    (a,x),(b,y)=rd(f),rd(g); n,m=len(a)//8,len(b)//8
    ka=[(a[i*8]>>28,a[i*8+6]) if a[i*8]>>29==7 else tuple(a[i*8:i*8+4]) for i in range(n)]; kb=[(b[i*8]>>28,b[i*8+6]) if b[i*8]>>29==7 else tuple(b[i*8:i*8+4]) for i in range(m)]
    i=j=0; ex=[];w=0
    def same(i,j):
        if ka[i]!=kb[j]: return False
        if a[i*8]>>29!=7: return True
        return abs(x[i*8+1]-y[j*8+1])<=1+abs(x[i*8+1])*1e-3 and abs(x[i*8+2]-y[j*8+2])<=1+abs(x[i*8+2])*1e-3
    while i<n and j<m:
        if same(i,j):
            if a[i*8]>>29==7 and abs(x[i*8+1])<2000 and abs(x[i*8+2])<2000: w=max(w,abs(x[i*8+1]-y[j*8+1]),abs(x[i*8+2]-y[j*8+2])); 
            i+=1;j+=1; continue
        for d in range(1,3000):
            hit=None
            for di in ((d,0),(0,d)):
                p,q=i+di[0],j+di[1]
                if p+4<=n and q+4<=m and all(same(p+t,q+t) for t in range(4)): hit=di;break
            if hit: break
        else: print("lost",f,i,j); break
        P=[(x[t*8+1],x[t*8+2],1/max(x[t*8+3],1e-9)) for t in range(i,i+hit[0]) if a[t*8]>>29==7]+[(y[t*8+1],y[t*8+2],1/max(y[t*8+3],1e-9)) for t in range(j,j+hit[1]) if b[t*8]>>29==7]
        if P: ex.append(("-" if hit[0] else "+",len(P),"x %.0f..%.0f y %.0f..%.0f w %.0f..%.0f"%(min(p[0] for p in P),max(p[0] for p in P),min(p[1] for p in P),max(p[1] for p in P),min(p[2] for p in P),max(p[2] for p in P))))
        i+=hit[0]; j+=hit[1]
    print(f[2:-3],n,m,"max shift %.5f px"%w,ex[:12])
