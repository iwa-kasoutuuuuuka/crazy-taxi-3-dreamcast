"""leaf_zones.py IN.pak OUT.pak   Crazy X 2-I: leaf cards that stand behind others are not drawn.
The course is divided into 16 zones.  For every leaf card the largest visible area is counted from many places on and beside the road; a card is drawn in the zones from which it shows
more than ROAD (from the road) or FALL (beside and below it) of 76800 pixels, or leaves a hole of more than HOLE pixels in front of the sky or the road.  Cards with nearly the same zones and place form a mesh: ctpk2_mesh_t.reserved = one bit per zone, flag CTPK2_ZONES.
The zones (16 times x, z, radius, height, float) stand behind the chunks, ctpk_header_t.reserved[0] = place in the file.  The leaves and the ground become VQ.
Runs after tools/dc/thin_leaves.py, on the version 2 pack.  Needs gcc.  Prints how much of the leaves turns into something else, seen from other places than the ones counted."""
import ctypes, os, subprocess, sys, tempfile, collections, struct
from concurrent.futures import ProcessPoolExecutor
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path[:0]=[HERE]
import numpy as np
from ctpk import *
TRI=np.dtype([('p','f4',(3,3)),('uv','f4',(3,2)),('card','i4'),('tex','i4')])
JOIN=float(os.environ.get("JOIN",.5)); ROAD=int(os.environ.get("ROAD",80)); HOLE=int(os.environ.get("HOLE",8)); FALL=int(os.environ.get("FALL",320)); NZ=16; CELL=700.; ZONES=64; VIEWS=int(os.environ.get("VIEWS",64000))
def scene(p):
    use=collections.Counter()
    for i in range(p.nc):
        M,K,V,n=p.chunk(i)
        for m in M[n[0]:n[0]+n[1]]: use[int(m["tex"])]+=int(K["nv"][m["fc"]:m["fc"]+m["nc"]].sum())
    leaf=max(use,key=use.get); tri=[]; road=[]; C=[]                       # C: chunk, mesh, first vertex, last vertex, centre
    for i in range(p.nc):
        M,K,V,n=p.chunk(i); d=p.dir[i]
        for k,m in enumerate(M[:n[0]+n[1]]):
            at=int(m["fv"]); c=int(K["nv"][m["fc"]:m["fc"]+m["nc"]].sum()); v=V[at:at+c]; P=v["p"]*d[3]+np.array(d[:3]); uv=v["uv"]*2.0**np.array([m["ue"],m["ve"]],float)
            for s,e in strips(v["cmd"]):
                card=-1
                if k>=n[0] and m["tex"]==leaf: card=len(C); C.append((i,k,at+s,at+e,(P[s:e].min(0)+P[s:e].max(0))/2))
                elif k>=n[0]: continue                                    # other cut-outs do not hide anything
                for j in range(s,e-2):
                    o=[j,j+1,j+2] if (j-s)&1==0 else [j+1,j,j+2]; a=P[o]; tri.append((a,uv[o],card,leaf if card>=0 else 0 if m["fl"]&1 else -1))
                    if card<0: q=np.cross(a[1]-a[0],a[2]-a[0]); (abs(q[1])>.7*np.linalg.norm(q)>1) and road.append(a)
    return leaf,np.array(tri,TRI),np.array(road),C
def eyes(road,seed,n,fall):
    R=np.random.default_rng(seed); ar=np.linalg.norm(np.cross(road[:,1]-road[:,0],road[:,2]-road[:,0]),axis=1); k=R.choice(len(road),n,p=ar/ar.sum()); w=R.dirichlet([1,1,1],n); p=(road[k]*w[:,:,None]).sum(1); p[:,1]+=R.choice([40,60,90,150,300],n)
    if fall: p+=np.c_[R.normal(0,350,n),-R.uniform(0,350,n),R.normal(0,350,n)]
    return p,np.c_[p,R.uniform(0,2*np.pi,n),R.normal(-.1,.1,n)].astype("f4").copy()
def near(p,Z): return ((p[:,None,[0,2]]-Z[None,:,:2])**2).sum(2).argmin(1).astype("i4").copy()
def look(a):
    dll,tri,road,nc,al,seed,n,fall,Z,draw=a; L=ctypes.CDLL(dll); q=lambda x:None if x is None else x.ctypes.data_as(ctypes.c_void_p); p,E=eyes(road,seed,n,fall); zo=near(p,Z); z=np.zeros((nc,NZ),"i4"); h=np.zeros((n,3),"i4")
    L.views(q(tri),len(tri),q(al),al.shape[0],q(E),n,nc,q(zo),NZ,q(z),q(draw),q(h)); return z,h
def groups(mask,mid):
    """cards of one mesh -> lists of cards for new meshes; masks that differ little are joined"""
    cell=collections.defaultdict(lambda:collections.defaultdict(list))
    for j in range(len(mask)): cell[tuple(np.floor(mid[j]/CELL).astype(int))][int(mask[j])].append(j)
    pop=lambda x:bin(x).count("1"); out=[]
    for g in cell.values():
        g=dict(g)
        while len(g)>1:
            k=list(g); best=min(((len(g[a])*pop(b&~a)+len(g[b])*pop(a&~b))/(len(g[a])+len(g[b])),a,b) for i,a in enumerate(k) for b in k[i+1:])
            if best[0]>JOIN: break
            a,b=best[1:]; q=g.pop(a)+g.pop(b); g[a|b]=g.get(a|b,[])+q
        out+=[(m,sorted(v,key=lambda j:mid[j][0]+mid[j][2])) for m,v in g.items() if m]
    return sorted(out,key=lambda x:x[1][0])
