"""split_long.py IN.pak OUT.pak [CUT,CUT..]   version 2 packs: long thin triangles without a texture (grooves in a floor, narrow ledges) are cut across at CUT (part of the length, from the wide end).
The chip looks at a triangle in every tile of the rectangle around it: a line of 3000 units that runs diagonally over the screen is looked at in most of the screen, though it covers a few pixels.
Short pieces have small rectangles.  But a cut makes two triangles more, one of them as wide as the piece: for a line straight across the screen that is dearer, hence uneven cuts; the values are the best
of 15 tried on Crazy X 1-C, docs/GPU.md 15.  Surface, colours and the test that hides clusters stay the same; new corners lie on the old edges (whole units of the pack, 1/8 or finer)."""
import os, sys; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from ctpk import *
from trim_clear import save_order
def pieces(z,sc,cuts,longest,thin):
    """z: 3 vertices in their turning order -> strips of the parts, or None"""
    P=z["p"].astype(float); e=[np.linalg.norm(P[(k+1)%3]-P[k])*sc for k in range(3)]; k=int(np.argmin(e)); L=max(e); ar=np.linalg.norm(np.cross(P[1]-P[0],P[2]-P[0]))*sc*sc
    if L<longest or ar/L*thin>L or ar==0: return None
    a,b,c=z[k],z[(k+1)%3],z[(k+2)%3]; # a-b is the short side, c the far corner
    def at(u,w,t):
        # counted from the smaller end, so that a neighbour with the same edge gets the same point
        r=u.copy(); f,g=u["p"].astype(float),w["p"].astype(float)
        r["p"]=np.floor(f+(g-f)*t+.5) if tuple(f)<=tuple(g) else np.floor(g+(f-g)*(1-t)+.5)
        x=[(int(u["argb"])>>s&255)+((int(w["argb"])>>s&255)-(int(u["argb"])>>s&255))*t for s in (24,16,8,0)]; r["argb"]=sum(int(round(q))<<s for q,s in zip(x,(24,16,8,0))); return r
    out=[a,b]
    for t in cuts: out+=[at(a,c,t),at(b,c,t)]
    out.append(c); r=np.array(out,z.dtype); r["cmd"]=0xE000; r["cmd"][-1]=0xF000; return [r]
def run(src,dst,cuts=(.1,.25,.5),longest=1000.,thin=30.):
    p=Pack(src); out=[]; cut=[0,0,0,0]
    for i in range(p.nc):
        assert p.light(i) is None; M,K,V,n=p.chunk(i); sc=p.dir[i][3]; nM=[]; nK=[]; nV=[]; at=0
        for m in M:
            a=int(m["fv"]); m=m.copy(); ks=[x.copy() for x in K[m["fc"]:m["fc"]+m["nc"]]]; nk=[]; o=a
            for x in ks:
                w=V[o:o+int(x["nv"])]; o+=len(w); S=[]; hit=False
                for b,e in strips(w["cmd"]):
                    z=w[b:e]; got=[pieces(z[[j+1,j,j+2] if j&1 else [j,j+1,j+2]],sc,cuts,longest,thin) for j in range(e-b-2)] if not m["fl"]&2 else []
                    if not any(got): S.append(z); continue
                    hit=True
                    for j,g in enumerate(got):
                        if g: S+=g; cut[0]+=1; cut[1]+=len(g[0])-2
                        else: q=z[[j+1,j,j+2] if j&1 else [j,j+1,j+2]].copy(); q["cmd"]=0xE000; q["cmd"][-1]=0xF000; S.append(q)
                if not hit: nk.append(x); nV.append(w); at+=len(w); continue
                part=[]; size=0                                   # clusters of at most 48 vertices again; centre, radius and the test stay, they hold for every part
                for s in S+[None]:
                    if part and (s is None or size+len(s)>48): y=x.copy(); r=np.concatenate(part); y["nv"]=len(r); nk.append(y); nV.append(r); at+=len(r); part=[]; size=0
                    if s is not None: part.append(s); size+=len(s)
            m["fv"]=at-sum(int(x["nv"]) for x in nk); m["fc"]=len(nK); m["nc"]=len(nk); nM.append(m); nK+=nk
        out.append((np.array(nM,MESH),np.array(nK,CL),np.concatenate(nV),tuple(n))); cut[2]+=len(V); cut[3]+=at
    save_order(p,dst,out); print(os.path.basename(src),"long triangles %d -> %d, vertices %d -> %d"%tuple(cut))
if __name__=="__main__": run(*sys.argv[1:3],*([[float(x) for x in sys.argv[3].split(",")]] if len(sys.argv)>3 else []))
