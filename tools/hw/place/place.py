# place.py: where functions and variables lie in the caches (see place.sh)
#   text  MAP OUT TRACE.i...            what opt needs for the instruction cache (256 lines): OUT.bin, OUT.units
#   data  MAP OUT TEXT TRACE.d...       the same for the data cache (512 lines); TEXT: the result for the functions (their constants are read as data)
#   write MAP TEXT DATA places.ld [MAP2]    the input for the linker. MAP2: for another program made of the same parts, some of them left out (the finished version, docs/FINAL.md)
import sys,re,os,struct,array,bisect,collections,random
HEAVY={0:[5,2,1,1,1,3],1:[3,1,3,1,1],2:[1,2,1,1,5],3:[1,2,1],4:[1]*3,5:[1]*4,6:[1],7:[1],8:[3,3]}      # weight of the places of each leg of the measuring run: the long pictures count more
SMALL=96                                # variables up to this size share lines with others that are used just before or after
BASE=0x8c000000
def sections(m):                        # address, bytes, section, file: everything that is in the memory
    t=open(m,errors='replace').read(); t=re.sub(r'\n (\S+)\n\s+0x',r'\n \1 0x',t[t.index('\n.text  '):]); u=[]
    for q in re.finditer(r'\n (\.\S+|COMMON)\s+0x(8c[0-9a-f]+)\s+0x([0-9a-f]+) (\S.*)',t):
        n=int(q[3],16)
        if n and not q[1].startswith((".debug",".tdata",".tbss")): u.append((int(q[2],16)-BASE,n,q[1],q[4]))
    return sorted(u)
def first(o): return "crt1.o" in o or "crtbegin" in o
def pat(sec,obj):
    b=re.sub(r'^.*/','',obj); m=re.match(r'(.*\.a)\((.*)\)$',b)
    return f"*{m[1]}:{m[2]}({sec})" if m else f"*{b}({sec})"
def pictures(files):                    # weight and entries of every recorded picture
    for f in files:
        leg=int(re.search(r'\.(\d)\.\w$',f)[1]); a=array.array('I'); a.frombytes(open(f,'rb').read()); w=[x for x in HEAVY[leg] for _ in (0,1)]; cut=[i for i,x in enumerate(a) if not x]+[len(a)]
        for k in range(len(cut)-1): yield (w[k] if k<len(w) else 0),a[cut[k]+1:cut[k+1]]
def save(out,units,blocks,refs,W,names):
    with open(out+".bin","wb") as f:
        f.write(struct.pack("<3I",len(units),blocks,len(refs)))
        for x in units: f.write(struct.pack("<iiII",*x))
        refs.tofile(f); f.write(bytes(W))
    open(out+".units","w").write("".join(n+"\n" for n in names)); print(len(units),"units",len(refs),"references")
def result(p):
    for l,c in zip(open(p+".units"),open(p+".col")): yield [tuple(x.split(" ",3)) for x in l.rstrip("\n").split("|")],list(map(int,c.split()))
def text(m,out,files):
    u=sections(m); st=[x[0] for x in u]; idx={}; ul=[]; ui={}; refs=array.array('I'); W=bytearray(); gap=0
    for w,a in pictures(files):
        for l in a:
            b=idx.get(l)
            if b is None:
                p=(l&0x7ffff)<<5; i=bisect.bisect_right(st,p+31)-1
                while i>0 and u[i][0]>p and u[i-1][0]+u[i-1][1]>p: i-=1
                if u[i][0]+u[i][1]<=p: gap+=1; continue         # the space after a function: sh4sim takes a function of the interrupts as long as the way to the next symbol
                if i not in ui: ui[i]=len(ul); ul.append(i)
                b=idx[l]=ui[i]<<10|(p>>5)-(u[i][0]>>5)
            refs.append(b); W.append(w)
    if gap: print(gap,"entries in the space between functions, left out")
    un=[]; t=0
    for i in ul: a,n=u[i][:2]; k=((a+n+31)>>5)-(a>>5); un.append((a>>5&255,int(first(u[i][3])),k,t)); t+=k
    save(out,un,t,array.array('I',[un[x>>10][3]+(x&1023) for x in refs]),W,["%x %d %s %s"%u[i] for i in ul])
