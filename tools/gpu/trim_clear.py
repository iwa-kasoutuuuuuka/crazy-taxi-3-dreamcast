"""trim_clear.py IN.pak OUT.pak [TREES=x0,x1,z0,z1[,gain]]   version 2 packs: blended triangles whose picture has wide clear margins are cut down to the part that shows something, so that the chip does not blend pixels that change nothing.
The visible part of the picture is covered by at most BANDS trapezoids.  A texel counts as visible when it can touch a pixel in one of the 3 largest mip levels (bilinear filter included), so the picture stays the same up close.
Only pictures that are not repeated over a triangle (at most 1.05 of one) and only when at least 30 % of the triangle goes away: repeated window panes (Crazy X 2-H) would need thousands of polygons.
Crazy X 1-H: the arrow on the ground at the start (docs/GPU.md 8).
TREES (up to 3 bands, from 20 % (gain .2) on): instead, the cut-out (punch-through) cards in this part of the map, seen from below their crowns nearly all of a card is clear (GLITTER OASIS: the wood at the cabins, docs/GPU.md 9)."""
import os, sys; HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,HERE)
from ctpk import *
from solid_faces import sphere
BANDS=3; LEVELS=3; GAIN=.3
def mask(t,add):
    """in steps of half a texel of the largest level: which places of the picture can show something.  The filter reaches half a texel (of its level) beyond the edge of a texel"""
    L=t.levels(); H,W=L[0].shape[:2]; M=np.zeros((2*H,2*W),bool)
    for l in L[:LEVELS]:
        a=(l[...,3]*l[...,:3].max(-1) if add else l[...,3])>0; h,w=a.shape; q=np.repeat(np.repeat(a,2,0),2,1); q=np.pad(q,1); q=np.any([q[1+y:1+y+2*h,1+x:1+x+2*w] for y in (-1,0,1) for x in (-1,0,1)],0)
        M|=np.repeat(np.repeat(q,H//h,0),W//w,1)
    return M
def line(P,mid,s):
    """highest line below all points (s=1) or lowest above (s=-1), seen at mid: value at 0 and slope"""
    P=sorted((y,s*x) for y,x in P); H=[]
    for q in P:
        while len(H)>1 and (H[-1][0]-H[-2][0])*(q[1]-H[-2][1])-(H[-1][1]-H[-2][1])*(q[0]-H[-2][0])<=0: H.pop()
        H.append(q)
    for a,b in zip(H,H[1:]):
        if a[0]<=mid<=b[0] and b[0]>a[0]: k=(b[1]-a[1])/(b[0]-a[0]); return s*(a[1]-k*a[0]),s*k
def cover(M,bands=BANDS,gaps=False):
    """-> trapezoids (y0, y1, left at y0, left at y1, right at y0, right at y1) in the steps of mask().  gaps: a band may be two of them, left and right of its widest clear column (the room between two trunks)"""
    if gaps and max(M.shape)>256: return [tuple(2*x for x in t) for t in cover(M.reshape(M.shape[0]//2,2,M.shape[1]//2,2).any((1,3)),bands,gaps)]      # large pictures: in steps of a texel, for the time it takes
    cost=2 if gaps else .25; R=np.nonzero(M.any(1))[0]; a,b=int(R[0]),int(R[-1])+1; H,W=M.shape; ends=lambda M: [(int(np.nonzero(M[y])[0][0]),int(np.nonzero(M[y])[0][-1])+1) if M[y].any() else None for y in range(H)]; whole=ends(M); half={}
    def band(y0,y1,ext=whole):
        l=[(y+d,ext[y][0]) for y in range(y0,y1) if ext[y] for d in (0,1)]; r=[(y+d,ext[y][1]) for y in range(y0,y1) if ext[y] for d in (0,1)]
        if not l: return 0,None
        m=min(max((y0+y1)/2,min(l)[0]+.25),max(l)[0]-.25); (p,q),(u,v)=line(l,m,1),line(r,m,-1); T=(y0,y1,p+q*y0,p+q*y1,u+v*y0,u+v*y1)      # not limited to the picture: that would turn the sides, and they would cut through it
        y=np.arange(y0,y1)+.5; return float((np.clip(u+v*y,0,W)-np.clip(p+q*y,0,W)).clip(0).sum()),T
    def two(y0,y1):
        A,T=band(y0,y1); used=M[y0:y1].any(0); c=np.nonzero(used)[0]
        if T is None or not gaps: return A,[T]
        g=np.diff(c); q=int(g.argmax()) if len(g) else 0
        if not len(g) or g[q]<W/8: return A,[T]
        x=int(c[q])+1
        if x not in half: L,Q=M.copy(),M.copy(); L[:,x:]=0; Q[:,:x]=0; half[x]=ends(L),ends(Q)
        (e,l),(f,r)=(band(y0,y1,h) for h in half[x]); return (e+f+W*2,[l,r]) if e+f+W*2<A else (A,[T])
    B={(i,j):two(i,j) for i in range(a,b) for j in range(i+1,b+1)}
    C={(0,a):(0,[])}
    for n in range(bands):
        for j in range(a+1,b+1): C[n+1,j]=min(((C[n,i][0]+B[i,j][0]+W*cost,C[n,i][1]+B[i,j][1]) for i in range(a,j) if (n,i) in C),key=lambda x:x[0],default=(1e9,[]))      # cost, in rows, for every band more
    return [t for t in min((C[n,b] for n in range(1,bands+1)),key=lambda x:x[0])[1] if t]
def clip(P,n,c):
    """keep n . (u, v) <= c;  P: barycentric rows with u v behind"""
    o=[]; d=[float(q[3:5]@n)-c for q in P]
    for i in range(len(P)):
        j=(i+1)%len(P)
        if d[i]<=1e-9: o.append(P[i])
        if (d[i]<-1e-9 and d[j]>1e-9) or (d[i]>1e-9 and d[j]<-1e-9): o.append(P[i]+(P[j]-P[i])*(d[i]/(d[i]-d[j])))
    return o
def area(P): return abs(sum(P[i][3]*P[i-1][4]-P[i-1][3]*P[i][4] for i in range(len(P))))/2 if len(P)>2 else 0
LV=np.dtype(VTX.descr+[("l","<f4",12)])                   # vertex and what the light does to it (tools/look/city_light.py)
def entries(E,l):
    """E: light entries of the chunk; l: the 12 values that every vertex should have -> entries, at most 256, and the entry of every vertex.  Old ones stay as they are (unused ones go when there is no
    room); new ones come where a value has none, and when they do not all fit, those first that are the farthest from what is there"""
    u,k=np.unique(np.rint(l).astype(int),axis=0,return_inverse=True); D=lambda E: np.concatenate([np.abs(u[a:a+512,None]-E[None]).max(2) for a in range(0,len(u),512)]); E=E.astype(int); d=D(E); new=u[d.min(1)>0]
    if len(E)+len(new)>256: E=E[np.unique(d.argmin(1)[d.min(1)==0])]; d=D(E)
    while len(E)<256 and (f:=d.min(1)).max()>0: q=u[[f.argmax()]]; E=np.concatenate([E,q]); d=np.c_[d,np.abs(u-q).max(1)]
    return E.astype(np.uint8),d.argmin(1)[k.ravel()].astype(np.uint8)
def save_order(p,dst,chunks,add=()):
    """only chunks with other contents are written anew; all the rest and the order in the file, made for the drive by tools/dc/reorder_pak.py, stay.  add: more textures; they get the numbers behind the last one"""
    out=bytearray(p.b[:p.ck]); dirs=[list(d) for d in p.dir]; h=list(p.h); n=0
    if add:
        at=p.td+32*p.nt; assert at+32*len(add)<=p.tx and not any(out[at:at+32*len(add)]); del out[p.tx+p.ts:]
        for t in add: out+=bytes(-(len(out)-p.tx)%32); out[at:at+32]=t.rec(len(out)-p.tx); at+=32; out+=t.data
        h[7]+=len(add); h[10]=len(out)-p.tx; out+=bytes(-len(out)%2048); h[11]=len(out)
    for i in sorted(range(p.nc),key=lambda i:p.dir[i][8]):
        d=dirs[i]; raw=p.b[d[8]:d[8]+d[9]]; M,K,V,_=p.chunk(i); m,k,x,c=chunks[i]; L=p.light(i); v=np.zeros(len(x),VTX)
        for f in VTX.names: v[f]=x[f]
        if m.tobytes()!=M.tobytes() or k.tobytes()!=K.tobytes() or v.tobytes()!=V.tobytes():
            co=32+32*len(m); vo=co+16*len(k)+31&~31; sz=vo+16*len(v)+31&~31; raw=bytearray(sz); struct.pack_into("<4s4H5I",raw,0,b"CHN2",len(m),*c,co,vo,len(k),len(v),sz); raw[32:co]=m.tobytes(); raw[co:co+16*len(k)]=k.tobytes(); raw[vo:vo+16*len(v)]=v.tobytes(); d[11],d[13],d[14]=len(m),len(v),len(k); n+=1
            if L:
                assert x.dtype==LV,"chunk %d has light data"%i; E,j=entries(L[1],x["l"]); raw+=L[0][:4]+struct.pack("<H",len(E))+L[0][6:]+E.tobytes()+j.tobytes(); raw+=bytes(-len(raw)%32); struct.pack_into("<I",raw,28,len(raw))
                e=np.abs(E[j]-x["l"]).max(1); print("chunk %d: light entries %d -> %d for %d vertices, off by at most %.1f of 255, mean %.2f, over 2: %d"%(i,len(L[1]),len(E),len(e),e.max(),e.mean(),(e>2).sum()))
            d[9]=len(raw)
        d[8]=len(out); out+=raw; out+=bytes(-len(out)%2048)
    h[4]=len(out); h[12]=max(d[9] for d in dirs); HEAD.pack_into(out,0,*h); print("chunks changed:",n)
    for i,d in enumerate(dirs): DIR.pack_into(out,p.cd+64*i,*d)
    open(dst,"wb").write(out)
def near(v,d,b): x=v["p"]*d[3]+np.array(d[:3]); return b[0]<=x[:,0].min() and x[:,0].max()<=b[1] and b[2]<=x[:,2].min() and x[:,2].max()<=b[3]
def run(src,dst,box=None):
    p=Pack(src); out=[]; done=[0,0,0.,0.]; cov={}; gain=(box[4] if len(box)>4 else .2) if box else GAIN
    for i in range(p.nc):
        M,K,V,n=p.chunk(i); nK=[]; nV=[]; nM=[]; at=0; L=p.light(i)
        if L:
            q=np.zeros(len(V),LV); q["l"]=L[1][L[2]]
            for f in VTX.names: q[f]=V[f]
            V=q
        for k,m in enumerate(M):
            a=int(m["fv"]); m=m.copy(); ks=[x.copy() for x in K[m["fc"]:m["fc"]+m["nc"]]]; v=V[a:a+sum(int(x["nv"]) for x in ks)]; tsp=int(m["tsp"]); t=p.tex[int(m["tex"])] if m["fl"]&2 else None
            if k>=n[0]+n[1] and t is not None and tsp>>26 in (4<<3|5,4<<3|1) and not tsp&3<<17 and not box or box and n[0]<=k<n[0]+n[1] and t is not None and not tsp&3<<17 and near(v,p.dir[i],box):
                q=(int(m["tex"]),tsp>>26&7); tw,th=2*t.w,2*t.h; s=np.array([2.**m["ue"]*tw,2.**m["ve"]*th]); o=0; vv=[]
                if q not in cov: x=mask(t,q[1]==1); cov[q]=cover(x,*(3,True) if box else ()) if x.any() and x.mean()<1-gain else None
                for x in ks:
                    w=v[o:o+int(x["nv"])]; o+=len(w); S=[]
                    for b,e in strips(w["cmd"]):
                        z=w[b:e]; new=[]; was=now=0
                        for j in range(e-b-2) if cov[q] else ():
                            T=z[[j+1,j,j+2] if j&1 else [j,j+1,j+2]]; uv=T["uv"]*s; f=np.floor((uv.min(0)+uv.max(0))/2/[tw,th])*[tw,th]; uv=uv-f
                            if (uv.min(0)<[-.05*tw,-.05*th]).any() or (uv.max(0)>[1.05*tw,1.05*th]).any(): new=None; break
                            Q=[np.r_[np.eye(3)[c],uv[c]] for c in range(3)]; was+=area(Q)
                            for y0,y1,l0,l1,r0,r1 in cov[q]:
                                h=y1-y0; P=clip(Q,np.array([0,-1.]),-y0); P=clip(P,np.array([0,1.]),y1); P=clip(P,np.array([-1,(l1-l0)/h]),-l0+(l1-l0)/h*y0); P=clip(P,np.array([1,-(r1-r0)/h]),r0-(r1-r0)/h*y0); P=[c for c,d in zip(P,P[-1:]+P[:-1]) if np.abs(c-d).max()>1e-6]
                                if area(P)<2: continue
                                now+=area(P); B=np.array([c[:3] for c in P]); r=np.zeros(len(P),T.dtype); r["p"]=np.round(B@T["p"].astype(float)); r["uv"]=np.round(B@T["uv"].astype(float)); C=np.stack([T["argb"]>>g&255 for g in (24,16,8,0)],1).astype(float); C=np.round(B@C).astype(np.uint32)
                                if L: r["l"]=B@T["l"].astype(float)
                                r["argb"]=C[:,0]<<24|C[:,1]<<16|C[:,2]<<8|C[:,3]; g=[0]; lo,hi=1,len(P)-1       # convex polygon -> strip that turns the same way
                                while lo<=hi:
                                    g.append(lo); lo+=1
                                    if lo<=hi: g.append(hi); hi-=1
                                r=r[g]; r["cmd"]=0xE000; r["cmd"][-1]=0xF000; new.append(r)
                        if new and now<was*(1-gain): S+=new; done[0]+=e-b-2; done[1]+=sum(len(c)-2 for c in new); done[2]+=was; done[3]+=now
                        else: S.append(z)
                    r=np.concatenate(S)
                    if len(r)!=len(w): c,g=sphere(r); x["c"]=c; x["r"]=g; x["nv"]=len(r)
                    vv.append(r)
                v=np.concatenate(vv)
            m["fv"]=at; m["fc"]=len(nK); at+=len(v); nM.append(m); nK+=ks; nV.append(v)
        out.append((np.array(nM,MESH),np.array(nK,CL),np.concatenate(nV),tuple(n)))
    save_order(p,dst,out) if box else save(p,dst,out); print(os.path.basename(src),"triangles cut:",done[0],"->",done[1],"; part of their area left: %.0f%%"%(100*done[3]/max(done[2],1)))
if __name__=="__main__": run(*sys.argv[1:3],[float(x) for q in sys.argv[3:] if q.startswith("TREES=") for x in q[6:].split(",")])
