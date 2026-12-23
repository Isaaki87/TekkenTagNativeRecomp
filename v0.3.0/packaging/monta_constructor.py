"""Monta la carpeta builder/ del paquete: generador, motores con huecos, clang y Python minimos."""
import pathlib,shutil,zipfile,json,sys
H=pathlib.Path(__file__).resolve().parent;D=H/'paquete/builder';L=pathlib.Path(r'C:\Program Files\LLVM');PY=pathlib.Path(r'C:\Python')
if D.exists(): shutil.rmtree(D)
D.mkdir(parents=True);cp=lambda a,b:(b.parent.mkdir(parents=True,exist_ok=True),shutil.copyfile(a,b))
for f in (H/'generador').rglob('*'):
    if f.is_file() and '__pycache__' not in f.parts: cp(f,D/f.relative_to(H/'generador'))
for i in('avx2','sse41'): cp(H/f'lab/huecos/{i}.exe',D/f'engine/{i}.part');cp(H/f'lab/huecos/{i}.json',D/f'engine/{i}.json')
cp(L/'bin/clang++.exe',D/'llvm/bin/clang.exe')
need=set(json.loads((H/'lab/cabeceras_clang.json').read_text()))
for n in need: cp(L/'lib/clang/23/include'/n,D/'llvm/lib/clang/23/include'/n)
for f in('python.exe','python310.dll'): cp(PY/f,D/'python'/f)
cp(PY/'LICENSE.txt',D/'python/LICENSE.txt')
fuera={'test','idlelib','tkinter','lib2to3','ensurepip','distutils','site-packages','turtledemo','unittest','pydoc_data','asyncio','sqlite3','curses','venv','wsgiref','xmlrpc','msilib','dbm','ctypes','__pycache__','email','http','html','xml','urllib','multiprocessing','logging','zoneinfo'}
with zipfile.ZipFile(D/'python/python310.zip','w',zipfile.ZIP_DEFLATED) as z:
    for f in sorted((PY/'Lib').rglob('*.py')):
        r=f.relative_to(PY/'Lib')
        if r.parts[0] in fuera-{'logging','urllib'} or '__pycache__' in r.parts: continue
        z.writestr(zipfile.ZipInfo(r.as_posix(),(2022,6,6,0,0,0)),f.read_bytes(),zipfile.ZIP_DEFLATED)
shutil.copy2(H/'licencias/LLVM-LICENSE.txt',D/'llvm/LICENSE.txt')
(D/'python/python310._pth').write_text('python310.zip\n')
n=[f for f in D.rglob('*') if f.is_file()];print(len(n),sum(f.stat().st_size for f in n)//1000000,'MB')
