"""leaf_cores.py IN.pak IN.pvs OUT.pak OUT.pvs   Crazy X 2-I, after leaf_bands.py: every leaf card also as its solid middle (opaque) and the ring round it (cut-out).  About 5 seconds.
Which of them are drawn is decided picture by picture in src/dc/viewer/cores.c: near by middle + ring, else the whole card as before; what lies behind a middle is left out.  docs/GPU.md
The middle has the same texture at the same place.  Its few clear texels (4 in 100, single ones) show the dark green of the texture in place of the leaf behind.
IN.pvs keeps its lists; the new meshes are hidden in all of them until cores.c turns them on.  Files next to each other: OUT.pvs.md5"""
import os,sys,struct,hashlib; HERE=os.path.dirname(os.path.abspath(__file__)); sys.path[:0]=[HERE]
from leaf_zones import scene
from ctpk import *
VS=(.32,.64,.97); LAP=.02; CORE=8; HIDDEN=64            # rows of the middle; the ring reaches so far under it; CTPK2_CORE, CTPK2_ZONES
EDGE=((0,1),(.02,.965),(.25,.765))                      # the leaf reaches so far to the left and right at .32, .64 and 1: closer to it than the card, whose clear border is a layer like any other
TRUNK=((.475,0),(.54,0),(.475,.23),(.54,.23)); CAP=((.22,.205),(.82,.205),(0,VS[0]+LAP),(1,VS[0]+LAP))
def groups(b):
    """size of the group of set texels that every set texel belongs to"""
    n=len(b); lab=np.zeros(b.shape,int); size=[0]
    for y,x in np.argwhere(b):
        if lab[y,x]: continue
        k=len(size); size.append(0); lab[y,x]=k; todo=[(y,x)]
        while todo:
            a,d=todo.pop(); size[k]+=1
            for q in range(max(0,a-1),min(n,a+2)):
                for r in range(max(0,d-1),min(n,d+2)):
                    if b[q,r] and not lab[q,r]: lab[q,r]=k; todo.append((q,r))
    return np.array(size)[lab]
def core(al):
    """alpha of the leaf texture -> left and right edge of the solid middle at the heights VS: as wide as it gets; a clear texel in it costs 3 solid ones, one that belongs to a hole of more than two 20"""
    n=len(al); C=np.cumsum(np.c_[np.zeros(n),np.where(al,0.,np.where(groups(~al)<=2,3.,20.))],1); best=np.array([[.3,.7],[.3,.7],[.45,.55]])
    def worth(E):
        s=0
        for a,b in ((0,1),(1,2)):
            y=np.arange(int(np.ceil(VS[a]*n-.5)),int(np.floor(VS[b]*n-.5))+1); t=((y+.5)/n-VS[a])/(VS[b]-VS[a]); l=np.rint((E[a,0]+(E[b,0]-E[a,0])*t)*n).astype(int); r=np.rint((E[a,1]+(E[b,1]-E[a,1])*t)*n).astype(int)
            if (r<=l).any(): return -1e9
            s+=(r-l).sum()-(C[y,r]-C[y,l]).sum()
        return s
    w=worth(best)
    for step in (.08,.04,.02,.01,.005)*3:
        go=True
        while go:
            go=False
            for i in range(3):
                for j in range(2):
                    for d in (-step,step):
                        E=best.copy(); E[i,j]+=d
                        if not 0<=E[i,j]<=1: continue
                        q=worth(E)
                        if q>w: w,best,go=q,E,True
    return best
def shapes(E,bands):
    """strips (u, v) of the middle and of the ring for a card that has these bands (0 top, 1, 2)"""
    (l0,r0),(l1,r1),(l2,r2)=E; I=LAP; b=VS[2]-LAP; low=bool(2 in bands); mid=bool(1 in bands)
    C=([(l0,VS[0]),(r0,VS[0])] if mid else [])+[(l1,VS[1]),(r1,VS[1])]+([(l2,VS[2]),(r2,VS[2])] if low else [])
    (a0,z0),(a1,z1),(a2,z2)=EDGE; L=([(a0,VS[0]),(l0+I,VS[0])] if mid else [])+[(a1,VS[1]),(l1+I,VS[1])]; R=[(z1,VS[1]),(r1-I,VS[1])]+([(z0,VS[0]),(r0-I,VS[0])] if mid else [])
    S=[L+[(a2,1),(l2+I,b),(z2,1),(r2-I,b)]+R] if low else [L,R]
    if 0 in bands: S+=[list(TRUNK),list(CAP)]
    return C,S
