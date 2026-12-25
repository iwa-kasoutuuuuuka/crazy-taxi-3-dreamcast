"""pvs_more.py CITY IN.pvs OUT.pvs [NEED SAVE [KEEP.npz]]   lists of hidden meshes for squares that have none  (docs/SPEED.md, last chapter)
convert_pvs.py makes a list only where more than 15000 vertices are in the worst direction; without a list everything is drawn.  This adds the squares above NEED (lv 13000, sa 11000) in which at
least SAVE (800) vertices are hidden.  The lists that are there keep all their meshes.
Everything that later turned out to be missing in the first tables is looked at at once: places from the ground to the highest the list holds for, the chunks that the game draws from that height,
between the zones each zone up to 600 around as the one that stayed, and what hides others is only what the game draws at that distance.  Runs after pvs_heights.py.
pvs_more.py again CITY IN.pvs OUT.pvs [SEED LEAST MOST]     looks from every square once more, and only adds what the lists still missed"""
import os,sys,time
import numpy as np
import convert_pvs as cp, pvs_heights as ph
M_=14.
class GL(cp.GL):
    """what hides others: only meshes within the distance up to which the game draws them; what is asked for: only the chunks given"""
    def __init__(s,pk,res):
        super().__init__(pk,res); m=pk.VM[:,0]; det=(pk.tsp>>np.uint64(26))==18
        s.far=s.g.program("#version 430\nuniform mat4 M; uniform vec3 e; uniform float far; in vec3 p; in vec2 q; in vec4 s; in float l; void main(){ vec4 c=M*vec4(p-e,1); c.z=4.0*q.x; gl_Position=distance(e,s.xyz)-s.w>min(l,far)?vec4(2,2,2,1):c; }","#version 430\nvoid main(){}")
        a=np.zeros(len(pk.P),dtype=[("s","<f4",4),("l","<f4")]); a["s"]=pk.msph[m]; a["l"]=np.where(det,900.,1e9)[m]; s.sb=s.g.buffer(a.tobytes()); s.occ={}; s.ask_=[]; s.tm_=m[pk.T[:,2]]; s.F=[np.frombuffer(x,"<f4").reshape(4,4).T[[0,1,3],:3].astype(float) for x in s.M]
    def tri(s,pr,fmt,al,occ):                                   # al: chunks; for the others meshes
        r=[]; a=al[s.tc]&(s.tl==0) if occ else al[s.tm_]
        for two in (0,1):
            t=s.pk.T[a&(s.t2==two)]; ib=s.g.buffer(t.astype("<u4").tobytes()) if len(t) else None; r.append((s.g.vertex_array(pr,fmt,ib),ib) if ib else None)
        return r
    def free(s,r):
        for v in r:
            if v: v[0].release(); v[1].release()
    def ask(s,ms): s.free(s.ask_); s.ask_=s.tri(s.p1,[(s.vb,"3f 2f 1u","p","q","i")],ms,0); s.sph=s.pk.msph[ms]     # meshes not seen yet
    def look(s,eye,al,far):
        g=s.g; k=al.tobytes()
        if k not in s.occ:
            if len(s.occ)>24: s.free(s.occ.pop(next(iter(s.occ))))
            s.occ[k]=s.tri(s.far,[(s.vb,"3f 2f 4x","p","q"),(s.sb,"4f 1f","s","l")],al,1)
        s.fb.use(); g.viewport=(0,0,s.R,s.R); g.enable(g.DEPTH_TEST); g.depth_func=">="; g.front_face="ccw"; g.cull_face="back"; e=tuple(map(float,eye)); s.far["e"].value=s.p1["e"].value=e; s.far["far"].value=float(far); s.p1["k"].value=1.0004
        D=s.sph[:,:3]-eye; R=s.sph[:,3]*1.4143
        for f in range(6):
            a=D@s.F[f].T
            if not (np.maximum(np.abs(a[:,0]),np.abs(a[:,1]))-R<=a[:,2]).any(): continue
            s.far["M"].write(s.M[f]); s.p1["M"].write(s.M[f]); s.fb.depth_mask=True; s.fb.clear(depth=0.)
            for j,v in enumerate(s.occ[k]+s.ask_):
                if j==2: s.fb.depth_mask=False
                if v: (g.disable if j&1 else g.enable)(g.CULL_FACE); v[0].render()
