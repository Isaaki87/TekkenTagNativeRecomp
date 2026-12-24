"""TIGRE F2: motores AVX2 y SSE4.1 de la v0.3.1 con A+B (core2_upload.cpp y core2_renderer.cpp). "control" = mismas fuentes selladas: debe dar los motores publicados. Maximo 4 trabajos."""
import subprocess,pathlib,re,shutil,time,sys,hashlib,os,json,concurrent.futures as cf
H=pathlib.Path(__file__).resolve().parent.parent;O=H.parent;F=O/'legado_hierro_f54';B=F/'irongs_build';A=r'C:\Program Files\LLVM\bin\llvm-ar.exe';N=sys.argv[1];C=H/'compila'/N;K=C/'core';sys.argv=[sys.argv[0],*sys.argv[2:]]
alt=dict(x.split('=') for x in sys.argv[1:] if '=' in x);DBG=[];SEL={'core2_upload.cpp':F/'motor_v023/irongs/src/core2','core2_renderer.cpp':O/'acabado_de_hierro_f3/motor/nucleo'}
if not K.exists(): C.mkdir(parents=True,exist_ok=True);shutil.copytree(O/'acabado_de_hierro_f3/compila/core',K,ignore=shutil.ignore_patterns('*.d'))
T=[l for l in subprocess.run(['ninja','-C',str(B),'-t','commands','coregs','coregs_gpu','coregs_core'],capture_output=True,text=True).stdout.splitlines() if ' -c ' in l]
SRC=(F/'motor_v023/irongs/src').as_posix()
import os;NUC=pathlib.Path(os.environ.get('NUC',str(H/'motor/nucleo')))
def uno(n):
    q=[x for x in T if re.search(r'-c \S*[/\\]'+re.escape(n)+r'(\s|$)',x)];assert len(q)==1,(n,len(q));l=q[0]
    src=re.search(r'-c (\S*'+re.escape(n)+')',l)[1];lib=re.search(r'CMakeFiles[\\/](\w+)\.dir',l)[1];o=K/(n+'.obj');d='' if n.startswith('hw_gs_backend') else '/core2'
    X=f'-fprofile-use="{F.as_posix()}/motor_v023/irongs_pgo/core.profdata" -flto=thin -Wno-profile-instr-unprofiled -Wno-profile-instr-out-of-date -Wno-backend-plugin {" ".join(DBG)} -iquote "{SRC}{d}" -iquote "{(O/"acabado_de_hierro_f3/motor/nucleo").as_posix()}"'
    # la fuente se nombra por su ruta sellada (el perfil PGO va por ruta); el candidato la sustituye con un mapa virtual
    f=str(SEL[n]/n) if n=='core2_renderer.cpp' else (SEL[n]/n).as_posix()
    if N!='control':
        w=C/f'mapa_{n}.json';w.write_text(json.dumps({'version':0,'case-sensitive':'false','roots':[{'type':'file','name':str(SEL[n]/n),'external-contents':str(NUC/n)}]}));X+=f' -ivfsoverlay "{w}"'
    c=re.sub(r'-MF \S+',lambda m:f'-MF "{o}.d"',re.sub(r'-o \S+\.obj',lambda m:f'-o "{o}" '+X,l)).replace('-c '+src,f'-c "{f}"')
    r=subprocess.run(c,cwd=B,capture_output=True,text=True,errors='replace')
    if r.returncode: raise SystemExit(n+'\n'+'\n'.join(x for x in r.stderr.splitlines() if 'error' in x)[:2500])
    return n,lib,o
t=time.time()
with cf.ThreadPoolExecutor(4) as x: R=list(x.map(uno,('core2_renderer.cpp','core2_upload.cpp')))
for n,lib,o in R:
    v=subprocess.run([A,'p',str(K/f'{lib}.lib'),n+'.obj'],capture_output=True).stdout;print(n,'objeto igual al sellado',v==o.read_bytes())
    subprocess.run([A,'rcs',str(K/f'{lib}.lib'),str(o)],check=True)
