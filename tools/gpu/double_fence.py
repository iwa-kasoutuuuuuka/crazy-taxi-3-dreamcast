"""double_fence.py IN.pak OUT.pak   version 2 packs: strips that lie twice in the same mesh, equal in every byte, are drawn once.
Blended ones (San Francisco: the wire fence at the courts around (-7760, 1090, 2400); it filled the screen up to three times, docs/GPU.md 9) looked denser because of that, so the mesh gets its own
picture with the opacity of two layers, 1-(1-a)(1-a).  Cut-out (punch-through) ones look the same without the second.  Chunks, meshes and clusters keep their numbers, and the shape stays."""
import copy, os, sys; HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,HERE)
from ctpk import *
from trim_clear import save_order
def twice(t):
    """only the 256 blocks of the VQ picture change (4444: opacity in the top 4 bits)"""
    assert t.vq and t.fmt==2 and not t.cut; c=np.frombuffer(t.data,"<u2",1024).astype(np.uint32); a=np.rint(15*(1-(1-(c>>12)/15)**2)).astype(np.uint32)
    t=copy.copy(t); t.data=(a<<12|c&0xfff).astype("<u2").tobytes()+t.data[2048:]; return t
def run(src,dst):
    p=Pack(src); out=[]; add=[]; new={}
    for i in range(p.nc):
        M,K,V,n=p.chunk(i); M=M.copy(); K=K.copy(); nV=[]; at=0
        for k,m in enumerate(M):
            a=int(m["fv"]); o=a; keep=[]; seen={}; gone=0; ks=range(m["fc"],m["fc"]+m["nc"])
            for c in ks:
                w=V[o:o+int(K["nv"][c])]; o+=len(w); S=[w[b:e] for b,e in strips(w["cmd"])]; keep.append([])
                for s in S:
                    q=s.tobytes(); seen[q]=seen.get(q,0)+1
                    if seen[q]==1 or k<n[0]: keep[-1].append(s)
                    else: gone+=1
            tsp=int(m["tsp"]); ok=gone and all(keep) and (k<n[0]+n[1] or set(seen.values())=={2} and tsp>>26==(4<<3|5) and m["fl"]&2 and not tsp>>19&1 and p.tex[int(m["tex"])].fmt==2)
            v=V[a:o]
            if ok:
                for c,s in zip(ks,keep): K["nv"][c]=sum(map(len,s))
                v=np.concatenate([s for x in keep for s in x]); print("chunk",i,"mesh",k,"strips left out:",gone)
                if k>=n[0]+n[1]:
                    t=int(m["tex"])
                    if t not in new: new[t]=p.nt+len(add); add.append(twice(p.tex[t]))
                    M["tex"][k]=new[t]
            M["fv"][k]=at; at+=len(v); nV.append(v)
        out.append((M,K,np.concatenate(nV) if nV else V,tuple(n)))
    save_order(p,dst,out,add)
if __name__=="__main__": run(*sys.argv[1:3])
