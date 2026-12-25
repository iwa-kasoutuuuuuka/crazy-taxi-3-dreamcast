"""Which meshes of a city can be seen from where -> build/data/lv.pvs  (docs/SPEED.md; read by src/dc/viewer/pvs.c, which also describes the file)
The ground on which cars can drive is cut into squares of 200.  In each square the whole city is drawn from 600 to 1800 places (up to 80 above the ground, all six directions, 768 x 768 pixels each; until nothing new turns up) on the
graphics card of the PC: first the depth of the opaque meshes that the zones of the original (convert_zones.py) allow there, then, against that depth, everything; what leaves no pixel anywhere is hidden.
Only squares in which much is drawn (estimate over 15000 vertices in the worst direction, of which at least 1500 are hidden) get a list.  Similar neighbours share one.
usage: convert_pvs.py lv OUT.pvs [KEEP.npz]      about 15 minutes; KEEP = result of the slow part, used again when it is there
       convert_pvs.py check lv FILE.pvs [VIEWS]  random cameras, picture with and without the hidden meshes: number of pixels that differ
Needs moderngl and OpenGL 4.3.  Without them no file is written; the game then draws everything."""
import os,struct,sys,time
os.environ.setdefault("OPENBLAS_NUM_THREADS","1")
import numpy as np
ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
if not os.path.exists(os.path.join(ROOT,'extracted')): ROOT=r'G:\Crazy Taxi 3'
PAK=lambda c: os.environ.get("PAK") or f"{ROOT}/build/data/v2/{c}.pak"
class Pack:
    def __init__(s,fn):
        f=open(fn,"rb").read(); s.f=f; h=struct.unpack_from("<32I",f,0); s.n,do=h[4],h[5]; s.far=struct.unpack_from('<f',f,64)[0]; P=[];TR=[];CL=[];two=[];lst=[];zb=[];mc=[];cc=[];cv=[];tsp=[]; s.org=np.zeros((s.n,3));s.half=np.zeros((s.n,3));s.scale=np.zeros(s.n);s.rad=np.zeros(s.n); s.mfirst=[0]
        msph=[];csph=[];cn=[]; nv=0;nm=0;nc=0; mk=[]
        for i in range(s.n):
            d=struct.unpack_from("<8f3I",f,do+64*i); s.org[i]=d[:3]; sc=s.scale[i]=d[3]; s.half[i]=d[4:7]; s.rad[i]=d[7]; o=d[8]
            m,op,pt,tr,co,vo,c_,v_,sz=(*struct.unpack_from("<4H",f,o+4),*struct.unpack_from("<5I",f,o+12))
            V=np.frombuffer(f,np.dtype([("p","<i2",3),("c","<u2"),("uv","<i2",2),("a","<u4")]),v_,o+vo); K=np.frombuffer(f,np.dtype([("c","<i2",3),("r","<u2"),("n","i1",3),("s","u1"),("o","<u2"),("v","<u2")]),c_,o+co)
            W=V["p"].astype(float)*sc+s.org[i]; eol=V["c"]&0x1000!=0; st=np.r_[True,eol[:-1]]; ix=np.arange(v_); s0=np.maximum.accumulate(np.where(st,ix,0)); pos=ix-s0
            vm=np.zeros(v_,int); vc=np.zeros(v_,int)
            for j in range(m):
                q=struct.unpack_from("<3hHIIIbbBBHHHH",f,o+32+32*j); fv,fc,n_=q[6],q[11],q[12]; cnt=K["v"][fc:fc+n_]; e=fv+int(cnt.sum()); vm[fv:e]=nm+j; vc[fv:e]=nc+fc+np.repeat(np.arange(n_),cnt)
                two.append(q[9]&1); zb.append(q[10]); lst.append(0 if j<op else 1 if j<op+pt else 2); mc.append(i); tsp.append(q[4]); msph.append((*(np.array(q[:3])*sc+s.org[i]),q[3]*sc)); mk.append((nc+fc,n_))
            csph.append(np.c_[K["c"]*sc+s.org[i],K["r"]*sc]); cn.append(np.c_[K["n"]/127.,K["s"]/255.,K["o"]*sc]); cv.append(K["v"])
            t=ix[pos>=2]; odd=pos[t]&1; T=np.stack([np.where(odd,t-1,t-2),np.where(odd,t-2,t-1),t],1); P.append(W); TR.append(T+nv); s_v=(vm,vc); CL.append(np.c_[vm,vc]); nv+=v_;nm+=m;nc+=c_; s.mfirst.append(nm)
        s.P=np.concatenate(P); s.T=np.concatenate(TR); s.VM=np.concatenate(CL); s.two=np.array(two); s.zb=np.array(zb); s.lst=np.array(lst); s.mc=np.array(mc); s.tsp=np.array(tsp,"u8"); s.msph=np.array(msph); s.mk=np.array(mk); s.csph=np.concatenate(csph); s.cn=np.concatenate(cn); s.cv=np.concatenate(cv).astype(int); s.nm,s.nc=nm,nc; s.mfirst=np.array(s.mfirst)
        s.cm=np.repeat(np.arange(nm),s.mk[:,1]) if (np.diff(s.mk[:,0])>0).all() else None
        s.mv=np.bincount(s.VM[:,0],minlength=nm)