ROW=((0.,(.44,.56)),(.325,(0,1)),(.64,(0,1)),(1.,(.25,.75)))
def split(v,ue,ve,E,scale):
    """strip of a card -> strip of the middle, strips of the ring; or None: only drawn whole"""
    uv=v["uv"]*2.0**np.array([ue,ve],float); has=[any((abs(uv-(u,r))<.02).all(1).any() for u in x[:1]) and any((abs(uv-(u,r))<.02).all(1).any() for u in x[1:]) for r,x in ROW]
    if len(v) not in (4,6,8) or 2*sum(has)!=len(v): return None
    q=[i for i in range(4) if has[i]]; bands=[i for i in range(3) if has[i] and has[i+1]]
    if q!=list(range(q[0],q[-1]+1)) or not {1,2}&set(bands): return None
    A=np.c_[uv,np.ones(len(v))]; p=v["p"].astype(float); F=np.linalg.lstsq(A,p,rcond=None)[0]; col=np.stack([v["argb"]>>k&255 for k in (24,16,8,0)],1).astype(float); G=np.linalg.lstsq(A,col,rcond=None)[0]
    if abs(A@F-p).max()*scale>3 or abs(A@G-col).max()>4: return None             # not flat
    def strip(S,solid):
        q=np.c_[np.array(S,float),np.ones(len(S))]; x=np.zeros(len(q),VTX); x["p"]=np.rint(q@F); x["uv"]=np.rint(q[:,:2]/2.0**np.array([ue,ve],float)); c=np.rint(np.clip(q@G,0,255)).astype(np.uint32)
        if solid: c[:,0]=255
        x["argb"]=c[:,0]<<24|c[:,1]<<16|c[:,2]<<8|c[:,3]; x["cmd"]=0xE000; x["cmd"][-1]=0xF000; return x
    C,S=shapes(E,bands); return strip(C,1),[strip(s,0) for s in S]
def cover(S,n):
    """texels of an n x n picture whose middle lies in one of the strips"""
    y,x=np.mgrid[:n,:n]; x=(x+.5)/n; y=(y+.5)/n; o=np.zeros((n,n),bool)
    for s in S:
        for j in range(len(s)-2):
            a,b,c=s[j:j+3]; f=lambda p,q:(q[0]-p[0])*(y-p[1])-(q[1]-p[1])*(x-p[0]); w=(f(a,b),f(b,c),f(c,a)); o|=(w[0]>=0)&(w[1]>=0)&(w[2]>=0)|(w[0]<=0)&(w[1]<=0)&(w[2]<=0)
    return o
