"""Movies of adx0.afs (17-32: MPEG-1 / Sofdec, 33-34: GXMV) -> .ctm for src/dc/movie.c.  Format: docs/MOVIE.md
usage: convert_movie.py [all | full | screens | ID ...] [--rate 500] [--size 640x448] [--procs 6] [--out DIR] [--no-check]
Needs numpy, pillow, gcc (the encoder below is compiled to a DLL at run time) and an ffmpeg with the mpeg1video decoder.
Every file is decoded again by a separate decoder in this script and compared with the source; results go to OUT/report.json."""
import sys, os, struct, math, json, ctypes, subprocess, tempfile, hashlib, argparse, shutil
from multiprocessing import Pool
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
AFS = os.path.join(ROOT, "extracted/Media/ADX/adx0.afs")
NAME = {17: "load", 18: "logo", 19: "logo2", 20: "title", 21: "lv", 22: "lv1", 23: "lv2", 24: "lv3", 25: "sa1", 26: "sa2", 27: "sa3", 28: "sa", 29: "ac", 30: "ac1", 31: "ac2", 32: "ac3", 33: "scr_lv", 34: "scr_sa"}
NDICT, SEC = 512, 2048
RING = 1024 * 1024                  # must not be larger than MOVIE_RING in movie.c

C = r"""
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef _WIN32
#define X __declspec(dllexport)
#else
#define X
#endif
typedef float f32; typedef uint8_t u8;
/* 8 numbers per 2x2 texels: Y of left-top, left-bottom, right-top, right-bottom, then U,V of the upper and of the lower row */
static const f32 W[8]={3,3,3,3, 3.07f,2.36f, 3.07f,2.36f};     /* squared error of R+G+B; chroma counts half */
static f32 SW[8];
static uint32_t rs=1; static uint32_t rnd(void){rs^=rs<<13;rs^=rs>>17;rs^=rs<<5;return rs;}
static u8 c8(f32 v){int i=(int)lrintf(v);return i<0?0:i>255?255:i;}
/* order: position (in 2x2 cells) of every cell to be coded, 4 per 4x4 block */
X void prep(const u8*rgb,int w,const int32_t*order,int cells,u8*out){
  for(int i=0;i<cells;i++,out+=8){int x=order[2*i]*2,y=order[2*i+1]*2; f32 q[8]={0};
    for(int r=0;r<2;r++){const u8*p=rgb+((y+r)*w+x)*3; f32 u=0,v=0;
      for(int c=0;c<2;c++,p+=3){f32 Y=(5*p[0]+10*p[1]+2*p[2])/17.f; q[c*2+r]=Y; u+=(p[2]-Y)/1.71875f; v+=(p[0]-Y)/1.375f;}
      q[4+2*r]=128+u/2; q[5+2*r]=128+v/2;}
    for(int k=0;k<8;k++)out[k]=c8(q[k]);}}
/* nearest of K centres; c is stored dimension by dimension */
static int nearest(const f32*v,const f32*c,int K,int D,f32*best){f32 d[512] __attribute__((aligned(32))); for(int k=0;k<K;k++)d[k]=0;
  for(int j=0;j<D;j++){f32 a=v[j];const f32*q=c+j*512; for(int k=0;k<K;k++){f32 t=q[k]-a;d[k]+=t*t;}}
  f32 m=d[0];for(int k=1;k<K;k++)m=d[k]<m?d[k]:m; int b=0;while(d[b]!=m)b++; if(best)*best=m; return b;}
static void kmeans(const f32*s,int n,int D,int K,f32*c,int iter,int warm){
  int*lab=malloc(n*4); f32*e=malloc(n*4); double*sum=malloc(sizeof(double)*K*D); int*cnt=malloc(K*4);
  if(!warm)for(int k=0;k<K;k++){const f32*p=s+(size_t)(rnd()%n)*D;for(int j=0;j<D;j++)c[j*512+k]=p[j];}
  for(int it=0;it<iter;it++){memset(sum,0,sizeof(double)*K*D);memset(cnt,0,K*4); double*err=calloc(K,8);
    for(int i=0;i<n;i++){int b=lab[i]=nearest(s+(size_t)i*D,c,K,D,&e[i]);cnt[b]++;err[b]+=e[i];for(int j=0;j<D;j++)sum[b*D+j]+=s[(size_t)i*D+j];}
    for(int k=0;k<K;k++)if(cnt[k])for(int j=0;j<D;j++)c[j*512+k]=(f32)(sum[k*D+j]/cnt[k]);
    if(it<iter-2)for(int k=0;k<K;k++)if(!cnt[k]||err[k]*K*40<0){ /* empty: split the cell with the largest error */
      int b=0;for(int q=1;q<K;q++)if(err[q]>err[b])b=q; if(err[b]<=0)break; f32 m=-1;int far=0; for(int t=0;t<64;t++){int i=rnd()%n;for(int z=0;z<n&&z<4000&&lab[i]!=b;z++)i=(i+1)%n; if(lab[i]==b&&e[i]>m){m=e[i];far=i;}}
      for(int j=0;j<D;j++)c[j*512+k]=s[(size_t)far*D+j]; err[b]*=.25;}
    free(err);}
  free(lab);free(e);free(sum);free(cnt);}
static inline f32 d8(const f32*a,const f32*b){f32 s=0;for(int j=0;j<8;j++){f32 t=a[j]-b[j];s+=t*t;}return s;}
typedef struct{int n,nb;f32*v,*dd,*dr;uint32_t*raw;uint16_t*di;u8 cb[2048];f32 cr[256][8];uint32_t dict[512];}G;
/* one group of n frames sharing one table: trains the tables, finds the best code of every block */
static void dictfit(G*g,const u8*use,int smax,int warm,f32*c){int nb=g->nb*g->n,m=0; f32*s=malloc(sizeof(f32)*32*(smax+1)); int cand=0; for(int i=0;i<nb;i++)cand+=!use||use[i];
  if(cand<64){use=NULL;cand=nb;} double step=cand>smax?(double)cand/smax:1,nx=0; int q=0;
  for(int i=0;i<nb&&m<smax;i++)if(!use||use[i]){if(q>=nx){memcpy(s+32*(size_t)m++,g->v+32*(size_t)i,128);nx+=step;}q++;}
  kmeans(s,m,32,512,c,warm?6:9,warm); free(s);
  static __thread f32 C8[8*512]; for(int k=0;k<256;k++)for(int j=0;j<8;j++)C8[j*512+k]=g->cr[k][j];
  static __thread f32 R[32*512]; for(int k=0;k<512;k++){u8 t[4];for(int p=0;p<4;p++){f32 z[8];for(int j=0;j<8;j++)z[j]=c[(p*8+j)*512+k];t[p]=nearest(z,C8,256,8,NULL);for(int j=0;j<8;j++)R[(p*8+j)*512+k]=g->cr[t[p]][j];}memcpy(&g->dict[k],t,4);}
  for(int i=0;i<nb;i++)g->di[i]=nearest(g->v+32*(size_t)i,R,512,32,&g->dd[i]);}
/* decision for one lambda: writes the block codes and returns the size; mode 0 same, 1/2 table entry, 3 four indices */
static long decide(G*g,f32 lam,u8*mode,uint32_t*cur,double*dist,int*fs){long tot=0;*dist=0;
  for(int f=0;f<g->n;f++){long b=16+(f?0:2048+2048)+(g->nb+3)/4;
    for(int i=0;i<g->nb;i++){size_t k=(size_t)f*g->nb+i; const f32*v=g->v+32*k; f32 best=g->dr[k]+lam*4;int m=3; f32 a=g->dd[k]+lam;if(a<=best){best=a;m=1+(g->di[k]>>8);}
      if(f){u8*t=(u8*)&cur[i];f32 s=0;for(int p=0;p<4&&s<=best;p++)s+=d8(v+p*8,g->cr[t[p]]);if(s<=best){best=s;m=0;}}
      if(m==3){cur[i]=g->raw[k];b+=4;*dist+=g->dr[k];}else if(m){cur[i]=g->dict[g->di[k]];b++;*dist+=g->dd[k];}else *dist+=best; mode[k]=m;}
    b=(b+3)&~3L; fs[f]=b; tot+=b;} return tot;}
/* vec: n*nb*32 bytes. seedcb: 8*512 floats kept between calls (warm start). Returns the bytes written to out; fs = size of each packet */
X long gop(const u8*vec,int n,int nb,f32*seed,int warm,double lammin,long budget,u8*out,int*fs,double*lamout,int fast){
  G g;g.n=n;g.nb=nb;size_t N=(size_t)n*nb; g.v=malloc(N*128);g.dd=malloc(N*4);g.dr=malloc(N*4);g.raw=malloc(N*4);g.di=malloc(N*2);rs=88172645u;
  for(int j=0;j<8;j++)SW[j]=sqrtf(W[j]); for(size_t i=0;i<N*32;i++)g.v[i]=vec[i]*SW[i&7];
  /* cells for the 2x2 table: every changed cell of the group, evenly thinned out */
  int smax=fast?24000:70000,m=0;f32*s=malloc(sizeof(f32)*8*smax);size_t C=N*4;
  size_t live=0;u8*ch=malloc(C);for(size_t i=0;i<C;i++)live+=ch[i]=i<(size_t)nb*4||memcmp(vec+8*i,vec+8*(i-nb*4),8);
  double st=live>(size_t)smax?(double)live/smax:1,nx=0;size_t q=0;for(size_t i=0;i<C&&m<smax;i++)if(ch[i]){if(q>=nx){memcpy(s+8*m++,g.v+8*i,32);nx+=st;}q++;}
  kmeans(s,m,8,256,seed,fast?6:warm?10:16,warm);free(s);free(ch);
  f32 C8[8*512];for(int k=0;k<256;k++){u8 t[8];for(int j=0;j<8;j++){t[j]=c8(seed[j*512+k]/SW[j]);g.cr[k][j]=C8[j*512+k]=t[j]*SW[j];}
    /* texel order of a twiddled YUV422 table entry: left-top, left-bottom, right-top, right-bottom; left texels carry U, right ones V */
    u8*e=g.cb+8*k;e[0]=t[4];e[1]=t[0];e[2]=t[6];e[3]=t[1];e[4]=t[5];e[5]=t[2];e[6]=t[7];e[7]=t[3];}
  for(size_t i=0;i<N;i++){u8 t[4];f32 d=0,e;for(int p=0;p<4;p++){t[p]=nearest(g.v+32*i+8*p,C8,256,8,&e);d+=e;}memcpy(&g.raw[i],t,4);g.dr[i]=d;}
  f32*dc=malloc(sizeof(f32)*32*512);u8*mode=malloc(N),*use=malloc(N);uint32_t*cur=calloc(nb,4);double dist;int cap=fast?12000:36000;
  dictfit(&g,NULL,cap,0,dc);
  double lam=lammin;long tot=0; for(int round=0;;round++){
    lam=lammin;tot=decide(&g,lam,mode,cur,&dist,fs);
    if(tot>budget){double lo=log(lammin+1),hi=log(3e5);for(int k=0;k<9;k++){double md=(lo+hi)/2;tot=decide(&g,exp(md),mode,cur,&dist,fs);if(tot>budget)lo=md;else hi=md;}lam=exp(hi);tot=decide(&g,lam,mode,cur,&dist,fs);}
    if(round==(fast?0:1))break;
    for(size_t i=0;i<N;i++)use[i]=mode[i]==1||mode[i]==2;dictfit(&g,use,cap,1,dc);}
  u8*o=out;for(int f=0;f<n;f++){size_t k0=(size_t)f*nb;uint32_t nr=0,nd=0;for(int i=0;i<nb;i++){nr+=mode[k0+i]==3;nd+=mode[k0+i]==1||mode[k0+i]==2;}
    uint32_t h[4]={fs[f],f?0:1,nr,nd};u8*b=o;memcpy(o,h,16);o+=16;if(!f){memcpy(o,g.cb,2048);memcpy(o+2048,g.dict,2048);o+=4096;}
    for(int i=0;i<nb;i++)if(mode[k0+i]==3){memcpy(o,&g.raw[k0+i],4);o+=4;}
    for(int i=0;i<nb;i+=4){int c=0;for(int j=0;j<4&&i+j<nb;j++)c|=mode[k0+i+j]<<(2*j);*o++=c;}
    for(int i=0;i<nb;i++)if(mode[k0+i]==1||mode[k0+i]==2)*o++=g.di[k0+i]&255;
    while((o-b)&3)*o++=0; if(o-b!=fs[f])return -1;}
  *lamout=lam;free(g.v);free(g.dd);free(g.dr);free(g.raw);free(g.di);free(dc);free(mode);free(use);free(cur);return o-out;}
"""
_L = None
def lib():
    global _L
    if _L is None:
        p = os.path.join(tempfile.gettempdir(), "ct3movie_%s.dll" % hashlib.md5(C.encode()).hexdigest()[:10])
        if not os.path.exists(p):
            q = p + ".%d" % os.getpid(); open(q + ".c", "w").write(C); env = dict(os.environ)
            gcc = "C:/msys64/ucrt64/bin/gcc.exe" if os.path.exists("C:/msys64/ucrt64/bin/gcc.exe") else "gcc"; env["PATH"] = os.path.dirname(gcc) + os.pathsep + env["PATH"]
            subprocess.run([gcc, "-O3", "-march=x86-64-v3", "-ffast-math", "-shared", "-static", "-o", q, q + ".c", "-lm"], check=True, env=env)
            try: os.replace(q, p)
            except OSError: pass
            os.remove(q + ".c")
        _L = ctypes.CDLL(p); vp, ci, db, lg = ctypes.c_void_p, ctypes.c_int, ctypes.c_double, ctypes.c_long
        _L.prep.argtypes = [vp, ci, vp, ci, vp]; _L.gop.argtypes = [vp, ci, ci, vp, ci, db, lg, vp, vp, vp, ci]; _L.gop.restype = lg
    return _L
