"""software pipelining of the vertex loop of citydraw.c: finds a two-stage modulo schedule and prints the assembly"""
import random,sys
# name: (text, group, [(source op, latency)...])   flow edges inside one vertex
G={}; E=[]
def op(n,t,g): G[n]=(t,g)
def e(a,b,l,d=0): E.append((a,b,l,d))       # time(b)+d*II >= time(a)+l
op('lx','mov.w  @%[p]+,r0','LS');op('ly','mov.w  @%[p]+,r1','LS');op('lz','mov.w  @%[p]+,r2','LS');op('lc','mov.w  @%[p]+,r3','LS');op('lu','mov.w  @%[p]+,r4','LS');op('lv','mov.w  @%[p]+,r5','LS');op('la','mov.l  @%[p]+,r6','LS')
P=['lx','ly','lz','lc','lu','lv','la']
for a,b in zip(P,P[1:]): e(a,b,2)
e('la','lx',2,1)
FP=[]
for v,r,f in (('x','r0','fr0'),('y','r1','fr1'),('z','r2','fr2'),('u','r4','fr4'),('v','r5','fr5')):
    op('s'+v,f'lds    {r},fpul','LS');op('f'+v,f'float  fpul,{f}','FE');e('l'+v,'s'+v,2);e('s'+v,'f'+v,1);e('s'+v,'l'+v,0,1);FP.append(('s'+v,'f'+v))
op('one','fldi1  fr3','LS');op('T','ftrv   xmtrx,fv0','FE');e('one','T',0)
for v in 'xyz': e('f'+v,'T',3)
op('w2','fmul   fr3,fr3','FE');e('T','w2',6);op('q','fsrra  fr3','FE');e('w2','q',3)
op('mx','fmul   fr3,fr0','FE');op('my','fmul   fr3,fr1','FE');op('mz','fmul   fr10,fr3','FE')
for m in('mx','my','mz'): e('q',m,4)
e('mx','mz',0);e('my','mz',0)
op('mu','fmul   fr8,fr4','FE');op('mv','fmul   fr9,fr5','FE');e('fu','mu',3);e('fv','mv',3)
# output pointer: a chain
C=[('ac','mov.l  r6,@(24,%[o])','LS'),('cc','mov.l  r3,@%[o]','LS'),('a1','add    #24,%[o]','EX'),('ov','fmov.s fr5,@-%[o]','LS'),('ou','fmov.s fr4,@-%[o]','LS'),('a2','add    #-12,%[o]','EX'),('ox','fmov.s fr0,@%[o]','LS'),('a3','add    #4,%[o]','EX'),('oy','fmov.s fr1,@%[o]','LS'),('a4','add    #4,%[o]','EX'),('oz','fmov.s fr3,@%[o]','LS'),('a5','add    #-12,%[o]','EX'),('go','pref   @%[o]','LS'),('a6','xor    %[k],%[o]','EX')]
for n,t,g in C: op(n,t,g)
for (a,_,_),(b,_,_) in zip(C,C[1:]): e(a,b,1 if a[0]=='a' and a!='ac' or a in('ov','ou') else 0)
e('a6','ac',1,1)
e('la','ac',2);e('mv','ov',3);e('mu','ou',3);e('mx','ox',3);e('my','oy',3);e('mz','oz',3)
op('sh','shll16 r3','EX');e('lc','sh',2);e('sh','cc',1);e('cc','lc',0,1);e('ac','la',0,1)
op('pf','pref   @%[pp]','LS');op('pa','add    #16,%[pp]','EX');e('pf','pa',0);e('pa','pf',1,1)
# a register may be written for the next vertex only after its last use
e('ox','fx',0,1);e('oy','fy',0,1);e('T','fz',0,1);e('oz','one',0,1);e('ou','fu',0,1);e('ov','fv',0,1)
def attempt(II,rng,LS):
    import collections
    prio=dict((n,rng.random()*6) for n in G); t={}
    # longest path heights
    for n in G: t[n]=0
    H=dict.fromkeys(G,0)
    for _ in range(60):
        ch=0
        for a,b,l,d in E:
            if H[a]<H[b]+l-d*II: H[a]=H[b]+l-d*II; ch=1
        if not ch: break
    else: return None
    time={}; last={}; res={}; budget=1500
    def fits(n,s):
        g=G[n][1]; m=s%II; o=[x for x in res.get(m,())]
        if len(o)>=2 or any(G[x][1]==g for x in o): return False
        if g=='FE':
            for k in range(1,4):
                if any(x=='T' for x in res.get((m-k)%II,())): return False
                if n=='T' and any(G[x][1]=='FE' for x in res.get((m+k)%II,())): return False
        for A,B in FP:
            if n in(A,B):
                if A==n and B in time: lo,hi=s,time[B]
                elif B==n and A in time: lo,hi=time[A],s
                else: lo=hi=s
                for A2,B2 in FP:
                    if A2==A: continue
                    if A2 in time:
                        l2=time[A2]; h2=time.get(B2,l2+1); L=hi-lo if hi>lo else 1
                        x=(l2-lo)%II
                        if x<L or (lo-l2)%II<h2-l2: return False
        return True
    def rm(n): res[time[n]%II].remove(n); del time[n]
    work=set(G)
    while work and budget:
        budget-=1; n=max(work,key=lambda n:H[n]+prio[n]*.4); work.remove(n)
        lo=max([time[a]+l-d*II for a,b,l,d in E if b==n and a in time and a!=n]+[0]); s=None
        for x in range(lo,lo+II):
            if fits(n,x): s=x; break
        if s is None: s=max(lo,last.get(n,-1)+1)
        last[n]=s; g=G[n][1]
        if not fits(n,s):
            for x in list(time):
                if x in time:
                    dm=(time[x]-s)%II
                    if (dm==0 and (G[x][1]==g or len(res[s%II])>=2)) or (g=='FE' and G[x][1]=='FE' and (dm==0 or n=='T' and dm<4 or x=='T' and dm>II-4)): rm(x); work.add(x)
            if not fits(n,s):
                for A,B in FP:
                    if n not in(A,B):
                        for x in(A,B):
                            if x in time and min((time[x]-s)%II,(s-time[x])%II)<4: rm(x); work.add(x)
        if not fits(n,s): return None
        time[n]=s; res.setdefault(s%II,[]).append(n)
        for a,b,l,d in E:
            if a==n and b in time and b!=n and time[b]+d*II<s+l: rm(b); work.add(b)
            if b==n and a in time and a!=n and s+d*II<time[a]+l: rm(a); work.add(a)
    return None if work else time
