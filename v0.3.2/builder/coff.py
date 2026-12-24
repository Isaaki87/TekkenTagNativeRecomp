# SPDX-License-Identifier: GPL-3.0-or-later
"""Minimal COFF object reader and placement of its sections at fixed addresses of a PE image."""
import struct
class Obj:
    def __init__(o,b):
        o.b=b;sig,ns=struct.unpack_from('<HH',b,0);big=sig==0 and ns==0xffff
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
BASE = 0x140000000
def escribe(e, o, S, X, m):
    """S: section -> RVA; X: symbol -> RVA; m: PE sections [rva, size, file offset] and TLS base."""
    def off(r):
        for va, t, p in m['pe']:
            if va <= r < va + t: return p + r - va
        raise ValueError('address outside the image')
    X = {int(k): v for k, v in X.items()}
    for k, r in S.items():
        k = int(k); s = o.sec[k]; d = bytearray(s['data'])
        for va, si, ty in s['rel']:
            t = X[si]
            if ty == 1: struct.pack_into('<Q', d, va, struct.unpack_from('<Q', d, va)[0] + t + BASE); continue
            a = struct.unpack_from('<i', d, va)[0]
            struct.pack_into('<i', d, va, a + (t - (r + va + ty) if 4 <= ty <= 9 else t if ty == 3 else t - m['tls']))
        p = off(r); e[p:p + len(d)] = d