def far_at(c,pk,e):                                             # how far the game draws from here (viewer.c: in GLITTER OASIS it depends on the place)
    d=np.hypot(e[0]+165,e[2]+3015); return pk.far if c!='lv' else 4000. if d<5000 else d-1000 if d<7000 else 6000.
class Zones:
    def __init__(s,fn):
        b=open(fn,"rb").read(); _,z,o,w=struct.unpack_from("<4s3I",b); a=16+32*z; s.q=np.frombuffer(b,"<f4",8*z,16).reshape(z,4,2).astype(float); s.g=struct.unpack_from("<4f",b,a); c=struct.unpack_from("<101I",b,a+16); L=np.frombuffer(b,"<i2",c[100],a+420); s.cells=[]
        for i in range(100):
            r=[];k=c[i]
            while L[k]>=0: r.append(int(L[k])); k+=1
            s.cells.append(r)
        B=np.frombuffer(b,"<u4",z*w,a+420+2*c[100]+4*z).reshape(z,w); s.bits=np.unpackbits(B.view("u1"),axis=1,bitorder="little")[:,:o].astype(bool); s.n=z; s.dy=np.frombuffer(b,"<f4",z,a+420+2*c[100]).astype(float)
    def drawn(s,z,y,pk): return s.bits[z]&(np.abs(pk.org[:,1]-y)<s.dy[z])      # chunks that the game draws in this zone from this height
    def at(s,x,z):
        fx,fz=(x-s.g[0])/s.g[2],(z-s.g[1])/s.g[3]; i=0 if fx<0 else 9 if fx>=9 else int(fx); k=0 if fz<0 else 9 if fz>=9 else int(fz)
        for p in s.cells[i*10+k]:
            q=s.q[p]-[x,z]; r=np.roll(q,1,0)
            if (q[:,1]*r[:,0]-q[:,0]*r[:,1]>=0).all(): return p
        return -1