def squares(c,S=200.):
    """as in convert_pvs.bake: places of a camera on and beside the ground, sorted; squares and levels in them"""
    rng=np.random.default_rng(3); P=cp.points(cp.ground(c),20.); J=np.concatenate([P]+[P+rng.uniform(-60,60,P.shape)*[1,0,1] for _ in range(2)]); K=np.floor(J[:,[0,2]]/S).astype(int); o=np.lexsort((J[:,1],K[:,1],K[:,0])); J=J[o]; K=K[o]
    st=np.nonzero(np.r_[True,(K[1:]!=K[:-1]).any(1)|(J[1:,1]-J[:-1,1]>160)])[0]; en=np.r_[st[1:],len(J)]; return J,st,en,np.array([(*K[a],J[a,1],J[b-1,1]+80) for a,b in zip(st,en)])
def around(zo,x,z,r=600): return sorted({zo.at(x+a,z+b) for a in range(-r-100,r+101,50) for b in range(-r-100,r+101,50) if a*a+b*b<=(r+100)**2}-{-1})
def places(rng,G,c,S,hi,n):
    """c: corner of the square, G: ground in it"""
    p=np.zeros((n,3)); u=rng.random((n,2)); k=n//4; e=rng.integers(0,2,k); u[np.arange(k),e]=np.where(rng.random(k)<.5,0,1)                  # a quarter on the rim
    p[:,[0,2]]=c-M_+(S+2*M_)*u; H=G[rng.integers(len(G),size=min(len(G),500))]; y=H[((H[None,:,0]-p[:,None,0])**2+(H[None,:,2]-p[:,None,2])**2).argmin(1),1]
    top=np.maximum(hi-y,2); p[:,1]=y+np.where(rng.random(n)<.5,np.minimum(rng.uniform(2,50,n),top),rng.uniform(1,1+top)); return p
def look(c,pk,zo,todo,J,st,en,cell,S=200.,batch=100,least=800,most=2400,idle_=3):
    gl=GL(pk,1024); rng=np.random.default_rng(21); first=np.r_[0,np.nonzero(np.diff(pk.cm))[0]+1]; R=np.zeros((len(todo),pk.nm),bool); t=time.time(); N=0
    for q,i in enumerate(todo):
        G=J[st[i]:en[i]]; xz=cell[i,:2]*S; zs=around(zo,*(xz+S/2))
        if not zs: continue
        al=np.logical_or.reduce(zo.bits[zs])[pk.mc]; gl.ask(al); gl.clear(); had=n=idle=0; r=np.zeros(pk.nm,bool)
        while n<most and (n<least or idle<idle_):
            p=places(rng,G,xz,S,cell[i,3],batch); v=[]
            for e in p: z=zo.at(e[0],e[2]); v.append(z if z>=0 and rng.random()>.1 else zs[rng.integers(len(zs))])
            for j in sorted(range(batch),key=lambda j:v[j]): gl.look(p[j],zo.drawn(v[j],p[j,1],pk),cp.far_at(c,pk,p[j]))
            n+=batch; r=np.logical_or.reduceat(gl.read(),first)&al; now=int(r.sum()); idle=idle+1 if now==had else 0
            if now!=had: gl.ask(al&~r)
            had=now
        R[q]=r; N+=n
        if q%100==0: print(q,"of",len(todo),"places",N,"%.0f s"%(time.time()-t),flush=True)
    return R
