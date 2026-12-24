"""lattice.py IN.sky OUT.sky [--error 3] : the steel lattice that carries the course of 1-A (docs/GPU.md, chapter 9)
Its walls stand on y = -17200, but the floor of the valley lies at about -11500: the part below the floor can never be seen and costs the graphics chip as much time as if it could (every triangle is
looked at in every tile that it touches, up to 4 times in the cut-out list).  Here every wall ends just under the floor, and neighbouring panels are joined as long as height, texture and colour stay the same
(colour: at most --error of 255).  Walls with a picture that bars_fit() knows also get a mark: near the camera scenery.c draws
their bars as polygons (chapter 11).  Nothing else in the file changes.
What stands behind two other walls is left out, 1/10 of it would show, dark in front of dark rock: the outer walls (x = -3000 and 3000) for a camera more than FAR_WALL on the other side of the middle, a
wall across (ACROSS, but not the two ends: sky behind them) for a camera with two others in between.  ctpk_mesh_t.reserved carries the range, scenery.c looks at it: file and program belong together.  Works on cut-out meshes that consist of upright walls along x or z only; others are left alone."""
import struct,sys,os; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from ctpk import *
V1=np.dtype([("p","<i2",3),("c","<u2"),("uv","<i2",2),("a","u1"),("n","i1",3)])
BARS={5:(128,8,(10,5,3,54.5,63.5,.5,9.5)),10:(64,24,(4,2,1,28.5,31.5,.5,3.5))}    # picture (number in the bank): size, flags, and what scenery.c has in bar[]
FAR_WALL=1500; ACROSS=(-28850,-23000,-19000,-15000,-11000,-7000,-2850)    # z of the walls across that fill the whole width
def rgb(c): c=np.asarray(c).astype(int); return np.stack([(c>>11)*255/31,(c>>5&63)*255/63,(c&31)*255/31],-1)
def c565(x): x=np.asarray(x); r,g,b=x[...,0]*31/255,x[...,1]*63/255,x[...,2]*31/255; return (np.rint(r).astype(int)<<11|np.rint(g).astype(int)<<5|np.rint(b).astype(int)).astype("<u2")
def tris(ix):
    o=[];s=[]
    for i in ix.tolist():
        s.append(i&0x7fff)
        if i&0x8000: o+=[(s[j+(j&1)],s[j+1-(j&1)],s[j+2]) for j in range(len(s)-2) if len(set(s[j:j+3]))==3]; s=[]
    return o
def bars_fit(t):
    """flags for a picture whose bars are where scenery.c draws them (chapter 11), else 0: at most 2 % of the texels differ"""
    if t.src not in BARS or t.w!=BARS[t.src][0] or t.h!=t.w: return 0
    n,fl,(b,p,c,l0,r0,l1,r1)=BARS[t.src]; y,x=np.mgrid[0:n,0:n]+.5; q=(y-b)/(n-2*b); s=np.minimum(x,n-x)
    a=(np.minimum(y,n-y)<b)|(s<p)|(abs(x-n/2)<c)|((s>l0+(l1-l0)*q)&(s<r0+(r1-r0)*q)); d=(a!=(t.levels()[0][...,3]>.5)).mean(); print("picture %d: %.2f %% of the texels differ from the bars"%(t.src,100*d)); return fl if d<.02 else 0
def grid(m,Q,I):
    """walls whose picture runs evenly and begins and ends with a whole one"""
    a=0
    for e in np.nonzero(I&0x8000)[0]:
        q=Q[a:e+1]; k=np.arange(a,e+1); u=q["uv"][:,0]*float(m["us"]); v=q["uv"][:,1]*float(m["vs"]); o=0 if np.ptp(q["p"][:,0].astype(int)) else 2; s=q["p"][:,o].astype(float); y=q["p"][:,1].astype(float); a=e+1
        if (I[k]&0x7fff!=k).any() or len(q)%2 or (np.diff(u[::2])<=0).any() or (s[::2]!=s[1::2]).any(): return 0
        for w,z in ((u,s),(v,y)):
            f=np.polyfit(z,w,1)
            if abs(np.polyval(f,z)-w).max()>.006: return 0
        if abs(u[[0,-1]]-np.rint(u[[0,-1]])).max()>.001: return 0
    return 1
