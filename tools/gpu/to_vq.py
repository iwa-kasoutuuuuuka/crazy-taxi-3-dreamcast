"""to_vq.py IN.pak OUT.pak NUMBER,NUMBER.. | all [--add]   16 bit textures of a pack (version 1 or 2, also .prp) -> VQ.
Alpha is kept (it weighs more than the colour).  --add: pictures that are added times their alpha (flames).  Why: 64 x 64 texels in 16 bits do not fit into the texture cache of the chip (1 KB), the indices
of a VQ picture do; without mip levels that is a factor of 5 in time.  It also saves VRAM."""
import os, sys; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from ctpk import *
def run(src,dst,which,add=False):
    p=Pack(src); a=sum(len(t.data) for t in p.tex)
    for i in range(p.nt) if which=="all" else map(int,which.split(",")):
        t=p.tex[i]
        if t.vq or t.w<64: continue
        L=t.levels(); p.tex[i],b=retex(t,L,t.fmt,True,add); print(os.path.basename(src),i,t.name(),len(t.data),"->",len(p.tex[i].data),"PSNR %.1f dB, mean alpha error %.4f"%(psnr(L[0],b[0]),np.abs(L[0][...,3]-b[0][...,3]).mean()))
    save(p,dst); print("textures",a,"->",sum(len(t.data) for t in p.tex))
if __name__=="__main__": run(*sys.argv[1:4],"--add" in sys.argv)
