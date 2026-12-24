"""few_codes.py IN.pak OUT.pak NUMBER:ENTRIES,...   VQ textures get a smaller code table.
The chip keeps 64 entries of the table (8 bytes each) and fetches the others anew: a picture that is drawn smaller than it is, without mip levels, asks for another entry at every other pixel.  With at most
64 entries nothing is fetched twice.  The table is filled from its end, and the unused start is left out of the file and of the VRAM as far as whole 512 bytes go, but not
in a .sky: scenery.c takes the address of the picture as that of the whole table.  Alpha is kept.  docs/GPU.md"""
import os, sys; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from ctpk import *
def fewer(t,n,cut=True):
    L=t.levels(); q,_=retex(t,L,t.fmt,True,n=n); cb=np.frombuffer(q.data,"<u2",1024).reshape(256,4); ix=np.frombuffer(q.data,np.uint8,offset=2048); used=np.unique(ix); s=256-len(used); new=np.zeros_like(cb); new[s:]=cb[used]
    q.cut=s*8//512*512 if cut else 0; q.data=(new.tobytes()+(np.searchsorted(used,ix)+s).astype(np.uint8).tobytes())[q.cut:]; q.adj=t.adj; q.tcw=t.tcw; return L,q,len(used)
def run(src,dst,what):
    p=Pack(src)
    for w in what.split(","):
        i,n=map(int,w.split(":")); t=p.tex[i]; assert t.vq; L,q,k=fewer(t,n,not src.endswith((".sky",".sky.in"))); l=q.levels()
        print(os.path.basename(src),i,t.name(),"entries",k,"bytes",len(t.data),"->",len(q.data),"PSNR %.1f dB, texels with other alpha %d"%(psnr(L[0],l[0]),(np.abs(L[0][...,3]-l[0][...,3])>.01).sum())); p.tex[i]=q
    save(p,dst)
if __name__=="__main__": run(*sys.argv[1:4])
