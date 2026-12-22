"""ADX music, Xbox IMA ADPCM / PCM16 effects and DTPK engine sounds -> AICA 4-bit ADPCM (build/data/audio).
usage: convert_audio.py [music|se|voice|engine|all] [--leak] [--rate 44100] [--procs 6] [--out DIR]
Needs numpy and gcc (the encoder/decoder/resampler below is C, compiled to a DLL at run time).
File formats: docs/AUDIO.md. Per-sound measurements go to OUT/report_*.json."""
import sys, os, struct, math, json, glob, ctypes, subprocess, tempfile, hashlib, argparse
from multiprocessing import Pool
import numpy as np
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SE, AFS = os.path.join(ROOT, "extracted/Media/SE"), os.path.join(ROOT, "extracted/Media/ADX/adx0.afs")
MAXS, FRAME = 65532, 4096          # AICA end address is 16 bits; samples per music frame (2048 bytes per channel)
PREROLL = 128
LEAK = 0                           # decoder model the files are encoded for (--leak): 0 predictor kept, 1 predictor*254/256 per sample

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
static const int SC[8]={230,230,230,230,307,409,512,614};
static inline int cl(int v,int a,int b){return v<a?a:v>b?b:v;}
static inline void st(int n,int*h,int*s,int leak){if(leak)*h=*h*254/256; int d=((1+2*(n&7))**s)>>3; if(d>32767)d=32767; *h=cl(n&8?*h-d:*h+d,-32768,32767); *s=cl((*s*SC[n&7])>>8,127,24576);}
/* leak=0: predictor kept as is; leak=1: predictor*254/256 before every sample (KOS wav2adpcm decoder) */
X void aica_dec(const uint8_t*in,int64_t n,int16_t*out,int*h,int*s,int leak){
  for(int64_t i=0;i<n;i++){int c=(in[i>>1]>>((i&1)*4))&15; st(c,h,s,leak); out[i]=*h;}}
/* decoders disagree on whether a difference is limited to 32767 (KOS yes, ffmpeg no): the encoder never uses such a code */
#define BIG(q,s) ((((1+2*(q))*(s))>>3)>32767)
/* Beam search. State (h,s) in/out. target!=0: also steer the last samples so that the final state equals (th,ts). */
typedef struct{int h,s;double c;uint32_t p;uint8_t n;}N;
static int cmp(const void*a,const void*b){double x=((const N*)a)->c,y=((const N*)b)->c;return x<y?-1:x>y;}
/* R[k][v]: from step size v the size ts can be reached in exactly k samples */
#define BK 30
static uint8_t*reach(int ts){uint8_t*R=calloc(BK,24577); R[ts]=1; for(int k=1;k<BK;k++)for(int v=127;v<=24576;v++)for(int q=3;q<8;q++)if(R[(k-1)*24577+cl((v*SC[q])>>8,127,24576)]){R[k*24577+v]=1;break;} return R;}
static void run(const int16_t*x,int n,uint8_t*nib,int*h,int*s,int W,int leak,int target,int th,int ts){
  int CN=W*(target?16:6); N*cur=malloc(sizeof(N)*(CN+1)),*nx=malloc(sizeof(N)*(CN+1)); uint32_t*par=malloc(sizeof(uint32_t)*(size_t)n*W); uint8_t*pn=malloc((size_t)n*W);
  int hs=1; while(hs<CN*4)hs<<=1; int*ht=malloc(sizeof(int)*hs); uint32_t*stamp=calloc(hs,4); int m=1; uint8_t*R=target?reach(ts):0; cur[0].h=*h;cur[0].s=*s;cur[0].c=0;
  for(int i=0;i<n;i++){ int k=0,filt=R&&n-1-i<BK;
    again: for(int j=0;j<m;j++){ int e=x[i]-(leak?cur[j].h*254/256:cur[j].h),a=abs(e),q=cl((a<<2)/cur[j].s,0,7),sg=e<0?8:0,c[16],cn=0; while(BIG(q,cur[j].s))q--;
      if(target)for(cn=0;cn<16;cn++)c[cn]=cn; else{c[cn++]=q|sg; if(q>0)c[cn++]=(q-1)|sg; if(q<7)c[cn++]=(q+1)|sg; if(q==0)c[cn++]=sg^8; if(q<6)c[cn++]=(q+2)|sg;}
      for(int t=0;t<cn;t++){ N o; o.h=cur[j].h;o.s=cur[j].s; if(BIG(c[t]&7,o.s))continue; st(c[t],&o.h,&o.s,leak); if(filt&&!R[(n-1-i)*24577+o.s])continue; double d=x[i]-o.h; o.c=cur[j].c+d*d; o.p=j; o.n=c[t];
        uint32_t z=((uint32_t)o.h*2654435761u^(uint32_t)o.s*40503u); z=(z^(z>>15))&(hs-1);
        while(stamp[z]==(uint32_t)i+1&&(nx[ht[z]].h!=o.h||nx[ht[z]].s!=o.s))z=(z+1)&(hs-1);
        if(stamp[z]==(uint32_t)i+1){if(o.c<nx[ht[z]].c)nx[ht[z]]=o;} else{stamp[z]=i+1;ht[z]=k;nx[k++]=o;} } }
    if(!k){filt=0; goto again;} /* no state can reach ts any more or yet: take this step unfiltered */
    if(target&&i==n-1){ /* exact state first, then the nearest one */
      for(int j=0;j<k;j++){double r=log((double)nx[j].s/ts),d=nx[j].h-th; if(nx[j].s!=ts||nx[j].h!=th)nx[j].c+=1e12+r*r*1e12+d*d*1e7;} }
    if(k>W){ if(W<=32){for(int a=0;a<W;a++){int b=a;for(int j=a+1;j<k;j++)if(nx[j].c<nx[b].c)b=j; N t=nx[a];nx[a]=nx[b];nx[b]=t;}} else qsort(nx,k,sizeof(N),cmp); k=W; }
    for(int j=0;j<k;j++){par[(size_t)i*W+j]=nx[j].p;pn[(size_t)i*W+j]=nx[j].n;} N*t=cur;cur=nx;nx=t;m=k; }
  int b=0; for(int j=1;j<m;j++)if(cur[j].c<cur[b].c)b=j; *h=cur[b].h;*s=cur[b].s;
  for(int i=n-1;i>=0;i--){nib[i]=pn[(size_t)i*W+b];b=par[(size_t)i*W+b];}
  free(cur);free(nx);free(par);free(pn);free(ht);free(stamp);free(R); }
