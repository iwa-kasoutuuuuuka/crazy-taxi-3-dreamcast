"""leaf_cells.py IN.pak OUT.pak OUT.pvs   Crazy X 2-I: leaf cards that others hide are not drawn, from every place of the stage (docs/GPU.md 13; took the place of leaf_zones.py: 16 zones, on the course only).
The course is divided into squares of ROAD_CELL, the ground 2000 below it into squares of FLOOR_CELL.  For every leaf card the largest visible area is counted from many places in every square; it is drawn
where it shows more than a limit, or where it would leave a hole.  Cards that show from nearly the same squares form a mesh.  OUT.pvs is the table that src/dc/viewer/pvs.c reads for the cities too.
IN.pak = what tools/dc/thin_leaves.py makes.  Needs gcc.  JOBS=5  VIEWS=1 (times as many)"""
import collections, hashlib, os, struct, subprocess, sys, tempfile, ctypes, time
from concurrent.futures import ProcessPoolExecutor
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path[:0]=[HERE]
import numpy as np
from ctpk import *
from leaf_zones import TRI,scene,eyes
ROAD_CELL=400; FLOOR_CELL=1200; GRID=400; FLOOR=-2000.; EXT=(6600.,7600.); MORE=float(os.environ.get("VIEWS",1)); LAMBDA=.35
LIM_ROAD,LIM_FALL,LIM_FLOOR,LIM_DROP=80,320,3,80; HOLE=8; DROP=(-1000,-60); LAYER=dict(floor=1,drop=2)
def sq(p,c): return [tuple(q) for q in np.floor(p[:,[0,2]]/c).astype(int)]
def floor_eyes(seed,n):
    R=np.random.default_rng(seed); p=np.c_[R.uniform(-EXT[0],EXT[0],n),FLOOR+R.choice([12,25,40,60,90,150,300,800],n),R.uniform(-EXT[1],EXT[1],n)]
    at=np.c_[R.uniform(-3600,3600,n),R.uniform(-4000,2400,n)]-p[:,[0,2]]; return p,np.c_[p,np.arctan2(at[:,0],at[:,1]),R.normal(.05,.12,n)].astype("f4").copy()
def drop_eyes(road,seed,n):
    """a car that falls off (y -60 to -1000): its own camera looks down (pitch -0.4 to -1.4), those of the replay look anywhere; at most 930 from the course in 1,500 falls"""
    R=np.random.default_rng(seed); p,_=eyes(road,seed+5000,n,0); r=950*np.sqrt(R.uniform(0,1,n)); a=R.uniform(0,2*np.pi,n); p=np.c_[p[:,0]+r*np.sin(a),R.uniform(DROP[0],DROP[1]+20,n),p[:,2]+r*np.cos(a)]
    return p,np.c_[p,R.uniform(0,2*np.pi,n),np.where(R.uniform(0,1,n)<.65,R.uniform(-1.45,-.3,n),R.uniform(-.4,.5,n))].astype("f4").copy()
def view_set(road,kind,seed,n):
    return floor_eyes(seed,n) if kind=="floor" else drop_eyes(road,seed,n) if kind=="drop" else eyes(road,seed,n,kind=="fall")
def look(a):
    dll,tri,road,nc,al,kind,seed,n,cells,draw=a; L=ctypes.CDLL(dll); q=lambda x:None if x is None else x.ctypes.data_as(ctypes.c_void_p); p,E=view_set(road,kind,seed,n)
    zo=np.array([cells.get((LAYER.get(kind,0),)+c,-1) for c in sq(p,FLOOR_CELL if kind=="floor" else ROAD_CELL)],"i4"); k=zo>=0; zo=zo[k].copy(); E=E[k].copy(); nz=len(cells); z=np.zeros((nc,nz),"i4"); h=np.zeros((len(E),3),"i4")
    L.views(q(tri),len(tri),q(al),al.shape[0],q(E),len(E),nc,q(zo),nz,q(z),q(draw),q(h)); return kind,z,h
def join(vis,mid,rad=700.):
    """cards of one mesh -> lists: a mesh counts as LAMBDA cards, so two groups are joined while that saves more than the cards drawn in vain cost"""
    G=[[j] for j in range(len(vis))]; B=[v.copy() for v in vis]; n=len(G); A=np.array(B,bool); S=np.ones(n); C=mid.astype(float).copy(); live=np.ones(n,bool)
    def gain(i):
        both=(A[i]&A).sum(1); d=LAMBDA*both-S[i]*(A&~A[i]).sum(1)-S*(A[i]&~A).sum(1); d[~live]=-1e9; d[i]=-1e9; d[np.linalg.norm(C-C[i],axis=1)>rad]=-1e9; return d
    W=np.stack([gain(i) for i in range(n)])
    while n>1:
        i,j=np.unravel_index(W.argmax(),W.shape)
        if W[i,j]<=0: break
        C[i]=(C[i]*S[i]+C[j]*S[j])/(S[i]+S[j]); G[i]+=G[j]; A[i]|=A[j]; S[i]+=S[j]; live[j]=False; W[j]=-1e9; W[:,j]=-1e9; g=gain(i); W[i]=g; W[:,i]=g
    return [(sorted(G[i],key=lambda j:mid[j][0]+mid[j][2]),A[i]) for i in range(n) if live[i]]