def data(m,out,tx,files):
    u=sections(m); st=[x[0] for x in u]; end=max(a+n for a,n,_,_ in u); COL={p[0][2]+" "+p[0][3]:c[0] for p,c in result(tx) if not first(p[0][3])}
    own={}; cnt=collections.Counter(); near=collections.defaultdict(collections.Counter); recent=[]; tr=[]; small=lambda i:u[i][1]<=SMALL and u[i][2].startswith(".bss")
    for w,a in pictures(files):
        for x in a:
            p=x&0xffffff
            if p>=end: tr.append((-1,p>>5,w)); continue
            i=own.get(p)
            if i is None: i=bisect.bisect_right(st,p)-1; i=own[p]=i if u[i][0]+u[i][1]>p else -1
            if i<0: continue
            tr.append((i,p-u[i][0],w)); cnt[i]+=1
            if small(i) and (not recent or recent[-1]!=i):
                for j in recent[-6:]:
                    if j!=i: near[i][j]+=1; near[j][i]+=1
                recent=recent[-6:]+[i]
    units=[]; members=[]; place={}; left={i for i in cnt if small(i)}
    for i in sorted(left,key=lambda i:(-cnt[i],i)):
        if i not in left: continue
        left.discard(i); g=[i]; room=-u[i][1]%32
        while room>=4:
            c=collections.Counter()
            for j in g: c.update(near[j])
            b=next((j for j,_ in c.most_common() if j in left and (u[j][1]+3&~3)<=room),None)
            if b is None: break
            g.append(b); left.discard(b); room-=u[b][1]+3&~3
        o=0
        for j in g: place[j]=(len(units),o); o+=u[j][1]+3&~3
        units.append([-1,0,(o+31)>>5]); members.append(g)
    for i in cnt:
        if i in place: continue
        a,n,sec,obj=u[i]; c=COL.get(sec+" "+obj); off=0 if c is not None else a&31; place[i]=(len(units),off)
        units.append([a>>5&511 if c is None else c,2 if c is not None else 0 if sec.startswith(".bss") and sec!=".bss.cd_hot" else 1,(off+n+31)>>5]); members.append([i])       # 2: only the half of the cache is free
    t=0
    for x in units: x.append(t); t+=x[2]
    pages={}; refs=array.array('I'); W=bytearray(); last=None
    for i,o,w in tr:
        if i<0:
            if o>>9 not in pages: pages[o>>9]=t; units.append([0,1,512,t]); members.append([]); t+=512
            b=pages[o>>9]+(o&511)
        else: q,f=place[i]; b=units[q][3]+((f+o)>>5)
        if b!=last: refs.append(b); W.append(w); last=b
    save(out,units,t,refs,W,["|".join("%x %d %s %s"%u[i] for i in g) or "0 0 page -" for g in members])
def other(m,m2):                         # the same function or variable in the other program: section and file, the k-th of that name
    o=collections.defaultdict(list); s=collections.defaultdict(list); f={}
    for a,n,k,x in sections(m2): o[k,os.path.basename(x)].append((a,n,k,x))
    for a,n,k,x in sections(m): s[k,os.path.basename(x)].append(a)
    for k,l in s.items():
        for i,a in enumerate(l):
            if i<len(o[k]): f[a]=o[k][i]
    return f