def heights(T,x,z,under):
    """highest opaque surface under every point that lies below the height under[] (the course itself lies on the walls); T: triangles (n,3,3)"""
    y=np.full(len(x),-np.inf)
    for a,b,c in T:
        lo=np.minimum(np.minimum(a,b),c); hi=np.maximum(np.maximum(a,b),c); k=np.nonzero((x>=lo[0])&(x<=hi[0])&(z>=lo[2])&(z<=hi[2]))[0]
        d=(b[2]-c[2])*(a[0]-c[0])+(c[0]-b[0])*(a[2]-c[2])
        if not len(k) or abs(d)<1e-6: continue
        u=((b[2]-c[2])*(x[k]-c[0])+(c[0]-b[0])*(z[k]-c[2]))/d; v=((c[2]-a[2])*(x[k]-c[0])+(a[0]-c[0])*(z[k]-c[2]))/d; i=(u>=-1e-6)&(v>=-1e-6)&(u+v<=1+1e-6); h=u*a[1]+v*b[1]+(1-u-v)*c[1]; i&=h<under[k]; y[k[i]]=np.maximum(y[k[i]],h[i])
    return y
def floor_of(p,pak):
    """valley floor: faces that look up, from the scenery itself and from the stage"""
    R=[]
    for i in range(p.nc):
        if p.dir[i][11]==0: continue
        M,ix,V,n=p.chunk(i); v=np.frombuffer(V.tobytes(),V1); d=p.dir[i]
        for m in M:
            if m["list"] or max(d[4:7])>90000: continue                 # not the dome
            W=v["p"][m["fv"]:m["fv"]+m["nv"]]*d[3]+np.array(d[:3]); t=tris(ix[m["fi"]:m["fi"]+m["ni"]])
            if t: R.append(W[np.array(t)])
    if pak:
        q=Pack(pak)
        for i in range(q.nc):
            M,K,V,n=q.chunk(i); d=q.dir[i]; W=V["p"]*d[3]+np.array(d[:3])
            for m in M[:n[0]]:
                a=int(m["fv"])
                for k in K["nv"][m["fc"]:m["fc"]+m["nc"]]:
                    e=np.nonzero(V["cmd"][a:a+k]==0xF000)[0]; s=0
                    for f in e: R.append(np.stack([W[a+s+j:a+s+j+3] for j in range(f+1-s-2)])); s=f+1
                    a+=int(k)
    return np.concatenate(R)
