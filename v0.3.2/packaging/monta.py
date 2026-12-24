"""Paquete publico v0.3.2: carpeta, ZIP, fuentes, huellas y auditoria. Todo local; no publica."""
import pathlib,shutil,hashlib,zipfile,json,re,subprocess,sys,io
H=pathlib.Path(__file__).resolve().parent;O=H.parent;TF=O/'tigre_de_hierro_f2';V='0.3.2';N=f'TekkenTagNativeRecomp-v{V}-win64';A=H/'dist';X=H/'paquete';L0=H/'lab/l0/TekkenTagNativeRecomp-v0.3.1-win64'
h=lambda b:hashlib.sha256(b if isinstance(b,bytes) else b.read_bytes()).hexdigest();USU=re.compile(r'(?i)c:([\\/]+)users\1isa'+'ac');limpio=lambda t:USU.sub('%USERPROFILE%',t).replace('/c/Users/isa'+'ac','%USERPROFILE%')
def zipea(z,L):
    with zipfile.ZipFile(z,'w',zipfile.ZIP_DEFLATED,compresslevel=9) as f:
        for n,b in sorted(L): i=zipfile.ZipInfo(n,(2026,12,24,0,0,0));i.compress_type=zipfile.ZIP_DEFLATED;i.external_attr=0o644<<16;f.writestr(i,b)
def carpeta(r,pre,ig=()): return [(pre+p.relative_to(r).as_posix(),p.read_bytes()) for p in sorted(r.rglob('*')) if p.is_file() and not any(x in p.relative_to(r).parts for x in(*ig,'__pycache__','build','pruebas','obj','datos'))]
def texto(L): return [(n,limpio(b.decode('utf-8')).encode() if pathlib.PurePath(n).suffix in('.py','.json','.sh','.ps1','.md','.cs','.cpp','.hpp','.inc','.txt') else b) for n,b in L]
if not(X/'builder').exists(): sys.exit('falta builder')
for p in X.iterdir():
    if p.name in('datos','.ironupdater'): sys.exit('hay datos de prueba en el paquete')
    if p.name!='builder': shutil.rmtree(p) if p.is_dir() else p.unlink()
S=zipfile.ZipFile(O/'publicacion_v031/dist/TekkenTagNativeRecomp-v0.3.1-source.zip');SL=[(n.split('/',1)[1],S.read(n)) for n in S.namelist() if not n.endswith('/')]
lz=texto(carpeta(H/'launcher/launcher','launcher/launcher/')+carpeta(H/'launcher/locales','launcher/locales/')+carpeta(H/'ironupdater','ironupdater/')+[('launcher/recomplauncher.json',(H/'launcher/recomplauncher.json').read_bytes()),('COPYING.GPLv3.txt',(L0/'LICENSES/COPYING.GPLv3.txt').read_bytes())])
for d in('bin','LICENSES','docs','source','locales'):(X/d).mkdir()
for n in('SDL2.dll','wgpu_native.dll','dxcompiler.dll'): shutil.copyfile(L0/'bin'/n,X/'bin'/n)
for p in(L0/'LICENSES').iterdir():
    if p.name not in('THIRD_PARTY_NOTICES.txt','WGPU_NATIVE_RUST_CRATES.md'): shutil.copyfile(p,X/'LICENSES'/p.name)
for p in(H/'licencias').iterdir(): shutil.copyfile(p,X/'LICENSES'/p.name)
shutil.copyfile(H/'publico/THIRD_PARTY_NOTICES.txt',X/'LICENSES/THIRD_PARTY_NOTICES.txt')
for n in('README.md','README_ES.md','CHANGELOG.md','CHANGELOG_ES.md'): shutil.copyfile(H/'publico'/n,X/n)
shutil.copyfile(H/'publico/RECOMPLAUNCHER.md',X/'docs/RECOMPLAUNCHER.md')
for p in(H/'launcher/locales').iterdir(): shutil.copyfile(p,X/'locales'/p.name)
for a in(H/'launcher/build/Launcher.exe',H/'launcher/build/Launcher.exe.config',H/'ironupdater/build/IronUpdater.exe',H/'launcher/recomplauncher.json',H/'launcher/recomplauncher.json.license',): shutil.copyfile(a,X/a.name)
(X/'version.json').write_text(json.dumps({'Id':'ttnr','Version':V})+'\n',newline='\n')
en=json.loads((H/'launcher/launcher/engines.json').read_text())[0]
for k,v in en['Files'].items(): assert h(X/'bin'/k)==v,k
B=en['Built'];m={}
for i,k,e in(('avx2','AVX2','TekkenTag.exe'),('sse41','SSE','TekkenTag-sse41.exe')):
    j=(X/f'builder/engine/{i}.json').read_text(encoding='utf-8');assert B[e] in j,i   # el manifiesto exige la misma huella que el launcher
    a=(X/f'builder/engine/{i}.part').read_bytes();b=(H/'motor_f2'/i/e).read_bytes();assert h(b)==B[e]
    m|={f'@{k}@':B[e],f'@{k}P@':h(a),f'@{k}Z@':f'{sum(x!=y for x,y in zip(a,b)):,}'}
