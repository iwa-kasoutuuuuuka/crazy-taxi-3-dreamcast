"""solid_faces.py IN.pak OUT.pak   version 2 packs: blended faces that are solid in truth (vertex alpha 250..255 of 255, no texture or one without alpha) go into the opaque list.
The picture is the same (at most 5/255 of what is behind is missing), but the chip draws nothing behind them any more.  Crazy X 2-H and 2-B: buildings that dissolve in the clouds only at their feet.
A blended layer that lies on top of such a face keeps its place in the translucent list and its depth offset."""
import os, sys; HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,HERE)
from ctpk import *
FULL=250
def sphere(v): lo,hi=v["p"].min(0).astype(int),v["p"].max(0).astype(int); o=(lo+hi)//2; return o,min(65535,int(np.ceil(np.linalg.norm(v["p"]-o,axis=1).max())+1))
def run(src,dst):
    p=Pack(src); clear=[t.levels()[0][...,3].min()==1 for t in p.tex]; out=[]; moved=[0,0]
    for i in range(p.nc):
        M,K,V,n=p.chunk(i); L=([],[],[])                         # list -> (mesh, clusters, vertices)
        for k,m in enumerate(M):
            l=0 if k<n[0] else 1 if k<n[0]+n[1] else 2; a=int(m["fv"]); ks=[x.copy() for x in K[m["fc"]:m["fc"]+m["nc"]]]; c=sum(int(x["nv"]) for x in ks); v=V[a:a+c]; tsp=int(m["tsp"])
            if l!=2 or tsp>>26!=(4<<3|5) or m["fl"]&2 and not clear[int(m["tex"])]: L[l].append((m,ks,v)); continue
            A=([],[]); B=([],[]); at=0                           # solid, still blended
            for x in ks:
                w=v[at:at+int(x["nv"])]; at+=int(x["nv"]); S=([],[])
                for s,e in strips(w["cmd"]):
                    q=w[s:e]; al=q["argb"]>>24; tri=[al[j:j+3].min()>=FULL for j in range(e-s-2)]; j=0
                    while j<len(tri):                            # runs of equal triangles; no triangle without area is made, the chip may draw those as bright lines
                        r=j
                        while r<len(tri) and tri[r]==tri[j]: r+=1
                        g=[q[[j+1,j,j+2]]] if j&1 else []       # a run from an odd place: the first triangle alone and turned round
                        if r-j>len(g): g.append(q[j+len(g):r+2])
                        for z in g: z=z.copy(); z["cmd"]=0xE000; z["cmd"][-1]=0xF000; S[0 if tri[j] else 1].append(z)
                        j=r
                for T,R in zip((A,B),S):
                    if R:
                        r=np.concatenate(R); y=x.copy(); o,rad=sphere(r); y["c"]=o; y["r"]=rad; y["nv"]=len(r); y["sp"]=255; y["n"]=0; y["off"]=0
                        if len(r)==int(x["nv"]): y=x.copy()
                        T[0].append(y); T[1].append(r)
            for T,l2 in ((A,0),(B,2)):
                if not T[0]: continue
                r=np.concatenate(T[1]); m2=m.copy(); o,rad=sphere(r); m2["c"]=o; m2["r"]=rad
                if l2==0: r["argb"]|=0xff000000; m2["tsp"]=(1<<29|0<<26|(tsp&0x03FFFFFF&~(1<<20)&~(3<<6))|(0 if m["fl"]&2 and tsp>>6&3 in (0,2) else 1)<<6); moved[0]+=len(r); moved[1]+=1
                L[l2].append((m2,T[0],r))
        nM=[]; nK=[]; nV=[]; at=0
        for q in L:
            for m,ks,v in q: m=m.copy(); m["fv"]=at; m["fc"]=len(nK); m["nc"]=len(ks); nM.append(m); nK+=ks; nV.append(v); at+=len(v)
        out.append((np.array(nM,MESH),np.array(nK,CL),np.concatenate(nV),tuple(len(q) for q in L)))
    save(p,dst,out); print(os.path.basename(src),"vertices moved to the opaque list",moved[0],"in",moved[1],"meshes; vertices",sum(p.dir[i][13] for i in range(p.nc)),"->",sum(len(c[2]) for c in out))
if __name__=="__main__": run(*sys.argv[1:3])