def main():
    A=[x for x in sys.argv[1:] if not x.startswith("--")]; tol=float(sys.argv[sys.argv.index("--error")+1]) if "--error" in sys.argv else 3
    if "--error" in sys.argv: A.remove(sys.argv[sys.argv.index("--error")+1])
    p=Pack(A[0]); F=floor_of(p,A[2] if len(A)>2 else None); r0,rn=struct.unpack_from("<2I",p.b,116); blobs=[bytes(p.b[d[8]:d[8]+d[9]]) for d in p.dir]
    for ci in range(p.nc):
        M,ix,V,n=p.chunk(ci); v=np.frombuffer(V.tobytes(),V1); d=p.dir[ci]; org=np.array(d[:3]); sc=d[3]; NV=[];NI=[];NM=[]; done=0; fv=fi=0
        for mi,m in enumerate(M):
            I=ix[m["fi"]:m["fi"]+m["ni"]].copy(); Q=v[m["fv"]:m["fv"]+m["nv"]].copy(); W=Q["p"]*sc+org; T=tris(I); new=None
            if m["list"]==1: new=walls(m,Q,W,T,F,org,sc,tol,mi)
            for Q,I,ns,nt,cam,fl in new or [(Q,I,m["ns"],m["nt"],None,0)]:
                g=m.copy()
                if cam is not None: done+=1; g["res"]=cam; g["fl"]|=fl|(bars_fit(p.tex[m["tex"]]) if grid(m,Q,I) else 0); g["ns"],g["nt"]=ns,nt; w=Q["p"].astype(float); c=np.rint((w.min(0)+w.max(0))/2); g["c"]=c; g["r"]=int(np.ceil(np.linalg.norm(w-c,axis=1).max()))+1
                g["fv"],g["fi"],g["nv"],g["ni"]=fv,fi,len(Q),len(I); fv+=len(Q); fi+=len(I); NV.append(Q); NI.append(I); NM.append(g)
        if not done: continue
        M=np.array(NM,MESH1); n=tuple(int((M["list"]==k).sum()) for k in range(3)); d[11]=len(M)
        nv=np.concatenate(NV); ni=np.concatenate(NI).astype("<u2"); vo=32+48*len(M); io=vo+16*len(nv); sz=io+2*len(ni)+31&~31; b=bytearray(sz); struct.pack_into("<4s4H5I",b,0,blobs[ci][:4],len(M),*n,vo,io,len(nv),len(ni),sz)
        b[32:vo]=M.tobytes(); b[vo:io]=nv.tobytes(); b[io:io+2*len(ni)]=ni.tobytes(); blobs[ci]=bytes(b); d[9]=sz; d[13],d[14],d[15]=len(nv),len(ni),int(M["nt"].sum())
    out=bytearray(p.b[:p.ck]); assert r0+64*rn<=p.ck                 # the table of places lies in front of the chunks
    for i,b in enumerate(blobs): p.dir[i][8]=len(out); out+=b; out+=bytes(-len(out)%2048)
    h=list(p.h); h[4]=len(out); h[12]=max(map(len,blobs)); h[13]=max(d[11] for d in p.dir); HEAD.pack_into(out,0,*h)
    for i,d in enumerate(p.dir): DIR.pack_into(out,p.cd+64*i,*d)
    open(A[1],"wb").write(out); print(A[1],len(p.b),"->",len(out),"bytes")
