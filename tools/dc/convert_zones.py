"""The original game's own lists of visible objects -> build/data/{ac,lv,sa}.zon  (docs/SPEED.md)
Original: the zone that holds the camera (0x2E2E0 with 0x21A1A0; none = the last one stays) selects two lists of objects, and only those are drawn (0x2CD90 AC, 0x2CF20 LV, 0x2D040 SA -> 0x2C420).
AC leaves out objects whose centre is more than 1400 (zones 10 to 32: 2000) above or below the car (0x2C4B4; here the camera, therefore 30 more).
Objects of the special lists (under the ground: AC 0x1C0ECC 0x1C0EE4, SA 0x1C2138 0x1C21EC) depend on more than the zone; here they, and objects in no list, are always allowed.
File: "CTZN", u32 zones, objects, words per zone; zones * 8 f32 (x, z of four corners); grid: f32 x0, z0, dx, dz, 100 u32 (first number in the list below), i16 zone numbers, each cell ends with -1, padded to 4; zones f32: largest difference in height between camera and object centre; bits: zones * words u32
usage: convert_zones.py OUTDIR [ac lv sa]"""
import os,sys,struct,numpy as np
ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
if not os.path.exists(os.path.join(ROOT,'extracted')): ROOT=r'G:\Crazy Taxi 3'
sys.path.insert(0,os.path.join(ROOT,'tools'))
from xbe import XBE
CITY={'ac':(285,0x17ddc8,0x1c2ad0,(0x1c05e0,0x1c0a58),((0x1c0ecc,6),(0x1c0ee4,4)),0x2da90),'lv':(365,0x181bd8,0x1c3108,(0x1c0ef8,0x1c14b0),(),0x2da2a),'sa':(218,0x1860c8,0x1c3850,(0x1c1a68,0x1c1dd0),((0x1c2138,45),(0x1c21ec,11)),0x2d9ad)}
def tables(x,c):
    n,quad,grid,main,extra,code=CITY[c]; U=lambda a,k=1: struct.unpack_from('<%dI'%k,x.d,x.off(a))
    def lst(p):
        r=[]
        while True:
            v=U(p+4*len(r))[0]
            if v==0xffffffff: return r
            assert v>>24==1 and len(r)<1000,hex(v); r.append(v&0xffffff)
    Q=np.frombuffer(x.d,'<f4',8*n,x.off(quad)).reshape(n,4,2); L=[set() for _ in range(n)]
    for t in main:
        for z,p in enumerate(U(t,n)): L[z]|=set(lst(p))
    S=set().union(*[lst(p) for t,k in extra for p in U(t,k)]) if extra else set()
    # mov dword ptr [0x223558], x0 ; [0x223588], z0 ; [0x223594], dx ; [0x22359c], dz : ten bytes each
    o=x.off(code); g=[struct.unpack_from('<f',x.d,o+10*k+6)[0] for k in range(4)]; assert [struct.unpack_from('<I',x.d,o+10*k+2)[0] for k in range(4)]==[0x223558,0x223588,0x223594,0x22359c]
    cells=[]
    for p in U(grid,100):
        r=[]
        while (v:=struct.unpack_from('<h',x.d,x.off(p)+2*len(r))[0])>=0: r.append(v)
        cells.append(r)
    return Q,L,S,g,cells
def main(out,names):
    x=XBE(os.path.join(ROOT,'extracted','default.xbe')); os.makedirs(out,exist_ok=True)
    for c in names or CITY:
        Q,L,S,g,cells=tables(x,c); b=open(f'{ROOT}/build/data/v2/{c}.pak','rb').read(40); nobj=struct.unpack_from('<I',b,16)[0]; n=len(Q); w=(nobj+31)//32
        free=set(range(nobj))-set().union(*L)|S; B=np.zeros((n,w),'<u4'); assert max(max(l) for l in L)<nobj
        for z in range(n):
            for i in L[z]|free: B[z,i>>5]|=np.uint32(1<<(i&31))
        first,li=[],[]
        for r in cells: first.append(len(li)); li+=r+[-1]
        li+=[-1]*(len(li)&1); d=struct.pack('<4s3I',b'CTZN',n,nobj,w)+Q.tobytes()+struct.pack('<4f',*g)+struct.pack('<101I',*first,len(li))+struct.pack('<%dh'%len(li),*li)+np.array([1e9 if c!='ac' else 2030. if 10<=z<=32 else 1430. for z in range(n)],'<f4').tobytes()+B.tobytes()
        open(os.path.join(out,c+'.zon'),'wb').write(d); print(c,'zones',n,'objects',nobj,'always allowed',len(free),'allowed per zone mean %.0f max %d'%(np.mean([len(l|free) for l in L]),max(len(l|free) for l in L)),'grid',[round(v,1) for v in g],'bytes',len(d))
if __name__=='__main__': main(sys.argv[1],sys.argv[2:])
