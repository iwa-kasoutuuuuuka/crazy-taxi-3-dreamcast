import struct,sys
def blocks(d):
    a,b=struct.unpack_from("<HH",d,4); o=8; vb=[]
    for i in range(a):
        n,dd,s,f,x=struct.unpack_from("<HHBBH",d,o); assert dd==0xdd00,(i,hex(o),hex(dd)); vb.append((o+8,n,s*4,f,x)); o+=8+n*s*4
    return a,b,vb,o
if __name__=="__main__":
    for p in sys.argv[1:]:
        d=open(p,"rb").read()
        try: a,b,vb,o=blocks(d); print(p[-10:],a,b,hex(o),hex(len(d)),{(s,hex(f),x) for _,_,s,f,x in vb})
        except Exception as e: print(p[-10:],"ERR",e)