def again(c,src,dst,seed=31,least=300,most=900,S=200.,batch=100):
    """looks from every square once more, at the meshes that its list hides, and adds what shows; between the zones from each place with every zone that may still be the one that stayed"""
    pk=cp.Pack(cp.PAK(c)); zo=cp.Zones(f"{cp.ROOT}/build/data/{c}.zon"); old=ph.Pvs(src,pk); assert old.n==pk.n; J,st,en,cell=squares(c,S); gl=GL(pk,1024); rng=np.random.default_rng(int(seed)); first=np.r_[0,np.nonzero(np.diff(pk.cm))[0]+1]
    M=np.array([old.meshes(l[2]&0x7fffffff) for l in old.lev]); was=M.copy(); t=time.time(); N=0; C=[]
    for q,(i,k,lo,hi) in enumerate(cell):
        x,z=int(i)-old.x0,int(k)-old.z0
        if 0<=x<old.nx and 0<=z<old.nz and old.g[z,x]: C+=[(q,l) for l in old.levels(x,z) if old.lev[l][0]<=hi-1 and lo<=old.lev[l][1]]
    for m,(q,l) in enumerate(C):
        G=J[st[q]:en[q]]; xz=cell[q,:2]*S; zs=around(zo,*(xz+S/2)); lo,hi=old.lev[l][:2]
        if m%200==0: print(m,"of",len(C),"places",N,"lists that got more",int((M&~was).any(1).sum()),"%.0f s"%(time.time()-t),flush=True)
        if not zs: continue
        al=np.logical_or.reduce(zo.bits[zs])[pk.mc]; ask=al&~M[l]
        if not ask.any(): continue
        gl.ask(ask); gl.clear(); n=idle=0; had=0
        while n<int(most) and (n<int(least) or idle<3):
            p=places(rng,G,xz,S,hi,batch); v=[]
            for j,e in enumerate(p):
                z=zo.at(e[0],e[2])
                if e[1]<lo: continue
                if z>=0: v.append((z,j)); continue
                near=[b for b in zs if dist(zo.q[b],e[0],e[2])<=400]; v+=[(b,j) for b in near]
            for b,j in sorted(v): gl.look(p[j],zo.drawn(b,p[j,1],pk),cp.far_at(c,pk,p[j]))
            n+=batch; N+=len(v); r=np.logical_or.reduceat(gl.read(),first)&ask; now=int(r.sum()); idle=idle+1 if now==had else 0; had=now
        M[l]|=r
    print("places",N,"lists that got more",(M&~was).any(1).sum(),"of",len(M),"meshes",(M&~was).sum(),"vertices per list %.0f -> %.0f"%((was@pk.mv).mean(),(M@pk.mv).mean())); ph.write(old,M,pk,dst,True)
def dist(q,x,z):
    """from a place outside to a zone"""
    d=1e9
    for a in range(4):
        p=q[a]; e=q[(a+1)%4]-p; w=np.array([x,z])-p; t=min(max(w@e/max(e@e,1e-9),0),1); d=min(d,np.hypot(*(w-t*e)))
    return d
def gain(c,pk,zo,cell,R,S=200.):
    """vertices in the worst direction: all, and with the list"""
    W=cp.gains(dict(cell=cell,S=S),pk,zo,c)[:,0]; V=np.zeros(len(cell)); mv=pk.mv
    for q in range(len(cell)):
        keep=pk.mv; pk.mv=np.where(R[q],mv,0); V[q]=cp.gains(dict(cell=cell[q:q+1],S=S),pk,zo,c)[0,0]; pk.mv=keep
    return W,V
def near(old,new,pk,extra=150):
    """a new list takes a pattern that is there and shows at most so many vertices more; nothing is taken out of a list"""
    for c in range(pk.n):
        a,b=pk.mfirst[c],pk.mfirst[c+1]; v=pk.mv[a:b]; own=[(x,x@v) for x in np.unique(old[:,a:b],axis=0) if x.any()]; w,inv=np.unique(new[:,a:b],axis=0,return_inverse=True); cost=w@v; to=w.copy()
        for j in np.argsort(-cost):
            if not w[j].any(): continue
            k=[(k,x) for x,k in own if 0<=k-cost[j]<=extra and not (w[j]&~x).any()]
            if k: to[j]=min(k,key=lambda k:k[0])[1]
            else: own.append((w[j],cost[j]))
        new[:,a:b]=to[inv.ravel()]
    return new
