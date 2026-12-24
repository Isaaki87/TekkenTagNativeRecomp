"""ACABADO F5: solo ventana (combinacion del menu) y adaptador (telemetria). El resto son los objetos sellados de F1, F2 y F3. "control" enlaza F3 sin cambios y debe dar sus motores. Maximo 4 trabajos."""
import json,os,pathlib,subprocess,hashlib,sys,shutil,time
from concurrent.futures import ThreadPoolExecutor
H=pathlib.Path(__file__).resolve().parent.parent;F=H.parent/'legado_hierro_f54';BASE=F/'motor_v023';BB=F/'build_base';B=H/'compila/f5';B.mkdir(parents=True,exist_ok=True)
R=json.loads((BASE/'receta.json').read_text(encoding='utf-8'));L=pathlib.Path(r'C:\Program Files\LLVM\bin');CXX=str(L/'clang++.exe')
e=subprocess.run(f'call "{R["toolchain"]["vcvars"]}" >nul && set',shell=True,capture_output=True,text=True,errors='replace').stdout
ENV=dict(l.split('=',1) for l in e.splitlines() if '=' in l and not l.startswith('='));ENV['TMP']=ENV['TEMP']=str(B)
f=lambda p:str(p).replace('\\','/');sub=lambda s,c='':s.replace('{BASE}',f(BASE)).replace('{IRONGS}',c or f(H.parent/'acabado_de_hierro_f3/compila/core')).replace('{BUILD}',f(BB));sha=lambda p:hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
def run(c,n):
    p=subprocess.run(c,env=ENV,cwd=B,capture_output=True,text=True,errors='replace');(B/f'{n}.log').write_text(subprocess.list2cmdline(c)+'\n'+p.stdout+p.stderr,encoding='utf-8')
    if p.returncode: print('FALLO',n,'\n'.join(l[-230:] for l in (p.stdout+p.stderr).splitlines() if 'error' in l)[:2500]);raise SystemExit(1)
U={t['k']:t for t in R['unidades']};mp=(BB/'mapa.json').read_text();O=H.parent
def mapa(n,**c):
    m=json.loads(mp);q=[0]
    def pon(es):
        for x in es:
            if x['type']!='file': pon(x['contents']);continue
            e=x['external-contents'].replace('\\','/')
            for a,b in c.items():
                if e.endswith(a.replace('__','/')+'.cpp'): x['external-contents']=f(b);q[0]+=1
    pon(m['roots']);assert q[0]>=len(c) or n=='sio',(n,q);(B/f'mapa_{n}.json').write_text(json.dumps(m));return B/f'mapa_{n}.json',pon
def comp(k,nombre,main=None,mapa=None,extra=()):
    t=U[k];o=[]
    for n,v in enumerate(t['vfs']): p=B/f'{nombre}.{n}.json';p.write_text(json.dumps(v));o+=['-ivfsoverlay',str(p)]
    obj=B/f'{nombre}.obj';run([CXX,*[sub(x) for x in t['args']],*extra,'-ivfsoverlay',str(mapa or BB/'mapa.json'),*o,'-c',main or sub(t['main']),'-o',str(obj)],nombre);return obj
K=O/'acabado_de_hierro_f1/compila/f1';K2=O/'acabado_de_hierro_f2/compila/f2'
mw,_=mapa('win',host__window_f6=H/'motor/window_f5.cpp');K3=O/'acabado_de_hierro_f3/compila/f3'
I=('-I'+f(BASE/'motor/efectivo/irongs'),'-I'+f(H/'motor'));W=('-I'+f(H/'motor'),);t0=time.time()
with ThreadPoolExecutor(4) as x:
    q=[x.submit(comp,'irongs_gs','irongs_f5',f(H/'motor/irongs_gs_f5.cpp'),None,I),x.submit(comp,'window','window_f5',None,mw,W),x.submit(comp,'window','window_banco',None,mw,(*W,'-UF2_VPAD_TEST','-DF2_VPAD_TEST=1'))]
    ig,wi,wb=[y.result() for y in q]
print('compilado',round(time.time()-t0,1),'s')
REF={'avx2':'26b61e835022af80','sse41':'67c37c24da557ccd'};EE={t['k']:t['main'].replace('\\','/').split('/')[-1][5:9] for t in R['unidades'] if t['k'].startswith('ee_')};EE={k:v for k,v in EE.items() if v in('0005','000B','000C','001F')}
def enlaza(m,modo):
    M=R['motores'][m];out=B/f'{modo}_{m}';out.mkdir(parents=True,exist_ok=True);c=modo=='control';core=''
    rsp=out/'unidades.rsp';rsp.write_text('\n'.join('"'+f(K2/f"{M['ee']}_{EE[M['ee']+'/'+i]}.obj" if M['ee']+'/'+i in EE else BB/'obj'/f"{M['ee']}_{i}.obj")+'"' for i in M['orden'])+'\n')
    def ex(x):
        if x=='{UNITS}': return ['@'+str(rsp)]
        if x=='{RES}': return [str(BB/'version.res')]
        if x.startswith('{OBJ:'):
            k=x[5:-1];d={'gs_c1':K/'gs_f4.obj','irongs_gs':K3/'irongs_f3.obj','window':K3/'window_f3.obj','ic_ttt':K2/'ic_ttt.obj','sio2':K3/'sio2_f3.obj'}
            if not c: d.update(irongs_gs=ig,window=wb if modo=='banco' else wi)
            if k=='vif_x': return [str(BB/'obj/vif_x.obj'),str(K/'queue_f3.obj')]
            return [str(d.get(k) or BB/'obj'/(k.replace('/','_')+'.obj'))]
        if x.startswith('{LIB:'): return [str(BB/(x[5:-1]+'.lib'))]
        return [sub(x,core).replace('{OUT}',str(out))]
    run([CXX,*[z for x in R['enlace'] for z in ex(x)],'-lgdi32','-luser32','-Xlinker',f"/timestamp:{M['timestamp']}"],f'enlace_{modo}_{m}')
    ex_=out/M['fichero'];gen=out/'TekkenTag.exe'
    if gen!=ex_: gen.replace(ex_)
    return m,modo,sha(ex_)
for m in('avx2','sse41'):
    for o in('control','candidato','banco'):
        if o=='control' and '--sin-control' in sys.argv: continue
        m,o,h=enlaza(m,o);print(o,m,h[:16],('IDENTICO A F3' if h[:16]==REF[m] else 'DISTINTO') if o=='control' else '',flush=True)
