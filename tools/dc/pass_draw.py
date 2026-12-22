"""Draws the scenes written by pass_test (DUMP) with the car, from the files in build/data/pass. usage: pass_draw.py OUT.png DUMP.txt..  -> build/work_pass"""
import sys,re,struct,os; import numpy as np, chars_draw as D
R=D.ROOT+"/"
class Pak(D.Pak):
    def texture(s,i):
        o=s.to+32*i; off,sz,tcw,r0=struct.unpack_from("<4I",s.d,o); w,h=struct.unpack_from("<2H",s.d,o+16); t=D.texture(bytes(r0)+s.d[s.td+off:s.td+off+sz],tcw,w,h); return t[0] if isinstance(t,(list,tuple)) else t
P={}
def pak(n):
    if n not in P: P[n]=Pak(open(R+("build/data/pass/%s.pak"%n if n!="car" else "build/data/car.pak"),"rb").read())
    return P[n]
car=pak("car"); k=[c[0] for c in car.ch].index(0x7001); dr=D.Draw(520,380); cells=[]
for f in sys.argv[2:]:
    for b in open(f).read().split("F ")[1:]:
        L=b.splitlines(); C=np.array(list(map(float,L[1].split()[1:]))).reshape(4,3); its=[]; pts=[]
        for l in L[2:]:
            q=l.split(); m=np.array(list(map(float,q[3:]))).reshape(4,3); m=(m-np.array([[0]*3]*3+[C[3]]))@C[:3].T; its.append((pak(q[1]),int(q[2]),m)); pts.append(m[3])
        near=[i for i in its if np.abs(i[2][3]).max()<90] or its; pts=np.array([i[2][3] for i in near]); body=(car,k,np.r_[np.eye(3)*car.ch[k][2],[car.ch[k][1]]])
        box=np.r_[pts-4,pts+4,[[-8,0,-14],[8,8,14]]]; t=L[0].split()[0]; yaw=215 if t in("ride","angry","board") else 30
        cells.append((dr.cell(near+[body],yaw,25 if t=="ride" else 14,box),"%s %s"%(os.path.basename(f),L[0])))
from PIL import Image
D.PRE=R+"build/work_pass"; D.sheet(cells,4,sys.argv[1]); print(len(cells))