def run(src,dst,jobs=int(os.environ.get("JOBS",5))):
    p=Pack(src); leaf,tri,road,C=scene(p); al=(p.tex[leaf].levels()[0][...,3]>.5).astype("u1").copy(); mid=np.array([c[4] for c in C],"f4").copy(); nc=len(C)
    dll=os.path.join(tempfile.mkdtemp(prefix="ct3gpu_"),"leafzone.dll" if os.name=="nt" else "leafzone.so"); subprocess.check_call(["gcc","-O3","-ffast-math","-shared"]+([] if os.name=="nt" else ["-fPIC"])+["-o",dll,os.path.join(HERE,"leafzone.c"),"-lm"])
    P,_=eyes(road,1,20000,0); Q=P[:,[0,2]]; Z=Q[np.random.default_rng(5).choice(len(Q),NZ,replace=False)]
    for _ in range(60): z=near(P,Z); Z=np.array([Q[z==i].mean(0) if (z==i).any() else Z[i] for i in range(NZ)])
    f,_=eyes(road,2,20000,1); a=np.concatenate([P,f]); z=near(a,Z); rad=[np.sqrt(((a[z==i][:,[0,2]]-Z[i])**2).sum(1).max()) for i in range(NZ)]; top=[P[near(P,Z)==i][:,1].max()+50 for i in range(NZ)]
    with ProcessPoolExecutor(jobs) as x:
        r=list(x.map(look,[(dll,tri,road,nc,al,100+i,VIEWS//32,i>=32,Z,None) for i in range(44)]))
        r=[a for a,_ in r]; draw=(np.max(r[:32],0)>ROAD)|(np.max(r[32:],0)>FALL)
        for turn in range(3):                            # cards that leave a hole in front of the sky or the road come back
            r=[a for a,_ in x.map(look,[(dll,tri,road,nc,al,100+i,VIEWS//32,i>=32,Z,draw.astype("u1").copy()) for i in range(44)])]; back=(np.max(r[:32],0)>HOLE)|(np.max(r[32:],0)>4*HOLE); print("  drawn",draw.sum(),"card-zones, back",(back&~draw).sum()); draw|=back
            if not (back.any()): break
    mask=(draw<<np.arange(NZ)).sum(1); print("cards",nc,"drawn per zone",draw.sum(0))
    out=[]; nmesh=0; real=np.zeros((nc,NZ),"u1")
    for i in range(p.nc):
        M,K,V,n=p.chunk(i); nM=[]; nK=[]; nV=[]; at=0; cnt=[0,0,0]
        def add(m,ks,v,l):
            nonlocal at; m=m.copy(); m["fv"]=at; m["fc"]=len(nK); m["nc"]=len(ks); nK.extend(ks); nV.append(v); at+=len(v); nM.append(m); cnt[l]+=1
        def ball(v): lo,hi=v["p"].min(0).astype(int),v["p"].max(0).astype(int); o=(lo+hi)//2; return o,min(65535,int(np.ceil(np.linalg.norm(v["p"]-o,axis=1).max())+1))
        for k,m in enumerate(M):
            l=0 if k<n[0] else 1 if k<n[0]+n[1] else 2; a=int(m["fv"]); ks=[x.copy() for x in K[m["fc"]:m["fc"]+m["nc"]]]; c=sum(int(x["nv"]) for x in ks); J=[j for j,q in enumerate(C) if q[0]==i and q[1]==k]
            if l!=1 or m["tex"]!=leaf: add(m,ks,V[a:a+c],l); continue
            for bits,L in groups(mask[J],mid[J]):
                L=[J[j] for j in L]; ks=[]; vs=[]; real[L]=[bits>>z&1 for z in range(NZ)]
                for s in range(0,len(L),8): v=np.concatenate([V[C[j][2]:C[j][3]] for j in L[s:s+8]]); x=np.zeros((),CL); x["c"],x["r"]=ball(v); x["sp"]=255; x["nv"]=len(v); ks.append(x); vs.append(v)
                v=np.concatenate(vs); m2=m.copy(); m2["c"],m2["r"]=ball(v); m2["fl"]|=ZONES; m2["res"]=bits; add(m2,ks,v,1); nmesh+=1
        out.append((np.array(nM,MESH),np.array(nK,CL),np.concatenate(nV),tuple(cnt)))
    print("meshes",nmesh,"cards per zone with joined meshes",real.sum(0))
    with ProcessPoolExecutor(jobs) as x: h=[b for _,b in x.map(look,[(dll,tri,road,nc,al,900+i,250,i>=8,Z,real) for i in range(12)])]
    for name,q in (("from the road",np.concatenate(h[:8])),("beside and below it",np.concatenate(h[8:]))): f=q[:,1]/768; print(f"{name}: leaves cover {q[:,0].mean()/768:.1f} % of the picture; of the picture turned into something behind: mean {f.mean():.3f} %, 95 of 100 views below {np.percentile(f,95):.3f} %, most {f.max():.3f} %; into other leaves: mean {q[:,2].mean()/768:.2f} %")
    for k,t in enumerate(p.tex):
        if k==leaf or not t.vq and t.fmt==1 and t.w>=64: L=t.levels(); p.tex[k],back=retex(t,L,t.fmt,True); print("texture",k,"leaves" if k==leaf else "",len(t.data),"->",len(p.tex[k].data),"bytes, PSNR %.1f dB"%psnr(L[0],back[0]))
    save(p,dst,out); b=bytearray(open(dst,"rb").read()); struct.pack_into("<I",b,116,len(b)); b+=b"".join(struct.pack("<4f",*Z[i],rad[i]+50,top[i]) for i in range(NZ)); b+=bytes(-len(b)%2048); struct.pack_into("<I",b,12,len(b)); open(dst,"wb").write(b); print("file",len(p.b),"->",len(b))
if __name__=="__main__": run(*sys.argv[1:3])