static void seg(const int16_t*x,int64_t a,int64_t b,uint8_t*nib,int*h,int*s,int W,int leak){for(int64_t k;a<b;a+=k){k=b-a; if(k>16384)k=16384; run(x+a,(int)k,nib+a,h,s,W,leak,0,0,0);}}
/* n even. ls<0: no loop. Loop: pass 1 encodes everything and gives a state A at the loop end; pass 2 starts from A, is steered back
   to exactly A in its last 64 samples, and is the one kept; the lead-in (ls >= 64) is steered to A as well.
   leak: decoder model to encode for. out_state: state at ls, state at the end */
X void aica_enc(const int16_t*x,int64_t n,int64_t ls,int leak,int W,uint8_t*out,int*state){
  uint8_t*nib=malloc(n); int h=0,s=127; seg(x,0,n,nib,&h,&s,W,leak);
  if(ls>=0){ /* some step sizes cannot be reached cleanly from both sides: try several near the natural one, keep the best */
    static const double F[13]={1,.95,1.05,.89,1.12,.8,1.25,.7,1.4,.6,1.6,.5,2}; int A=h,B=s; double best=1e300; int16_t y[64]; /* lead-in end, bent towards A */
    for(int i=0;i<64;i++)y[i]=cl(x[ls-64+i]+(A-x[ls-1])*(i+1)/64,-32768,32767);
    uint8_t*bn=malloc(n);
    for(int t=0;t<13;t++){ int ts=cl((int)(B*F[t]),127,24576),b[4]; double c=0,all=0;
      h=A;s=ts; seg(x,ls,n-64,nib,&h,&s,W,leak); run(x+n-64,64,nib+n-64,&h,&s,3000,leak,1,A,ts); b[2]=h;b[3]=s;
      h=0;s=127; seg(x,0,ls-64,nib,&h,&s,W,leak); run(y,64,nib+ls-64,&h,&s,3000,leak,1,A,ts); b[0]=h;b[1]=s;
      for(int k=0;k<4;k+=2){double d=b[k]-A,r=log((double)b[k+1]/ts); c+=d*d*1e9+r*r*1e12;}
      h=0;s=127; for(int64_t i=0;i<n;i++){st(nib[i],&h,&s,leak); if((i>=ls-64&&i<ls)||i>=n-64){double d=x[i]-h;c+=d*d;} {double d=x[i]-h;all+=d*d;} if(i==ls-1){h=A;s=ts;}}
      if(c<best){best=c;memcpy(bn,nib,n);memcpy(state,b,sizeof b);}
      if(c<128*4*all/n)break; /* exact and at most twice the usual error: good enough */ }
    memcpy(nib,bn,n);free(bn);}
  else{state[2]=h;state[3]=s;}
  for(int64_t i=0;i<n;i+=2)out[i>>1]=nib[i]|nib[i+1]<<4; free(nib);}
