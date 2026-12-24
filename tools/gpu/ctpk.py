"""Reading and writing city/stage/prop packs (version 1 and 2) for the GPU/VRAM work."""
import struct, numpy as np
MESH=np.dtype([("c","<i2",3),("r","<u2"),("tsp","<u4"),("tex","<u4"),("fv","<u4"),("ue","i1"),("ve","i1"),("fl","u1"),("zb","u1"),("fc","<u2"),("nc","<u2"),("tr","<u2"),("res","<u2")])
MESH1=np.dtype([("c","<i2",3),("r","<u2"),("us","<f4"),("vs","<f4"),("fv","<u4"),("fi","<u4"),("nv","<u2"),("ni","<u2"),("tex","<u2"),("list","u1"),("src","u1"),("dst","u1"),("env","u1"),("uvm","u1"),("zb","u1"),("ns","<u2"),("nt","<u2"),("fl","<u4"),("res","<u4")])
CL=np.dtype([("c","<i2",3),("r","<u2"),("n","i1",3),("sp","u1"),("off","<u2"),("nv","<u2")])
VTX=np.dtype([("p","<i2",3),("cmd","<u2"),("uv","<i2",2),("argb","<u4")])
DIR=struct.Struct("<8f3I2H4I"); TEX=struct.Struct("<4I4H2BHI"); HEAD=struct.Struct("<4s2H4s13I")
BITS={0:(1,5,5,5),1:(0,5,6,5),2:(4,4,4,4)}; KIND=("1555","565","4444")
TW=np.array([sum((i>>b&1)<<2*b for b in range(10)) for i in range(1024)])
def twmap(w,h):
    m=min(w,h); y,x=np.mgrid[0:h,0:w]; q=TW[y&(m-1)]|TW[x&(m-1)]<<1
    return q+(x//m if w>h else y//m)*m*m
def unpack(v,f):
    a,r,g,b=BITS[f]; v=np.asarray(v).astype(np.uint32); s=[(g+b,r),(b,g),(0,b)]
    c=[(v>>o&(1<<n)-1)/((1<<n)-1) for o,n in s]; c.append((v>>(r+g+b)&(1<<a)-1)/((1<<a)-1) if a else np.ones(v.shape)); return np.stack(c,-1)       # r g b a, 0..1
def pack(x,f):
    a,r,g,b=BITS[f]; o=np.zeros(x.shape[:-1],np.uint32)
    for k,(of,n) in enumerate([(g+b,r),(b,g),(0,b),(r+g+b,a)]):
        if n: o|=np.rint(np.clip(x[...,k],0,1)*((1<<n)-1)).astype(np.uint32)<<of
    return o.astype("<u2")
class Tex:
    def __init__(s,rec,data): s.off,s.size,s.tcw,s.cut,s.w,s.h,s.src,s.fmt,s.vq,s.mip,s.adj,s.r1=rec; s.data=bytes(data)
    def rec(s,off): return TEX.pack(off,len(s.data),s.tcw,s.cut,s.w,s.h,s.src,s.fmt,s.vq,s.mip,s.adj,s.r1)
    def levels(s):
        """largest first, RGBA 0..1"""
        d=bytes(s.cut)+s.data; out=[]; dims=[(s.w>>i,s.h>>i) for i in range(s.w.bit_length())] if s.mip else [(s.w,s.h)]
        for w,h in dims:
            if s.vq:
                cb=np.frombuffer(d,"<u2",1024).reshape(256,4); o=2048
                if s.mip: o+=0 if w==1 else 1+(w*w//4-1)//3
                bw,bh=max(1,w//2),max(1,h//2); b=cb[np.frombuffer(d,np.uint8,bw*bh,o)[twmap(bw,bh)]]; px=np.zeros((bh*2,bw*2),np.uint16)
                px[0::2,0::2],px[1::2,0::2],px[0::2,1::2],px[1::2,1::2]=b[...,0],b[...,1],b[...,2],b[...,3]; px=px[:h,:w]
            else:
                o=6+2*((w*w-1)//3) if s.mip else 0; px=np.frombuffer(d,"<u2",w*h,o)[twmap(w,h)]
            out.append(unpack(px,s.fmt))
        return out
    def name(s): return f"{s.w}x{s.h} {KIND[s.fmt]}{' VQ' if s.vq else ''}{' mip' if s.mip else ''}"
class Pack:
    def __init__(s,path):
        s.b=b=bytearray(open(path,"rb").read()); s.h=list(HEAD.unpack_from(b)); s.ver=s.h[1]; s.nc,s.cd,s.nt,s.td,s.tx,s.ts,s.ck=s.h[5:12]
        s.dir=[list(DIR.unpack_from(b,s.cd+64*i)) for i in range(s.nc)]; s.tex=[]
        for i in range(s.nt): r=TEX.unpack_from(b,s.td+32*i); s.tex.append(Tex(r,b[s.tx+r[0]:s.tx+r[0]+r[1]]))
    def chunk(s,i):
        o=s.dir[i][8]; b=s.b
        if s.ver==2:
            nm,op,pt,tr,co,vo,nc,nv,sz=struct.unpack_from("<4H5I",b,o+4); return np.frombuffer(b,MESH,nm,o+32),np.frombuffer(b,CL,nc,o+co),np.frombuffer(b,VTX,nv,o+vo),(op,pt,tr)
        nm,op,pt,tr,vo,io,nv,ni,sz=struct.unpack_from("<4H5I",b,o+4); return np.frombuffer(b,MESH1,nm,o+32),np.frombuffer(b,"<u2",ni,o+io),np.frombuffer(b,np.uint8,nv*16,o+vo).reshape(-1,16),(op,pt,tr)
    def light(s,i):
        """what the light does to the vertices of a chunk (ctpk2_light_t, tools/look/city_light.py): None or head (32 bytes), entries (n, 12), entry of every vertex"""
        if s.ver!=2: return None
        o,z=s.dir[i][8:10]; c=bytes(s.b[o:o+z]); vo,_,nv=struct.unpack_from("<3I",c,16); a=vo+16*nv+31&~31
        if c[a:a+4]!=b"LITE": return None
        n,=struct.unpack_from("<H",c,a+4); return c[a:a+32],np.frombuffer(c,np.uint8,12*n,a+32).reshape(n,12),np.frombuffer(c,np.uint8,nv,a+32+12*n)
def strips(cmd):
    s=0
    for e in np.nonzero(cmd==0xF000)[0]: yield s,int(e)+1; s=int(e)+1
def save(p,path,chunks=None):
    """p.tex (Tex list) and, if given, chunks = [(M,K,V,(op,pt,tr))] (version 2) -> file. The place of the chunk table does not change; version 1 chunks and tables behind them are moved as they are"""
    h=list(p.h); td=bytearray(); data=bytearray()
    seen={}
    for t in p.tex:
        k=(t.off,t.data)                                # records that shared their data go on sharing it
        if k not in seen: data+=bytes(-len(data)%32); seen[k]=len(data); data+=t.data
        td+=t.rec(seen[k])
    data+=bytes(-len(data)%32); assert len(p.tex)==p.nt
    out=bytearray(p.b[:p.td])+td+p.b[p.td+len(td):p.tx]; out+=data; out+=bytes(-len(out)%(2048 if p.ck%2048==0 else 32)); ck=len(out); h[9+0]=p.tx; h[10]=len(data); h[11]=ck; dirs=[list(d) for d in p.dir]
    if chunks is None:
        move=ck-p.ck; out+=p.b[p.ck:]
        for d in dirs: d[8]+=move
        r0,=struct.unpack_from('<I',out,116)                # props, scenery: a table behind the chunks
        if p.ver==1 and r0>=p.ck: struct.pack_into('<I',out,116,r0+move)
    else:
        big=0; assert not any(p.light(i) for i in range(p.nc)),"the light data behind the vertices would be lost; trim_clear.save_order keeps it"
        for d,(M,K,V,n) in zip(dirs,chunks):
            co=32+32*len(M); vo=co+16*len(K)+31&~31; sz=vo+16*len(V)+31&~31; c=bytearray(sz)
            struct.pack_into("<4s4H5I",c,0,b"CHN2",len(M),*n,co,vo,len(K),len(V),sz); c[32:co]=M.tobytes(); c[co:co+16*len(K)]=K.tobytes(); c[vo:vo+16*len(V)]=V.tobytes()
            d[10+1]=len(M); d[13]=len(V); d[14]=len(K); d[8]=len(out); d[9]=sz; big=max(big,sz); out+=c; out+=bytes(-len(out)%2048)
        h[12]=big
    h[4]=len(out); HEAD.pack_into(out,0,*h)
    for i,d in enumerate(dirs): DIR.pack_into(out,p.cd+64*i,*d)
    open(path,"wb").write(out)
# ---------------------------------------------------------------- VQ
def _near(X,C):
    o=np.empty(len(X),np.int64); d=np.empty(len(X)); cc=(C**2).sum(1)
    for s in range(0,len(X),8192): q=cc-2*X[s:s+8192]@C.T+(X[s:s+8192]**2).sum(1)[:,None]; o[s:s+8192]=q.argmin(1); d[s:s+8192]=q.min(1)
    return o,np.maximum(d,0)
def blocks(m):
    h,w=m.shape[:2]
    if h==1 or w==1: return np.broadcast_to(m.reshape(-1,1,4)[:1],(1,4,4)).copy()
    return m.reshape(h//2,2,w//2,2,4).transpose(0,2,3,1,4).reshape(-1,4,4)      # order in the table: TL BL TR BR
def vq(levels,fmt,add=False,alpha=1.5,n=256,it=40,top=1.0,small=.6):
    """levels: largest first, RGBA 0..1 -> table+indices as the chip wants them (small levels first) and the decoded levels.  add: the picture is added times alpha, only the product counts"""
    B=[blocks(l) for l in levels]; W=np.concatenate([np.full(len(b),top if k==0 else small) for k,b in enumerate(B)]); X=np.concatenate(B); cw=np.array([.55,.8,.4])**.5
    def feat(x):
        a=x[...,3:]; c=x[...,:3]*(a if (fmt!=1) else 1)*cw
        return np.concatenate([c,a*(.15 if add else alpha)],-1).reshape(len(x),16)
    F=feat(X); U,inv=np.unique(F.round(5),axis=0,return_inverse=True); inv=inv.ravel(); w=np.bincount(inv,W); first=np.full(len(U),-1); first[inv[::-1]]=np.arange(len(inv))[::-1]
    if len(U)<=n: lab=np.arange(len(U)); K=len(U)
    else:
        rng=np.random.default_rng(1); c=[int(w.argmax())]; d=((U-U[c[0]])**2).sum(1)
        while len(c)<n: q=d*w; c.append(int(rng.choice(len(U),p=q/q.sum()))); d=np.minimum(d,((U-U[c[-1]])**2).sum(1))
        C=U[c].copy(); K=n
        for _ in range(it):
            lab,d=_near(U,C); cnt=np.bincount(lab,w,K); C=np.stack([np.bincount(lab,w*U[:,j],K) for j in range(16)],1)/np.maximum(cnt,1e-9)[:,None]; dead=np.nonzero(cnt==0)[0]
            if len(dead): C[dead]=U[np.argsort(-d*w)[:len(dead)]]
        lab,d=_near(U,C)
    L=lab[inv]; T=np.zeros((256,4,4))
    for k in range(K):
        q=X[L==k]
        if not len(q): continue
        ww=W[L==k][:,None,None]; a=np.average(q[...,3:],axis=0,weights=W[L==k]); u=ww*((q[...,3:]+1e-3) if fmt!=1 else 1); col=(q[...,:3]*u).sum(0)/np.broadcast_to(u,q[...,:3].shape).sum(0); T[k]=np.concatenate([col,a],-1)
    cb=pack(T,fmt); D=unpack(cb,fmt); L,_=_near(F,feat(D)[:K] if K<256 else feat(D)); ix=b""; o=len(X); out=[]
    for b,l in zip(B[::-1],levels[::-1]):
        o-=len(b); hh,ww=max(1,l.shape[0]//2),max(1,l.shape[1]//2); t=np.zeros(hh*ww,np.uint8); t[twmap(ww,hh).ravel()]=L[o:o+len(b)]; ix+=t.tobytes()
        out.append(D[L[o:o+len(b)]].reshape(hh,ww,2,2,4).transpose(0,3,1,2,4).reshape(hh*2,ww*2,4)[:l.shape[0],:l.shape[1]])
    return cb.tobytes()+ix,out[::-1]
def raw16(levels,fmt,mip):
    b=b"\0"*6 if mip else b""
    for l in levels[::-1]: q=pack(l,fmt).reshape(l.shape[:2]); t=np.zeros(q.size,"<u2"); t[twmap(q.shape[1],q.shape[0]).ravel()]=q.ravel(); b+=t.tobytes()
    return b
def psnr(a,b,add=False):
    x=a[...,:3]*a[...,3:]; y=b[...,:3]*b[...,3:]; e=((x-y)**2).mean(); return 99. if e<1e-10 else -10*np.log10(e)
def retex(t,levels,fmt,use_vq,add=False,**k):
    """new Tex like t with other contents"""
    n=Tex((0,0,0,0,levels[0].shape[1],levels[0].shape[0],t.src,fmt,int(use_vq),int(len(levels)>1),t.adj if t.mip==(len(levels)>1) else 4 if len(levels)==1 else 2,t.r1),b"")
    n.data,back=vq(levels,fmt,add,**k) if use_vq else (raw16(levels,fmt,len(levels)>1),levels); n.tcw=n.mip<<31|n.vq<<30|fmt<<27; return n,back
