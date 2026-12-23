"""trim_clear.py IN.pak OUT.pak   version 2 packs: blended triangles whose picture has wide clear margins are cut down to the part that shows something, so that the chip does not blend pixels that change nothing.
The visible part of the picture is covered by at most BANDS trapezoids.  A texel counts as visible when it can touch a pixel in one of the 3 largest mip levels (bilinear filter included), so the picture stays the same up close.
Only pictures that are not repeated over a triangle (at most 1.05 of one) and only when at least 30 % of the triangle goes away: repeated window panes (Crazy X 2-H) would need thousands of polygons.
Crazy X 1-H: the arrow on the ground at the start (docs/GPU.md 8)."""
import os, sys; HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,HERE)
from ctpk import *
from solid_faces import sphere
BANDS=3; LEVELS=3; GAIN=.3
def mask(t,add):
    """in steps of half a texel of the largest level: which places of the picture can show something.  The filter reaches half a texel (of its level) beyond the edge of a texel"""
    L=t.levels(); H,W=L[0].shape[:2]; M=np.zeros((2*H,2*W),bool)
    for l in L[:LEVELS]:
        a=(l[...,3]*l[...,:3].max(-1) if add else l[...,3])>0; h,w=a.shape; q=np.repeat(np.repeat(a,2,0),2,1); q=np.pad(q,1); q=np.any([q[1+y:1+y+2*h,1+x:1+x+2*w] for y in (-1,0,1) for x in (-1,0,1)],0)
        M|=np.repeat(np.repeat(q,H//h,0),W//w,1)
    return M
def line(P,mid,s):
    """highest line below all points (s=1) or lowest above (s=-1), seen at mid: value at 0 and slope"""
    P=sorted((y,s*x) for y,x in P); H=[]
    for q in P:
        while len(H)>1 and (H[-1][0]-H[-2][0])*(q[1]-H[-2][1])-(H[-1][1]-H[-2][1])*(q[0]-H[-2][0])<=0: H.pop()
        H.append(q)
    for a,b in zip(H,H[1:]):
        if a[0]<=mid<=b[0] and b[0]>a[0]: k=(b[1]-a[1])/(b[0]-a[0]); return s*(a[1]-k*a[0]),s*k
def cover(M):
    """-> trapezoids (y0, y1, left at y0, left at y1, right at y0, right at y1) in the steps of mask()"""
    R=np.nonzero(M.any(1))[0]; a,b=int(R[0]),int(R[-1])+1; H,W=M.shape; ext=[(int(np.nonzero(M[y])[0][0]),int(np.nonzero(M[y])[0][-1])+1) if M[y].any() else None for y in range(H)]; best={}
    def band(y0,y1):
        l=[(y+d,ext[y][0]) for y in range(y0,y1) if ext[y] for d in (0,1)]; r=[(y+d,ext[y][1]) for y in range(y0,y1) if ext[y] for d in (0,1)]
        if not l: return 0,None
        m=min(max((y0+y1)/2,min(l)[0]+.25),max(l)[0]-.25); (p,q),(u,v)=line(l,m,1),line(r,m,-1); T=[max(0,p+q*y0),max(0,p+q*y1),min(W,u+v*y0),min(W,u+v*y1)]
        T=(y0,y1,min(T[0],T[2]),min(T[1],T[3]),max(T[0],T[2]),max(T[1],T[3])); return (y1-y0)*(T[4]-T[2]+T[5]-T[3])/2,T
    B={(i,j):band(i,j) for i in range(a,b) for j in range(i+1,b+1)}
    C={(0,a):(0,[])}
    for n in range(BANDS):
        for j in range(a+1,b+1): C[n+1,j]=min(((C[n,i][0]+B[i,j][0]+W*.25,C[n,i][1]+[B[i,j][1]]) for i in range(a,j) if (n,i) in C),key=lambda x:x[0],default=(1e9,[]))      # a quarter of a row for every band more
    return [t for t in min((C[n,b] for n in range(1,BANDS+1)),key=lambda x:x[0])[1] if t]
def clip(P,n,c):
    """keep n . (u, v) <= c;  P: barycentric rows with u v behind"""
    o=[]; d=[float(q[3:5]@n)-c for q in P]
    for i in range(len(P)):
        j=(i+1)%len(P)
        if d[i]<=1e-9: o.append(P[i])
        if (d[i]<-1e-9 and d[j]>1e-9) or (d[i]>1e-9 and d[j]<-1e-9): o.append(P[i]+(P[j]-P[i])*(d[i]/(d[i]-d[j])))
    return o
def area(P): return abs(sum(P[i][3]*P[i-1][4]-P[i-1][3]*P[i][4] for i in range(len(P))))/2 if len(P)>2 else 0
def run(src,dst):
    p=Pack(src); out=[]; done=[0,0,0.,0.]; cov={}
    for i in range(p.nc):
        M,K,V,n=p.chunk(i); nK=[]; nV=[]; nM=[]; at=0
        for k,m in enumerate(M):
            a=int(m["fv"]); m=m.copy(); ks=[x.copy() for x in K[m["fc"]:m["fc"]+m["nc"]]]; v=V[a:a+sum(int(x["nv"]) for x in ks)]; tsp=int(m["tsp"]); t=p.tex[int(m["tex"])] if m["fl"]&2 else None
            if k>=n[0]+n[1] and t is not None and tsp>>26 in (4<<3|5,4<<3|1) and not tsp&3<<17:
                q=(int(m["tex"]),tsp>>26&7); tw,th=2*t.w,2*t.h; s=np.array([2.**m["ue"]*tw,2.**m["ve"]*th]); o=0; vv=[]
                if q not in cov: x=mask(t,q[1]==1); cov[q]=cover(x) if x.any() and x.mean()<1-GAIN else None
                for x in ks:
                    w=v[o:o+int(x["nv"])]; o+=len(w); S=[]
                    for b,e in strips(w["cmd"]):
                        z=w[b:e]; new=[]; was=now=0
                        for j in range(e-b-2) if cov[q] else ():
                            T=z[[j+1,j,j+2] if j&1 else [j,j+1,j+2]]; uv=T["uv"]*s; f=np.floor((uv.min(0)+uv.max(0))/2/[tw,th])*[tw,th]; uv=uv-f
                            if (uv.min(0)<[-.05*tw,-.05*th]).any() or (uv.max(0)>[1.05*tw,1.05*th]).any(): new=None; break
                            Q=[np.r_[np.eye(3)[c],uv[c]] for c in range(3)]; was+=area(Q)
                            for y0,y1,l0,l1,r0,r1 in cov[q]:
                                h=y1-y0; P=clip(Q,np.array([0,-1.]),-y0); P=clip(P,np.array([0,1.]),y1); P=clip(P,np.array([-1,(l1-l0)/h]),-l0+(l1-l0)/h*y0); P=clip(P,np.array([1,-(r1-r0)/h]),r0-(r1-r0)/h*y0); P=[c for c,d in zip(P,P[-1:]+P[:-1]) if np.abs(c-d).max()>1e-6]
                                if area(P)<2: continue
                                now+=area(P); B=np.array([c[:3] for c in P]); r=np.zeros(len(P),VTX); r["p"]=np.round(B@T["p"].astype(float)); r["uv"]=np.round(B@T["uv"].astype(float)); C=np.stack([T["argb"]>>g&255 for g in (24,16,8,0)],1).astype(float); C=np.round(B@C).astype(np.uint32)
                                r["argb"]=C[:,0]<<24|C[:,1]<<16|C[:,2]<<8|C[:,3]; g=[0]; lo,hi=1,len(P)-1       # convex polygon -> strip that turns the same way
                                while lo<=hi:
                                    g.append(lo); lo+=1
                                    if lo<=hi: g.append(hi); hi-=1
                                r=r[g]; r["cmd"]=0xE000; r["cmd"][-1]=0xF000; new.append(r)
                        if new and now<was*(1-GAIN): S+=new; done[0]+=e-b-2; done[1]+=sum(len(c)-2 for c in new); done[2]+=was; done[3]+=now
                        else: S.append(z)
                    r=np.concatenate(S)
                    if len(r)!=len(w): c,g=sphere(r); x["c"]=c; x["r"]=g; x["nv"]=len(r)
                    vv.append(r)
                v=np.concatenate(vv)
            m["fv"]=at; m["fc"]=len(nK); at+=len(v); nM.append(m); nK+=ks; nV.append(v)
        out.append((np.array(nM,MESH),np.array(nK,CL),np.concatenate(nV),tuple(n)))
    save(p,dst,out); print(os.path.basename(src),"triangles cut:",done[0],"->",done[1],"; part of their area left: %.0f%%"%(100*done[3]/max(done[2],1)))
if __name__=="__main__": run(*sys.argv[1:3])
