"""fountain.py IN.sky OUT.sky : fountain A of SMALL APPLE (chunk with the walls of water 10 apart, docs/GPU.md, chapter 9)
Seen from outside, the light always passes both walls.  The second wall is put into the picture of the first: 1-(1-a)(1-b), which fits because both walls use the same picture, run in opposite directions along
the length and are moved by the same (random) amount.  scenery.c draws the wall on the camera's side with that picture, or, from between the walls, both with the old one.  All water pictures become VQ."""
import struct,sys,os; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from ctpk import *
from lattice import V1
FAR=32767; ALWAYS=(0,0)                                                 # ctpk_mesh_t.reserved: two int16, the mesh is drawn while  first <= camera x - place x < second  (scenery.c); 0 = always
def main():
    p=Pack(sys.argv[1]); ci=[i for i in range(p.nc) if [round(x) for x in p.dir[i][4:7]]==[40,18,190]][0]; M,ix,V,n=p.chunk(ci); v=np.frombuffer(V.tobytes(),V1); d=p.dir[ci]; m=M[0]; assert len(M)==1 and n==(0,0,1)
    I=ix[m["fi"]:m["fi"]+m["ni"]].astype(int); W=v["p"]*d[3]+np.array(d[:3]); U=v["uv"]*np.array([m["us"],m["vs"]]); T=[]; s=[]
    for i in I:
        s.append(i&0x7fff)
        if i&0x8000: T+=[(s[j+(j&1)],s[j+1-(j&1)],s[j+2]) for j in range(len(s)-2) if len(set(s[j:j+3]))==3]; s=[]
    side={1:[],-1:[],0:[]}
    for t in T:                                                         # the two long walls: |x| <= 5, between the ends, above the basin, and not the slopes at the foot (they reach |x| = 10)
        w=W[list(t)]; k=1 if (w[:,0]>0).all() else -1; long_=(abs(w[:,2])<=150.1).all() and abs(w[:,0]).max()<5.1 and abs(w[:,0]).min()>1 and np.ptp(w[:,1])>4 and (w[:,0]*k>0).all(); side[k if long_ else 0].append(t)
    print("triangles: east wall",len(side[1]),"west wall",len(side[-1]),"rest",len(side[0]))
    fit={}
    for k in (1,-1):
        q=sorted({i for t in side[k] for i in t}); X=np.c_[W[q][:,2],np.ones(len(q))]; c,*_=np.linalg.lstsq(X,U[q][:,1],rcond=None); e=abs(X@c-U[q][:,1]).max(); fit[k]=c; print("wall",k,"v = %.5f z %+.4f, error %.4f"%(*c,e))
    H=[np.linalg.lstsq(np.c_[W[q][:,1],np.ones(len(q))],U[q][:,0],rcond=None)[0] for k in (1,-1) for q in [sorted({i for t in side[k] for i in t})]]; print("u over height, east and west",H,"uv mode",m["uvm"],[ (W[q][:,k].min().round(1),W[q][:,k].max().round(1)) for z in (1,-1) for q in [sorted({i for t in side[z] for i in t})] for k in (0,1,2)])
    assert m["uvm"]==0 and abs(H[0]-H[1]).max()<.05 and abs(fit[1][0]+fit[-1][0])<2e-5; both=fit[1][1]+fit[-1][1]     # v(west) = both - v(east)
    t0=p.tex[m["tex"]]; L=t0.levels(); N=L[0].shape[0]; out=[]
    def other(l):                                                       # the picture l at (u, both - v), v = (row + 1/2) / height
        h=l.shape[0]; y=(both*h-(np.arange(h)+.5)-.5)%h; a=np.floor(y).astype(int); f=(y-a)[:,None,None]; return l[a%h]*(1-f)+l[(a+1)%h]*f
    for l in L: q=l.copy(); q[...,3]=1-(1-l[...,3])*(1-other(l)[...,3]); out.append(q)
    e,back=retex(t0,out,t0.fmt,True); print("both walls in one: mean alpha %.3f of %.3f twice, PSNR %.1f"%(out[0][...,3].mean(),L[0][...,3].mean(),psnr(out[0],back[0])))
    a,back=retex(t0,L,t0.fmt,True); print("one wall VQ: PSNR %.1f, alpha error mean %.4f"%(psnr(L[0],back[0]),abs(L[0][...,3]-back[0][...,3]).mean())); p.tex[m["tex"]]=a
    # picture `e` belongs to the east wall; the west wall sees it with v' = both - v
    p.tex.append(e); NM=[];NV=[];NI=[]; fv=fi=0
    def mesh(tr,camera,tex,flip):
        nonlocal fv,fi
        q=sorted({i for t in tr for i in t}); r={i:j for j,i in enumerate(q)}; x=v[q].copy()
        if flip:
            f=U[q][:,1]; f=both-f; f-=np.round(f.mean()); x["uv"][:,1]=np.rint(f/m["vs"]); assert abs(f/m["vs"]).max()<32767
        st=strip([tuple(r[i] for i in t) for t in tr]); idx=[]
        for s in st: idx+=s[:-1]+[s[-1]|0x8000]
        g=m.copy(); w=x["p"].astype(float); c=np.rint((w.min(0)+w.max(0))/2); g["c"]=c; g["r"]=int(np.ceil(np.linalg.norm(w-c,axis=1).max()))+1; g["fv"],g["fi"],g["nv"],g["ni"]=fv,fi,len(q),len(idx); g["tex"]=tex; g["res"]=camera[0]&65535|camera[1]<<16&0xffffffff; g["ns"],g["nt"]=len(st),len(tr)
        fv+=len(q); fi+=len(idx); NM.append(g); NV.append(x); NI.append(np.array(idx,"<u2")); print("   mesh for camera x",camera,"picture",tex,"triangles",len(tr),"strips",len(st),"vertices sent",len(idx))
    e=p.nt; mesh(side[0],ALWAYS,m["tex"],0); mesh(side[1]+side[-1],(-5,5),m["tex"],0); mesh(side[1],(5,FAR),e,0); mesh(side[-1],(-FAR-1,-5),e,1)
    M=np.array(NM,MESH1); nv=np.concatenate(NV); ni=np.concatenate(NI); vo=32+48*len(M); io=vo+16*len(nv); sz=io+2*len(ni)+31&~31; b=bytearray(sz); blobs=[bytes(p.b[q[8]:q[8]+q[9]]) for q in p.dir]
    struct.pack_into("<4s4H5I",b,0,blobs[ci][:4],len(M),0,0,len(M),vo,io,len(nv),len(ni),sz); b[32:vo]=M.tobytes(); b[vo:io]=nv.tobytes(); b[io:io+2*len(ni)]=ni.tobytes(); blobs[ci]=bytes(b); d[9]=sz; d[10+1]=len(M); d[13],d[14],d[15]=len(nv),len(ni),int(M["nt"].sum())
    write(p,blobs,sys.argv[2])
