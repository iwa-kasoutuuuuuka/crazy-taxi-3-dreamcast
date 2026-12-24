"""bake_floor.py IN.pak OUT.pak   GLITTER OASIS: the floor of the large pool is one picture instead of a picture and a second one that is added over it (docs/GPU.md 14).
Both have the same triangles, and the second repeats 6 times per tile of the first (5.989: its joints move by 0.09 tiles at the far edge).  The base's vertex colours (dark picture, nearly white colours) go into the picture as their mean.
The added mesh stays in the file with radius 0, so that it is never drawn: the numbers of meshes and vertices are those that lv.pvs and lv.lit know.  Any other place is left alone: the pair is looked up by what it is, not by its number."""
import collections, os, sys
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from ctpk import *
SIZE=512; TIMES=6
def sample(L,u,v):
    """bilinear, repeating"""
    h,w=L.shape[:2]; x=u*w-.5; y=v*h-.5; i=np.floor(x).astype(int); j=np.floor(y).astype(int); a=(x-i)[...,None]; b=(y-j)[...,None]; g=lambda q,r:L[q%h,r%w]
    return (g(j,i)*(1-a)+g(j,i+1)*a)*(1-b)+(g(j+1,i)*(1-a)+g(j+1,i+1)*a)*b
def run(src,dst):
    p=Pack(src); C=[]; found=collections.defaultdict(list)
    for i in range(p.nc):
        M,K,V,n=p.chunk(i); M,K,V=M.copy(),K.copy(),V.copy(); C.append((M,K,V,n)); solid={}
        cut=lambda m:(int(m["fv"]),int(m["fv"])+int(K["nv"][m["fc"]:m["fc"]+m["nc"]].sum()))
        for k,m in enumerate(M):
            if m["r"]==0: continue              # baked already
            a,e=cut(m); v=V[a:e]; tsp=int(m["tsp"])
            if k<n[0]: solid.setdefault(v["p"].tobytes(),k)
            elif k>=n[0]+n[1] and m["fl"]&2 and tsp>>26==(1<<3|1) and v["p"].tobytes() in solid and (v["argb"]==0xffffffff).all():
                o=solid[v["p"].tobytes()]
                if M[o]["fl"]&2: found[(int(M[o]["tex"]),int(m["tex"]))].append((i,o,k,cut(M[o]),(a,e)))
    done=0; changed=set()
    for (t0,t1),L in found.items():
        for i,o,k,(a,e),(a2,e2) in L:
            M,K,V,n=C[i]; uv=lambda q,x,y:V[x:y]["uv"]*2.0**np.array([M[q]["ue"],M[q]["ve"]],float); A,B=uv(o,a,e),uv(k,a2,e2); off=(B-A*TIMES).mean(0); err=np.abs(A*TIMES+off-B).max()
            if err>.15: continue                                # another pair, with another number of repeats
            c=V[a:e]["argb"].astype(np.int64); mean=np.append(np.stack([c>>16&255,c>>8&255,c&255],1).mean(0)/255,1.)
            g=(np.arange(SIZE)+.5)/SIZE; u,v=np.meshgrid(g,g); im=sample(p.tex[t0].levels()[0],u,v)*mean+sample(p.tex[t1].levels()[0],u*TIMES+off[0],v*TIMES+off[1]); im[...,3]=1; lv=[im.clip(0,1)]
            while lv[-1].shape[0]>1: q=lv[-1]; lv.append((q[::2,::2]+q[1::2,::2]+q[::2,1::2]+q[1::2,1::2])/4)
            t,back=retex(p.tex[t0],lv,1,True); t.off=-1; new=len(p.tex); p.tex.append(t); code=SIZE.bit_length()-4
            print("chunk %d meshes %d + %d, pictures %d + %d -> %d: %d x %d, %d bytes, %.1f dB, joints off by at most %.2f tiles"%(i,o,k,t0,t1,new,SIZE,SIZE,len(t.data),psnr(lv[0],back[0]),err)); done+=1; changed.add(i)
            # + 0.5 in the choice of the small pictures: a tile of the second picture had 64 texels and now has 85, so the same sharpness and as few reads as before
            M["tex"][o]=new; M["tsp"][o]=(int(M["tsp"][o])&~63|code<<3|code)+(2<<8); V["argb"][a:e]=0xffffffff; M["r"][k]=0
            for c in range(int(M["fc"][k]),int(M["fc"][k])+int(M["nc"][k])): K["r"][c]=0
    if not done: sys.exit("the floor was not found")
    write(p,src,dst,C,changed)
def write(p,src,dst,C,changed):
    """in place: the order of the chunks in the file is that of the drives over the disc (save() would sort them). The new pictures go into the room between the pictures and the first chunk"""
    b=bytearray(open(src,"rb").read()); h=list(p.h); end=p.tx+h[10]; n0=p.nt
    for k in range(n0,len(p.tex)):
        t=p.tex[k]; at=end+31&~31; assert at+len(t.data)<=min(d[8] for d in p.dir) and not any(b[at:at+len(t.data)]) and p.td+TEX.size*(k+1)<=p.tx,"no room"
        b[at:at+len(t.data)]=t.data; b[p.td+TEX.size*k:p.td+TEX.size*(k+1)]=t.rec(at-p.tx); end=at+len(t.data)
    h[7]=len(p.tex); h[10]=end-p.tx; HEAD.pack_into(b,0,*h)
    for i in changed:
        M,K,V,n=C[i]; o=p.dir[i][8]; co=32+32*len(M); vo=co+16*len(K)+31&~31
        for q,x in ((32,M),(co,K),(vo,V)): b[o+q:o+q+x.nbytes]=x.tobytes()
    open(dst,"wb").write(b)
if __name__=="__main__": run(*sys.argv[1:3])
