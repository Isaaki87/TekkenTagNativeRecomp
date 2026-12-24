"""Laboratorio: a partir de los motores certificados y de los objetos generados, crea el motor con huecos y su manifiesto."""
import sys,json,pathlib,hashlib,struct;sys.path[:0]=['generador']
import coff as gc, importlib.util
sp=importlib.util.spec_from_file_location('lc','lab/coff.py');lc=importlib.util.module_from_spec(sp);sp.loader.exec_module(lc)
w=pathlib.Path(sys.argv[1]);isa=sys.argv[2];D=pathlib.Path(f'../acabado_de_hierro_f1b/compila/f1b/candidato_{isa}');exe=D/{'avx2':'TekkenTag.exe','sse41':'TekkenTag-sse41.exe'}[isa]
e=lc.Exe(exe);m=lc.mapa(D/'ps2run.map');E0=bytes(e.b);H=bytearray(E0);objs=sorted({v for d in m.values() for v in d})
def nombre(n):
    c=[z for z in objs if z.lower().endswith(('/' if 0 else '')+n.lower()+'.obj') or z.lower().endswith(n.lower()+'.cpp.obj')];return c
Q=lambda n:any(z in n for z in('vu0_native_','vu0_b1c_','p40_apply','p50_image_match','g_vu0_images@','vu0_code_','vu0_entries_','??$lanes@')) and not n.startswith(('?vu0_native_7A849CC518A9087B@vu','?vxa')) and 'vu0_native_table' not in n
MAN={'final':hashlib.sha256(E0).hexdigest(),'pe':[[s[1],s[2],s[3]] for s in e.sec],'tls':next((s[1] for s in e.sec if s[4]=='.tls'),0),'objetos':{}};tot=0;huecos=[]
for p in sorted((w/'obj').glob('*.obj')):
    o=lc.Obj(p);n=p.stem
    # etiqueta del objeto en el mapa: la del primer simbolo externo de codigo
    ex=[a for a,v,sn,cl in o.sym.values() if sn>0 and cl==2 and a in m and not a.startswith(('__real','__xmm','__ymm','??_C'))]
    cl_={'unit_':'?'+n+'@gen','table':'?kUnits','vu1_t':'?register_generated_vu@','vu1_0':'?vu1_','p61_v':'?vu1_'}.get(n[:5],'');z=[a for a in ex if a.startswith(cl_)];et='vu_micro.obj' if n=='vu_micro' else next(iter(m[(z or ex)[0]]))
    if not z: print('etiqueta',n,et,ex[:4])
    S,X,mal=lc.resuelve(o,e,m,et,Q if n=='vu_micro' else lambda z:True)
    # tablas de datos sin funcion propia
    pend=False
    for i,(a,v,sn,cl) in o.sym.items():
        if sn>0 and S[sn-1] is None and not a.startswith('.') and o.sec[sn-1]['name'].startswith(('.rdata','.data')) and o.sec[sn-1]['data'] is not None and a in m and (n!='vu_micro' or Q(a)):
            r=next((z for k,z in m[a].items() if k.endswith(et)),None)
            if r is not None:S[sn-1]=r-v;pend=True
    if pend:
        # segunda vuelta con esas secciones como semilla
        for k,s in enumerate(o.sec):
            if S[k] is None or s['data'] is None: continue
            for va,si,ty in s['rel']:
                if si in X: continue
                q=e.off(S[k])+va;a,v,sn,cl=o.sym[si]
                X[si]=(struct.unpack_from('<Q',e.b,q)[0]-struct.unpack_from('<Q',s['data'],va)[0]-gc.BASE) if ty==1 else (struct.unpack_from('<i',e.b,q)[0]-struct.unpack_from('<i',s['data'],va)[0]+(S[k]+va+ty if 4<=ty<=9 else 0))
                if sn>0 and S[sn-1] is None and o.sec[sn-1]['name'].startswith('.rdata') and o.sec[sn-1]['data'] is not None and ty==1: S[sn-1]=X[si]-v
    SS={k:r for k,r in enumerate(S) if r is not None and o.sec[k]['data'] is not None and o.sec[k]['name'].startswith(('.text','.rdata')) and len(o.sec[k]['data'])}
    US={si for k in SS for _,si,_ in o.sec[k]['rel']};XX={si:X[si] for si in US}
    MAN['objetos'][n]=[SS,XX]
    if mal: print('conflictos',n,mal[:3])
    for k,r in SS.items():
        q=e.off(r);l=len(o.sec[k]['data']);H[q:q+l]=bytes(l);tot+=l;huecos.append((r,l))
    sin=[(s['name'],len(s['data']),[a for a,v,sn,c in o.sym.values() if sn==k+1][-1][:50]) for k,s in enumerate(o.sec) if k not in SS and s['data'] and s['name'].startswith(('.text','.rdata')) ]
    sin=[z for z in sin if not(z[0].startswith('.text') and z[1]<400) and not z[2].startswith(('__','??_C'))]
    if n!='vu_micro' and sin: print('sin colocar',n,sin[:5])
    if n=='vu_micro': print('vu sin colocar',[z for z in sin if z[1]>60])
MAN['hueco']=hashlib.sha256(H).hexdigest();O=pathlib.Path('lab/huecos');O.mkdir(exist_ok=True);(O/f'{isa}.exe').write_bytes(H);(O/f'{isa}.json').write_text(json.dumps(MAN,separators=(',',':')))
import genera
r=genera.rellena(w,bytes(H),(O/f'{isa}.json').read_text());print(isa,'relleno identico',r==E0,'huecos',len(huecos),tot,'manifiesto',(O/f'{isa}.json').stat().st_size)