def run(src,dst,table,jobs=int(os.environ.get("JOBS",5))):
    t0=time.time(); p=Pack(src); leaf,tri,road,C=scene(p); al=(p.tex[leaf].levels()[0][...,3]>.5).astype("u1").copy(); mid=np.array([c[4] for c in C],"f4").copy(); nc=len(C)
    dll=os.path.join(tempfile.mkdtemp(prefix="ct3gpu_"),"leafzone.dll" if os.name=="nt" else "leafzone.so"); subprocess.check_call(["gcc","-O3","-march=native","-ffast-math","-shared"]+([] if os.name=="nt" else ["-fPIC"])+["-o",dll,os.path.join(HERE,"leafzone.c"),"-lm"])
    P,_=eyes(road,1,60000,0); F,_=eyes(road,2,60000,1); cells={}
    for c,n in collections.Counter(sq(P,ROAD_CELL)+sq(F,ROAD_CELL)).items():
        if n>=25: cells[(0,)+c]=len(cells)
    for x in range(int(-EXT[0]//FLOOR_CELL),int(EXT[0]//FLOOR_CELL)+1):
        for z in range(int(-EXT[1]//FLOOR_CELL),int(EXT[1]//FLOOR_CELL)+1): cells[(1,x,z)]=len(cells)
    D,_=drop_eyes(road,3,200000)
    for c,n in collections.Counter(sq(D,ROAD_CELL)).items():
        if n>=200: cells[(2,)+c]=len(cells)                      # a square with fewer places has no level: everything drawn
    nz=len(cells); print("cards",nc,"cells",nz,"of them on the ground below",sum(k[0]==1 for k in cells),"beside the course",sum(k[0]==2 for k in cells))
    plan=[("road",100+i,int(1250*MORE)) for i in range(48)]+[("fall",300+i,int(1250*MORE)) for i in range(16)]+[("floor",500+i,int(1250*MORE)) for i in range(48)]+[("drop",700+i,int(1250*MORE)) for i in range(160)]
    lim=dict(road=LIM_ROAD,fall=LIM_FALL,floor=LIM_FLOOR,drop=LIM_DROP)
    with ProcessPoolExecutor(jobs) as x:
        go=lambda draw,plan:x.map(look,[(dll,tri,road,nc,al,k,s,n,cells,draw) for k,s,n in plan],chunksize=1); draw=np.zeros((nc,nz),bool); hist=collections.Counter()
        for k,z,h in go(None,plan): draw|=z>lim[k]
        print("%.0f s, drawn card-cells %d of %d"%(time.time()-t0,draw.sum(),draw.size),flush=True)
        for turn in range(2):                                    # the second time from other places beside the course: the same ones bring nothing back
            back=np.zeros((nc,nz),bool); c=draw.astype("u1").copy()
            for k,z,h in go(c,[(k,s+1000*turn*(k=="drop"),n) for k,s,n in plan]): back|=z>(HOLE*4 if k=="fall" else HOLE)
            print("%.0f s, back %d"%(time.time()-t0,(back&~draw).sum()),flush=True); draw|=back
    np.savez(dst+".npz",draw=draw); build(p,leaf,tri,road,C,mid,cells,draw,dst,table,dll,al,jobs)
def build(p,leaf,tri,road,C,mid,cells,draw,dst,table,dll=None,al=None,jobs=5):
    nz=len(cells); nc=len(C); out=[]; vis=[]; real=np.zeros((nc,nz),"u1"); nmesh=0; use=np.array([1. if k[0] else 1. for k in cells])
    for i in range(p.nc):
        M,K,V,n=p.chunk(i); nM=[]; nK=[]; nV=[]; at=0; cnt=[0,0,0]; vb=[]
        def add(m,ks,v,l,bits):
            nonlocal at; m=m.copy(); m["fv"]=at; m["fc"]=len(nK); m["nc"]=len(ks); nK.extend(ks); nV.append(v); at+=len(v); nM.append(m); cnt[l]+=1; vb.append(bits)
        def ball(v): lo,hi=v["p"].min(0).astype(int),v["p"].max(0).astype(int); o=(lo+hi)//2; return o,min(65535,int(np.ceil(np.linalg.norm(v["p"]-o,axis=1).max())+1))
        for k,m in enumerate(M):
            l=0 if k<n[0] else 1 if k<n[0]+n[1] else 2; a=int(m["fv"]); ks=[x.copy() for x in K[m["fc"]:m["fc"]+m["nc"]]]; c=sum(int(x["nv"]) for x in ks); J=[j for j,q in enumerate(C) if q[0]==i and q[1]==k]
            if l!=1 or m["tex"]!=leaf: add(m,ks,V[a:a+c],l,np.ones(nz,bool)); continue
            for L,bits in join(draw[J],mid[J]):
                L=[J[j] for j in L]; ks=[]; vs=[]; real[L]=bits
                if not bits.any(): bits=bits.copy()              # never seen: stays in the pack for places outside of all squares
                for s in range(0,len(L),8): v=np.concatenate([V[C[j][2]:C[j][3]] for j in L[s:s+8]]); x=np.zeros((),CL); x["c"],x["r"]=ball(v); x["sp"]=255; x["nv"]=len(v); ks.append(x); vs.append(v)
                v=np.concatenate(vs); m2=m.copy(); m2["c"],m2["r"]=ball(v); m2["res"]=0; m2["fl"]&=~np.uint8(64); add(m2,ks,v,1,bits); nmesh+=1
        out.append((np.array(nM,MESH),np.array(nK,CL),np.concatenate(nV),tuple(cnt))); vis.append(np.array(vb))
    w=np.array([k[0] for k in cells]); print("leaf meshes",nmesh,"| cards drawn per square, course: mean %.0f most %d; ground below: mean %.0f most %d; beside it: mean %.0f most %d; all %d"%(real[:,w==0].sum(0).mean(),real[:,w==0].sum(0).max(),real[:,w==1].sum(0).mean(),real[:,w==1].sum(0).max(),real[:,w==2].sum(0).mean(),real[:,w==2].sum(0).max(),nc))
    for k,t in enumerate(p.tex):
        if k==leaf or not t.vq and t.fmt==1 and t.w>=64: L=t.levels(); p.tex[k],back=retex(t,L,t.fmt,True)
    save(p,dst,out)
    # the table
    first=[]; bits=bytearray(); num=[]
    for v in vis:                                       # per chunk: patterns 1..255; when there are more, the two that differ least become one
        first.append(len(bits)); pat=[x for x in {bytes(np.packbits(v[:,z],bitorder="little")) for z in range(nz)} if x]; pat.sort(); U=np.array([np.unpackbits(np.frombuffer(x,"u1"),bitorder="little") for x in pat]).astype(bool); own={x:j for j,x in enumerate(pat)}; live=list(range(len(pat)))
        while len(live)>255:
            A=U[live].astype(int); D=(A@(1-A.T)); D=D+D.T+np.eye(len(live),dtype=int)*10**6; a,b=np.unravel_index(D.argmin(),D.shape); a,b=live[a],live[b]; U[a]|=U[b]; live.remove(b); own={x:(a if j==b else j) for x,j in own.items()}
        no={j:q+1 for q,j in enumerate(live)}; num.append({x:no[j] for x,j in own.items()})
        for j in live: bits+=np.packbits(U[j],bitorder="little").tobytes()
    first.append(len(bits)); lists=bytearray(); where={}
    def lst(z):
        b=bytearray(); was=0
        for i,v in enumerate(vis):
            x=bytes(np.packbits(v[:,z],bitorder="little"))
            if not any(x): continue
            if v[:,z].all(): b.append(128|(i-was))
            else: b+=bytes([i-was,num[i][x]])
            was=i
        b.append(127); b=bytes(b)
        if b not in where: where[b]=len(lists); lists.extend(b)
        return where[b]
    x0,z0=int(-EXT[0]//GRID),int(-EXT[1]//GRID); nx,nzz=int(EXT[0]//GRID)+1-x0,int(EXT[1]//GRID)+1-z0; grid=np.zeros((nzz,nx),"<u2"); lev=bytearray(); nl=0
    for z in range(nzz):
        for x in range(nx):
            c=((x+x0+.5)*GRID,(z+z0+.5)*GRID); L=[(-2100,-1000,cells[(1,int(c[0]//FLOOR_CELL),int(c[1]//FLOOR_CELL))])]; r=cells.get((0,int(c[0]//ROAD_CELL),int(c[1]//ROAD_CELL)))
            f=cells.get((2,int(c[0]//ROAD_CELL),int(c[1]//ROAD_CELL)))
            if f is not None: L.append((*DROP,f))
            if r is not None: L.append((-60,900,r))
            grid[z,x]=nl+1
            for q,(lo,hi,k) in enumerate(L): lev+=struct.pack("<2hI",lo,hi,lst(k)|(q==len(L)-1)<<31); nl+=1
    g=grid.tobytes(); g+=bytes(-len(g)%4); size=44+len(g)+len(lev)+4*len(first)+len(bits)+len(lists)
    b=struct.pack("<4s5If4i",b"CTVS",p.nc,size,nl,len(bits),len(lists),float(GRID),x0,z0,nx,nzz); b+=g+lev+struct.pack("<%dI"%len(first),*first)+bits+lists; open(table,"wb").write(b)
    with open(table+".md5","w",newline="\n") as f:              # the two belong together: tools/setup/build_disc.sh looks
        for n in (dst,table): f.write("%s  %s\n"%(hashlib.md5(open(n,"rb").read()).hexdigest(),os.path.basename(n)))
    print("table",len(b),"bytes, patterns",[len(set(n.values())) for n in num])
if __name__=="__main__": run(*sys.argv[1:4])