class GL:
    def __init__(s,pk,res=768):
        import moderngl; g=s.g=moderngl.create_standalone_context(require=430); s.pk=pk; s.R=res; m=pk.VM[:,0]
        VS="#version 430\nuniform mat4 M; uniform vec3 e; uniform float k; in vec3 p; in vec2 q; in uint i; flat out uint id; void main(){ vec4 c=M*vec4(p-e,1); c.z=4.0*q.x*k; gl_Position=c; id=i; }"
        s.p0=g.program(VS,"#version 430\nvoid main(){}"); s.p1=g.program(VS,"#version 430\nlayout(early_fragment_tests) in; layout(std430,binding=0) buffer S{uint s[];}; flat in uint id; void main(){ s[id]=1u; }")
        vb=np.zeros(len(pk.P),dtype=[("p","<f4",3),("q","<f4",2),("i","<u4")]); vb["p"]=pk.P; vb["q"][:,0]=1+pk.zb[m]*.0004; vb["i"]=pk.VM[:,1]; s.vb=g.buffer(vb.tobytes())
        s.fb=g.framebuffer([],g.depth_renderbuffer((res,res))); s.ss=g.buffer(reserve=4*pk.nc); s.ss.bind_to_storage_buffer(0); g.disable(g.BLEND); s.cache={}; tm=m[pk.T[:,2]]; s.tl=pk.lst[tm]; s.t2=pk.two[tm]; s.tc=pk.mc[tm]
        F=[((0,0,1),(0,1,0)),((0,0,-1),(0,1,0)),((1,0,0),(0,1,0)),((-1,0,0),(0,1,0)),((0,1,0),(0,0,1)),((0,-1,0),(0,0,1))]; s.M=[]
        for f,u in F:
            f,u=np.array(f,float),np.array(u,float); r=np.cross(f,u); A=np.eye(4); A[0,:3]=r; A[1,:3]=u; A[2]=0; A[3,:3]=f; A[3,3]=0; s.M.append(A.T.astype("f4").tobytes())      # w = f.p ; clip x = r.p
    def sets(s,key,allowed):                                    # allowed: chunks
        if key not in s.cache:
            if len(s.cache)>12:
                for v in s.cache.pop(next(k for k in s.cache if k!='all')): v and v[0].release()
            a=allowed[s.tc]; r=[]
            for pr,occ in ((s.p0,1),(s.p1,0)):
                for two in (0,1):
                    t=s.pk.T[a&(s.t2==two)&((s.tl==0)|(not occ))]
                    if not len(t): r.append(None); continue
                    ib=s.g.buffer(t.astype("<u4").tobytes()); fmt=[(s.vb,"3f 2f 4x","p","q")] if occ else [(s.vb,"3f 2f 1u","p","q","i")]; r.append((s.g.vertex_array(pr,fmt,ib),))
            s.cache[key]=r
        return s.cache[key]
    def clear(s): s.ss.write(bytes(4*s.pk.nc))
    def sample(s,eye,key,allowed,faces=range(6)):
        g=s.g; r=s.sets(key,allowed)[:2]+s.sets('all',np.ones(s.pk.n,bool))[2:]; s.fb.use(); g.viewport=(0,0,s.R,s.R); g.enable(g.DEPTH_TEST); g.depth_func=">="; g.front_face="ccw"; g.cull_face="back"
        for p in (s.p0,s.p1): p["e"].value=tuple(map(float,eye))
        s.p0["k"].value=1.; s.p1["k"].value=1.0004
        for f in faces:
            s.p0["M"].write(s.M[f]); s.p1["M"].write(s.M[f]); s.fb.depth_mask=True; s.fb.clear(depth=0.)
            for j in range(4):
                if j==2: s.fb.depth_mask=False
                if not r[j]: continue
                (g.disable if j&1 else g.enable)(g.CULL_FACE); r[j][0].render()
    def read(s): return np.frombuffer(s.ss.read(),"<u4")>0
def frame(eye,fwd):
    f=np.array(fwd,float); f/=np.linalg.norm(f); r=np.cross(f,[0,1,0]); r/=np.linalg.norm(r); return f,r,np.cross(r,f)
def count(pk,eye,fwd,allowed,far=4000.,vm=None,vc=None,F=415.692,detail=900.):
    """vertices sent as citydraw.c does it; vm, vc: flags of visible meshes, clusters"""
    f,r,u=frame(eye,fwd); d=pk.msph[:,:3]-eye; R=pk.msph[:,3]; w=d@f; mx,my=np.hypot(320,F),np.hypot(240,F)
    lim=np.where((pk.tsp>>np.uint64(26))==18,min(detail,far),far)
    k=(np.abs(d@r)*F<=w*320+R*mx)&(np.abs(d@u)*F<=w*240+R*my)&(R*F>=.5*w)&(w+R>=4)&(w-R<=lim)&allowed[pk.mc]
    if vm is not None: k&=vm
    c=k[pk.cm]; d=pk.csph[:,:3]-eye; R=pk.csph[:,3]; w=d@f; n=pk.cn; q=(d*n[:,:3]).sum(1)-n[:,4]; back=(q>0)&(q>n[:,3]*np.linalg.norm(d,axis=1))
    c&=~back&(np.abs(d@r)*F<=w*320+R*mx)&(np.abs(d@u)*F<=w*240+R*my)&(R*F>=.5*w)&(w+R>=4)
    if vc is not None: c&=vc
    return k.sum(),c.sum(),pk.cv[c].sum()