D=[('bin/SDL2.dll','SDL 2.30.0'),('bin/dxcompiler.dll','DirectX Shader Compiler 1.9.0.5512'),('bin/wgpu_native.dll','wgpu-native v29.0.1.1'),('builder/llvm/bin/clang.exe','LLVM/clang 23.1.4'),('builder/python/python.exe','Python 3.10.5'),('builder/python/python310.dll','Python 3.10.5'),('builder/bin/eerecomp.exe','ps2-web-recomp, project build'),('builder/bin/vurecomp.exe','ps2-web-recomp, project build'),('builder/bin/vurecomp_exact.exe','ps2-web-recomp, project build')]
m['@DLLS@']='\n'.join(f'| `{f}` | {o} | `{h(X/f)}` |' for f,o in D);t=(H/'publico/PROVENANCE.md').read_text(encoding='utf-8')
for k,v in m.items(): assert k in t,k;t=t.replace(k,v)
(X/'PROVENANCE.md').write_text(t,encoding='utf-8',newline='\n');zipea(X/f'source/TekkenTagNativeRecomp-v{V}-launcher-source.zip',lz)
F=sorted(p for p in X.rglob('*') if p.is_file());(X/'SHA256SUMS.txt').write_text(''.join(f'{h(p)}  {p.relative_to(X).as_posix()}\n' for p in F),encoding='utf-8',newline='\n')
if A.exists(): shutil.rmtree(A)
A.mkdir();Z=A/f'{N}.zip';zipea(Z,[(f'{N}/{p.relative_to(X).as_posix()}',p.read_bytes()) for p in F+[X/'SHA256SUMS.txt']]);(A/f'{Z.name}.sha256').write_text(f'{h(Z)}  {Z.name}\n',newline='\n')
# fuentes: las ya publicadas, con el launcher y el generador nuevos
G=O/'publicacion/operacion_codigo_abierto/fuentes_publicables/TekkenTagNativeRecomp/engine/herramientas/genesis'
s=[(n,b) for n,b in SL if not n.startswith(('launcher_v031/','builder/','builder_tools/','packaging/','LICENSES/')) and n not in('README.md','PROVENANCE.md','SHA256SUMS.txt')]+[('launcher_v032/'+n,b) for n,b in lz]
s+=texto([(n,b) for n,b in carpeta(H/'generador','builder/') if not n.endswith('.exe')]+carpeta(G/'upstream_e026b97','builder_tools/upstream_e026b97/')+carpeta(G/'raiz_a6189b9','builder_tools/raiz_a6189b9/')+[('packaging/'+p.name,p.read_bytes()) for p in(H/'monta.py',H/'monta_constructor.py',H/'lab/vacia.py',H/'lab/coff.py',H/'lab/audita.py',H/'lab/objetos.py')])
s+=texto([('v032/construccion/compilar_tigre.py',(TF/'banco/compila.py').read_bytes()),('v032/CAMBIOS.md',(H/'publico/CAMBIOS_FUENTES.md').read_bytes())])
s+=[('LICENSES/'+p.name,p.read_bytes()) for p in(X/'LICENSES').iterdir()];s=list(dict(s).items())
s.append(('PROVENANCE.md',t.encode()));s.append(('README.md',f'''# TekkenTagNativeRecomp v{V} — project sources / fuentes propias

| Folder | Contents |
|---|---|
| `fuentes/`, `generadores/` | Sources and generators published with v0.2.2, unchanged. They are still the base of the engine |
| `v030/motor/`, `v030/cambios/`, `v030/construccion/` | Engine sources as the v0.3.0 build uses them, the files that replace or extend them, and the build recipe |
| `v031/cambios/`, `v031/construccion/` | The files that change in v0.3.1 (presentation queue, window, IronGS adapter, session log) and their build script. They replace `gs_f4.cpp`, `window_f5.cpp` and `irongs_gs_f5.cpp` |
| `v032/` | What changes in v0.3.2 and the script that builds its engines. The 16:9 menu fix is complete in `builder/ee/recetas.json`; the texture upload fix belongs to IronGS Core and is only described |
| `launcher_v032/` | Complete sources of the launcher and IronUpdater |
| `builder/` | Generator that completes the engine on the user's PC from the user's ISO |
| `builder_tools/` | Sources of its translators: `upstream_e026b97` (`eerecomp`, `vurecomp`) and `raiz_a6189b9` (`vurecomp_exact`). clang, `-std=c++20 -O3 -DNDEBUG -fms-runtime-lib=static` |
| `packaging/` | Scripts that empty the engines and assemble the package |

Finished engines / Motores terminados: `TekkenTag.exe` `{B['TekkenTag.exe']}`, `TekkenTag-sse41.exe` `{B['TekkenTag-sse41.exe']}`.

**Not included:** code generated from the game (the builder makes it from your ISO), the ISO/ELF, IronGS Core (Apache-2.0, private repository),
compilers and SDKs. Without IronGS Core this archive cannot recompile the incomplete engines. `v030/NO_INCLUIDO.json` lists what is
missing by SHA-256.

**No incluido:** código generado a partir del juego (lo crea el generador con tu ISO), ISO/ELF, IronGS Core (Apache-2.0, repositorio privado),
compiladores y SDK. Sin IronGS Core no se pueden volver a compilar los motores incompletos con este archivo.

Licences: ps2-web-recomp MIT; PCSX2-derived helper, launcher, IronUpdater and project code GPL-3.0-or-later; the rest as noted in each file
and in `LICENSES/`. Personal paths of the build machine are replaced with `%USERPROFILE%`.
'''.encode()))
s.append(('SHA256SUMS.txt',''.join(f'{h(b)}  {n}\n' for n,b in sorted(s)).encode()))
P=f'TekkenTagNativeRecomp-v{V}-source';SZ=A/f'{P}.zip';zipea(SZ,[(f'{P}/{n}',b) for n,b in s]);(A/f'{SZ.name}.sha256').write_text(f'{h(SZ)}  {SZ.name}\n',newline='\n')
# auditoria (inc/alt/generated.hpp: cabecera del proyecto con estructuras y declaraciones, revisada; la clasificacion antigua era por carpeta)
B23=O/'legado_hierro_f54/motor_v023';mal=[];todo={};M=json.loads(dict(SL)['fuentes/MANIFIESTO_FUENTES.json']);JUEGO={f['sha256'] for f in M['ficheros'] if f['clase']=='generado_del_juego'}|{h(p) for r in('acabado_de_hierro_f2/privado','legado_hierro_f54/motor_v023/privado','tigre_de_hierro_f2/privado','publicacion_v032/lab/gen/avx2/ee','publicacion_v032/lab/gen/avx2/vu') for p in(O/r).rglob('*') if p.is_file()}
IG={h(p) for r in(B23/'irongs',TF/'motor/nucleo') for p in r.rglob('*') if p.is_file() and p.name not in('LICENSE','NOTICE')};elf=(O/'publicacion/legado_l2b_genesis_ii/trabajo/autonomia1/disc/SLUS_200.01').read_bytes()
import collections
E={elf[i:i+16] for i in range(0,len(elf)-15,4) if len(set(elf[i:i+16]))>6}
def abre(n,b):
    if n.endswith('.zip'):
        z=zipfile.ZipFile(io.BytesIO(b))
        for q in z.namelist():
            if not q.endswith('/'): abre(n+'!'+q,z.read(q))
    else: todo[n]=b
