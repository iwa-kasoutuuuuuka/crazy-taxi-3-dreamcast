"""pvs_seen.py CITY FILE.pvs [VIEWS] [new=OLD.pvs] [eyes=FILE.csv...] [seed=N] [fix=OUT.pvs]   does a list of hidden meshes take away anything that can be seen?  (docs/SPEED.md, last chapter)
Against the picture with everything drawn: counts the pixels of 640 x 480 in which a mesh shows that the list leaves out (glass and fences included; behind solid meshes only, so rather too many than too few).
Cameras: behind a car on the ground in any direction (so also a car that goes backwards), hops and flights up to the highest the list holds for, the replay's (anywhere, up and down, 5 to 65 degrees), never less than 3 above the ground,
on the rim of the squares, on the border of a zone and between the zones with each zone within 400 as the one that stayed (zones.c gives it up farther away).
new=: only squares that have no list in OLD.  eyes=: x,y,z of a drive (columns ex ey ez), eight directions each.
fix=: adds the meshes that were lost to their lists (nothing is taken out) and writes OUT"""
import csv,sys
import numpy as np
import convert_pvs as cp, pvs_heights as ph, pvs_more as pm
class Look(pm.GL):
    def __init__(s,pk,views=256):
        super().__init__(pk,256); g=s.g; s.pic=g.framebuffer([],g.depth_renderbuffer((640,480))); s.n=views; s.cnt=g.buffer(reserve=4*views); s.cnt.bind_to_storage_buffer(1); s.many=g.buffer(reserve=4*pk.nm); s.many.bind_to_storage_buffer(2)
        s.pc=g.program("#version 430\nuniform mat4 M; uniform vec3 e; in vec3 p; in vec2 q; in uint i; flat out uint id; void main(){ vec4 c=M*vec4(p-e,1); c.z=4.0*q.x*1.00002; gl_Position=c; id=i; }","#version 430\nlayout(early_fragment_tests) in; layout(std430,binding=1) buffer A{uint a[];}; layout(std430,binding=2) buffer B{uint b[];}; flat in uint id; uniform uint v; uniform uint w; void main(){ if(w==0u) atomicAdd(a[v],1u); else atomicAdd(b[id],1u); }")
        s.pd=g.program("#version 430\nuniform mat4 M; uniform vec3 e; in vec3 p; in vec2 q; void main(){ vec4 c=M*vec4(p-e,1); c.z=4.0*q.x; gl_Position=c; }","#version 430\nvoid main(){}")
        vb=np.zeros(len(pk.P),dtype=[("p","<f4",3),("q","<f4",2),("i","<u4")]); m=pk.VM[:,0]; vb["p"]=pk.P; vb["q"][:,0]=1+pk.zb[m]*.0004; vb["i"]=m; s.vm_=g.buffer(vb.tobytes()); s.det=(pk.tsp>>np.uint64(26))==18; s.tri_=[[None]*2 for _ in range(2)]
        o=np.argsort(s.tm_,kind="stable"); s.T_=pk.T[o]; s.tf=np.searchsorted(s.tm_[o],np.arange(pk.nm+1)); s.ib=g.buffer(s.T_.astype("<u4").tobytes()); s.vo=g.vertex_array(s.pd,[(s.vm_,"3f 2f 4x","p","q")],s.ib); s.vv=g.vertex_array(s.pc,[(s.vm_,"3f 2f 1u","p","q","i")],s.ib); s.cmd=g.buffer(reserve=20*pk.nm)
    def draw(s,va,ms):
        for two in (0,1):
            k=np.nonzero(ms&(s.pk.two==two)&(s.tf[1:]>s.tf[:-1]))[0]
            if not len(k): continue
            c=np.zeros((len(k),5),"<u4"); c[:,0]=3*(s.tf[k+1]-s.tf[k]); c[:,1]=1; c[:,2]=3*s.tf[k]; s.cmd.write(c.tobytes()); (s.g.disable if two else s.g.enable)(s.g.CULL_FACE); va.render_indirect(s.cmd,count=len(k))
    def lost(s,eye,fw,al,shown,far,F=415.692,v=0,w=0):
        """al: meshes that the game draws here without the list"""
        pk=s.pk; g=s.g; f,r,u=cp.frame(eye,fw); D=pk.msph[:,:3]-eye; R=pk.msph[:,3]; d=D@f; mx,my=np.hypot(320,F),np.hypot(240,F); al=al&(d-R<=np.where(s.det,min(900.,far),far))&(d+R>0)&(np.abs(D@r)*F<=d*320+R*mx)&(np.abs(D@u)*F<=d*240+R*my); h=al&~shown
        if not h.any(): return 0
        M=np.zeros((4,4)); M[0,:3]=r*F/320; M[1,:3]=u*F/240; M[3,:3]=f; b=M.T.astype("f4").tobytes()
        for p in (s.pd,s.pc): p["M"].write(b); p["e"].value=tuple(map(float,eye))
        s.pc["v"].value=v; s.pc["w"].value=w; s.pic.use(); g.viewport=(0,0,640,480); s.pic.depth_mask=True; s.pic.clear(depth=0.); g.enable(g.DEPTH_TEST); g.depth_func=">="; g.front_face="ccw"; g.cull_face="back"; s.draw(s.vo,al&(pk.lst==0)); s.pic.depth_mask=False; s.draw(s.vv,h); return 1