def ground(c="lv"):
    b=open(f"{ROOT}/build/data/{c}.col","rb").read(); m,x0,z0,nx,nc,nf,ni,size=struct.unpack_from("<4s6if",b); o=160+nc*12+ni*4
    F=np.frombuffer(b,"<f4",nf*19,o).reshape(-1,19).astype(float); nv=np.frombuffer(b,"<i4",nf*19,o).reshape(-1,19)[:,18]; at=np.frombuffer(b,"<i4",nf*19,o).reshape(-1,19)[:,17]; V=F[:,5:17].reshape(-1,4,3); tri=nv==3
    up=np.abs(F[:,1])>.5; a=tri&up; q=~tri&up
    return np.concatenate([V[a][:,1:],V[q][:,[0,1,2]],V[q][:,[0,2,3]]])
def points(T,step=25.,seed=1):
    r=np.random.default_rng(seed); A=np.linalg.norm(np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]),axis=1)/2; n=np.maximum(1,(A/step**2).astype(int)); n=np.minimum(n,4000); i=np.repeat(np.arange(len(T)),n); u,v=r.random(len(i)),r.random(len(i)); k=u+v>1; u[k],v[k]=1-u[k],1-v[k]
    return T[i,0]+(T[i,1]-T[i,0])*u[:,None]+(T[i,2]-T[i,0])*v[:,None]
def bake(c,pk,zo,S=200.,need=15000,batch=200,least=600,most=1800):
    g=GL(pk); rng=np.random.default_rng(3)
    P=points(ground(c),20.); J=np.concatenate([P]+[P+rng.uniform(-60,60,P.shape)*[1,0,1] for _ in range(2)]); K=np.floor(J[:,[0,2]]/S).astype(int)      # the camera is up to 60 beside the ground
    o=np.lexsort((J[:,1],K[:,1],K[:,0])); J=J[o]; K=K[o]
    new=np.r_[True,(K[1:]!=K[:-1]).any(1)|(J[1:,1]-J[:-1,1]>160)]; st=np.nonzero(new)[0]; en=np.r_[st[1:],len(J)]                 # squares, and levels in them
    cell=np.array([(*K[a],J[a,1],J[b-1,1]+80) for a,b in zip(st,en)]); W=gains(dict(cell=cell,S=S),pk,zo,c)[:,0]; busy=np.nonzero(W>need)[0]; print("squares",len(cell),"with much in the picture",len(busy),flush=True)
    keep=[];bits=[];t=time.time();total=0;M=14.
    for q,i in enumerate(busy):
        G=J[st[i]:en[i]]; xz=K[st[i]]*S; g.clear(); seen=0; idle=0; n=0
        while n<most and (n<least or idle<2):                   # until two batches in a row find nothing new
            p=np.empty((batch,3)); n1=batch*3//4; p[:n1,[0,2]]=xz-M+(S+2*M)*np.c_[(np.arange(n1)+rng.random(n1))/n1,((np.arange(n1)*0.6180339887+rng.random())%1)]
            H=G[rng.integers(len(G),size=min(len(G),600))]; near=((H[None,:,0]-p[:n1,None,0])**2+(H[None,:,2]-p[:n1,None,2])**2).argmin(1); p[:n1,1]=H[near,1]+rng.uniform(4,80,n1)
            k=rng.integers(len(G),size=batch-n1); p[n1:]=G[k]+np.c_[rng.uniform(-M,M,batch-n1),rng.uniform(4,80,batch-n1),rng.uniform(-M,M,batch-n1)]
            z=np.array([zo.at(x,y) for x,_,y in p]); zs=sorted(set(z[z>=0].tolist()))
            if not zs: break
            z[z<0]=rng.choice(zs,(z<0).sum())
            for a in np.argsort(z,kind="stable"): g.sample(p[a],int(z[a]),zo.bits[z[a]])
            n+=batch; r=g.read(); now=int(pk.cv[r].sum()); idle=idle+1 if now==seen else 0; seen=now
        total+=n
        if n: keep.append(cell[i]); bits.append(np.packbits(r,bitorder="little"))
        if q%200==0: print(q,"places looked from",total,"%.0f s"%(time.time()-t),flush=True)
    return dict(cell=np.array(keep,"f4"),bits=np.array(bits),S=np.float64(S))
