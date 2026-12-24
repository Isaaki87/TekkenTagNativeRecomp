import sys,collections
elf=open('../publicacion/legado_l2b_genesis_ii/trabajo/autonomia1/disc/SLUS_200.01','rb').read()
def T(b,n,p): return {b[i:i+n]:i for i in range(0,len(b)-n,p) if len(set(b[i:i+n]))>5}
E=T(elf,16,4)
for f in sys.argv[1:]:
    b=open(f,'rb').read();h=[(i,E[b[i:i+16]]) for i in range(0,len(b)-16) if b[i:i+16] in E]
    r=[]
    for i,j in h:
        if r and i==r[-1][1]+1: r[-1][1]=i
        else: r.append([i,i,j])
    print(f,len(b),'tramos',len(r),[(hex(a),z-a+16,hex(j),b[a:z+16][:40]) for a,z,j in r][:12])