def views(rng,G,c,S,lo,hi,n):
    p=np.zeros((n,3)); u=rng.random((n,2)); k=n//3; e=rng.integers(0,2,k); u[np.arange(k),e]=np.where(rng.random(k)<.5,.002,.998); u=u*.999+.0005; p[:,[0,2]]=c+S*u; H=G[rng.integers(len(G),size=min(len(G),500))]; y=H[((H[None,:,0]-p[:,None,0])**2+(H[None,:,2]-p[:,None,2])**2).argmin(1),1]
    t=rng.choice(4,n,p=[.45,.2,.15,.2]); top=np.maximum(hi-y,1); h=np.select([t==0,t==1,t==2],[rng.uniform(8,32,n),rng.uniform(20,80,n),top*rng.random(n)],rng.uniform(2,1+top)); p[:,1]=np.clip(y+np.maximum(np.minimum(h,top),3),lo,hi); a=rng.uniform(0,2*np.pi,n); dy=np.where(t==0,rng.uniform(-.25,.02,n),np.where(t<3,rng.uniform(-.6,.2,n),rng.uniform(-1.5,1,n)))
    return p,np.c_[np.sin(a),dy,np.cos(a)],t,np.where(t==3,240/np.tan(np.radians(np.where(rng.random(n)<.3,rng.uniform(5,20,n),rng.uniform(20,65,n)))/2),415.692)
