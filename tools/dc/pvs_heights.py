"""pvs_heights.py CITY IN.pvs OUT.pvs [PLACES SEED [edge]]   adds to the lists of hidden meshes what convert_pvs.py did not look for  (docs/SPEED.md, last chapter)
A list holds up to 80 above the highest ground of its square, but the places it was made from are only up to 80 above the ground below them.  Over a slope, or beside a bridge, a car that flies and its camera are higher.
This looks from there too (every zone with the chunks that the game draws in it, heights included) and adds the meshes that turn up.  Nothing is ever taken out of a list.
With a SEED: other places, in the flat squares too, for what the first look missed.  The tables were made with both, one after the other: 400, then 600 12, then 1200 13 edge.
edge: only places outside every zone, with each zone up to 600 around as the one that the car came from: between the zones the last one stays."""
import struct,sys,time,collections
import numpy as np
import convert_pvs as cp
class Pvs(cp.PVS):
    def levels(s,x,z):
        k=int(s.g[z,x])-1
        while k>=0:
            yield k
            if s.lev[k][2]>>31: break
            k+=1
def write(old,M,pk,dst,exact=False):
    """the same squares and levels, other meshes.  At most 254 patterns per chunk, so some lists show more than asked; exact = exactly these: a chunk may have more than 254 patterns, then the file is a CTV2 and 255 stands before a number of two bytes (pvs.c)"""
    P=[]; bits=bytearray(); first=[]; wide=0
    for c in range(pk.n):
        a,b=pk.mfirst[c],pk.mfirst[c+1]; first.append(len(bits)); w,inv,n=np.unique(M[:,a:b],axis=0,return_inverse=True,return_counts=True); inv=inv.ravel(); part=np.nonzero(w.any(1)&~w.all(1))[0]; f=w[part]; to=np.arange(len(part))
        if not exact and len(part)>254: to,f=cp.fewer(w[part],n[part],pk.mv[a:b])
        if exact: wide|=len(part)>254; o=np.argsort(-n[part],kind="stable"); f=f[o]; to[o]=np.arange(len(part)); assert len(part)<65535          # the ones used most get the short numbers
        no=np.full(len(w),-1); no[w.all(1)]=0; no[part]=to+1; P.append(no[inv])                  # -1 nothing, 0 everything, else pattern
        for x in f: bits+=np.packbits(x,bitorder="little").tobytes()
    first.append(len(bits)); P=np.array(P); lists=bytearray(); at={}; lev=bytearray()
    for k,(lo,hi,l) in enumerate(old.lev):
        b=bytearray(); was=0
        for c in np.nonzero(P[:,k]>=0)[0]:
            c=int(c); d=c-was; b+=bytes([127])*(d//127); d%=127; p=int(P[c,k]); b+=bytes([d|128]) if not p else bytes([d,p]) if p<255 else bytes([d,255,p&255,p>>8]); was=c
        d=pk.n-was; b+=bytes([127])*(d//127)+bytes([d%127]); b=bytes(b)
        if b not in at: at[b]=len(lists); lists+=b
        lev+=struct.pack("<2hI",lo,hi,at[b]|l&0x80000000)
    g=old.g.astype("<u2").tobytes(); g+=bytes(-len(g)%4); size=44+len(g)+len(lev)+4*len(first)+len(bits)+len(lists)
    open(dst,"wb").write(struct.pack("<4s5If4i",b"CTV2" if wide else b"CTVS",pk.n,size,len(old.lev),len(bits),len(lists),old.S,old.x0,old.z0,old.nx,old.nz)+g+lev+struct.pack("<%dI"%len(first),*first)+bits+lists); print("table",size,"bytes")
    new=Pvs(dst,pk)
    for k in range(len(M)): assert not (M[k]&~new.meshes(new.lev[k][2]&0x7fffffff)).any()
def run(city,src,dst,places=400,seed=0,edge=0,batch=100):
    t0=time.time(); pk=cp.Pack(cp.PAK(city)); zo=cp.Zones(f"{cp.ROOT}/build/data/{city}.zon"); old=Pvs(src,pk); S=old.S; assert old.n==pk.n; rng=np.random.default_rng(seed or 11); gl=cp.GL(pk); M=np.array([old.meshes(l[2]&0x7fffffff) for l in old.lev]); was=M.copy()
    J=cp.points(cp.ground(city),20.); J=np.concatenate([J]+[J+rng.uniform(-60,60,J.shape)*[1,0,1] for _ in range(2)]); K=np.floor(J[:,[0,2]]/S).astype(int)-[old.x0,old.z0]; key=K[:,0]*100000+K[:,1]; o=np.argsort(key,kind="stable"); J=J[o]; key=key[o]
    first=np.r_[0,np.nonzero(np.diff(pk.cm))[0]+1]; o6=[(a,b) for a in range(-600,601,50) for b in range(-600,601,50) if a*a+b*b<=640000]; n=tall=0; W=14.; cells=[(x,z,k) for z,x in np.argwhere(old.g>0) for k in old.levels(x,z)]
    for q,(x,z,k) in enumerate(cells):
        lo,hi,_=old.lev[k]; a,b=np.searchsorted(key,[x*100000+z,x*100000+z+1]); G=J[a:b]; G=G[(G[:,1]>=lo-1)&(G[:,1]<=hi)]; c=np.array([x+old.x0,z+old.z0])*S
        if q%1000==0: print(q,"of",len(cells),"squares and levels, steep",tall,"places",n,"meshes added",int((M&~was).sum()),"%.0f s"%(time.time()-t0),flush=True)
        if not len(G) or (not seed and hi-G[:,1].min()<=88): continue                              # flat: everything the list holds for was looked at
        tall+=1; gl.clear(); zs={zo.at(c[0]+S/2+i,c[1]+S/2+j) for i,j in o6}-{-1}; al=np.logical_or.reduce(zo.bits[sorted(zs)]) if zs else np.ones(pk.n,bool)
        had=-1; r=None; own=set(); zs=sorted(zs)
        if edge:
            U=lambda n: (lambda T: T[[zo.at(*t)<0 for t in T]])(c-W+(S+2*W)*rng.random((n,2)))
            if not zs or not len(U(150)): continue
            T=U(1500)
            if not len(T): continue
        for i in range(int(places)//batch):
            p=np.zeros((batch,3)); p[:,[0,2]]=c-W+(S+2*W)*rng.random((batch,2)) if not edge else T[rng.integers(len(T),size=batch)]; H=G[rng.integers(len(G),size=min(len(G),500))]; y=H[((H[None,:,0]-p[:,None,0])**2+(H[None,:,2]-p[:,None,2])**2).argmin(1),1]; p[:,1]=y+4+rng.random(batch)*np.maximum(hi-y-4,1)
            v=[zo.at(e[0],e[2]) for e in p] if not edge else list(rng.choice(zs,batch)); w=sorted(set(v)-{-1})
            if not w: continue
            own|=set(w); w=sorted(own); v=[i if i>=0 and (not seed or edge or rng.random()>.35) else w[rng.integers(len(w))] for i in v]      # also with the zones next door: between zones the last one stays, and a narrow one is seldom hit
            for j in sorted(range(batch),key=lambda j:v[j]): d=zo.drawn(v[j],p[j,1],pk); gl.sample(p[j],(v[j],d.tobytes()),d)
            n+=batch; r=np.logical_or.reduceat(gl.read(),first)&al[pk.mc]|M[k]
            if seed and i>=(5 if edge else 1) and r.sum()==had: break                                      # a hundred places in a row found nothing new
            had=r.sum()
        if r is not None: M[k]=r
    print("steep",tall,"of",len(cells),"places",n,"lists that got more",int((M&~was).any(1).sum()),"of",len(M),"vertices per list %.0f -> %.0f"%((was@pk.mv).mean(),(M@pk.mv).mean())); write(old,M,pk,dst)
if __name__=="__main__": run(*sys.argv[1:4],*map(int,sys.argv[4:6]),*(x=="edge" for x in sys.argv[6:7]))