def ptr(a): return a.ctypes.data_as(ctypes.c_void_p)

def order(w, h, tw, th):
    """cells (2x2 texels) in the order of the texture's memory, only those inside w x h; and their positions in memory"""
    s = min(tw, th) // 2; n = tw * th // 4; a = np.arange(n); x = np.zeros(n, int); y = np.zeros(n, int); r = a % (s * s)
    for b in range(int(math.log2(s))): y |= (r >> (2 * b) & 1) << b; x |= (r >> (2 * b + 1) & 1) << b
    if tw > th: x += a // (s * s) * s
    else: y += a // (s * s) * s
    k = (x < w // 2) & (y < h // 2); return np.stack([x[k], y[k]], 1).astype(np.int32), np.nonzero(k)[0]
def pot(v): return 1 << (v - 1).bit_length()

def entry(i):
    with open(AFS, "rb") as f:
        f.seek(8 + 8 * i); o, s = struct.unpack("<II", f.read(8)); f.seek(o); return f.read(s)
def dxt1(b, w, h):
    b = np.frombuffer(b, np.uint8).reshape(-1, 8); c = b[:, :4].copy().view("<u2").astype(int); ix = b[:, 4:].copy().view("<u4")[:, 0]
    ex = lambda v: np.stack([(v >> 11 & 31) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31], -1); p0, p1 = ex(c[:, 0]), ex(c[:, 1]); op = (c[:, 0] > c[:, 1])[:, None]
    P = np.stack([p0, p1, np.where(op, (2 * p0 + p1) // 3, (p0 + p1) // 2), np.where(op, (p0 + 2 * p1) // 3, 0)], 1); i = np.stack([ix >> (2 * k) & 3 for k in range(16)], 1)
    return np.take_along_axis(P, i[..., None], 1).reshape(h // 4, w // 4, 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(h, w, 3).astype(np.uint8)
def frames(i, d, w, h, tmp, limit=0):
    """RGB frames of w x h"""
    if d[:4] == b"GXMV":
        W, H, sz, n = struct.unpack_from("<HHIH", d, 4); assert (w, h) == (W, H)
        for k in range(n): yield dxt1(d[2048 + k * sz:2048 + (k + 1) * sz], W, H)
        return
    vf = "scale=%d:%d:flags=lanczos+accurate_rnd+full_chroma_int:in_color_matrix=bt601:in_range=tv:out_range=pc,format=rgb24" % (w, h)
    p = subprocess.Popen(["ffmpeg", "-v", "fatal", "-threads", "1", "-i", tmp, "-map", "0:v:0", "-fps_mode", "passthrough", "-vf", vf, *(["-frames:v", str(limit)] if limit else []), "-f", "rawvideo", "-"], stdout=subprocess.PIPE)
    while True:
        b = p.stdout.read(w * h * 3)
        if len(b) < w * h * 3: break
        yield np.frombuffer(b, np.uint8).reshape(h, w, 3)
    p.wait(); assert p.returncode == 0 and not b
def pes_audio(d):
    """payload of the audio stream 0xC0 of an MPEG-1 system stream"""
    p = 0; o = bytearray(); first = {}
    while p + 4 <= len(d):
        assert d[p:p + 3] == b"\0\0\1", hex(p); c = d[p + 3]
        if c == 0xB9: break
        if c == 0xBA: p += 12; continue
        n = struct.unpack_from(">H", d, p + 4)[0]; b = d[p + 6:p + 6 + n]; p += 6 + n
        if c not in (0xC0, 0xE0): continue
        q = 0
        while b[q] == 0xFF: q += 1
        if b[q] >> 6 == 1: q += 2
        t = b[q] >> 4
        if t in (2, 3):
            pts = (b[q] >> 1 & 7) << 30 | (struct.unpack_from(">H", b, q + 1)[0] >> 1) << 15 | struct.unpack_from(">H", b, q + 3)[0] >> 1; first.setdefault(c, pts); q += 5 if t == 2 else 10
        else: assert b[q] == 0x0F; q += 1
        if c == 0xC0: o += b[q:]
    return bytes(o), first
def audio(d, tmp):
    import convert_audio as A
    b, first = pes_audio(d); pad = b.find(b"(c)CRI"); assert b[:2] == b"\x80\0" and pad > 0
    x, rate, lp, clip = A.adx(b); fn = tmp + ".str"; r = A.stream(fn, [x[:, k] for k in range(x.shape[1])], rate, None, rate); s = open(fn, "rb").read(); os.remove(fn)
    return s, dict(rate=rate, ch=x.shape[1], seconds=len(x) / rate, pts_audio=first.get(0xC0), pts_video=first.get(0xE0), snr=[round(10 * math.log10(max(q["sig"], 1) / max(q["err"], 1)), 1) for q in r["ch"]])

def encode(i, w, h, rate, tmp, lammin, div, fast, limit=0):
    """returns the whole file; rate = bytes per second for sound and picture together"""
    L = lib(); d = entry(i); open(tmp, "wb").write(d) if d[:4] != b"GXMV" else None
    tw, th = pot(w), pot(h); od, _ = order(w, h, tw, th); cells = len(od); nb = cells // 4; od = np.ascontiguousarray(od)
    snd, info = audio(d, tmp) if d[:4] == b"\0\0\1\xba" else (b"", {}); fps = (30000, 1001 * div); T = fps[1] / fps[0]
    vrate = rate                                           # the sound is read before the start and does not use the rate later
    seed = np.zeros((8, 512), np.float32); warm = 0; pk = []; lam = []; keys = []; cap = RING * .5; level = cap * .75   # level: bytes saved so far, at most half of the ring
    def flush(g):
        nonlocal warm, level
        v = np.ascontiguousarray(np.stack(g)); n = len(g); out = np.empty(n * (nb * 5 + 4200) + 64, np.uint8); fs = np.zeros(n, np.int32); lo = ctypes.c_double(); room = vrate * T * n + level * .5
        k = L.gop(ptr(v), n, nb, ptr(seed), warm, lammin, int(room), ptr(out), ptr(fs), ctypes.byref(lo), fast); assert k == fs.sum(); warm = 1; o = 0; keys.append(len(pk)); lam.append(lo.value)
        for f in fs: pk.append(out[o:o + f].tobytes()); o += f
        level = min(cap, level + vrate * T * n - k)
    g = []; acc = 0.0; prev = None; k = -1; ar = np.arange(0, cells, 256)
    for k, fr in enumerate(frames(i, d, w, h, tmp, limit)):
        if k % div: continue
        a = np.empty(cells * 8, np.uint8); fr = np.ascontiguousarray(fr); L.prep(ptr(fr), w, ptr(od), cells, ptr(a)); a = a.reshape(cells, 8); y = a[:, :4].astype(np.int16)
        if prev is not None:
            df = np.abs(y - prev); moved = float((df.max(1) > 12).mean()); dl = np.abs(np.add.reduceat(y.mean(1), ar) - np.add.reduceat(prev.mean(1), ar)) / 256; cut = float(dl.mean()) > 24 and len(g) >= 3; acc += moved
            if cut or acc > 5 or len(g) >= 90: flush(g); g = []; acc = 0.0
        g.append(a); prev = y
    if g: flush(g)
    n = len(pk); body = b"".join(pk); need = 0; got = 0.0
    for q, p in enumerate(pk): need += len(p); got = max(got, need - vrate * T * q)        # bytes that must be there before frame 0 is shown
    ao = SEC; vo = (ao + len(snd) + SEC - 1) // SEC * SEC; mx = max(map(len, pk))
    assert got + mx < RING, (i, got, mx)
    H = struct.pack("<4s4H", b"CTMV", 1, NDICT, w, h) + struct.pack("<2H9I", tw, th, n, fps[0], fps[1], ao if snd else 0, len(snd), vo, len(body), mx, int(got) + 1)
    f = (H.ljust(SEC, b"\0") + snd).ljust(vo, b"\0") + body; f = f.ljust((len(f) + SEC - 1) // SEC * SEC, b"\0")
    rep = dict(id=i, name=NAME[i], size=[w, h], frames=n, fps=round(fps[0] / fps[1], 3), seconds=round(n * T, 2), bytes=len(f), video=len(body), sound=len(snd), prebuffer=int(got) + 1, maxpacket=mx, groups=len(keys), kb_per_s=round(len(body) / n / T / 1000, 1), lam_median=round(float(np.median(lam)), 1), lam_max=round(max(lam), 1), audio=info)
    if snd: rep["av_offset_ms"] = round((info["pts_video"] - info["pts_audio"]) / 90, 1)
    return f, rep

def decode(f, want=None):
    """independent decoder (numpy only): yields RGB frames as the PowerVR shows them, YUV422 table"""
    m, ver, nd, w, h, tw, th, n, fn, fd, ao, al, vo, vl, mx, pre = struct.unpack_from("<4s6H9I", f); assert m == b"CTMV" and ver == 1
    od, at = order(w, h, tw, th); p = vo; idx = np.zeros(tw * th // 4, np.uint8); lay = at.reshape(-1, 4)
    for k in range(n):
        sz, fl, nr, nx = struct.unpack_from("<4I", f, p); q = p + 16
        if fl & 1: cb = np.frombuffer(f, np.uint8, 2048, q).reshape(256, 4, 2).astype(int); dic = np.frombuffer(f, np.uint8, nd * 4, q + 2048).reshape(-1, 4); q += 2048 + nd * 4
        raw = np.frombuffer(f, np.uint8, nr * 4, q).reshape(-1, 4); q += nr * 4; nb = len(lay); c = np.frombuffer(f, np.uint8, (nb + 3) // 4, q); q += len(c); c = np.stack([c >> 2 * j & 3 for j in range(4)], 1).reshape(-1)[:nb]
        dx = np.frombuffer(f, np.uint8, nx, q).astype(int); q += nx; assert p + sz - q in range(4) and (c == 3).sum() == nr and ((c == 1) | (c == 2)).sum() == nx and (not fl & 1 or (c > 0).all())
        idx[lay[c == 3]] = raw; t = (c == 1) | (c == 2); idx[lay[t]] = dic[dx + 256 * (c[t] == 2)]; p += sz
        if want is not None and not want(k): yield None; continue
        e = cb[idx[at]]; Y = e[..., 1]; U = np.stack([e[:, 0, 0], e[:, 1, 0]] * 2, 1) - 128; V = np.stack([e[:, 2, 0], e[:, 3, 0]] * 2, 1) - 128
        px = np.clip(np.stack([Y + V * 11 / 8, Y - U * 11 / 32 - V * 11 / 16, Y + U * 55 / 32], -1), 0, 255).round().astype(np.uint8); o = np.empty((h, w, 3), np.uint8)
        for j, (cx, cy) in enumerate(((0, 0), (0, 1), (1, 0), (1, 1))): o[od[:, 1] * 2 + cy, od[:, 0] * 2 + cx] = px[:, j]
        yield o
    assert p == vo + vl

def check(i, f, w, h, div, tmp, step, prefix=None, limit=0):
    """PSNR against the source at its own size (a smaller picture is enlarged with a bilinear filter first)"""
    from PIL import Image
    d = entry(i); W, H = (128, 128) if d[:4] == b"GXMV" or i == 17 else (640, 448); E = []; Yw = np.array([5, 10, 2]) / 17; ref = (x for k, x in enumerate(frames(i, d, W, H, tmp, limit)) if k % div == 0); q = -1; ey = []; shots = []
    for q, (a, b) in enumerate(zip(ref, decode(f, lambda k: k % step == 0))):
        if b is None: continue
        if (w, h) != (W, H): b = np.asarray(Image.fromarray(b).resize((W, H), Image.BILINEAR))
        e = a.astype(np.float32) - b; E.append(float((e * e).mean())); ey.append(float(((e @ Yw) ** 2).mean()))
        if prefix and len(shots) < 400: shots.append((E[-1], q, a, b)) if len(E) % 4 == 1 else None
    P = lambda e: 10 * np.log10(65025 / np.maximum(e, .05)); E, ey = np.array(E), np.array(ey)
    if prefix:
        s = sorted(shots, key=lambda t: t[0]); pick = sorted({len(s) // 2, len(s) * 9 // 10, len(s) - 1}); Image.fromarray(np.vstack([np.hstack([s[k][2], s[k][3]]) for k in pick])).save(prefix + ".png")
    return dict(psnr_rgb=round(float(P(E.mean())), 2), psnr_y=round(float(P(ey.mean())), 2), psnr_rgb_worst5=round(float(np.quantile(P(E), .05)), 2), psnr_rgb_min=round(float(P(E).min()), 2), compared=len(E))

def job(a):
    i, w, h, rate, out, lammin, div, chk, fast, limit = a; tmp = os.path.join(out, "tmp%d_%d.sfd" % (i, os.getpid()))
    if i in (17, 33, 34): w = h = 128
    f, r = encode(i, w, h, rate * 1000, tmp, lammin, div, fast, limit); r["file"] = NAME[i] + ".ctm"
    if not limit: open(os.path.join(out, r["file"]), "wb").write(f)
    if chk: r.update(check(i, f, w, h, div, tmp, 3 if r["frames"] > 100 else 1, os.path.join(out, "cmp_" + NAME[i]), limit))
    if os.path.exists(tmp): os.remove(tmp)
    return r

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("what", nargs="*", default=["all"]); ap.add_argument("--rate", type=float, default=500, help="KB per second (1000 bytes)"); ap.add_argument("--size", default="640x448")
    ap.add_argument("--lam", type=float, default=60, help="smallest lambda = best quality that is asked for"); ap.add_argument("--procs", type=int, default=6); ap.add_argument("--out", default=os.path.join(ROOT, "build/work_movie/out")); ap.add_argument("--no-check", action="store_true"); ap.add_argument("--fast", action="store_true"); ap.add_argument("--limit", type=int, default=0, help="only the first N frames, nothing is written")
    a = ap.parse_args(); S = {"full": list(range(17, 33)), "screens": [33, 34], "all": list(range(17, 35))}; ids = sorted({j for x in a.what for j in (S[x] if x in S else [int(x)])}); w, h = map(int, a.size.split("x")); assert w % 8 == 0 and h % 16 == 0
    assert shutil.which("ffmpeg"), "ffmpeg not found"; os.makedirs(a.out, exist_ok=True); lib(); J = [(i, w, h, 40 if i >= 33 else a.rate, a.out, a.lam, 2 if i >= 33 else 1, not a.no_check, int(a.fast), a.limit) for i in sorted(ids, key=lambda i: -(i in (21, 28, 29)))]
    R = []
    with Pool(min(a.procs, len(J))) as p:
        for r in p.imap_unordered(job, J): R.append(r); print({k: v for k, v in r.items() if k not in ("audio",)}, flush=True)
    if a.limit: raise SystemExit
    fn = os.path.join(a.out, "report.json"); old = {r["id"]: r for r in json.load(open(fn))} if os.path.exists(fn) else {}; old.update({r["id"]: r for r in R}); R = [old[k] for k in sorted(old)]; json.dump(R, open(fn, "w"), indent=1)
    print("total", len(R), "files", sum(r["bytes"] for r in R), "bytes", round(sum(r["seconds"] for r in R), 1), "s")
