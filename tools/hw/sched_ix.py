"""software pipelining of cd_indexed()"""
import random,sys,json,time as tm
s2=open('sched2.py').read(); s2=s2[s2.index("G['br']"):s2.index("if __name__=='__main__'")]; s2="exec(open('sched.py').read().split('if __name__==')[0])\nG.clear(); E.clear(); FP.clear(); exec(OPS)\n"+s2
OPS='''
op('ix','mov.w  @%[ix]+,r7','LS'); e('ix','ix',2,1)
op('cp','mov    r7,r3','MT'); e('ix','cp',2)
op('c1','and    %[eb],r3','EX'); op('c2','add    %[cv],r3','EX'); e('cp','c1',0); e('c1','c2',1)
op('h1','shll2  r7','EX'); op('h2','shll2  r7','EX'); op('h3','and    %[im],r7','EX'); op('h4','add    %[vb],r7','EX'); e('cp','h1',0); e('h1','h2',1); e('h2','h3',1); e('h3','h4',1)
op('lx','mov.w  @r7+,r0','LS');op('ly','mov.w  @r7+,r1','LS');op('lz','mov.w  @r7+,r0','LS');op('sk','add    #2,r7','EX');op('lu','mov.w  @r7+,r0','LS');op('lv','mov.w  @r7+,r1','LS');op('la','mov.l  @r7,r6','LS')
e('h4','lx',1); P=['lx','ly','lz','sk','lu','lv','la']
for a,b in zip(P,P[1:]): e(a,b,1 if a=='sk' else 2)
e('la','ix',0,1)
RG=[('fpul',[]),('r0',[]),('r1',[])]
for v,r,f in (('x','r0','fr0'),('y','r1','fr1'),('z','r0','fr2'),('u','r0','fr4'),('v','r1','fr5')):
    op('s'+v,f'lds    {r},fpul','LS');op('f'+v,f'float  fpul,{f}','FE');e('l'+v,'s'+v,2);e('s'+v,'f'+v,1);FP.append(('s'+v,'f'+v,0)); FP.append(('l'+v,'s'+v,1 if r=='r0' else 2))
op('one','fldi1  fr3','LS');op('T','ftrv   xmtrx,fv0','FE');e('one','T',0)
for v in 'xyz': e('f'+v,'T',3)
op('w2','fmul   fr3,fr3','FE');e('T','w2',6);op('q','fsrra  fr3','FE');e('w2','q',3)
op('mx','fmul   fr3,fr0','FE');op('my','fmul   fr3,fr1','FE');op('mz','fmul   fr10,fr3','FE')
for m in('mx','my','mz'): e('q',m,4)
e('mx','mz',0);e('my','mz',0)
op('mu','fmul   fr8,fr4','FE');op('mv','fmul   fr9,fr5','FE');e('fu','mu',3);e('fv','mv',3)
C=[('ac','mov.l  r6,@(24,%[o])','LS'),('cc','mov.l  r3,@%[o]','LS'),('a1','add    #24,%[o]','EX'),('ov','fmov.s fr5,@-%[o]','LS'),('ou','fmov.s fr4,@-%[o]','LS'),('a2','add    #-12,%[o]','EX'),('ox','fmov.s fr0,@%[o]','LS'),('a3','add    #4,%[o]','EX'),('oy','fmov.s fr1,@%[o]','LS'),('a4','add    #4,%[o]','EX'),('oz','fmov.s fr3,@%[o]','LS'),('a5','add    #-12,%[o]','EX'),('go','pref   @%[o]','LS'),('a6','xor    %[k],%[o]','EX')]
for n,t,g in C: op(n,t,g)
for (a,_,_),(b,_,_) in zip(C,C[1:]): e(a,b,1 if a[0]=='a' and a!='ac' or a in('ov','ou') else 0)
e('a6','ac',1,1)
e('la','ac',2);e('mv','ov',3);e('mu','ou',3);e('mx','ox',3);e('my','oy',3);e('mz','oz',3)
e('c2','cc',1);e('cc','cp',0,1);e('ac','la',0,1)
e('ox','fx',0,1);e('oy','fy',0,1);e('T','fz',0,1);e('oz','one',0,1);e('ou','fu',0,1);e('ov','fv',0,1)
'''
s2=s2.replace("""    fp=[(ix[a],ix[b]) for a,b in FP]""","""    fp=[(ix[a],ix[b],c) for a,b,c in FP]""").replace("for A,B in fp:","for A,B,CL in fp:").replace("for A2,B2 in fp:\n                    if A2==A: continue","for A2,B2,CL2 in fp:\n                    if A2==A or CL2!=CL: continue").replace("a=b-1","a=b-(1 if CL==0 else 2)").replace("b=a+1\n                if b-a","b=a+(1 if CL==0 else 2)\n                if b-a").replace("a2=b2-1","a2=b2-(1 if CL==0 else 2)").replace("b2=a2+1","b2=a2+(1 if CL==0 else 2)")
src_emit=open('sched.py').read()
exec(s2)
_e=src_emit[src_emit.index('def emit('):src_emit.index("if __name__==")].replace("any(x==B1 and y==A2 for A1,B1 in FP for A2,B2 in FP if A2!=A1)","any(x==B1 and y==A2 and c1==c2 for A1,B1,c1 in FP for A2,B2,c2 in FP if A2!=A1)")
exec(_e)
main=open('sched2.py').read().split("if __name__=='__main__':\n")[1].replace("sched.json","sched_ix.json").replace("28)","34)")
import textwrap; exec(textwrap.dedent(main))