print('core',round(time.time()-t),'s',flush=True)
if os.environ.get('SOLO'): raise SystemExit(0)
# resto: la receta de F1B, con sus fuentes y objetos sellados
s=(O/'acabado_de_hierro_f1b/banco/compilar.py').read_text('utf-8')
s=s[:s.index("REF={'avx2'")].replace("H=pathlib.Path(__file__).resolve().parent.parent","H=O_/'acabado_de_hierro_f1b'").replace("B=H/'compila/f1b'","B=C_").replace("H.parent/'acabado_de_hierro_f3/compila/core'","C_/'core'").replace("obj=B/f'{nombre}.obj';run([CXX,","obj=B/f'{nombre}.obj';run([CXX,*DBG_,").replace("ThreadPoolExecutor(3)","ThreadPoolExecutor(4)")
s=s.replace("efectivo__gs_c1=H/'motor/gs_f1b.cpp'","efectivo__gs_c1=GS_").replace("f(H/'motor/irongs_gs_f1b.cpp')","f(IG_)")
g=dict(O_=O,C_=C,DBG_=DBG,GS_=H/alt['gs'] if 'gs' in alt else O/'acabado_de_hierro_f1b/motor/gs_f1b.cpp',IG_=H/alt['irongs'] if 'irongs' in alt else O/'acabado_de_hierro_f1b/motor/irongs_gs_f1b.cpp',__name__='x');exec(compile(s,'f1b','exec'),g)
q=(O/'acabado_de_hierro_f1b/banco/compilar.py').read_text('utf-8');q=q[q.index("EE={t['k']"):q.index("for m in('avx2'")];
q=q.replace("""'"'+f(K2/f""","""'"'+f(UNI_[M['ee']+'/'+i] if M['ee']+'/'+i in UNI_ else K2/f""")
# menu 16:9: la unidad del juego que dibuja la interfaz 2D (sin UNI: la sellada; UNI=ruta: la sustituye)
g['UNI_']={}
ISAS=tuple(os.environ.get('ISAS','avx2,sse41').split(','))
def unidades(ruta,pre):   # todas las unit_*.cpp de una carpeta
    mm=json.loads(g['mp']);F_={p.name:p for p in pathlib.Path(ruta).glob('unit_*.cpp')}
    def pon(es):
        n=0
        for x in es:
            if x['type']!='file': n+=pon(x['contents']);continue
            b=x['external-contents'].replace('\\','/').split('/')[-1]
            if b in F_: x['external-contents']=str(F_[b]).replace('\\','/');n+=1
        return n
    n=pon(mm['roots']);assert n>=len(F_);w=C/f'mapa_{pre}.json';w.write_text(json.dumps(mm))
    T_=[(m,b,next(t['k'] for t in g['R']['unidades'] if t['k'].startswith(f'ee_{m}/') and t['main'].replace('\\','/').endswith('/'+b))) for m in ISAS for b in F_]
    with cf.ThreadPoolExecutor(4) as x: return dict(zip([k for _,_,k in T_],x.map(lambda a:g['comp'](a[2],f'{pre}_{a[0]}_{a[1][5:9]}',None,w),T_)))
igual=lambda a,b:(lambda a,b:a[:4]+a[8:]==b[:4]+b[8:])(pathlib.Path(a).read_bytes(),pathlib.Path(b).read_bytes())   # sin la fecha del objeto
if os.environ.get('UNI'):
    U_=pathlib.Path(os.environ['UNI'])
    if 'SOLO_LAB' not in os.environ:
        z=C/'selladas';z.mkdir(exist_ok=True);[shutil.copyfile(O/'legado_hierro_f54/motor_v023/privado/ee'/p.name,z/p.name) for p in U_.glob('unit_*.cpp')]
        for k,o in unidades(z,'sellada').items(): print('unidad sin cambios igual a la sellada',k,igual(o,g['BB']/'obj'/(k.replace('/','_')+'.obj')))
        shutil.rmtree(z)
    g['UNI_']=unidades(U_,'menu')
exec(compile(q,'enl','exec'),g)
PUB={'avx2':'4f916e0f81f53e9e6d801d434eb7f4ad852b6e30b9e29089fbf54692ca34dd36','sse41':'425bf693'}
for m in ISAS:
    _,_,h_=g['enlaza'](m,'candidato');print(N,m,h_,'= v0.3.1' if h_.startswith(PUB[m]) else 'distinto de v0.3.1',round(time.time()-t),'s',flush=True)