def walls(m,Q,W,T,F,org,sc,tol,mi):
    P={}
    for t in T:                                                         # wall = (axis, place): columns s -> [low, high] (vertex numbers)
        w=W[list(t)]; a=[k for k in (0,2) if np.ptp(w[:,k])<.01]
        if len(a)!=1: return None
        P.setdefault((a[0],round(float(w[0,a[0]]),2)),[]).append(t)
    uvs=np.array([m["us"],m["vs"]]); G={}
    for (ax,at),TT in P.items():
        o=2-ax; col={}
        for t in TT:
            for i in t: col.setdefault(round(float(W[i,o]),2),set()).add(i)
        S=sorted(col); L=[]
        for s in S:
            q=sorted(col[s],key=lambda i:W[i,1]); lo,hi=q[0],q[-1]; f=lambda i:np.r_[W[i,1],Q["uv"][i]*uvs,rgb(Q["c"][i])]
            if any(min(abs(f(i)-f(lo)).max(),abs(f(i)-f(hi)).max())>.3 for i in q): return None
            L.append((s,f(lo),f(hi)))
        nrm=np.cross(W[TT[0][1]]-W[TT[0][0]],W[TT[0][2]]-W[TT[0][0]])[ax]
        x=np.linspace(S[0],S[-1],int((S[-1]-S[0])/25)+2); y=np.full(len(x),np.inf); cap=np.interp(x,S,[l[2][0] for l in L])-600
        for e in (-60.,0.,60.): y=np.minimum(y,heights(F,*((np.full(len(x),at+e),x) if ax==0 else (x,np.full(len(x),at+e))),cap))       # next to the wall, too
        K=[]; low=y.min()
        for k,(s,lo,hi) in enumerate(L):
            g=low; c=np.floor((g-40-org[1])/sc)*sc+org[1]
            if not np.isfinite(g) or c<=lo[0]: c=lo[0]
            t=(c-lo[0])/(hi[0]-lo[0]); assert t<.95; K.append((s,lo+(hi-lo)*t,hi))
        keep=[0]; i=0
        while i<len(K)-1:
            j=len(K)-1
            while j>i+1:
                ok=1; a,b=K[i],K[j]
                for k in range(i+1,j):
                    u=(K[k][0]-a[0])/(b[0]-a[0]); top=a[2]*(1-u)+b[2]*u; bot=a[1]*(1-u)+b[1]*u
                    if abs(top[0]-K[k][2][0])>1 or abs(bot[0]-K[k][1][0])>1: ok=0; break
                    for t in (0,.25,.5,.75,1):                          # the same height on both; the two triangles differ from the even mixture by u(1-u)-like terms: both ways are looked at
                        Y=K[k][1][0]+(K[k][2][0]-K[k][1][0])*t; q=K[k][1]+(K[k][2]-K[k][1])*t
                        # triangles (low a, high a, low b), (high a, low b, high b) in the plane
                        for tri in ((a[0],a[1]),(a[0],a[2]),(b[0],b[1])),((a[0],a[2]),(b[0],b[1]),(b[0],b[2])):
                            A_=np.array([[1,s_,f_[0]] for s_,f_ in tri]); w=np.linalg.solve(A_.T,np.array([1,K[k][0],Y]))
                            if (w<-1e-6).any(): continue
                            g=w@np.array([f_ for _,f_ in tri])
                            if abs(g[1:3]-q[1:3]).max()>.004 or abs(g[3:]-q[3:]).max()>tol: ok=0
                    if not ok: break
                if ok: break
                j-=1
            keep.append(j); i=j
        cam=0; fl=0
        if ax==0 and abs(at)==3000: cam=(-FAR_WALL&65535|32767<<16) if at>0 else (-32768&65535|FAR_WALL<<16)
        if ax==2 and at in ACROSS[1:-1]: i=ACROSS.index(at); fl=4; lo,hi=[ACROSS[j] if 0<=j<len(ACROSS) else e for j,e in ((i-2,-32768),(i+2,32767))]; cam=lo&65535|(hi&65535)<<16
        out,idx,cnt=G.setdefault((cam,fl),([],[],[0,0])); base=len(out); R=[]
        for k in keep:
            s,lo,hi=K[k]
            for f in (lo,hi): w=np.zeros(3); w[ax]=at; w[o]=s; w[1]=f[0]; q=np.zeros((),V1); q["p"]=np.rint((w-org)/sc); q["uv"]=np.rint(f[1:3]/uvs); q["c"]=c565(f[3:]); q["a"]=255; q["n"]=Q["n"][TT[0][0]]; R.append(q)
        w=np.array([r["p"] for r in R[:3]],float); flip=np.cross(w[1]-w[0],w[2]-w[0])[ax]*nrm<0
        if flip: R=[R[i^1] for i in range(len(R))]
        out+=R; k=list(range(base,len(out))); k[-1]|=0x8000; idx+=k; cnt[0]+=1; cnt[1]+=len(R)-2
        print("mesh %d wall %s = %.0f: %d -> %d triangles, lower end %.0f -> %.0f .. %.0f"%(mi,"xyz"[ax],at,len(TT),len(R)-2,L[0][1][0],min(K[k][1][0] for k in keep),max(K[k][1][0] for k in keep)))
    return [(np.array(o,V1),np.array(i,"<u2"),*c,cam,fl) for (cam,fl),(o,i,c) in G.items()]
if __name__=="__main__": main()
