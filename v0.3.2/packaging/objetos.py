"""Objetos derivados del juego, generados desde la ISO con el constructor: base para vaciar los motores. 4 compilaciones."""
import sys,pathlib,shutil,time
sys.path.insert(0,'generador');import genera
ISO=r'C:\recopilaciones\Tekken Tag Tournament (USA) (v2.00)\ISO\SLUS-20001 (2.00).iso';isa=sys.argv[1];w=pathlib.Path('lab/gen',isa).resolve()
assert not w.exists();w.mkdir(parents=True);t=time.time();genera.fuentes(ISO,w);genera.compila(w,isa,r'C:\Program Files\LLVM\bin\clang++.exe',4);print(isa,len(list((w/'obj').glob('*.obj'))),round(time.time()-t,1),'s')