def write(m,tx,dt,out,m2=None):
    if m2:
        f=other(m,m2); gone=0; sames=lambda p:[tuple(map(str,("%x"%f[int(q[0],16)][0],)+f[int(q[0],16)][1:])) for q in p if int(q[0],16) in f]
        global result; old=result; result=lambda x:[(q,c) for p,c in old(x) for q in [sames(p)] if q]
        print(sum(1 for x in (tx,dt) for p,_ in old(x) if not sames(p) and p[0][2]!="page"),"parts are not in the other program"); m=m2
    LI,LD=150,100                       # what gains less than this many (weighted) misses at its place is only used to fill the gaps
    half={}; B=[]; T=[]; used=set()
    for p,(col,w,g) in result(dt):
        if p[0][2].startswith(".text"): half[p[0][2]+" "+p[0][3]]=(col,g)
        if not p[0][2].startswith(".bss"): continue
        used|={int(q[0],16) for q in p}; hot=p[0][2]==".bss.cd_hot"       # this one starts a page of the cache, chars.c and citydraw.c count on it
        B.append(dict(n=(sum(int(q[1])+3&~3 for q in p)+31)//32,p=p,col=0 if hot else col,g=1<<60 if hot else g,m=512))
    for p,(col,w,g) in result(tx):
        used.add(int(p[0][0],16))
        if first(p[0][3]): continue
        h=half.get(p[0][2]+" "+p[0][3]); wide=h and h[1]>LD and g>LI
        T.append(dict(n=(int(p[0][1])+31)//32,p=p,col=h[0] if wide else col,g=g,m=512 if wide else 256))
    cold=lambda k:[dict(n=(n+31)//32,p=[(0,n,s,o)]) for a,n,s,o in sections(m) if s.startswith(k) and a not in used and not first(o)]
    def lay(U,C,lim,pos0,seed):
        R=random.Random(seed); pos=pos0; F=[u for u in U if u["g"]>lim]; G=sorted((u for u in U if u["g"]<=lim),key=lambda u:-u["n"]); H=sorted(C,key=lambda u:-u["n"]); o=[]; waste=0
        while F:
            c=sorted(F,key=lambda u:(u["col"]-pos)%u["m"])[:3]; u=c[0] if not seed or R.random()<.7 else R.choice(c); d=(u["col"]-pos)%u["m"]
            for L in (G,H):
                while d:
                    k=next((g for g in L if g["n"]<=d),None)
                    if not k: break
                    L.remove(k); o.append((k,0)); d-=k["n"]; pos+=k["n"]
            waste+=d; o.append((u,1)); F.remove(u); pos+=d+u["n"]
        return waste,o+[(g,0) for g in G]
    def part(U,C,lim,pos0,what):
        while 1:                        # memory left empty: at most 4 KB, otherwise what gains least gives up its place
            w,o=min((lay(U,C,lim,pos0,s) for s in range(40)),key=lambda x:x[0]+len(x[1])*.2)
            if w<=128: break
            lim*=1.25
        print(what,sum(u["g"]>lim for u in U),"placed,",len(o),"in all,",w*32,"bytes empty")
        return "".join((f". += ({u['col']} * 32 - .) & {u['m']*32-1}; " if p else ". = ALIGN(32); ")+" . = ALIGN(4); ".join(pat(q[2],q[3]) for q in u["p"])+"\n" for u,p in o)
    a,n=next((a,n) for a,n,s,o in sections(m) if "crt1.o" in o and s==".text")
    s='''/* places.ld - where functions and variables lie in the two caches (8 KB for instructions, 16 KB for data, one place for every line of 32 bytes): input for the linker.  Made by
 * tools/hw/place/place.sh from recorded pictures of the measuring run; docs/SPEED.md says how.  ". += (n * 32 - .) & 8191" goes on to the next address whose line is n of 256, "& 16383" to
 * line n of 512 (both sections start at a multiple of 16 KB).  Variables on one line of the file are used together.  What is not named here lies behind all of these.  A function that has
 * grown takes nothing else out of its place, but after large changes make the file again. */
.text : {
*crt1.o(.text)
'''+part(T,cold(".text"),LI,(n+31)//32+2,"functions:")+". = ALIGN(32);\n}\n.bss : {\n"+part(B,cold(".bss"),LD,0,"variables:")+". = ALIGN(32);\n}\n"
    open(out,"w",newline="\n").write(s)
k,m,*a=sys.argv[1:]
if k=="text": text(m,a[0],a[1:])
elif k=="data": data(m,a[0],a[1],a[2:])
else: write(m,*a)
