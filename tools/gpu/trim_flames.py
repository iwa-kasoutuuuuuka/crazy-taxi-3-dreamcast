"""trim_flames.py IN.prp OUT.prp [BANDS [LEVELS]]   version 1 packs: single quads with a picture of a flame that is added to what is behind (Crazy X 1-H, the burning rings) become a strip of BANDS trapezoids around the
part of the picture that is not empty.  What is cut away adds nothing, so the picture stays; the chip has less to blend.  Looked at: the LEVELS largest mip levels (3) with the texels next to them (bilinear).
What makes a difference are flames so near that one of them fills the picture: for these the largest level is enough, in the smaller ones the cut takes at most a faint rim.  docs/GPU.md"""
import itertools, os, sys; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from ctpk import *
G=64                                                        # lines on which the corners may lie
def extents(t,levels):
    """for each of G rows the first and last+1 column that is not empty (G, 0 if there is none)"""
    m=np.zeros((G,G),bool)
    for l,a in enumerate(t.levels()[:levels]):
        s=G/a.shape[0]
        for y,x in zip(*np.nonzero(a[...,3]>0)): m[max(0,int(np.floor((y-.5)*s))):int(np.ceil((y+1.5)*s)),max(0,int(np.floor((x-.5)*s))):int(np.ceil((x+1.5)*s))]=True
    r=[np.nonzero(q)[0] for q in m]; return np.array([(q[0],q[-1]+1) if len(q) else (G,0) for q in r])
def side(lim,ys):
    """lim: for each row the largest x allowed; -> x at every y of ys, as far to the right as possible, by trying all"""
    X=np.arange(G+1.); best=np.zeros(G+1); back=[]
    for y0,y1 in zip(ys,ys[1:]):
        ok=np.ones((G+1,G+1),bool)
        for r in range(y0,y1):
            for y in (r,r+1): f=(y-y0)/(y1-y0); ok&=X[:,None]*(1-f)+X[None]*f<=lim[r]+1e-9
        s=np.where(ok,best[:,None]+(X[:,None]+X[None])/2*(y1-y0),-1e9); back.append(s.argmax(0)); best=s.max(0)
    k=int(best.argmax()); a=best[k]; x=[k]
    for b in back[::-1]: x.append(int(b[x[-1]]))
    return a,x[::-1]
def outline(t,bands,levels=3):
    e=extents(t,levels); f=np.nonzero(e[:,1])[0]; lo,hi=int(f[0]),int(f[-1])+1; best=None
    even=[tuple(lo+(hi-lo)*k//bands for k in range(1,bands))]        # more than 4 bands: evenly, trying all would take hours
    for c in even if bands>4 else itertools.combinations(range(lo+4,hi-3,4),bands-1):
        ys=[lo,*c,hi]; a,l=side(e[:,0],ys); b,r=side(G-e[:,1],ys)
        if best is None or a+b>best[0]: best=(a+b,ys,l,[G-x for x in r])
    return [q for q in best[1:]],((hi-lo)*G-best[0])/G/G
def run(src,dst,bands=3,levels=3):
    p=Pack(src); assert p.ver==1; out=bytearray(p.b[:p.ck]); left=[]; r0,=struct.unpack_from("<I",out,116); tail=p.b[r0:] if r0>=p.ck else b""; end=max(d[8]+d[9] for d in p.dir); gap=p.b[end:r0] if r0>=p.ck else p.b[end:]; assert not any(gap)
    dirs=[list(d) for d in p.dir]; big=0
    for i in sorted(range(p.nc),key=lambda i:p.dir[i][8]):
        d=dirs[i]; raw=bytes(p.b[d[8]:d[8]+d[9]]); M,I,V,n=p.chunk(i); m=M[0]
        if len(M)==1 and len(V)==4 and I.tolist()==[0,1,2,0x8003] and (int(m["src"]),int(m["dst"]))==(4,1):
            P=V[:,:6].copy().view("<i2").astype(float); uv=V[:,8:12].copy().view("<i2").astype(float); W=V.astype(float); S=uv*[float(m["us"]),float(m["vs"])]; S=S-np.floor(S.min(0)+1e-6); (ys,l,r),a=outline(p.tex[int(m["tex"])],bands,levels); left.append(a)
            A=np.linalg.lstsq(np.c_[S,np.ones(4)],np.c_[P,uv],rcond=None)[0]; assert np.abs(np.c_[S,np.ones(4)]@A-np.c_[P,uv]).max()<2,"not a flat rectangle"
            assert (V[:,12:]==V[0,12:]).all() and (V[:,6:8]==V[0,6:8]).all(); lo,hi=S.min(0),S.max(0); q=[]
            for y,x0,x1 in zip(ys,l,r): q+=[(x0/G,y/G),(x1/G,y/G)]
            q=np.clip(np.array(q),lo,hi); N=np.rint(np.c_[q,np.ones(len(q))]@A).astype("<i2"); v=np.repeat(V[:1],len(q),0).copy(); v[:,:6]=N[:,:3].copy().view(np.uint8).reshape(-1,6); v[:,8:12]=N[:,3:].copy().view(np.uint8).reshape(-1,4)
            t0=np.cross(P[1]-P[0],P[2]-P[0]); t1=np.cross(N[1,:3].astype(float)-N[0,:3],N[2,:3].astype(float)-N[0,:3])
            if t0@t1<0: v=v.reshape(-1,2,16)[:,::-1].reshape(-1,16)
            m=M.copy(); m["nv"]=m["ni"]=len(v); 
            for f in ("ns","nt"): m[f]=1 if f=="ns" else len(v)-2
            ix=np.arange(len(v),dtype="<u2"); ix[-1]|=0x8000; vo=32+m.nbytes+31&~31; io=vo+16*len(v); sz=io+ix.nbytes+31&~31; c=bytearray(sz); struct.pack_into("<4s4H5I",c,0,raw[:4],1,*n,vo,io,len(v),len(ix),sz); c[32:32+m.nbytes]=m.tobytes(); c[vo:io]=v.tobytes(); c[io:io+ix.nbytes]=ix.tobytes(); raw=bytes(c); d[13]=len(v); d[14]=len(ix); d[15]=len(v)-2; d[9]=sz
        big=max(big,len(raw)); d[8]=len(out); out+=raw; out+=bytes(-len(out)%32)
    if r0>=p.ck: struct.pack_into("<I",out,116,len(out)); out+=tail
    h=list(p.h); h[4]=len(out); h[12]=max(big,h[12]); HEAD.pack_into(out,0,*h)
    for i,d in enumerate(dirs): DIR.pack_into(out,p.cd+64*i,*d)
    open(dst,"wb").write(out); print(os.path.basename(src),"flames cut:",len(left),"part of the quad left: %.2f"%np.mean(left),"bytes",len(p.b),"->",len(out))
if __name__=="__main__": run(*sys.argv[1:3],*map(int,sys.argv[3:]))
