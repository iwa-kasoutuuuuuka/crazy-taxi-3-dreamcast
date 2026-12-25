"""leaf_bands.py IN.pak CELLS.pak OUT.pak OUT.pvs   after leaf_cells.py: the bend of Crazy X 2-I where the car hangs over the edge and the whole picture is leaves (docs/GPU.md 13)
IN.pak = what leaf_cells.py read; CELLS.pak (CELLS.pvs and CELLS.pak.npz beside it) = what it wrote.  About 4 minutes, needs gcc.  Only the squares of BEND draw less; everywhere else at least everything is drawn that the table of leaf_cells.py draws.
1. A leaf card is a strip of three bands above each other; mostly only one of them shows.  In the squares of BEND (FINE wide) every band counts for itself: it is left out when no view shows more than BAND pixels of it (320 x 240).
2. A wall that runs around the bend, and the pattern on it, are cut into pieces of about PIECE; from these squares only those are drawn of which one pixel shows (also from the squares next to it).
3. The pieces near the bend are cut into ROWS rows: seen with a tilted camera the long triangles of the wall touch many tiles of which they fill little."""
import os,sys; HERE=os.path.dirname(os.path.abspath(__file__)); sys.path[:0]=[HERE]
import leaf_cells as LC
from leaf_cells import *
LAMBDA=.1                                                # fewer leaves drawn in vain than with the .35 of leaf_cells.py, for more meshes
BEND=(2000,2400,800,1600); FINE=100; BAND=8; PIECE=500.; WEIGHT=8; RUNS=320; ROWS=4; NEAR=lambda P: np.hypot(P[:,0].mean()-(BEND[0]+BEND[1])/2,P[:,2].mean()-(BEND[2]+BEND[3])/2)<1500
FEW=1000; FARX=0; NX=(BEND[1]-BEND[0])//FINE; NZ=(BEND[3]-BEND[2])//FINE
def eyeset(road,seed,n):
    """eyes above the squares of BEND: 5 to 350 above the course or its edge, down to -60 beside it; the camera turned and tilted any way"""
    R=np.random.default_rng(seed); m=road[:,:,[0,2]].mean(1); near=road[(abs(m[:,0]-(BEND[0]+BEND[1])/2)<1500)&(abs(m[:,1]-(BEND[2]+BEND[3])/2)<1500)]; ar=np.linalg.norm(np.cross(near[:,1]-near[:,0],near[:,2]-near[:,0]),axis=1); out=[]; t=0
    while t<n:
        k=R.choice(len(near),20000,p=ar/ar.sum()); w=R.dirichlet([1,1,1],20000); p=(near[k]*w[:,:,None]).sum(1); p[:,1]=np.maximum(-59,p[:,1]+np.where(R.uniform(size=20000)<.7,R.uniform(5,90,20000),R.uniform(-60,350,20000))); p[:,[0,2]]+=R.normal(0,60,(20000,2)); g=(p[:,0]>=BEND[0])&(p[:,0]<BEND[1])&(p[:,2]>=BEND[2])&(p[:,2]<BEND[3]); out.append(p[g]); t+=g.sum()
    p=np.concatenate(out)[:n]; return np.c_[p,R.uniform(0,2*np.pi,n),np.where(R.uniform(size=n)<.6,R.normal(-.1,.2,n),R.uniform(-1.4,.6,n))].astype("f4").copy()