def run(c,fn,n="40",*more):
    o=dict(a.split("=",1) for a in more if a.startswith("new=")); eyes=[a[5:] for a in more if a.startswith("eyes=")]; n=int(n); seed=int(dict(a.split("=") for a in more if a.startswith("seed=")).get("seed",5))
    pk=cp.Pack(cp.PAK(c)); zo=cp.Zones(f"{cp.ROOT}/build/data/{c}.zon"); v=ph.Pvs(fn,pk); old=ph.Pvs(o["new"],pk) if o else None; S=v.S; J,st,en,cell=pm.squares(c,S); rng=np.random.default_rng(seed); g=Look(pk); Q=[]; far=lambda e: cp.far_at(c,pk,e)
    def held(e):                                                # zones that may still hold here
        z=zo.at(e[0],e[2]); return [z] if z>=0 else sorted({zo.at(e[0]+a,e[2]+b) for a in range(-400,401,40) for b in range(-400,401,40) if a*a+b*b<=160000}-{-1})
    if not eyes:
        for i,(x,z,lo,hi) in enumerate(cell):
            G=J[st[i]:en[i]]; e0=((x+.5)*S,min(hi-5,lo+30),(z+.5)*S)
            if v.at(e0) is None or old and old.at(e0) is not None: continue
            Q+=[(p,f,"chase hop flight replay".split()[t],F,i) for p,f,t,F in zip(*views(rng,G,np.array([x,z])*S,S,lo,hi,n))]
    for q in eyes:
        E=[r for r in csv.DictReader(open(q)) if r.get("ez") and r["ex"]!="nan"]; E=np.array([[float(r[k]) for k in("ex","ey","ez")] for r in E]); E=E[np.isfinite(E).all(1)]; E=E[np.r_[True,np.abs(np.diff(E,axis=0)).sum(1)>2]][::max(1,n)]
        for e in E:
            if v.at(e) is None or old and old.at(e) is not None: continue
            for a in rng.uniform(0,.785)+np.arange(8)*.7854: Q.append((e,(np.sin(a),rng.uniform(-.25,.02),np.cos(a)),"drive",415.692,0))
    todo=[]; none=0
    for q in Q:
        l=v.at(q[0]); zs=held(q[0])
        if l is None or not zs: none+=1; continue
        for z in (zs if len(zs)==1 else [zs[j] for j in rng.permutation(len(zs))[:3]]): todo.append((*q,l,z,len(zs)>1 or zo.at(q[0][0],q[0][2])<0))
    L=np.zeros(len(todo),int)
    for a in range(0,len(todo),g.n):
        g.cnt.write(bytes(4*g.n))
        for j,(e,f,t,F,i,l,z,b) in enumerate(todo[a:a+g.n]): g.lost(e,f,zo.drawn(z,e[1],pk)[pk.mc],v.meshes(l),far(e),F,j)
        L[a:a+g.n]=np.frombuffer(g.cnt.read(),"<u4")[:len(todo)-a]
        if a//g.n%200==0: print(a,"of",len(todo),"worst so far",L.max(),flush=True)
    fix=[a[4:] for a in more if a.startswith("fix=")]
    if fix:
        M=np.array([v.meshes(l[2]&0x7fffffff) for l in v.lev]); was=M.copy(); at={}
        for k,l in enumerate(v.lev): at.setdefault(l[2]&0x7fffffff,[]).append(k)
        for j in np.nonzero(L)[0]:
            e,f,t,F,i,l,z,b=todo[j]; g.many.write(bytes(4*pk.nm)); g.lost(e,f,zo.drawn(z,e[1],pk)[pk.mc],v.meshes(l),far(e),F,0,1); w=np.frombuffer(g.many.read(),"<u4")>0
            for k in at[l]: M[k]|=w
        print("lists that got more",(M&~was).any(1).sum(),"meshes",(M&~was).sum(),"vertices per list %.0f -> %.0f"%((was@pk.mv).mean(),(M@pk.mv).mean())); ph.write(v,M,pk,exact=True,dst=fix[0])
    kind=np.array([("between " if q[7] else "")+q[2] for q in todo]); say=lambda n,x: print("  %-16s views %7d  nothing lost %.3f%%  over 20 pixels %.4f%%  over 100 %.4f%%  over 1000 %d  worst %d of 307200"%(n,len(x),100*(x==0).mean(),100*(x>20).mean(),100*(x>100).mean(),(x>1000).sum(),x.max()))
    print(c,fn,"views in the squares",len(L),"without a list",none)
    for k in np.unique(kind): say(k,L[kind==k])
    say("all",L); B=[]
    for j in np.argsort(-L)[:400]:
        if not L[j]: break
        e,f,t,F,i,l,z,b=todo[j]; g.many.write(bytes(4*pk.nm)); g.lost(e,f,zo.drawn(z,e[1],pk)[pk.mc],v.meshes(l),far(e),F,0,1); w=np.frombuffer(g.many.read(),"<u4"); m=np.argsort(-w.astype(int))[:3]; B.append((L[j],e,m[w[m]>0]))
        if len(B)<=8: print("  ",L[j],"pixels",kind[j],"eye",np.round(e,1),"dir",np.round(f,2),"zone",z,"meshes",[(int(x),int(w[x]),"list %d"%pk.lst[x],"%.0f away"%np.linalg.norm(pk.msph[x,:3]-e)) for x in m if w[x]])
if __name__=="__main__": run(*sys.argv[1:])
