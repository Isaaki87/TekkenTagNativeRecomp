"""Lector COFF/PE minimo y colocacion de objetos sobre un ejecutable enlazado. Codigo del proyecto."""
import struct,re,collections
class Obj:
    def __init__(o,p):
        b=o.b=open(p,'rb').read();sig,ns=struct.unpack_from('<HH',b,0);big=sig==0 and ns==0xffff
        if big: nsec,=struct.unpack_from('<I',b,44);symp,nsym=struct.unpack_from('<II',b,48);h=56;ss=20
        else: nsec=ns;symp,nsym=struct.unpack_from('<II',b,8);h=20;ss=18
        st=symp+nsym*ss
        def nm(raw):
            if raw[:4]==b'\0\0\0\0': q=st+struct.unpack('<I',raw[4:])[0];return b[q:b.index(b'\0',q)].decode()
            return raw.rstrip(b'\0').decode()
        o.sec=[]
        for i in range(nsec):
            q=h+40*i;n=b[q:q+8];rs,rp,lp,_,nr,nl,ch=struct.unpack_from('<IIIIHHI',b,q+16)
            n=n.rstrip(b'\0').decode();n=nm(b'\0\0\0\0'+struct.pack('<I',int(n[1:]))) if n[:1]=='/' else n
            if ch&0x01000000: nr,=struct.unpack_from('<I',b,lp);lp+=10;nr-=1
            o.sec.append(dict(name=n,size=rs,data=None if ch&0x80 else b[rp:rp+rs],rel=[struct.unpack_from('<IIH',b,lp+10*k) for k in range(nr)],ch=ch))
        o.sym={};i=0
        while i<nsym:
            q=symp+ss*i;val,=struct.unpack_from('<I',b,q+8)
            if big: sn,ty,cl,na=struct.unpack_from('<iHBB',b,q+12)
            else: sn,ty,cl,na=struct.unpack_from('<hHBB',b,q+12)
            o.sym[i]=(nm(b[q:q+8]),val,sn,cl);i+=1+na
class Exe:
    def __init__(e,p):
        e.b=bytearray(open(p,'rb').read());pe,=struct.unpack_from('<I',e.b,60);n,=struct.unpack_from('<H',e.b,pe+6);oh,=struct.unpack_from('<H',e.b,pe+20)
        e.sec=[(*struct.unpack_from('<IIII',e.b,pe+24+oh+40*i+8),e.b[pe+24+oh+40*i:pe+32+oh+40*i].rstrip(b'\0').decode()) for i in range(n)]
    def off(e,rva):
        for vs,va,rs,rp,_ in e.sec:
            if va<=rva<va+max(vs,rs): return rp+rva-va if rva-va<rs else None
def mapa(p):
    m=collections.defaultdict(dict)
    for l in open(p,encoding='latin1'):
        q=re.match(r' [0-9a-f]{4}:[0-9a-f]{8}\s+(\S.*?)\s+([0-9a-f]{16})\s+(.*)',l)
        if q: m[q[1]][q[3].strip()]=int(q[2],16)-0x140000000
    return m
def coloca(o,e,m,nombre,estricto=False):
    """RVA de cada seccion y simbolo; deduce las secciones anonimas leyendo el ejecutable."""
    S=[None]*len(o.sec);X={}
    def look(n):
        d=m.get(n)
        if not d: return None
        for k,v in d.items():
            if k.endswith(nombre): return v
        return next(iter(d.values()))
    for i,(n,v,sn,cl) in o.sym.items():
        if sn>0 and (cl==2 or n in m) and not n.startswith('.'):
            r=look(n) if cl==2 else m[n].get(nombre)
            if r is not None and S[sn-1] is None: S[sn-1]=r-v
        elif sn==0: X[i]=look(n)
    ch=True
    while ch:
        ch=False
        for k,s in enumerate(o.sec):
            if S[k] is None or s['data'] is None: continue
            for va,si,ty in s['rel']:
                n,v,sn,cl=o.sym[si]
                if not((sn>0 and S[sn-1] is None) or (sn==0 and X.get(si) is None)): continue
                p=e.off(S[k]+va)
                if p is None: continue
                f,=struct.unpack_from('<i',e.b,p);a,=struct.unpack_from('<i',s['data'],va)
                if ty==4 or 5<=ty<=9: t=S[k]+va+4+(ty-4)+f-a
                elif ty==3: t=f-a
                elif ty==1: t=struct.unpack_from('<Q',e.b,p)[0]-struct.unpack_from('<Q',s['data'],va)[0]-0x140000000
                else: continue
                if sn>0: S[sn-1]=t-v
                else: X[si]=t
                ch=True
    return S,X