def gains(z,pk,zo,c,F=415.692):
    C=z["cell"]; S=float(z["S"]); first=np.r_[0,np.nonzero(np.diff(pk.cm))[0]+1]; W=np.zeros((len(C),2)); mx,my=np.hypot(320,F),np.hypot(240,F); R=pk.msph[:,3]; det=(pk.tsp>>np.uint64(26))==18
    fs=[frame(0,(np.sin(a),-.12,np.cos(a))) for a in np.arange(8)*np.pi/4]
    for q,(i,k,lo,hi) in enumerate(C):
        eye=np.array([(i+.5)*S,min(hi-5,lo+30),(k+.5)*S]); zi=zo.at(eye[0],eye[2]); al=zo.bits[zi][pk.mc] if zi>=0 else np.ones(pk.nm,bool); far=far_at(c,pk,eye)
        vm=np.logical_or.reduceat(np.unpackbits(z["bits"][q],bitorder="little")[:pk.nc].astype(bool),first) if "bits" in z else np.ones(pk.nm,bool); D=pk.msph[:,:3]-eye; al=np.nonzero(al&(np.linalg.norm(D,axis=1)-R<far*1.2))[0]; D=D[al]; r_=R[al]; lim=np.where(det[al],min(900.,far),far); mv=pk.mv[al]*.62; v=vm[al]
        for f,r,u in fs:
            w=D@f; o=(np.abs(D@r)*F<=w*320+r_*mx)&(np.abs(D@u)*F<=w*240+r_*my)&(r_*F>=.5*w)&(w+r_>=4)&(w-r_<=lim); a=mv[o].sum(); b=mv[o&v].sum()
            W[q]=np.maximum(W[q],(a,b))
    return W
def fewer(w,n,v,most=254):
    """w: patterns (flags of the meshes of a chunk), n: levels that use each, v: vertices of each mesh -> number of the new pattern of each, new patterns: at most so many, joined where that sends least more"""
    to=np.arange(len(w)); w=w.copy(); n=n.astype(float); v=v.astype(float); c=w@v; live=np.ones(len(w),bool)
    def row(a): r=((w|w[a])@v); r=(r-c)*n+(r-c[a])*n[a]; r[~live]=np.inf; r[a]=np.inf; return r
    if len(w)>most:
        R=np.array([row(a) for a in range(len(w))])
        while live.sum()>most:
            a,b=np.unravel_index(R.argmin(),R.shape); w[a]|=w[b]; n[a]+=n[b]; c[a]=w[a]@v; live[b]=False; to[to==b]=a; R[b]=np.inf; R[:,b]=np.inf; R[a]=row(a); R[:,a]=R[a]
    k=np.cumsum(live)-1; return k[to],w[live]
