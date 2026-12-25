"""Which way does the original's arrow (0x59180) point? Runs its x86 code for targets ahead, left, right and behind and prints where the tip lies seen from the camera. usage: arrow_check.py [OUT.png]
The port turned it by half a turn up to the 13th set: src/dc/ui.c draw_arrow."""
import sys, os, math; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ui_emu import *; import ui_emu as U
hooks[0x587d0]=lambda a: r.__setitem__(0,0) or 0
def view(h,pitch=0.15):
    f=np.array([math.sin(h)*math.cos(pitch),-math.sin(pitch),math.cos(h)*math.cos(pitch)]); s=np.cross(f,[0,1,0]); s/=np.linalg.norm(s); u=np.cross(s,f)
    M=np.eye(4); M[:3,0]=s; M[:3,1]=u; M[:3,2]=-f; return M           # world -> camera, row vectors, camera looks along -z
vb,ob,_=bank("00"); P=np.concatenate([gxmd.field(vb[m["vb"]],"pos").astype(float) for m in ob[164]["meshes"]]); I=np.unique(np.concatenate([np.array(gxmd.tris(m)).ravel() for m in ob[164]["meshes"]])); P=gxmd.field(vb[ob[164]["meshes"][0]["vb"]],"pos").astype(float)[I]; tip=P[P[:,2].argmin()]; print("model tip",tip.round(3),"other end z",P[:,2].max().round(3))
fbs=[]
for cam in (0,50,200):
  for rel,name in ((0,"ahead"),(60,"left"),(-60,"right"),(180,"behind")):
    start(); S4(0x1cb4c8,1); S4(0x2bb320,0); V=view(math.radians(cam)); put(0x8b0000+0x105590,V)
    t=int((cam+rel)/360*65536)&0xffff; st.clear(); flush()
    b=0x8a0000+0xf000; mem[b:b+64]=bytes(64)
    call(0x59180,t,up("<I",pk("<f",3000.0))[0],0); L=[o for o in log if o["id"]==164]
    if not L: print("nothing",cam,name,len(log)); continue
    M=L[0]["world"]; q=tip@M[:3,:3]; print(f"camera {cam:3d}  target {name:6s} tip in camera space x {q[0]:+.3f} (+ = right) z {q[2]:+.3f} (- = away)  at",M[3,:3].round(2))
    if cam==50: fb=np.zeros((480,640,4)); fb[...,:3]=(.35,.45,.55); draw3d(fb,np.zeros((480,640)),L[0]); fbs.append(show(fb).crop((200,0,440,150)))
o=Image.new("RGB",(960,150)); [o.paste(i,(240*k,0)) for k,i in enumerate(fbs)]; len(sys.argv) > 1 and o.save(sys.argv[1])