/* out[i] = x(pos0+i*step), Kaiser windowed sinc; x is taken as 0 outside [0,n) */
static double i0(double x){double s=1,t=1;for(int k=1;k<40;k++){t*=x*x/(4.0*k*k);s+=t;}return s;}
X void resample(const float*x,int64_t n,double pos0,double step,int64_t m,float*out,int half){
  double fc=step>1?1/step:1,R=half/fc; fc*=0.97; int P=1024; int w=(int)ceil(R); float*T=malloc(sizeof(float)*(size_t)(P+1)*(2*w));
  for(int p=0;p<=P;p++){double sum=0; for(int k=0;k<2*w;k++){double t=(k-w+1)-(double)p/P,a=t/R,v=0; if(fabs(a)<1){double z=M_PI*t*fc; v=(fabs(z)<1e-9?1:sin(z)/z)*i0(9*sqrt(1-a*a));} T[(size_t)p*2*w+k]=v; sum+=v;} for(int k=0;k<2*w;k++)T[(size_t)p*2*w+k]/=sum;}
  for(int64_t i=0;i<m;i++){double q=pos0+i*step; int64_t b=(int64_t)floor(q); double f=(q-b)*P; int p=(int)f; float g=f-p; const float*A=T+(size_t)p*2*w,*B=A+2*w; float a=0,c=0;
    if(b-w+1>=0&&b+w<n){const float*s=x+b-w+1; for(int k=0;k<2*w;k++){a+=s[k]*A[k];c+=s[k]*B[k];}} else for(int k=0;k<2*w;k++){int64_t j=b-w+1+k; if(j>=0&&j<n){a+=x[j]*A[k];c+=x[j]*B[k];}} out[i]=a+(c-a)*g;}
  free(T);}
X int64_t adx_dec(const uint8_t*d,int64_t len,int ch,int64_t n,int c1,int c2,int16_t*out){
  int h1[2]={0},h2[2]={0}; int64_t i=0,clip=0; while(i<n){ for(int c=0;c<ch;c++){ if(len<18)return -1; int sc=((d[0]<<8|d[1])&0x1fff)+1;
      for(int k=0;k<32;k++){int v=k&1?d[2+k/2]&15:d[2+k/2]>>4; v=(v^8)-8; int r=v*sc+((c1*h1[c]+c2*h2[c])>>12); if(r>32767||r<-32768)clip++; r=cl(r,-32768,32767); h2[c]=h1[c];h1[c]=r; if(i+k<n)out[(i+k)*ch+c]=r;} d+=18;len-=18;} i+=32;} return clip;}