def encode(z,W,pk,zo,out,tol=1.1,plus=300,need=15000,save=1500,extra=200):
    C=z["cell"]; S=float(z["S"]); first=np.r_[0,np.nonzero(np.diff(pk.cm))[0]+1]
    keep=(W[:,0]>need)&(W[:,0]-W[:,1]>save); M=np.zeros((len(C),pk.nm),bool)
    o=np.array([(a,b) for a in range(-600,601,100) for b in range(-600,601,100) if a*a+b*b<=640000])
    for q in np.nonzero(keep)[0]:                               # chunks that the zones of the place and of the next 600 units allow; others are not asked for
        i,k=C[q,:2]; s={zo.at((i+.5)*S+a,(k+.5)*S+b) for a,b in o}-{-1}; al=np.logical_or.reduce(zo.bits[sorted(s)]) if s else np.ones(pk.n,bool)
        M[q]=np.logical_or.reduceat(np.unpackbits(z["bits"][q],bitorder="little")[:pk.nc].astype(bool),first)&al[pk.mc]
    raw=pk.mv[None,:]*M; print("meshes per place %.0f, vertices %.0f"%(M[keep].sum(1).mean(),raw[keep].sum(1).mean()))
    kq=np.nonzero(keep)[0]
    for c in range(pk.n):                                       # few different patterns per chunk: one that shows a little more serves for the smaller ones too
        a,b=pk.mfirst[c],pk.mfirst[c+1]; w,inv=np.unique(M[kq,a:b],axis=0,return_inverse=True); inv=inv.ravel(); v=pk.mv[a:b]; cost=w@v; o_=np.argsort(-cost); own=[]; to=np.zeros(len(w),int)
        for j in o_:
            if cost[j]==0: to[j]=j; continue
            cand=[k for k in own if cost[k]-cost[j]<=extra and not (w[j]&~w[k]).any()]
            if cand: to[j]=min(cand,key=lambda k:cost[k])
            else: own.append(j); to[j]=j
        M[kq,a:b]=w[to[inv]]
    print("after joining patterns: vertices %.0f"%(M[kq]@pk.mv).mean())
    cells={}
    ij=C[:,:2].astype(int)
    for q in np.nonzero(keep)[0]: cells.setdefault(tuple(ij[q]),[]).append(q)
    mv=pk.mv; L={k:[(C[q,2],C[q,3],M[q]) for q in v] for k,v in cells.items()}                 # square -> its levels: lowest, highest camera, meshes
    size=1; cur=dict(L)                                          # key (i,k) at this size -> levels
    store={(1,)+k:v for k,v in L.items()}; use={k:(1,)+k for k in L}
    while size<8:
        nxt={}
        groups={}
        for k in cur: groups.setdefault((k[0]>>1,k[1]>>1),[]).append(k)
        for g,ks in groups.items():
            if any(len(cur[k])>1 for k in ks): continue
            m=np.logical_or.reduce([cur[k][0][2] for k in ks]); a=mv[m].sum()
            if a<=tol*min(mv[cur[k][0][2]].sum() for k in ks)+plus:
                nxt[g]=[(min(cur[k][0][0] for k in ks),max(cur[k][0][1] for k in ks),m)]
                for c in use:
                    if any(use[c]==(size,)+k for k in ks): use[c]=(2*size,)+g
                store[(2*size,)+g]=nxt[g]
        cur=nxt; size*=2
    ids=sorted(set(use.values())); print("cells kept",keep.sum(),"of",len(C),"squares",len(use),"after merging",len(ids),"mean meshes %.0f"%np.mean([l[2].sum() for i in ids for l in store[i]]))
    for c in range(pk.n):                                       # a byte names the pattern: never more than 254 of them
        a,b=pk.mfirst[c],pk.mfirst[c+1]; L=[l for i in ids for l in store[i]]
        w,inv,n=np.unique(np.array([l[2][a:b] for l in L]),axis=0,return_inverse=True,return_counts=True)
        if len(w)>254:
            to,w=fewer(w,n,mv[a:b])
            for l,j in zip(L,to[inv.ravel()]): l[2][a:b]=w[j]
    pat=[{} for _ in range(pk.n)]; pb=[bytearray() for _ in range(pk.n)]; lists=bytearray(); lev=[]; at={}
    for i in ids:
        at[i]=len(lev)+1
        for j,(lo,hi,m) in enumerate(store[i]):
            lev.append((int(np.floor(lo)),int(np.ceil(hi)),len(lists)|(1<<31 if j==len(store[i])-1 else 0))); prev=0
            for c in range(pk.n):
                b=m[pk.mfirst[c]:pk.mfirst[c+1]]
                if not b.any(): continue
                if b.all(): p=0
                else:
                    w=np.packbits(b,bitorder="little").tobytes()
                    if w not in pat[c]:
                        if len(pat[c])==255:                    # full: the smallest pattern that covers it, or everything
                            p=0
                        else: pat[c][w]=len(pat[c])+1; pb[c]+=w; p=pat[c][w]
                    else: p=pat[c][w]
                d=c-prev
                while d>=127: lists.append(127); d-=127
                lists+=bytes((d,p)) if p else bytes((d|128,)); prev=c
            d=pk.n-prev
            while d>=127: lists.append(127); d-=127
            lists.append(d)
    I=np.array(list(use)); x0,z0=I.min(0); nx,nz=I.max(0)-I.min(0)+1; G=np.zeros((nz,nx),"<u2")
    for k,v in use.items(): G[k[1]-z0,k[0]-x0]=at[v]
    g=G.tobytes(); g+=bytes(-len(g)%4); fst=np.r_[0,np.cumsum([len(b) for b in pb])].astype("<u4"); bits=b"".join(map(bytes,pb)); n=44+len(g)+8*len(lev)+4*(pk.n+1)+len(bits)+len(lists)
    f=struct.pack("<4s5If4i",b"CTVS",pk.n,n,len(lev),len(bits),len(lists),S,x0,z0,nx,nz)+g+b"".join(struct.pack("<hhI",*l) for l in lev)+fst.tobytes()+bits+bytes(lists); assert len(f)==n
    open(out,"wb").write(f); print("bytes",n,"grid",len(g),"levels",8*len(lev),"patterns",len(bits),"most",max(map(len,pat)),"lists",len(lists))
