"""glass_sum.py IN.pak OUT.pak   Crazy X 2-H: the sum of picture and colour of the glass walls, without a second layer.
On these walls the original shows picture + vertex colour (stage operation 3 = add, 4 = a + b - a * b), blended with the alpha of the vertex.  tools/look/convert_fix.py draws that as two layers,
which was too slow for 2-H, so the pack has picture * colour: almost black.  The PVR2 can add in one pass with the offset colour: shown = picture * base + offset.  The meshes get the flag CTPK2_SUM,
citydraw.c then sends the colour of the vertex as the offset (reserved 1: base = 1 - colour, which makes a + b - a * b).  Run before solid_faces.py."""
import os, sys; HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,HERE)
from ctpk import *
OP={100:3,104:4}; SUM=128                                # number in bank19.art -> operation (stages() of tools/look/orig.py)
def run(src,dst):
    p=Pack(src); out=[]; k_=0
    for i in range(p.nc):
        M,K,V,n=p.chunk(i); M=M.copy()
        for k in range(n[0]+n[1],len(M)):
            if M["fl"][k]&2 and p.tex[int(M["tex"][k])].src in OP and int(M["tsp"][k])>>26==(4<<3|5): M["fl"][k]|=SUM; M["res"][k]=OP[p.tex[int(M["tex"][k])].src]-3; k_+=1
        out.append((M,K,V,n))
    save(p,dst,out); print("meshes",k_)
if __name__=="__main__": run(*sys.argv[1:3])
