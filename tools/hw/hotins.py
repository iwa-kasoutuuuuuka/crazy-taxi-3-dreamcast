# hotins.py viewer.elf TAG SCENE FUNC [min] : hot instructions of a function in blocks (sum per basic block), ms per hot frame
import csv,sys,re,subprocess,os
E,T,S,F=sys.argv[1:5]; mode=sys.argv[5] if len(sys.argv)>5 else "b"
pc={}
for r in csv.reader(open(f"o/{T}_{S}.pc.csv")): pc[int(r[0],16)]=float(r[1])
d=subprocess.run([os.path.expanduser("~/dc/sh-elf/bin/sh-elf-objdump"),"-dl","--no-show-raw-insn",f"--disassemble=_{F}",E],capture_output=True,text=True).stdout
ln="";b=[];
for l in d.split("\n"):
    m=re.match(r"\S*/([\w.]+:\d+)",l)
    if m: ln=m[1]; continue
    m=re.match(r"\s*([0-9a-f]+):\s*(.*)",l)
    if m: b.append((int(m[1],16),m[2],ln))
if mode=="b":
    tot={}; 
    for a,t,l in b: tot[l]=tot.get(l,0)+pc.get(a,0)
    print("total",sum(tot.values()))
    for l,v in sorted(tot.items(),key=lambda x:-x[1])[:int(sys.argv[6]) if len(sys.argv)>6 else 40]: print(f"{v:.4f} {l}")
else:
    for a,t,l in b: print(f"{a:x} {pc.get(a,0):.4f} {l:22} {t}")