def write(old,cell,R,pk,dst):
    L={}                                                        # square -> levels: (lowest, highest camera, number of the list)
    M=np.concatenate([np.array([old.meshes(l[2]&0x7fffffff) for l in old.lev]),R]); n0=len(old.lev)
    for z,x in np.argwhere(old.g>0): L[x+old.x0,z+old.z0]=[(old.lev[k][0],old.lev[k][1],k) for k in old.levels(x,z)]
    for q,(i,k,lo,hi) in enumerate(cell): L.setdefault((int(i),int(k)),[]).append((int(np.floor(lo)),int(np.ceil(hi)),n0+q))
    I=np.array(list(L)); x0,z0=I.min(0); nx,nz=I.max(0)-I.min(0)+1; g=np.zeros((nz,nx),"<u2"); lev=[]; at={}; use=[]
    for (i,k),v in sorted(L.items()):
        v=tuple(sorted(v))
        if v not in at:
            at[v]=len(lev)+1
            for j,(lo,hi,m) in enumerate(v): lev.append((lo,hi,1<<31 if j==len(v)-1 else 0)); use.append(m)
        g[k-z0,i-x0]=at[v]
    class T: pass
    t=T(); t.g=g; t.lev=lev; t.S=old.S; t.x0,t.z0,t.nx,t.nz=int(x0),int(z0),int(nx),int(nz); ph.write(t,M[use],pk,dst,True); new=ph.Pvs(dst,pk)
    for (i,k),v in L.items():                                   # every list that was there still holds, with at least the same meshes
        w=[new.lev[j] for j in new.levels(i-t.x0,k-t.z0)]; assert len(w)==len(v)
        for (lo,hi,m),(a,b,l) in zip(sorted(v),w): assert (lo,hi)==(a,b) and not (M[m]&~new.meshes(l&0x7fffffff)).any()
    o=np.array([(old.meshes(old.lev[m][2]&0x7fffffff)@pk.mv,new.meshes(new.lev[j][2]&0x7fffffff)@pk.mv) for j,m in enumerate(use) if m<n0]); print("squares",(old.g>0).sum(),"->",(g>0).sum(),"levels",n0,"->",len(lev),"; the old lists, vertices per list %.0f -> %.0f"%tuple(o.mean(0)))
def main(c,src,dst,need=None,save=800,keep=None):
    pk=cp.Pack(cp.PAK(c)); zo=cp.Zones(f"{cp.ROOT}/build/data/{c}.zon"); old=ph.Pvs(src,pk); S=old.S; assert old.n==pk.n; need=float(need or dict(lv=13000,sa=11000).get(c,15000)); J,st,en,cell=squares(c,S); W=cp.gains(dict(cell=cell,S=S),pk,zo,c)[:,0]
    def has(i,k): return 0<=i-old.x0<old.nx and 0<=k-old.z0<old.nz and old.g[k-old.z0,i-old.x0]>0
    over=lambda q: any(old.lev[k][0]<=cell[q,3]+1 and cell[q,2]-1<=old.lev[k][1] for k in old.levels(int(cell[q,0])-old.x0,int(cell[q,1])-old.z0)) if has(int(cell[q,0]),int(cell[q,1])) else False
    todo=np.array([q for q in np.nonzero(W>need)[0] if not over(q)]); print("squares and levels",len(cell),"without a list and above",need,":",len(todo),flush=True)
    if keep and os.path.exists(keep): z=np.load(keep); todo=z["todo"]; R=z["R"]
    else:
        R=look(c,pk,zo,todo,J,st,en,cell,S)
        if keep: np.savez_compressed(keep,todo=todo,R=R)
    a,b=gain(c,pk,zo,cell[todo],R,S); ok=R.any(1)&(a-b>=float(save)); print("lists worth it",ok.sum(),"of",len(todo),"; vertices in the worst direction %.0f -> %.0f"%(a[ok].mean(),b[ok].mean()),"; not taken %.0f -> %.0f"%(a[~ok].mean(),b[~ok].mean()) if (~ok).any() else "")
    M=np.array([old.meshes(l[2]&0x7fffffff) for l in old.lev]); write(old,cell[todo][ok],near(M,R[ok].copy(),pk),pk,dst)
if __name__=="__main__": again(*sys.argv[2:]) if sys.argv[1]=="again" else main(*sys.argv[1:])