def emit(time,II,shift):
    t={n:x+shift for n,x in time.items()}; S=max(t.values())//II
    if S>1: return None
    # order inside a cycle: every edge with equal time must go source first
    def order(slot,ops):
        if len(ops)<2: return ops
        a,b=ops
        def before(x,y): return any(u==x and v==y and t[u]+l==t[v]+d*II and l==0 for u,v,l,d in E) or any(x==B1 and y==A2 for A1,B1 in FP for A2,B2 in FP if A2!=A1)
        if before(a,b) and before(b,a): return None
        return [b,a] if before(b,a) else [a,b]
    K=[]
    for c in range(II):
        o=order(c,[n for n in t if t[n]%II==c])
        if o is None: return None
        K.append(o)
    pro=[n for c in K for n in c if t[n]//II==0]; epi=[n for c in K for n in c if t[n]//II==1]
    return K,pro,epi,t
if __name__=='__main__':
    for II in range(22,28):
        for seed in range(4000):
            r=attempt(II,random.Random(seed),0)
            if r is None: continue
            m=min(r.values()); r={k:v-m for k,v in r.items()}
            for sh in range(II):
                z=emit(r,II,sh)
                if z:
                    K,pro,epi,t=z; print('II',II,'seed',seed,'shift',sh,'prologue',len(pro),'epilogue',len(epi),'empty',sum(2-len(c) for c in K))
                    for c,o in enumerate(K): print(c,'  |  '.join(f"{G[n][0]} [{t[n]//II}]" for n in o))
                    import json; json.dump([II,K,pro,epi],open('sched.json','w')); sys.exit()
        print('II',II,'none',flush=True)