def where(E): return (np.clip((E[:,0]-BEND[0])//FINE,0,NX-1)+NX*np.clip((E[:,2]-BEND[2])//FINE,0,NZ-1)).astype("i4").copy()
def job(a):
    dll,tri,road,nu,al,seed,n=a; E=eyeset(road,seed,n); L=ctypes.CDLL(dll); q=lambda x:x.ctypes.data_as(ctypes.c_void_p); zo=where(E); z=np.zeros((nu,NX*NZ),"i4"); h=np.zeros((n,3),"i4")
    L.views(q(tri),len(tri),q(al),al.shape[0],q(E),n,nu,q(zo),NX*NZ,q(z),None,q(h)); return z,np.bincount(zo,minlength=NX*NZ)
def solids(p):
    """walls -> pieces of about PIECE that face the same way.  A blended triangle that lies on a wall belongs to the piece of that wall.  -> triangles, {(chunk, mesh): [piece of every triangle, -1 = always drawn]}, number of pieces"""
    tri=[]; of={}; no={}; twin={}
    for i in range(p.nc):
        M,K,V,n=p.chunk(i); d=p.dir[i]
        for k,m in enumerate(M):
            if n[0]<=k<n[0]+n[1]: continue
            a=int(m["fv"]); v=V[a:a+int(K["nv"][m["fc"]:m["fc"]+m["nc"]].sum())]; P=v["p"]*d[3]+np.array(d[:3]); own=[]
            for s,e in strips(v["cmd"]):
                for j in range(s,e-2):
                    o=[j,j+1,j+2] if (j-s)&1==0 else [j+1,j,j+2]; t=P[o]; name=(i,tuple(sorted(map(tuple,v["p"][o].tolist()))))
                    if k<n[0]:
                        N=np.cross(t[1]-t[0],t[2]-t[0]); N/=np.linalg.norm(N)+1e-9; c=t.mean(0); side=4 if abs(N[1])>.7 else int((np.arctan2(N[0],N[2])+np.pi/4)//(np.pi/2))%4
                        x=-1 if side==4 or m["zb"] else no.setdefault((i,k,int(c[0]//PIECE),int(c[2]//PIECE),side),len(no)); tri.append((t,np.zeros((3,2)),x,0 if m["fl"]&1 else -1)); twin.setdefault(name,x)
                    else: x=twin.get(name,-1)
                    own.append(x)
            of[i,k]=own
    return np.array(tri,TRI),of,len(no)
def cut(v,own):
    """vertices of a mesh, piece of every triangle -> {piece: strips}; a run from an odd place begins with one triangle turned round (solid_faces.py)"""
    out=collections.defaultdict(list); t=0
    for s,e in strips(v["cmd"]):
        q=v[s:e]; j=0
        while j<e-s-2:
            r=j
            while r<e-s-2 and own[t+r]==own[t+j]: r+=1
            g=[q[[j+1,j,j+2]]] if j&1 else []
            if r-j>len(g): g.append(q[j+len(g):r+2])
            for z in g: z=z.copy(); z["cmd"]=0xE000; z["cmd"][-1]=0xF000; out[own[t+j]].append(z)
            j=r
        t+=e-s-2
    assert t==len(own); return out
def rows(S,H):
    """strips of a tall wall -> strips cut at the heights H: seen with a tilted camera its long triangles touch many tiles of which they fill little (as tools/gpu/split_long.py).  Both sides of an edge get the same new corner"""
    out=[]
    def corner(a,b,h):
        if bytes(a)>bytes(b): a,b=b,a
        t=(h-float(a["p"][1]))/(float(b["p"][1])-float(a["p"][1])); q=a.copy(); q["p"]=np.rint(a["p"]+(b["p"].astype(float)-a["p"])*t); q["p"][1]=h; q["uv"]=np.rint(a["uv"]+(b["uv"].astype(float)-a["uv"])*t)
        c=lambda x:np.array([x["argb"]>>k&255 for k in (24,16,8,0)],float); k=np.rint(c(a)+(c(b)-c(a))*t).astype(int); q["argb"]=k[0]<<24|k[1]<<16|k[2]<<8|k[3]; return q
    for v in S:
        for j in range(len(v)-2):
            P=[v[k] for k in ([j,j+1,j+2] if j&1==0 else [j+1,j,j+2])]; y=[int(q["p"][1]) for q in P]
            if len({bytes(q["p"]) for q in P})<3: continue
            for lo,hi in zip([-40000]+H,H+[40000]):
                if max(y)<=lo or min(y)>=hi: continue
                Q=P
                for h,sg in ((lo,1),(hi,-1)):
                    o=[]
                    for k in range(len(Q)):
                        a,b=Q[k],Q[(k+1)%len(Q)]; da,db=sg*(int(a["p"][1])-h),sg*(int(b["p"][1])-h)
                        if da>=0: o.append(a)
                        if da*db<0: o.append(corner(a,b,h))
                    Q=o
                if len(Q)<3: continue
                n=len(Q); z=[0,1]; a,b=2,n-1
                while a<=b:
                    z.append(b); b-=1
                    if a<=b: z.append(a); a+=1
                x=np.array([Q[k] for k in z],VTX); x["cmd"]=0xE000; x["cmd"][-1]=0xF000; out.append(x)
    return out
def cluster(S,two):
    """strips -> cluster with the test for its back (as tools/dc/convert_city2.py), vertices"""
    v=np.concatenate(S); x=np.zeros((),CL); lo,hi=v["p"].min(0).astype(int),v["p"].max(0).astype(int); mid=(lo+hi)//2; A=[]; N=[]
    for s,e in strips(v["cmd"]):
        for j in range(s,e-2): t=v["p"][[j,j+1,j+2] if (j-s)&1==0 else [j+1,j,j+2]].astype(float); c=np.cross(t[1]-t[0],t[2]-t[0]); l=np.linalg.norm(c); l>0 and (A.append(t[0]),N.append(c/l))
    x["c"]=mid; x["r"]=min(65535,int(np.ceil(np.linalg.norm(v["p"]-mid,axis=1).max())+1)); x["nv"]=len(v); x["sp"]=255
    if N and not two:
        A,N=np.array(A),np.array(N); w=N.mean(0); w/=max(np.linalg.norm(w),1e-3); nq=np.round(w*127); d=int(np.ceil(np.linalg.norm(N-nq/127,axis=1).max()*255+.5))
        if d<250: x["n"]=nq; x["sp"]=d; x["off"]=max(0,int(np.ceil((N*(mid-A)).sum(1).max()+.01)))
    return x,v
def squares(road):
    """the squares of leaf_cells.py in its order"""
    P,_=eyes(road,1,60000,0); F,_=eyes(road,2,60000,1); cells={}
    for c,n in collections.Counter(sq(P,ROAD_CELL)+sq(F,ROAD_CELL)).items():
        if n>=25: cells[(0,)+c]=len(cells)
    for x in range(int(-EXT[0]//FLOOR_CELL),int(EXT[0]//FLOOR_CELL)+1):
        for z in range(int(-EXT[1]//FLOOR_CELL),int(EXT[1]//FLOOR_CELL)+1): cells[(1,x,z)]=len(cells)
    D,_=drop_eyes(road,3,200000)
    for c,n in collections.Counter(sq(D,ROAD_CELL)).items():
        if n>=200: cells[(2,)+c]=len(cells)
    return cells
def join(vis,mid,w,rad=700.):
    """as in leaf_cells.py, with a weight for every square"""
    G=[[j] for j in range(len(vis))]; n=len(G); A=np.array(vis,bool); S=np.ones(n); C=mid.astype(float).copy(); live=np.ones(n,bool)
    def gain(i):
        both=(A[i]&A)@w; d=LAMBDA*both-S[i]*((A&~A[i])@w)-S*((A[i]&~A)@w); d[~live]=-1e9; d[i]=-1e9; d[np.linalg.norm(C-C[i],axis=1)>rad]=-1e9; return d
    W=np.stack([gain(i) for i in range(n)])
    while n>1:
        i,j=np.unravel_index(W.argmax(),W.shape)
        if W[i,j]<=0: break
        C[i]=(C[i]*S[i]+C[j]*S[j])/(S[i]+S[j]); G[i]+=G[j]; A[i]|=A[j]; S[i]+=S[j]; live[j]=False; W[j]=-1e9; W[:,j]=-1e9; g=gain(i); W[i]=g; W[:,i]=g
    return [(sorted(G[i],key=lambda j:mid[j][0]+mid[j][2]),A[i]) for i in range(n) if live[i]]
def shown(p,C,cells,pak,table):
    """what the finished table of leaf_cells.py really draws in every square (joined patterns draw more than its counts ask for; that must not get lost): leaf cards, and all meshes of every chunk"""
    P=Pack(pak); b=open(table,"rb").read(); m,no,size,nl,nb,ny,cell,x0,z0,nx,nz=struct.unpack_from("<4s5If4i",b); assert m==b"CTVS" and no==P.nc==p.nc and size==len(b); o=44; grid=np.frombuffer(b,"<u2",nx*nz,o).reshape(nz,nx); o+=(nx*nz*2+3)&~3; lev=[struct.unpack_from("<2hI",b,o+8*i) for i in range(nl)]; o+=8*nl
    first=struct.unpack_from("<%dI"%(no+1),b,o); o+=4*(no+1); bits=b[o:o+nb]; ls=b[o+nb:]; at={}; where_=[]
    for i in range(p.nc):
        M,K,V,n=P.chunk(i)
        for k in range(n[0],n[0]+n[1]):
            v=V[int(M[k]["fv"]):][:int(K["nv"][M[k]["fc"]:M[k]["fc"]+M[k]["nc"]].sum())]
            for s,e in strips(v["cmd"]): at.setdefault((i,v[s:e].tobytes()),[]).append(k)
    for c in C: k=at[c[0],p.chunk(c[0])[2][c[2]:c[3]].tobytes()]; where_.append((c[0],k.pop(0) if len(k)>1 else k[0],len(P.chunk(c[0])[0])))
    out=np.zeros((len(C),len(cells)),bool); mesh=[np.zeros((len(P.chunk(i)[0]),len(cells)),bool) for i in range(no)]; lohi={0:(-60,900),1:(-2100,-1000),2:DROP}
    for (l,a,c),z in cells.items():
        s=FLOOR_CELL if l==1 else ROAD_CELL; mid=lambda q,e:float(np.clip((q+.5)*s,-e,e)); x,y=int(mid(a,EXT[0])//cell)-x0,int(mid(c,EXT[1])//cell)-z0; k=int(grid[y,x])-1; found=None      # the outer squares reach over the edge of the grid
        while k>=0:
            if lev[k][:2]==lohi[l]: found=lev[k][2]&0x7fffffff; break
            if lev[k][2]>>31: break
            k+=1
        assert found is not None,(l,a,c)
        now={}; q=0; g=found
        while 1:
            q+=ls[g]&127
            if q>=no: break
            t=ls[g]; g+=1
            if t&127!=127:
                if t&128: now[q]=-1
                else: now[q]=ls[g]; g+=1
        for i,t in now.items(): n=len(mesh[i]); mesh[i][:,z]=1 if t<0 else np.unpackbits(np.frombuffer(bits,"u1",(n+7)>>3,first[i]+(t-1)*((n+7)>>3)),bitorder="little")[:n]
        for j,(i,k,n) in enumerate(where_): out[j,z]=mesh[i][k,z]
    return out,mesh,P
def run(src,done,dst,table,jobs=int(os.environ.get("JOBS",4))):
    t0=time.time(); p=Pack(src); leaf,tri,road,C=scene(p); al=(p.tex[leaf].levels()[0][...,3]>.5).astype("u1").copy(); cells=squares(road); draw=np.load(done+".npz")["draw"]; assert draw.shape==(len(C),len(cells)),(draw.shape,len(C),len(cells))
    real,mesh,P=shown(p,C,cells,done,done[:-4]+".pvs"); assert not (draw&~real).any(); print("cards drawn before without being asked for",int((real&~draw).sum())); ask=draw; draw=draw|real
    dll=os.path.join(tempfile.mkdtemp(prefix="ct3gpu_"),"leafzone.dll" if os.name=="nt" else "leafzone.so"); subprocess.check_call(["gcc","-O3","-march=native","-ffast-math","-shared"]+([] if os.name=="nt" else ["-fPIC"])+["-o",dll,os.path.join(os.path.dirname(LC.__file__),"leafzone.c"),"-lm"])
    nf=NX*NZ; at=lambda j:(BEND[0]+(j%NX+.5)*FINE,BEND[2]+(j//NX+.5)*FINE); home=[cells[(0,int(at(j)[0]//ROAD_CELL),int(at(j)[1]//ROAD_CELL))] for j in range(nf)]; old=ask[:,home]     # what is drawn from there without this step
    # bands: two triangles each; the vertices 0-3, 2-5, 4-7 of the strip
    unit=np.full(len(tri),-1); own=[]; last=-1
    for i in np.nonzero(tri["card"]>=0)[0]:
        if tri["card"][i]!=last: last=tri["card"][i]; n=0
        if n%2==0: own.append((last,n//2))
        unit[i]=len(own)-1; n+=1
    U=tri.copy(); U["card"]=unit; own=np.array(own); S,of,ns=solids(p); one=np.ones((1,1),"u1")
    with ProcessPoolExecutor(jobs) as x:
        z=np.zeros((len(own),nf),int); w=np.zeros((ns,nf),int); seen=np.zeros(nf,int)
        for a in x.map(job,[(dll,U,road,len(own),al,s,400) for s in range(RUNS)]): z=np.maximum(z,a[0]); seen+=a[1]
        for a in x.map(job,[(dll,S,road,ns,one,50000+s,800) for s in range(RUNS)]): w=np.maximum(w,a[0])
    np.savez(dst+".npz",band=z,wall=w,own=own,seen=seen); few=seen<FEW; want=old[own[:,0]]&((z>BAND)|few); see=w>0;      # a square that eyes hardly reach stays as it was
    wall=see.copy()
    for j in range(nf):
        for a in (-1,0,1):
            for b in (-1,0,1):
                if 0<=j%NX+a<NX and 0<=j//NX+b<NZ: wall[:,j]|=see[:,j+a+NX*b]
    wall[:,few]=True
    print("views in a square",seen.tolist()); print("%.0f s, squares %d of %d, bands drawn there"%(time.time()-t0,nf,FINE),want.sum(0).tolist(),"before",old[own[:,0]].sum(0).tolist(),"| wall pieces",wall.sum(0).tolist(),"of",ns,flush=True)
    build(p,leaf,C,cells,draw,own,want,of,wall,P,mesh,home,dst,table)
def build(p,leaf,C,cells,draw,own,want,of,wall,P,mesh,home,dst,table):
    nf=want.shape[1]; nz=len(cells)+nf; w=np.r_[np.ones(len(cells)),np.full(nf,WEIGHT)]; first=np.searchsorted(own[:,0],np.arange(len(C)+1)); out=[]; vis=[]; nmesh=ncut=0
    def ball(v): lo,hi=v["p"].min(0).astype(int),v["p"].max(0).astype(int); o=(lo+hi)//2; return o,min(65535,int(np.ceil(np.linalg.norm(v["p"]-o,axis=1).max())+1))
    for i in range(p.nc):
        if FARX is not None and p.dir[i][0]<FARX: out.append(P.chunk(i)); vis.append(np.c_[mesh[i],mesh[i][:,home]]); continue      # the other side of the course: stays as leaf_cells.py wrote it
        M,K,V,n=p.chunk(i); nM=[]; nK=[]; nV=[]; at=0; cnt=[0,0,0]; vb=[]
        def add(m,ks,v,l,bits):
            nonlocal at; m=m.copy(); m["fv"]=at; m["fc"]=len(nK); m["nc"]=len(ks); nK.extend(ks); nV.append(v); at+=len(v); nM.append(m); cnt[l]+=1; vb.append(bits)
        for k,m in enumerate(M):
            l=0 if k<n[0] else 1 if k<n[0]+n[1] else 2; a=int(m["fv"]); ks=[x.copy() for x in K[m["fc"]:m["fc"]+m["nc"]]]; c=sum(int(x["nv"]) for x in ks)
            if l!=1 and any(x>=0 and not wall[x].all() for x in of[i,k]):
                part=cut(V[a:a+c],of[i,k]); same=collections.defaultdict(list)          # pieces that are drawn from the same squares stay together
                if ROWS>1:
                    lo,hi=(np.array([-1538.,0.])-p.dir[i][1])/p.dir[i][3]; H=[int(round(lo+(hi-lo)*q/ROWS)) for q in range(1,ROWS)]; part={x:rows(G,H) if x>=0 and NEAR(np.concatenate(G)["p"]*p.dir[i][3]+np.array(p.dir[i][:3])) else G for x,G in part.items()}
                for x,G in sorted(part.items()): same[tuple(wall[x]) if x>=0 else (True,)*nf].extend(G)
                for key,G in same.items():
                    y=[]; o=0; a0=0
                    for j in range(len(G)):
                        o+=len(G[j])
                        if o>=48 or j==len(G)-1: y.append(cluster(G[a0:j+1],m["fl"]&1)); o=0; a0=j+1
                    v=np.concatenate([q[1] for q in y]); m2=m.copy()
                    if l==0: m2["c"],m2["r"]=ball(v)                                    # the blended layer keeps the ball of the whole mesh: the distance up to which it is drawn (cd_detail_far) hangs on it
                    add(m2,[q[0] for q in y],v,l,np.r_[np.ones(len(cells),bool),np.array(key)])
                continue
            if l!=1 or m["tex"]!=leaf: add(m,ks,V[a:a+c],l,np.ones(nz,bool)); continue
            part=[]; vv=[]; mid=[]; P=lambda q:(q["p"].min(0)+q["p"].max(0).astype(float))/2*p.dir[i][3]+np.array(p.dir[i][:3])
            for j,q in enumerate(C):
                if q[0]!=i or q[1]!=k: continue
                u=range(first[j],first[j+1]); v=V[q[2]:q[3]]
                if len({bytes(want[x]) for x in u})==1: part.append(v); vv.append(np.r_[draw[j],want[u[0]]]); mid.append(P(v)); continue      # all bands alike: it stays one strip
                assert (len(v)-1)//2==len(u); ncut+=1; left=list(u)
                while left:                                                               # neighbours that are drawn alike stay together
                    s=e=left.pop(0)
                    while left and left[0]==e+1 and (want[left[0]]==want[s]).all(): e=left.pop(0)
                    b0,b1=own[s,1],own[e,1]; y=v[2*b0:2*b1+4].copy(); y["cmd"]=0xE000; y["cmd"][-1]=0xF000; part.append(y); vv.append(np.r_[draw[j],want[s]]); mid.append(P(y))
            mid=np.array(mid)
            for L,bits in join(vv,mid,w):
                ks=[]; vs=[]
                for s in range(0,len(L),8): v=np.concatenate([part[j] for j in L[s:s+8]]); x=np.zeros((),CL); x["c"],x["r"]=ball(v); x["sp"]=255; x["nv"]=len(v); ks.append(x); vs.append(v)
                v=np.concatenate(vs); m2=m.copy(); m2["c"],m2["r"]=ball(v); m2["res"]=0; m2["fl"]&=~np.uint8(64); add(m2,ks,v,1,bits); nmesh+=1
        out.append((np.array(nM,MESH),np.array(nK,CL),np.concatenate(nV),tuple(cnt))); vis.append(np.array(vb))
    print("leaf meshes",nmesh,"cards cut",ncut,"meshes",[len(q[0]) for q in out],"vertices",sum(len(q[2]) for q in out))
    for k,t in enumerate(p.tex):
        if k==leaf or not t.vq and t.fmt==1 and t.w>=64: L=t.levels(); p.tex[k],back=retex(t,L,t.fmt,True)
    save(p,dst,out)
    first=[]; bits=bytearray(); num=[]
    for v in vis:                                       # as in leaf_cells.py; the patterns of the bend are joined last
        first.append(len(bits)); pack=lambda z:bytes(np.packbits(v[:,z],bitorder="little")); keep={pack(z) for z in range(nz-nf,nz)}; pat=sorted(x for x in {pack(z) for z in range(nz)} if any(x)); U=np.array([np.unpackbits(np.frombuffer(x,"u1"),bitorder="little") for x in pat]).astype(bool); own_={x:j for j,x in enumerate(pat)}; live=list(range(len(pat))); fix=np.array([x in keep for x in pat])
        while len(live)>255:
            A=U[live].astype(int); D=(A@(1-A.T)); D=D+D.T+np.eye(len(live),dtype=int)*10**6; f=fix[live]; D[f]+=10**4; D[:,f]+=10**4; a,b=np.unravel_index(D.argmin(),D.shape); a,b=live[a],live[b]; U[a]|=U[b]; live.remove(b); own_={x:(a if j==b else j) for x,j in own_.items()}
        no={j:q+1 for q,j in enumerate(live)}; num.append({x:no[j] for x,j in own_.items()})
        for j in live: bits+=np.packbits(U[j],bitorder="little").tobytes()
    first.append(len(bits)); lists=bytearray(); at_={}
    def lst(z):
        b=bytearray(); was=0
        for i,v in enumerate(vis):
            x=bytes(np.packbits(v[:,z],bitorder="little"))
            if not any(x): continue
            if v[:,z].all(): b.append(128|(i-was))
            else: b+=bytes([i-was,num[i][x]])
            was=i
        b.append(127); b=bytes(b)
        if b not in at_: at_[b]=len(lists); lists.extend(b)
        return at_[b]
    x0,z0=int(-EXT[0]//FINE),int(-EXT[1]//FINE); nx,nzz=int(EXT[0]//FINE)+1-x0,int(EXT[1]//FINE)+1-z0; grid=np.zeros((nzz,nx),"<u2"); lev=bytearray(); nl=0; done={}
    for z in range(nzz):
        for x in range(nx):
            c=((x+x0+.5)*FINE,(z+z0+.5)*FINE); g=lambda s:(int(c[0]//s),int(c[1]//s)); L=[(-2100,-1000,cells[(1,)+g(FLOOR_CELL)])]; r=cells.get((0,)+g(ROAD_CELL)); f=cells.get((2,)+g(ROAD_CELL))
            if BEND[0]<=c[0]<BEND[1] and BEND[2]<=c[1]<BEND[3]: r=len(cells)+int((c[0]-BEND[0])//FINE)+NX*int((c[1]-BEND[2])//FINE)
            if f is not None: L.append((*DROP,f))
            if r is not None: L.append((-60,900,r))
            key=tuple(L)
            if key not in done:                          # squares with the same levels share them
                done[key]=nl+1
                for q,(lo,hi,k) in enumerate(L): lev+=struct.pack("<2hI",lo,hi,lst(k)|(q==len(L)-1)<<31); nl+=1
            grid[z,x]=done[key]
    g=grid.tobytes(); g+=bytes(-len(g)%4); size=44+len(g)+len(lev)+4*len(first)+len(bits)+len(lists)
    b=struct.pack("<4s5If4i",b"CTVS",p.nc,size,nl,len(bits),len(lists),float(FINE),x0,z0,nx,nzz); b+=g+lev+struct.pack("<%dI"%len(first),*first)+bits+lists; open(table,"wb").write(b)
    with open(table+".md5","w",newline="\n") as f:       # the two belong together: tools/setup/build_disc.sh looks
        for n in (dst,table): f.write("%s  %s\n"%(hashlib.md5(open(n,"rb").read()).hexdigest(),os.path.basename(n)))
    print("table",len(b),"bytes, patterns",[len(set(n.values())) for n in num])
if __name__=="__main__": run(*sys.argv[1:5])