class PVS:
    def __init__(s,fn,pk):
        f=open(fn,"rb").read(); m,s.n,size,nl,nb,ny,s.S,s.x0,s.z0,s.nx,s.nz=struct.unpack_from("<4s5If4i",f); s.wide=m==b"CTV2"; assert size==len(f); o=44; s.g=np.frombuffer(f,"<u2",s.nx*s.nz,o).reshape(s.nz,s.nx); o+=(s.nx*s.nz*2+3)&~3
        s.lev=[struct.unpack_from("<hhI",f,o+8*i) for i in range(nl)]; o+=8*nl; s.first=struct.unpack_from("<%dI"%(s.n+1),f,o); o+=4*(s.n+1); s.b=f[o:o+nb]; s.l=f[o+nb:]; s.pk=pk; s.c={}
    def at(s,e):
        x,z=int(np.floor(e[0]/s.S))-s.x0,int(np.floor(e[2]/s.S))-s.z0
        if not(0<=x<s.nx and 0<=z<s.nz): return None
        k=int(s.g[z,x])-1
        while k>=0:
            lo,hi,l=s.lev[k]
            if lo<=e[1]<=hi: return l&0x7fffffff
            if l>>31: return None
            k+=1
    def meshes(s,l):
        if l is None: return np.ones(s.pk.nm,bool)
        if l not in s.c:
            m=np.zeros(s.pk.nm,bool); p=l; c=0
            while True:
                d=s.l[p]; p+=1; al=d>>7; d&=127; c+=d
                if c>=s.n: break
                if d==127: continue
                q=0 if al else s.l[p]; p+=1-al
                if q==255 and s.wide: q=s.l[p]|s.l[p+1]<<8; p+=2                # more than 254 patterns
                a,b=s.pk.mfirst[c],s.pk.mfirst[c+1]
                if q==0: m[a:b]=1
                else: w=(b-a+7)//8; o=s.first[c]+(q-1)*w; m[a:b]=np.unpackbits(np.frombuffer(s.b[o:o+w],"u1"),bitorder="little")[:b-a]
            s.c[l]=m
        return s.c[l]