def ball(v): lo,hi=v["p"].min(0).astype(int),v["p"].max(0).astype(int); o=(lo+hi)//2; return o,min(65535,int(np.ceil(np.linalg.norm(v["p"]-o,axis=1).max())+1))
def run(src,srct,dst,table):
    p=Pack(src); leaf,_,_,cards=scene(p); al=p.tex[leaf].levels()[0][...,3]>.5; E=core(al); C,S=shapes(E,(0,1,2)); a=cover([C],len(al)); b=cover(S,len(al)); q=np.pad(al,1); near=sum(np.roll(np.roll(q,y,0),x,1) for y in (-1,0,1) for x in (-1,0,1))[1:-1,1:-1]>0; whole=cover([[(.44,0),(.56,0),(0,.33),(1,.32),(0,.64),(1,.64),(.25,1),(.75,1)]],len(al))
    print("middle of the leaf: left and right edge at",VS,E.round(3).tolist(),"clear texels in it %d of %d, leaf outside of it %d of %d, leaf of the whole card that middle and ring do not cover %d, of the texels beside a leaf %d"%((a&~al).sum(),a.sum(),(al&~a).sum(),al.sum(),(whole&al&~a&~b).sum(),(whole&near&~a&~b).sum())); assert not (whole&al&~a&~b).any()
    out=[]; put=[]; ncard=0; nv=[0,0]
    for i in range(p.nc):
        M,K,V,n=p.chunk(i); d=p.dir[i]; new=[]
        for k in range(n[0],n[0]+n[1]):
            m=M[k]
            if m["tex"]!=leaf: continue
            a=int(m["fv"]); v=V[a:a+int(K["nv"][m["fc"]:m["fc"]+m["nc"]].sum())]; cs=[]; rs=[]
            for s,e in strips(v["cmd"]):
                x=split(v[s:e],int(m["ue"]),int(m["ve"]),E,d[3])
                if x is None: rs.append(v[s:e].copy()); rs[-1]["cmd"]=0xE000; rs[-1]["cmd"][-1]=0xF000
                else: cs.append(x[0]); rs+=x[1]; ncard+=1
            if cs: new.append((k,cs,rs))
        nM=[]; nK=[]; nV=[]; at=0; old=[]
        def add(m,ks,v,w): nonlocal at; m=m.copy(); m["fv"]=at; m["fc"]=len(nK); m["nc"]=len(ks); nK.extend(ks); nV.append(v); at+=len(v); nM.append(m); old.append(w)
        def same(k): m=M[k]; a=int(m["fv"]); ks=[x.copy() for x in K[m["fc"]:m["fc"]+m["nc"]]]; add(m,ks,V[a:a+sum(int(x["nv"]) for x in ks)],k)
        def fresh(k,S,solid):
            m=M[k].copy(); ks=[]; vs=[]
            for s in range(0,len(S),8): y=np.concatenate(S[s:s+8]); x=np.zeros((),CL); x["c"],x["r"]=ball(y); x["sp"]=255; x["nv"]=len(y); ks.append(x); vs.append(y)
            y=np.concatenate(vs); m["c"],m["r"]=ball(y); m["fl"]|=CORE|HIDDEN; m["tr"]=0; m["res"]=0
            if solid: m["tsp"]=int(m["tsp"])&~(1<<20); m["res"]=k+len(new)              # the number of the whole card in the new chunk
            add(m,ks,y,-1)
        for k in range(n[0]): same(k)
        for k,cs,rs in new: fresh(k,cs,1)
        for k in range(n[0],n[0]+n[1]): same(k)
        for k,cs,rs in new: fresh(k,rs,0)
        for k in range(n[0]+n[1],len(M)): same(k)
        out.append((np.array(nM,MESH),np.array(nK,CL),np.concatenate(nV),(n[0]+len(new),n[1]+len(new),n[2]))); put.append(np.array(old)); nv[0]+=len(V); nv[1]+=at
    save(p,dst,out)
    b=open(srct,"rb").read(); h=list(struct.unpack_from("<4s5If4i",b)); no,nl,nb,ny=h[1],h[3],h[4],h[5]; o=44+(h[9]*h[10]*2+3&~3)+8*nl; first=struct.unpack_from("<%dI"%(no+1),b,o); o+=4*(no+1); bits=b[o:o+nb]; nf=[]; q=bytearray()
    for i in range(no):                                 # the patterns with the new numbers of the meshes
        w=len(p.chunk(i)[0])+7>>3; nf.append(len(q)); x=np.unpackbits(np.frombuffer(bits,"u1",first[i+1]-first[i],first[i]).reshape(-1,w),axis=1,bitorder="little"); q+=np.packbits(np.where(put[i]<0,0,x[:,np.maximum(put[i],0)]),axis=1,bitorder="little").tobytes()
    nf.append(len(q)); q=struct.pack("<%dI"%(no+1),*nf)+bytes(q)+b[o+nb:]; h[4]=nf[-1]; h[2]=len(b)-4*(no+1)-nb-ny+len(q); t=struct.pack("<4s5If4i",*h)+b[44:o-4*(no+1)]+q; assert len(t)==h[2]; open(table,"wb").write(t)
    with open(table+".md5","w",newline="\n") as f:
        for x in (dst,table): f.write("%s  %s\n"%(hashlib.md5(open(x,"rb").read()).hexdigest(),os.path.basename(x)))
    print("cards with a middle",ncard,"of",len(cards),"vertices",nv[0],"->",nv[1],"pack",os.path.getsize(src),"->",os.path.getsize(dst),"table",len(b),"->",len(t))
if __name__=="__main__": run(*sys.argv[1:5])
