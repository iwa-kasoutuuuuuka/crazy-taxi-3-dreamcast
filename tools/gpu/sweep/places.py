"""places.py NAME OUT.bin SIZE DIRS [SEED]: the ground a car can reach, one place in every square of SIZE (and level), DIRS directions each (evenly turned, random start) -> 5 floats each: x y z, direction x z
places.py near IN.csv OUT.bin LIMIT OFFSET DIRS : around every place of a sweep result whose time (column a) is above LIMIT: 9 points OFFSET apart, DIRS directions
NAME = ac lv sa, or the file of a stage (x1a); reached = a chain of steps from the start (or from the roads), or falls to lower ground"""
import sys,os,struct,csv,re
import numpy as np
ROOT=os.environ.get("ROOT") or os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
def faces(fn):
    b=open(fn,"rb").read(); m,x0,z0,nx,nc,nf,ni,size=struct.unpack_from("<4s6if",b); o=160+nc*12+ni*4
    F=np.frombuffer(b,"<f4",nf*19,o).reshape(-1,19).astype(float); I=np.frombuffer(b,"<i4",nf*19,o).reshape(-1,19); V=F[:,5:17].reshape(-1,4,3); tri=I[:,18]==3; up=F[:,1]>.7
    a=tri&up; q=~tri&up; return np.concatenate([V[a][:,1:],V[q][:,[0,1,2]],V[q][:,[0,2,3]]])
def cloud(T,step,rng):
    A=np.linalg.norm(np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]),axis=1)/2; n=np.maximum(1,(A/step**2)).astype(int); n=np.minimum(n,60000); k=np.repeat(np.arange(len(T)),n); u,v=rng.random(len(k)),rng.random(len(k)); w=u+v>1; u[w],v[w]=1-u[w],1-v[w]
    return T[k,0]+(T[k,1]-T[k,0])*u[:,None]+(T[k,2]-T[k,0])*v[:,None]
def thin(P,c,h): return P[np.unique(np.floor(P/[c,h,c]).astype(int),axis=0,return_index=True)[1]]
def reach(P,starts,c,r=4):                                      # P is thinned to c: a dictionary of columns
    K=np.floor(P[:,[0,2]]/c).astype(int).tolist(); Y=P[:,1].tolist(); G={}
    for j,(a,b) in enumerate(K): G.setdefault((a,b),[]).append(j)
    seen=bytearray(len(P)); todo=[]; N=[(a,b,a*a+b*b<=6) for a in range(-r,r+1) for b in range(-r,r+1)]
    for s in starts:
        j=int(np.linalg.norm(P-s,axis=1).argmin()); seen[j]=1; todo.append(j)
    while todo:
        j=todo.pop(); a,b=K[j]; y=Y[j]
        for u,v,near in N:
            for q in G.get((a+u,b+v),()):
                if not seen[q] and Y[q]-y<(30 if near else 10): seen[q]=1; todo.append(q)
    return P[np.frombuffer(seen,"u1")>0]
def stages():
    r={}; T=os.path.join(ROOT,"src/reference/")
    for m in re.finditer(r'\{\s*"(x\w\w)"\s*,\s*"[^"]*"\s*,([^}]*)\{([^}]*)\}\s*,\s*(-?\w+)',open(T+"crazyx_tab.h",encoding="utf-8").read()+open(T+"crazyx_ref.c",encoding="utf-8").read()): r[m[1]]=np.array([float(x.strip().rstrip("fF")) for x in m[3].split(",")])
    return r
if __name__=="__main__":
    if sys.argv[1]=="near":
        i,o,lim,off,nd=sys.argv[2],sys.argv[3],float(sys.argv[4]),float(sys.argv[5]),int(sys.argv[6]); L=[r for r in csv.DictReader(open(i)) if float(r["a"])>lim]; S=thin(np.array([[float(r[k]) for k in "xyz"] for r in L]),off,60.); out=[]
        for p in S:
            for a in (-1,0,1):
                for b in (-1,0,1):
                    for d in range(nd): t=2*np.pi*d/nd; out.append((p[0]+a*off,p[1]+2,p[2]+b*off,np.sin(t),np.cos(t)))
        np.array(out,"<f4").tofile(o); print(len(L),"rows,",len(S),"places,",len(out),"views"); sys.exit()
    n,o,c,nd=sys.argv[1],sys.argv[2],float(sys.argv[3]),int(sys.argv[4]); rng=np.random.default_rng(int(sys.argv[5]) if len(sys.argv)>5 else 1); DR=os.environ.get("DATA_ROOT",ROOT)
    fn=[p for p in (f"{DR}/build/data/{n}.col",f"{DR}/build/work_cx/{n}.col",f"{DR}/build/work_cx2/out/{n}.col") if os.path.exists(p)][0]; P=thin(cloud(faces(fn),min(25.,c/4),rng),30.,20.)
    if n[0]=="x": st=[stages()[n]]
    else:
        sys.path.insert(0,DR+"/tools"); import gamedata; st=[q for s in gamedata.splines(["ac","lv","sa"].index(n)) for q in np.asarray(s[0])[::10]]
    R=reach(P,st,30.); Q=thin(R[rng.permutation(len(R))],c,80.); out=[(*(p+[0,1,0]),np.sin(t),np.cos(t)) for p in Q for t in rng.uniform(0,6.2832)+np.arange(nd)*2*np.pi/nd]
    out=np.array(out,"<f4"); out[rng.permutation(len(out))].tofile(o); print(n,"ground points",len(P),"reached",len(R),"squares",len(Q),"views",len(out))
