"""thin_leaves.py IN.pak OUT.pak   last step for the version 2 pack of Crazy X 2-I (hundreds of leaf cards behind each other: up to 20 ms for the GPU).
Renders the stage from many places above the road and beside it, with the real cut-outs, and leaves out the leaf cards of which no picture shows more than ROAD
(from the road) or FALL (beside and below it, where the car is only while falling) of 76800 pixels.  Everything else in the pack stays bit for bit the same.
Needs gcc for leafvis.c (tools/dc/leafvis.c, compiled into the temporary folder)."""
import os,subprocess,tempfile,ctypes
import sys,struct
import numpy as np
MESH=np.dtype([("c","<i2",3),("r","<u2"),("tsp","<u4"),("tex","<u4"),("fv","<u4"),("ue","i1"),("ve","i1"),("fl","u1"),("zb","u1"),("fc","<u2"),("nc","<u2"),("tr","<u2"),("res","<u2")])
CL=np.dtype([("c","<i2",3),("r","<u2"),("n","i1",3),("sp","u1"),("off","<u2"),("nv","<u2")])
VTX=np.dtype([("p","<i2",3),("cmd","<u2"),("uv","<i2",2),("argb","<u4")]); DIR=struct.Struct("<8f3I2H4I"); TEX=struct.Struct("<4I4H2BHI")
ROAD=200; FALL=2500; HERE=os.path.dirname(os.path.abspath(__file__))
TRI=np.dtype([('p','f4',(3,3)),('uv','f4',(3,2)),('card','i4'),('tex','i4')])
def alpha0(raw,t):
    """alpha of the largest level, True = visible; None = this kind is not handled"""
    w,h,fmt,vq,mip=t[4],t[5],t[7],t[8],t[9]
    if w!=h or fmt==1: return None
    y,x=np.mgrid[0:w,0:w]; z=lambda y,x:sum((y>>i&1)<<2*i|(x>>i&1)<<2*i+1 for i in range(10))
    if vq:
        cb=np.frombuffer(raw,'<u2',1024).reshape(256,4); m=w//2; o=(m*m-1)//3+1 if mip else 0
        a=cb[np.frombuffer(raw,'u1',m*m,2048+o)[z(y>>1,x>>1)],(x&1)*2+(y&1)]
    else: a=np.frombuffer(raw,'<u2',w*w,(w*w-1)//3*2+6 if mip else 0)[z(y,x)]
    return a>=0x8000 if fmt==0 else a>>12>=8
def cards(X,T3):
    """groups of triangles that hang together by common edges"""
    key=[tuple(x[:5]) for x in X]; up=list(range(len(T3))); edge={}
    def top(i):
        while up[i]!=i: i=up[i]
        return i
    for i,t in enumerate(T3):
        for a,b in ((0,1),(1,2),(2,0)):
            e=frozenset((key[t[a]],key[t[b]]))
            if e in edge: up[top(i)]=top(edge[e])
            else: edge[e]=i
    G={}
    for i,t in enumerate(T3): G.setdefault(top(i),[]).append(t)
    return G.values()
def strips(cmd):
    s=0
    for e in np.nonzero(cmd==0xF000)[0]: yield s,int(e)+1; s=int(e)+1
def run(src,dst):
    b=bytearray(open(src,'rb').read()); h=list(struct.unpack_from("<4s2H4s13I",b)); assert h[1]==2,'version 2 packs only'
    D=[list(DIR.unpack_from(b,h[6]+64*i)) for i in range(h[5])]; T=[TEX.unpack_from(b,h[8]+32*i) for i in range(h[7])]; C=[]; use={}
    for d in D:
        o=d[8]; nm,op,pt,tr,co,vo,nc,nv,sz=struct.unpack_from("<4H5I",b,o+4); M=np.frombuffer(b,MESH,nm,o+32); K=np.frombuffer(b,CL,nc,o+co); V=np.frombuffer(b,VTX,nv,o+vo); C.append((M,K,V,op,pt,tr))
        for m in M[op:op+pt]: use[int(m['tex'])]=use.get(int(m['tex']),0)+int(K['nv'][m['fc']:m['fc']+m['nc']].sum())
    leaf=max(use,key=use.get); A=alpha0(b[h[9]+T[leaf][0]:h[9]+T[leaf][0]+T[leaf][1]],T[leaf]).astype('u1').copy(); tri=[]; road=[]; owner={}; nc=0
    for ci,(M,K,V,op,pt,tr) in enumerate(C):
        d=D[ci]
        for i,m in enumerate(M[:op+pt]):
            at=int(m['fv']); n=int(K['nv'][m['fc']:m['fc']+m['nc']].sum()); v=V[at:at+n]; P=v['p']*d[3]+np.array(d[:3]); uv=v['uv']*2.0**np.array([m['ue'],m['ve']],float); T3=[(j,j+1,j+2) for s,e in strips(v['cmd']) for j in range(s,e-2)]
            if i<op:
                for t in T3:
                    a=P[list(t)]; n_=np.cross(a[1]-a[0],a[2]-a[0]); tri.append((a,uv[list(t)],-1,0))
                    if abs(n_[1])>.7*np.linalg.norm(n_)>1: road.append(a)
            elif m['tex']==leaf:
                X=np.c_[P,uv]
                for c in cards(X,[t for t in T3 if len({tuple(X[a]) for a in t})==3]):
                    for t in c:
                        tri.append((P[list(t)],uv[list(t)],nc,leaf))
                        for a in t: owner[ci,at+a]=nc
                    nc+=1
    tri=np.array(tri,TRI); road=np.array(road); ar=np.linalg.norm(np.cross(road[:,1]-road[:,0],road[:,2]-road[:,0]),axis=1)
    dll=os.path.join(tempfile.mkdtemp(),'leafvis.dll' if os.name=='nt' else 'leafvis.so'); subprocess.check_call(['gcc','-O3','-ffast-math','-shared']+([] if os.name=='nt' else ['-fPIC'])+['-o',dll,os.path.join(HERE,'leafvis.c'),'-lm']); L=ctypes.CDLL(dll); q=lambda a:a.ctypes.data_as(ctypes.c_void_p)
    def most(n,seed,fall):
        R=np.random.default_rng(seed); k=R.choice(len(road),n,p=ar/ar.sum()); w=R.dirichlet([1,1,1],n); p=(road[k]*w[:,:,None]).sum(1); p[:,1]+=R.choice([40,60,90,150,300],n)
        if fall: p+=np.c_[R.normal(0,350,n),-R.uniform(0,350,n),R.normal(0,350,n)]
        E=np.c_[p,R.uniform(0,2*np.pi,n),R.normal(-.1,.1,n)].astype('f4').copy(); z=np.zeros(nc,'i4'); L.views(q(tri),len(tri),q(A),A.shape[0],q(E),n,nc,q(np.zeros(nc,'u1')),q(z),None); return z
    gone=(most(8000,1,0)<ROAD)&(most(2000,2,1)<FALL); out=bytearray(b[:h[11]]); big=0; n0=n1=0
    for ci,(M,K,V,op,pt,tr) in enumerate(C):
        d=D[ci]; M=M.copy(); K=K.copy(); keep=np.ones(len(V),bool); n0+=len(V)
        for m in M[op:op+pt]:
            if m['tex']!=leaf: continue
            at=int(m['fv']); n=int(K['nv'][m['fc']:m['fc']+m['nc']].sum())
            for s,e in strips(V['cmd'][at:at+n]):
                c=owner.get((ci,at+s),owner.get((ci,at+s+1)))
                if c is not None and gone[c]: keep[at+s:at+e]=False
        before=np.r_[0,np.cumsum(keep)]; nK=[]; nM=[]; cnt=[0,0,0]
        for i,m in enumerate(M):
            fc=len(nK); at=int(m['fv']); m['fv']=before[at]
            for k in K[m['fc']:m['fc']+m['nc']]:
                e=at+int(k['nv']); k=k.copy(); k['nv']=before[e]-before[at]; at=e
                if k['nv']: nK.append(k)
            m['fc']=fc; m['nc']=len(nK)-fc
            if m['nc']: nM.append(m); cnt[0 if i<op else 1 if i<op+pt else 2]+=1
        MM=np.array(nM,MESH); KK=np.array(nK,CL); VV=V[keep]; co=32+32*len(MM); vo=co+16*len(KK)+31&~31; sz=vo+16*len(VV)+31&~31; ck=bytearray(sz); n1+=len(VV)
        struct.pack_into("<4s4H5I",ck,0,b"CHN2",len(MM),*cnt,co,vo,len(KK),len(VV),sz); ck[32:co]=MM.tobytes(); ck[co:co+16*len(KK)]=KK.tobytes(); ck[vo:vo+16*len(VV)]=VV.tobytes()
        d[13]=len(VV); d[14]=len(KK)
        if d[11]==len(M): d[11]=len(MM)
        out+=bytes(-len(out)%2048); d[8]=len(out); d[9]=sz; big=max(big,sz); out+=ck
    out+=bytes(-len(out)%2048); h[4]=len(out); h[12]=big; struct.pack_into("<4s2H4s13I",out,0,*h)
    for i,d in enumerate(D): DIR.pack_into(out,h[6]+64*i,*d)
    open(dst,'wb').write(out); print(src,'leaf cards',nc,'left out',int(gone.sum()),'vertices',n0,'->',n1)
if __name__=='__main__': run(*sys.argv[1:3])