abre(Z.name,Z.read_bytes());abre(SZ.name,SZ.read_bytes())
for n,b in todo.items():
    q=h(b);e=pathlib.PurePath(n).suffix.lower()
    if q in JUEGO and not n.endswith('/builder/inc/alt/generated.hpp'): mal.append(('codigo generado del juego',n))
    if q in IG: mal.append(('fuente de IronGS',n))
    if q in B.values(): mal.append(('motor terminado',n))
    if e in('.iso','.elf','.bin','.ps2','.state','.vram','.flujo','.pdb','.obj','.wav','.ppm','.mcr') or 'SLUS_200' in n.split('/')[-1]: mal.append(('tipo prohibido',n))
    if e in('.exe','.dll') and '-win64.zip!' not in n: mal.append(('ejecutable en fuentes',n))
    if b[:4]==b'\x7fELF' or b[0x8001:0x8006]==b'CD001': mal.append(('imagen del juego',n))
    for pat in(rb'(?i)users[\\/]+isa'+rb'ac',rb'(?i)isaac'+rb'blanco',rb'(?i)u\x00s\x00e\x00r\x00s\x00\\\x00i\x00s\x00a\x00a\x00c',rb'(?i)gh[po]_[a-z0-9]{20}|BEGIN (RSA|OPENSSH) PRIVATE'):
        if re.search(pat,b): mal.append(('dato privado',n))
    if 'packaging' not in n and 'win64.zip!' in n and e in('.md','.txt','.json') and re.search(r'(?i)\bclassic\b|iron edition|paquete privado|private package|no publicar',b.decode('utf-8','replace')): mal.append(('texto interno',n))
    k=sum(b[i:i+16] in E for i in range(0,len(b)-15,4)) if len(b)>64 and ('builder' in n or e in('.exe','.dll')) else 0
    if k: print('  coincidencias con el ELF',k,n)
print('archivos',len(todo),'avisos',len(mal));[print('  ',*x) for x in mal[:40]]
for p in sorted(A.iterdir()): print(p.name,p.stat().st_size,h(p))