def aplica(o,k,S,X,tls=0):
    s=o.sec[k];d=bytearray(s['data']);mal=0
    for va,si,ty in s['rel']:
        n,v,sn,cl=o.sym[si];t=(S[sn-1]+v if S[sn-1] is not None else None) if sn>0 else X.get(si)
        if sn==-1:t=v
        if t is None: mal+=1;continue
        if ty==4 or 5<=ty<=9: a,=struct.unpack_from('<i',d,va);struct.pack_into('<i',d,va,a+t-(S[k]+va+4+ty-4))
        elif ty==3: a,=struct.unpack_from('<i',d,va);struct.pack_into('<i',d,va,a+t)
        elif ty==1: a,=struct.unpack_from('<Q',d,va);struct.pack_into('<Q',d,va,a+t+0x140000000)
        elif ty==0xb: a,=struct.unpack_from('<i',d,va);struct.pack_into('<i',d,va,a+t-tls)
        else: mal+=1
    return d,mal
def compara(o,e,m,nombre,ver=0):
    S,X=coloca(o,e,m,nombre);tls=next((s[1] for s in e.sec if s[4]=='.tls'),0);r=collections.Counter()
    for k,s in enumerate(o.sec):
        if s['name'].startswith(('.debug','.drectve','.llvm')) or not s['data']: continue
        if S[k] is None: r['sin sitio '+s['name'].split('$')[0]]+=1;continue
        d,mal=aplica(o,k,S,X,tls);p=e.off(S[k]);x=e.b[p:p+len(d)] if p is not None else b''
        dif=sum(a!=b for a,b in zip(d,x));r[s['name'].split('$')[0]+(' igual' if dif==0 and len(x)==len(d) else ' DISTINTA')]+=len(d)
        if dif and ver: print('  ',s['name'],hex(S[k]),len(d),'difieren',dif,'primero',next(i for i,(a,b) in enumerate(zip(d,x)) if a!=b),[n for n,v,sn,c in o.sym.values() if sn==k+1][:3])
    return dict(r)
def resuelve(o,e,m,nombre,quiere=lambda n:True):
    """Destino de cada relocacion leido del propio ejecutable, simbolo a simbolo. Devuelve secciones colocadas, simbolos y conflictos."""
    S=[None]*len(o.sec);X={};mal=[]
    def look(n):
        d=m.get(n)
        if not d: return None
        for k,v in d.items():
            if k.endswith(nombre): return v
    for i,(n,v,sn,cl) in o.sym.items():
        if sn>0 and not n.startswith('.') and quiere(n) and o.sec[sn-1]['name'].startswith('.text'):
            r=look(n)
            if r is not None and S[sn-1] is None:S[sn-1]=r-v
    tls=next((s[1] for s in e.sec if s[4]=='.tls'),0);pend=[k for k in range(len(S)) if S[k] is not None];hecho=set()
    while pend:
        k=pend.pop();s=o.sec[k]
        if k in hecho or s['data'] is None: continue
        hecho.add(k);p=e.off(S[k])
        for va,si,ty in s['rel']:
            n,v,sn,cl=o.sym[si]
            f,=struct.unpack_from('<i',e.b,p+va);a,=struct.unpack_from('<i',s['data'],va)
            if ty==4 or 5<=ty<=9:t=S[k]+va+4+(ty-4)+f-a
            elif ty==3:t=f-a
            elif ty==0xb:t=f-a+tls
            elif ty==1:t=struct.unpack_from('<Q',e.b,p+va)[0]-struct.unpack_from('<Q',s['data'],va)[0]-0x140000000
            else: mal.append((n,'tipo',ty));continue
            if X.setdefault(si,t)!=t: mal.append((n,X[si],t))
            if sn>0 and S[sn-1] is None and o.sec[sn-1]['name'].startswith('.rdata') and o.sec[sn-1]['data'] is not None: S[sn-1]=t-v;pend.append(sn-1)
    return S,X,mal
def compara2(o,e,m,nombre,quiere,ver=1):
    S,X,mal=resuelve(o,e,m,nombre,quiere);r=collections.Counter()
    tls=next((s[1] for s in e.sec if s[4]=='.tls'),0)
    for k,s in enumerate(o.sec):
        if S[k] is None or s['data'] is None: continue
        d=bytearray(s['data'])
        for va,si,ty in s['rel']:
            if ty==1: a,=struct.unpack_from('<Q',d,va);struct.pack_into('<Q',d,va,a+X[si]+0x140000000);continue
            a,=struct.unpack_from('<i',d,va);t=X[si];struct.pack_into('<i',d,va,a+(t-(S[k]+va+4+ty-4) if 4<=ty<=9 else t if ty==3 else t-tls))
        p=e.off(S[k])
        if p is None: print('fuera',s['name'],hex(S[k]),len(d));continue
        x=e.b[p:p+len(d)];dif=sum(a!=b for a,b in zip(d,x));r[s['name'].split('$')[0]+(' igual' if not dif else ' DISTINTA')]+=len(d)
        if dif and ver:print('  ',s['name'],hex(S[k]),len(d),dif,[n for n,v,sn,c in o.sym.values() if sn==k+1][:2])
    print('conflictos',len(mal),mal[:4]);return dict(r)