def strip(T):
    """triangles (both sides are drawn, so the winding does not matter) -> strips"""
    left=[set(t) for t in T]; out=[]
    while left:
        best=None
        t=left[0]
        for a in t:
            for b in t-{a}:
                c,=t-{a,b}; s=[a,b,c]; use=[t]
                while 1:
                    q=[x for x in left if x not in use and s[-1] in x and s[-2] in x]
                    if not q: break
                    use.append(q[0]); s.append(next(iter(q[0]-{s[-1],s[-2]})))
                if not best or len(s)>len(best[0]): best=(s,use)
        out.append(best[0]); left=[x for x in left if not any(x is y for y in best[1])]
    return out
def write(p,blobs,path):
    """version 1 with a table of places (scenery), which is put behind the chunks; p.tex may have grown"""
    r0,rn=struct.unpack_from("<2I",p.b,116); items=bytes(p.b[r0:r0+64*rn]); out=bytearray(p.b[:p.td]); td=bytearray(); data=bytearray()
    for t in p.tex: data+=bytes(-len(data)%32); td+=t.rec(len(data)); data+=t.data
    out+=td; out+=bytes(-len(out)%2048); tx=len(out); out+=data; h=list(p.h); h[7]=len(p.tex); h[9]=tx; h[10]=len(data); out+=bytes(-len(out)%2048); h[11]=len(out)
    for i,b in enumerate(blobs): p.dir[i][8]=len(out); out+=b; out+=bytes(-len(out)%2048)
    r1=len(out); out+=items; h[4]=len(out); h[12]=max(map(len,blobs)); h[13]=max(q[11] for q in p.dir); HEAD.pack_into(out,0,*h); struct.pack_into("<I",out,116,r1)
    for i,q in enumerate(p.dir): DIR.pack_into(out,p.cd+64*i,*q)
    open(path,"wb").write(out); print(path,len(p.b),"->",len(out),"bytes")
if __name__=="__main__": main()