static const int IT[89]={7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
static const int II[8]={-1,-1,-1,-1,2,4,6,8};
/* mono, 36-byte blocks: s16 first sample (unquantized), u8 index, u8 0, 63 nibbles low first, 1 unused nibble.
   Returns the blocks whose index after 63 nibbles differs from the next header; bad headers in *bad */
X int ima_dec(const uint8_t*d,int nb,int16_t*out,int*bad){int brk=0,p=0,ix=0;*bad=0; for(int b=0;b<nb;b++,d+=36){if(d[2]>88||d[3])++*bad; if(b&&d[2]!=ix)brk++; p=(int16_t)(d[0]|d[1]<<8);ix=cl(d[2],0,88);
    for(int i=0;i<64;i++){*out++=p; if(i==63)break; int c=(d[4+i/2]>>((i&1)*4))&15,s=IT[ix],f=s>>3; if(c&4)f+=s; if(c&2)f+=s>>1; if(c&1)f+=s>>2; p=cl(c&8?p-f:p+f,-32768,32767); ix=cl(ix+II[c&7],0,88);}} return brk;}
"""
_L = None
def lib():
    global _L
    if _L is None:
        d = tempfile.gettempdir(); p = os.path.join(d, "ct3audio_%s.dll" % hashlib.md5(C.encode()).hexdigest()[:10])
        if not os.path.exists(p):
            q = p + ".%d" % os.getpid(); open(q + ".c", "w").write(C)
            env = dict(os.environ)
            gcc = "C:/msys64/ucrt64/bin/gcc.exe" if os.path.exists("C:/msys64/ucrt64/bin/gcc.exe") else "gcc"
            env["PATH"] = os.path.dirname(gcc) + os.pathsep + env["PATH"]
            subprocess.run([gcc, "-O3", "-march=x86-64-v3", "-ffast-math", "-D_USE_MATH_DEFINES", "-shared", "-static", "-o", q, q + ".c", "-lm"], check=True, env=env)
            try: os.replace(q, p)
            except OSError: pass
        _L = ctypes.CDLL(p); i64, vp, ci, db = ctypes.c_int64, ctypes.c_void_p, ctypes.c_int, ctypes.c_double
        _L.aica_dec.argtypes = [vp, i64, vp, vp, vp, ci]; _L.aica_enc.argtypes = [vp, i64, i64, ci, ci, vp, vp]
        _L.resample.argtypes = [vp, i64, db, db, i64, vp, ci]; _L.adx_dec.argtypes = [vp, i64, ci, i64, ci, ci, vp]; _L.adx_dec.restype = i64
        _L.ima_dec.argtypes = [vp, ci, vp, vp]
    return _L
def ptr(a): return a.ctypes.data_as(ctypes.c_void_p)
def decode(b, n, leak=0, h=0, s=127):
    b = np.frombuffer(b, np.uint8); o = np.empty(n, np.int16); hh, ss = ctypes.c_int(h), ctypes.c_int(s)
    lib().aica_dec(ptr(b), n, ptr(o), ctypes.byref(hh), ctypes.byref(ss), leak); return o, (hh.value, ss.value)
def encode(x, ls=-1, W=8, leak=None):
    leak = LEAK if leak is None else leak
    x = np.ascontiguousarray(x, np.int16); assert len(x) % 2 == 0 and (ls < 0 or min(ls, len(x) - ls) >= 64)
    o = np.empty(len(x) // 2, np.uint8); st = np.zeros(4, np.int32); lib().aica_enc(ptr(x), len(x), ls, leak, W, ptr(o), ptr(st)); return o.tobytes(), st.tolist()
def resample(x, pos0, step, m, half=32):
    x = np.ascontiguousarray(x, np.float32); o = np.empty(m, np.float32); lib().resample(ptr(x), len(x), pos0, step, m, ptr(o), half); return o
def ima(b):
    n = len(b) // 36; a = np.frombuffer(b, np.uint8); o = np.empty(n * 64, np.int16); bad = ctypes.c_int()
    k = lib().ima_dec(ptr(a), n, ptr(o), ctypes.byref(bad)); return o, k, bad.value
def snr(x, y):
    x = x.astype(np.float64); e = x - y; return float(x @ x), float(e @ e)
def db(s, e): return 99.0 if e <= 0 else -99.0 if s <= 0 else 10 * math.log10(s / e)

def quality(x, b, ls):
    """encoding error with the decoder the file is made for and with the other one, clipping, and 4 loop passes"""
    y, _ = decode(b, len(x), LEAK); z, _ = decode(b, len(x), 1 - LEAK); s, e = snr(x, y); _, e2 = snr(x, z)
    r = dict(sig=s, err=e, err_other=e2, clip=int((np.abs(y.astype(int)) >= 32767).sum()), clip_other=int((np.abs(z.astype(int)) >= 32767).sum()), n=len(x))
    if ls >= 0:
        for m, k in ((LEAK, ""), (1 - LEAK, "_other")):
            a, st = decode(b, ls, m); p = []
            for _ in range(8): y, st = decode(b[ls // 2:], len(x) - ls, m, *st); p.append(y)
            r["loop_drift" + k] = int(np.abs(p[7].astype(int) - p[1]).max()) # pass 8 against pass 2
            r["loop_first" + k] = int(np.abs(p[1].astype(int) - p[0]).max())
            if not k:
                r["loop_jump"] = int(abs(int(p[1][0]) - int(p[0][-1]))); r["loop_p99"] = float(np.percentile(np.abs(np.diff(p[0].astype(int))), 99))
                r["loop_tail_err"] = float(np.sqrt(np.mean((p[0][-64:].astype(float) - x[-64:]) ** 2))); r["rms_err"] = math.sqrt(e / len(x))
    return r

# ---- sources
def tmbr(d):
    """TMBR group table (parser at 0xA22A0/0xA1AE1, record 0xA0ED0)"""
    t = d.index(b"xbhmTMBR"); o = t + 32; ng, = struct.unpack_from("<I", d, o); o += 4; G = []
    for g in range(ng):
        v, c = struct.unpack_from("<2I", d, o); fl, = struct.unpack_from("<I", d, o + 44); mix = d[o + 8:o + 44]; o += 48
        if fl & 1:
            for bit, n in ((4, 12), (8, 12), (16, 20), (32, 8), (64, 4)): o += n if fl & bit else 0
            if fl & 128: o += 4 + 4 * struct.unpack_from("<I", d, o)[0]
        E = []
        for i in range(c):
            ad, bits, loop, ch, rate, off, ln, ls, ll, vol, algn, _ = struct.unpack_from("<4B5IhBB", d, o); o += 28; assert ch == 1
            E.append(dict(adpcm=ad, loop=loop, rate=rate, off=off + 64, len=ln, ls=ls, ll=ll, vol=vol))
        G.append(dict(voices=v, flags=fl, mix=mix.hex(), e=E))
    assert o == len(d); return G
def pcm(d, e):
    b = d[e["off"]:e["off"] + e["len"]]
    if e["adpcm"]: return ima(b)
    return np.frombuffer(b, "<i2"), 0, 0
def dtpk(d):
    """engine bank: wave table {n-1, n*(offset, 0, samples, u16 format, u16 rate, bytes)}, offsets from 0x80; samples start right after the table"""
    tot, = struct.unpack_from("<I", d, 0x6C)
    for t in range(0x84, 0x3000, 4):
        n = struct.unpack_from("<I", d, t)[0] + 1
        if not 1 <= n <= 64: continue
        E = [struct.unpack_from("<IIIHHI", d, t + 4 + 20 * i) for i in range(n)]
        if E[0][3] in (4, 6) and 8000 <= E[0][4] <= 48000 and E[-1][0] + E[-1][5] <= tot + 64 and E[0][0] + 0x80 == t + 4 + 20 * n and all(a[0] + a[5] == b[0] for a, b in zip(E, E[1:])): break
    else: raise ValueError("no wave table")
    W = []
    for off, _, ns, fmt, rate, nb in E:
        b = d[0x80 + off:0x80 + off + nb]; x = np.frombuffer(b[:ns * 2], "<i2") if fmt == 4 else ima(b)[0][:ns]; W.append((x, rate, fmt))
    L = [] # layer records {u8 size, 0, u8 wave, 1, u8 lo, u8 hi ...}; point meaning is not decoded, kept raw
    p = 0x27C
    while p < t:
        if d[p] in (0x38, 0x3C, 0x40) and d[p + 1] == 0 and d[p + 3] == 1 and d[p + 2] < n and d[p + 5] <= 0x7F: L.append(dict(wave=d[p + 2], lo=d[p + 4], hi=d[p + 5], raw=d[p + 16:p + d[p]].hex())); p += d[p]
        else: p += 4
    return W, L

# ---- effects
def make(x, rate, ls=-1, ll=0, maxs=MAXS):
    """PCM -> (pcm out, loop start out or -1, rate out). Lengths become multiples of 4 samples."""
    if ls < 0:
        if len(x) > maxs - 4:
            m = maxs - 4; step = len(x) / m; y = resample(x, 0, step, m); rate = rate / step
        else: y = x
        y = np.concatenate([y, np.zeros(-len(y) % 4, y.dtype)]); return np.clip(np.rint(y), -32768, 32767).astype(np.int16), -1, rate
    body = x[ls:ls + ll]; pre = x[:ls]; L = len(body); lead = PREROLL
    room = maxs - (PREROLL if ls == 0 else max(ls + 4, 64)); Lo = min(int(round(L / 4)) * 4, room // 4 * 4); step = L / Lo
    if ls: lead = -(-int(round(ls / step)) // 4) * 4
    if ls and ls / step > lead: lead += 4
    if ls: lead = max(lead, 64)
    r = int(math.ceil(200 * step / L)) + 1; ext = np.concatenate(([np.tile(body, r)] if ls == 0 else [pre]) + [body, np.tile(body, r)]); base = r * L if ls == 0 else ls
    if step == 1 and (ls == 0 or lead == ls): y = ext[base - lead:base + L]
    else: y = resample(ext, base - lead * step, step, lead + Lo)
    return np.clip(np.rint(y), -32768, 32767).astype(np.int16), lead, rate / step
def fx(job):
    key, x, rate, ls, ll, vol, extra = job; n0 = len(x); y, l2, r2 = make(x, rate, ls, ll)
    b, st = encode(y, l2, 16); q = quality(y, b, l2); q.update(extra, id=key, src_rate=rate, src_n=n0, rate=r2, ls=l2, vol=vol, peak=int(np.abs(y.astype(int)).max()) if len(y) else 0); return b, q
def write_bank(path, magic, items):
    """32-byte header, 32-byte entries sorted by id, 32-byte aligned data"""
    items.sort(key=lambda t: t[1]["id"]); head = 32 + 32 * len(items); off = 0; T = b""; D = bytearray()
    for b, q in items:
        lin = max(1, round(255 * 10 ** (q["vol"] / 2000)))
        T += struct.pack("<IIIIIIhBBI", q["id"], len(D), len(b), q["n"], max(q["ls"], 0), round(q["rate"]), q["vol"], int(q["ls"] >= 0), lin, q["voices"])
        D += b + bytes(-len(b) % 32)
    open(path, "wb").write(struct.pack("<4sIIIII8x", magic, len(items), head, len(D), max(len(b) for b, _ in items), LEAK) + T + D)
    return head + len(D)
def report(name, qs, out, files):
    json.dump(dict(files=files, sounds=qs), open(os.path.join(out, "report_%s.json" % name), "w"), indent=0)

DRIVE = {0, 1, 2, 5, 6, 7, 9, 10}
CHARS = dict(ang="angel", axl="axel", bix="bixbite", cin="cinnamon", gen="gena", gus="gus", hot="hotd", ice="iceman", joe="bdjoe", sla="slash", ven="venus", zax="zax")
def bank_jobs(fn, bank, groups=None):
    d = open(os.path.join(SE, fn), "rb").read(); J = []; brk = bad = nb = 0
    for g, G in enumerate(tmbr(d)):
        if groups is not None and g not in groups: continue
        for i, e in enumerate(G["e"]):
            x, k, z = pcm(d, e); brk += k; bad += z; nb += e["len"] // 36 if e["adpcm"] else 0
            ls, ll = (e["ls"] // 2, e["ll"] // 2) if e["loop"] else (-1, 0)
            J.append((bank << 24 | g << 16 | i, x, e["rate"], ls, ll, e["vol"], dict(voices=G["voices"], group=g, src_bytes=e["len"], src="ima" if e["adpcm"] else "pcm16")))
    return J, (nb, brk, bad)
def split_long(J, bank):
    """sounds that would need a rate below 16 kHz to fit into 65532 samples become stream files; bank 3 groups 2+3 and 4+5 are left/right halves"""
    keep = []; S = []; by = {j[0]: j for j in J}
    for j in J:
        k = j[0]; g = k >> 16 & 255
        if bank == 3 and g in (3, 5): continue
        if bank == 3 and g in (2, 4): X = [j[1], by[k + 0x10000][1]]
        elif bank and len(j[1]) / j[2] > MAXS / 16000: X = [j[1]]
        else: keep.append(j); continue
        S.append(("x%08x.str" % k, X, j[2], (j[3], j[3] + j[4]) if j[3] >= 0 else None, j[5], k))
    return keep, S
def do_streams(pool, out, S): return pool.map(do_long, [(os.path.join(out, x[0]),) + x[1:] for x in S], 1)
# sounds of menu.snd that the code from 0x514D0 to 0x5A08D (display during a drive, inferred) and the pause menu ask for: a copy that fits next to drive.snd
HUD = {0x30004, 0x30008, 0x30009, 0x3000A, *range(0x3000C, 0x30014), *range(0x30015, 0x3001A), 0x3001C, 0x30020, 0x40008, 0x40009, 0x4000A}
def do_se(pool, out):
    qs = []; files = {}; LS = []
    for name, fn, bank, gr in (("drive", "taxi0.bin", 0, DRIVE), ("menu", "taxi0.bin", 0, set(range(11)) - DRIVE), ("crazyx", "taxi4.bin", 3, None)):
        J, chk = bank_jobs(fn, bank, gr); J, S = split_long(J, bank); LS += do_streams(pool, out, S); R = pool.map(fx, J, 4); f = name + ".snd"; files[f] = write_bank(os.path.join(out, f), b"CTSB", R)
        for _, q in R: q["file"] = f; qs.append(q)
        if name == "menu": H = [r for n, r in zip(J, R) if n[0] in HUD]; files["hud.snd"] = write_bank(os.path.join(out, "hud.snd"), b"CTSB", H); print("hud.snd", len(H), "sounds", files["hud.snd"], "bytes")
        print(f, len(R), "sounds", files[f], "bytes; IMA blocks/index breaks/bad headers", chk, flush=True)
    report("se", qs, out, files); report("long_se", LS, out, {r["file"]: r["bytes"] for r in LS})
def do_voice(pool, out):
    qs = []; files = {}; LS = []
    for name, fn, bank in [("speech", "taxi1.bin", 1)] + [("drv_" + v, "taxi2%s.bin" % k, 2) for k, v in CHARS.items()]:
        J, chk = bank_jobs(fn, bank); J, S = split_long(J, bank); LS += do_streams(pool, out, S); R = pool.map(fx, J, 16); f = name + ".vox"; files[f] = write_bank(os.path.join(out, f), b"CTSV", R)
        for _, q in R: q["file"] = f; qs.append(q)
        print(f, len(R), "sounds", files[f], "bytes", chk, flush=True)
    report("voice", qs, out, files); report("long_voice", LS, out, {r["file"]: r["bytes"] for r in LS})
def do_engine(pool, out):
    qs = []; files = {}; lay = {}
    for p in sorted(glob.glob(SE + "/*.bin")):
        n = os.path.basename(p)[:-4]
        if n.startswith("taxi"): continue
        W, L = dtpk(open(p, "rb").read()); lay[n] = L
        J = [(i, x, r, 0 if fm == 4 else -1, len(x) if fm == 4 else 0, 0, dict(voices=16, group=0, src_bytes=0, src="pcm16" if fm == 4 else "ima", # all layers sound together
             seam=int(abs(int(x[0]) - int(x[-1]))), seam_p99=float(np.percentile(np.abs(np.diff(x.astype(int))), 99)))) for i, (x, r, fm) in enumerate(W)]
        R = pool.map(fx, J, 1); f = "eng_%s.snd" % n; files[f] = write_bank(os.path.join(out, f), b"CTSB", R)
        for _, q in R: q["file"] = f; qs.append(q)
    json.dump(lay, open(os.path.join(out, "engine_layers.json"), "w"), indent=0); report("engine", qs, out, files); print("engine banks", files, flush=True)

CARS = "angel bixbite venus zax slash iceman cinnamon hotd axel bdjoe gena gus bicycle babycar horse".split() # car id, table 0x1BE7B0
def do_mix():
    """volume and pitch curves of the engine layers -> table in src/dc/carsound.c (format: docs/AUDIO.md, consumers 0xB0580, 0xAF7B0, 0xAF6D0)"""
    Ls = []; Ps = []; vts = set(); u4 = lambda b, o: struct.unpack_from("<I", b, o)[0]
    for car in CARS:
        b = open(os.path.join(SE, car + ".bin"), "rb").read()[0x80:]; pt = u4(b, 0x2C); vts.add(b[u4(b, 0x20) + 0x84:][:128]); n = u4(b, pt) + 1; assert n == (1 if car == "horse" else 2); row = []
        for i in range(n):
            o = pt + u4(b, pt + 4 + 4 * i); nl, vol = b[o] + 1, b[o + 2]; row.append("{%d,%d,%d}" % (len(Ls), nl, vol)); o += 8; assert nl <= 5
            for _ in range(nl):
                q = o + 16; tab = lambda k, f, s: [struct.unpack_from(f, b, q + b[q + k + 1] + s * j) for j in range(b[q + k])]
                w, lo, hi = struct.unpack_from("<HBB", b, o + 2); v, p, pan = tab(0, "<BBh", 4), tab(6, "<BxHh", 6), tab(2, "<BBh", 4)
                assert w >= 256 and len(v) <= 3 and len(p) <= 2 and v[-1][0] >= hi and p[-1][0] >= hi and all(x[1:] == (64, 0) for x in pan) and b[o + 0xB] == 0
                s = lambda t: ",".join("{%s}" % ",".join(map(str, x)) for x in t); Ls.append("{%d,%d,%d,{%s},{%s}}" % (w - 256, lo, hi, s(v), s(p))); o += b[o]
        Ps.append("{%s}" % ",".join(row))
    assert len(vts) == 1; wrap = lambda t, k: ",\n".join("    " + ", ".join(t[i:i + k]) for i in range(0, len(t), k))
    out = "static const uint8_t VT[128] = {\n%s };\nstatic const layer LAYER[%d] = {\n%s };\nstatic const prog PROG[15][2] = {\n%s };\n" % (wrap([str(x) for x in vts.pop()], 32), len(Ls), wrap(Ls, 2), wrap(Ps, 4))
    f = os.path.join(ROOT, "src/dc/carsound.c"); t = open(f, encoding="utf-8", newline="").read(); i = t.index("\n", t.index("/* GEN BEGIN")) + 1; j = t.index("/* GEN END"); open(f, "w", encoding="utf-8", newline="").write(t[:i] + out + t[j:]); print("carsound.c:", len(Ls), "layers")

# ---- music
def adx(d):
    co, enc, bs, bd, ch, rate, n, hp, ver, fl = struct.unpack_from(">HBBBBIIHBB", d, 2); assert (enc, bs, bd, ver) == (3, 18, 4, 3) and d[co - 2:co + 4] == b"(c)CRI"
    a, b = math.sqrt(2) - math.cos(2 * math.pi * hp / rate), math.sqrt(2) - 1; c = (a - math.sqrt(a * a - b * b)) / b; c1, c2 = int(c * 8192), int(c * c * -4096) # truncated towards 0 and scale + 1 as in the game's own decoder (0xB78B0, 0xBE8CB); ffmpeg differs in both
    buf = np.frombuffer(d, np.uint8)[co + 4:]; o = np.empty((n, ch), np.int16); clip = lib().adx_dec(ptr(np.ascontiguousarray(buf)), len(buf), ch, n, c1, c2, ptr(o)); assert clip >= 0
    lp = None
    if co > 0x2C and struct.unpack_from(">H", d, 0x16)[0]: _, s, _, e, _ = struct.unpack_from(">5I", d, 0x18); lp = (s, e)
    return o, rate, lp, int(clip)
def stream(path, X, r0, lp, rate, vol=0):
    """1 or 2 channels -> CTBM: 2048-byte header, then frames of 2048 bytes (4096 samples) per channel, left first"""
    N = len(X[0])
    if lp: # loop start and end on frame borders; the length change is absorbed by the resampling ratio
        s, e = lp; Lo = max(1, round((e - s) * rate / r0 / FRAME)) * FRAME; step = (e - s) / Lo; S = max(1, math.ceil(s / step / FRAME)) * FRAME; m = S + Lo; pos = s - S * step
        X = [np.concatenate([x[e - 256:e] if s == 0 else x[:0], x[:e], x[s:min(e, s + 4096)]]) for x in X]; pos += 256 if s == 0 else 0
    else: step = r0 / rate; pos = 0; S = -1; m = -(-math.ceil(N / step) // FRAME) * FRAME
    Y = [resample(x, pos, step, m, 48) for x in X]; pk = float(max(np.abs(y).max() for y in Y)); g = min(1.0, 32000 / max(pk, 1))
    Y = [np.rint(y * g).astype(np.int16) for y in Y]; Q = []; B = []; ch = len(Y)
    for y in Y: b, st = encode(y, S, 8); B.append(b); q = quality(y, b, S); q["state"] = st; Q.append(q)
    nf = m // FRAME; play = r0 / step; lin = max(1, min(255, round(255 * 10 ** (vol / 2000))))
    T = bytearray(struct.pack("<4s8I", b"CTBM", round(play), ch, nf, S // FRAME if lp else 0xFFFFFFFF, 2048, lin, LEAK, 0).ljust(2048, b"\0"))
    for k in range(nf):
        for b in B: T += b[k * 2048:k * 2048 + 2048]
    open(path, "wb").write(T)
    return dict(file=os.path.basename(path), src_n=N, src_rate=r0, src_loop=lp, rate=play, frames=nf, loop_frame=S // FRAME if lp else -1, gain=g, peak=pk, bytes=len(T), ch=Q)
def do_track(a):
    i, rate, out = a; f = open(AFS, "rb"); f.seek(8 + 8 * i); o, s = struct.unpack("<II", f.read(8)); f.seek(o); d = f.read(s)
    if d[:2] != b"\x80\0": return None
    x, r0, lp, aclip = adx(d); w = stream(os.path.join(out, "bgm%02d.str" % i), [x[:, 0], x[:, 1]], r0, lp, rate); w.update(id=i, adx_clip=aclip); return w
def do_long(a):
    path, X, rate, lp, vol, key = a; w = stream(path, X, rate, lp, rate, vol); w["id"] = key; return w
def do_music(pool, out, rate):
    R = [r for r in pool.imap(do_track, [(i, rate, out) for i in range(17)]) if r]; report("music", R, out, {r["file"]: r["bytes"] for r in R})

def set_leak(v):
    global LEAK; LEAK = v

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("what", nargs="?", default="all"); ap.add_argument("--rate", type=int, default=44100); ap.add_argument("--leak", action="store_true", help="encode for a decoder with the 254/256 leak (KallistiOS reference); default: no leak (Flycast, ffmpeg)"); ap.add_argument("--procs", type=int, default=6)
    ap.add_argument("--out", default=os.path.join(ROOT, "build/data/audio")); a = ap.parse_args(); set_leak(int(a.leak)); os.makedirs(a.out, exist_ok=True); lib()
    if a.what == "mix": do_mix(); raise SystemExit
    with Pool(a.procs, set_leak, (int(a.leak),)) as pool:
        if a.what in ("se", "all"): do_se(pool, a.out)
        if a.what in ("engine", "all"): do_engine(pool, a.out)
        if a.what in ("music", "all"): do_music(pool, a.out, a.rate)
        if a.what in ("voice", "all"): do_voice(pool, a.out)