class Cam:
    def __init__(s,pk,g):
        s.pk=pk; s.g=g; s.p=g.program("#version 430\nuniform mat4 M; uniform vec3 e; in vec3 p; in vec2 q; in uint i; flat out uint id; void main(){ vec4 c=M*vec4(p-e,1); c.z=4.0*q.x; gl_Position=c; id=i; }","#version 430\nflat in uint id; out vec4 c; void main(){ uint k=id+1u; c=vec4(float(k&255u),float(k>>8&255u),float(k>>16),255)/255.0; }")
        m=pk.VM[:,0]; vb=np.zeros(len(pk.P),dtype=[("p","<f4",3),("q","<f4",2),("i","<u4")]); vb["p"]=pk.P; vb["q"][:,0]=1+pk.zb[m]*.0004; vb["i"]=m; s.vb=g.buffer(vb.tobytes()); s.tm=m[pk.T[:,2]]
        s.fb=g.framebuffer([g.texture((640,480),4)],g.depth_renderbuffer((640,480)))
    def pic(s,eye,fw,ok,far):
        g=s.g; f,r,u=frame(eye,fw); F=415.692; M=np.zeros((4,4)); M[0,:3]=r*F/320; M[1,:3]=u*F/240; M[3,:3]=f; s.p["M"].write(M.T.astype("f4").tobytes()); s.p["e"].value=tuple(map(float,eye)); s.fb.use(); s.fb.depth_mask=True; g.viewport=(0,0,640,480); s.fb.clear(depth=0.); g.enable(g.DEPTH_TEST); g.depth_func=">="; g.front_face="ccw"; g.cull_face="back"
        w=(s.pk.msph[:,:3]-eye)@f-s.pk.msph[:,3]; ok=ok&(w<np.where((s.pk.tsp>>np.uint64(26))==18,min(900,far),far)); t=ok[s.tm]
        for l in range(3):
            s.fb.depth_mask=l<2
            for two in (0,1):
                k=t&(s.pk.lst[s.tm]==l)&(s.pk.two[s.tm]==two)
                if not k.any(): continue
                ib=g.buffer(s.pk.T[k].astype("<u4").tobytes()); va=g.vertex_array(s.p,[(s.vb,"3f 2f 1u","p","q","i")],ib); (g.disable if two else g.enable)(g.CULL_FACE); va.render(); va.release(); ib.release()
        s.fb.depth_mask=True; a=np.frombuffer(s.fb.read(components=3),"u1").reshape(480,640,3).astype(int); return a[...,0]+256*a[...,1]+65536*a[...,2]-1
def check(c,fn,n):
    import moderngl
    rng=np.random.default_rng(77); pk=Pack(PAK(c)); zo=Zones(ROOT+f"/build/data/{c}.zon"); v=PVS(fn,pk); cam=Cam(pk,moderngl.create_standalone_context(require=430)); P=points(ground(c),30.,5); bad=[]; done=0; tot=0; hid=[]
    while done<n:
        e=P[rng.integers(len(P))]+[rng.uniform(-60,60),rng.uniform(5,70 if done%2 else 300),rng.uniform(-60,60)]; l=v.at(e)
        if l is None: tot+=1; continue
        z=zo.at(e[0],e[2])
        if z<0: continue                                        # outside every zone the game does not use the lists (viewer.c)
        a=rng.uniform(0,6.283); fw=(np.sin(a),rng.uniform(-.3,.05),np.cos(a)); far=far_at(c,pk,e)
        al=zo.drawn(z,e[1],pk)[pk.mc]; m=v.meshes(l); A=cam.pic(e,fw,al,far); B=cam.pic(e,fw,al&m,far); x=(A!=B); done+=1; bad.append((x.sum(),done,e.round(),np.round(fw,2),np.unique(A[x],return_counts=True) if x.any() else None)); hid.append(1-(al&m).sum()/al.sum())
    b=np.array([q[0] for q in bad]); print(f"{n} views ({tot} more outside the lists): same picture {100*(b==0).mean():.1f}%, over 20 pixels {100*(b>20).mean():.2f}%, over 100 {100*(b>100).mean():.2f}%, over 1000 {100*(b>1000).mean():.2f}%, mean {b.mean():.2f}, max {b.max()} of 307200")
    for q in sorted(bad,key=lambda q:-q[0])[:6]:
        if q[0]: i=q[4][1].argsort()[::-1][:3]; print("  ",q[0],"pixels, eye",q[2],"dir",q[3],"meshes",[(int(q[4][0][j]),int(q[4][1][j]),"list %d"%pk.lst[q[4][0][j]]) for j in i])
def main():
    a=sys.argv[1:]
    if len(a)<2: return print(__doc__)
    try:
        import moderngl; moderngl.create_standalone_context(require=430)
    except Exception as e: return print("no lists of hidden meshes, the game draws everything:",e)
    if a[0]=="check": return check(a[1],a[2],int(a[3]) if len(a)>3 else 1000)
    c,out=a[:2]; keep=a[2] if len(a)>2 else None; pk=Pack(PAK(c)); zo=Zones(f"{ROOT}/build/data/{c}.zon")
    if keep and os.path.exists(keep): z=dict(np.load(keep))
    else:
        z=bake(c,pk,zo)
        if keep: np.savez(keep,**z)
    encode(z,gains(z,pk,zo,c),pk,zo,out)
if __name__=="__main__": main()
