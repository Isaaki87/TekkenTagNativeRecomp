"""CIERRE F3 - p61_sio2.cpp.obj: la fuente exacta es runtime/src/iop/sio2.cpp en el commit 7edebc1 (phase61D) de work/tekken-phase38-asynclog,
restaurada despues en el arbol de trabajo. Se extrae con `git show` (sin tocar el arbol) y se compila con el comando literal de
phase61/build-61e4dm/e4dm/compile-sio2.cmd + -ivfsoverlay que mapea la ruta original al archivo extraido (misma ruta virtual)."""
import json, pathlib, subprocess
R = pathlib.Path(r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro'); O = R / 'outputs'; LAB = O / 'cierre_f3'; D = LAB / 'sio2'; D.mkdir(exist_ok=True)
WT = R / 'work/tekken-phase38-asynclog'; ORIG = '%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/work/tekken-phase38-asynclog/runtime/src/iop/sio2.cpp'
src = D / 'sio2_7edebc1.cpp'
src.write_bytes(subprocess.run(['git', '-C', str(WT), 'show', '7edebc1:runtime/src/iop/sio2.cpp'], capture_output=True, check=True).stdout)
ov = D / 'overlay.json'
ov.write_text(json.dumps({'version': 0, 'case-sensitive': 'false', 'use-external-names': False, 'roots': [{'name': ORIG.rsplit('/', 1)[0], 'type': 'directory', 'contents': [{'name': 'sio2.cpp', 'type': 'file', 'external-contents': src.as_posix()}]}]}, indent=1))
cmd = (O / 'phase61/build-61e4dm/e4dm/compile-sio2.cmd').read_text()
old = '%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/outputs/phase61/build-61e4dm/e4dm/p61_sio2.cpp.obj'; assert cmd.count(old) == 1
new = D / 'p61_sio2.cpp.obj'
cmd = cmd.replace(old, new.as_posix()).replace(' -c ' + ORIG, f' -ivfsoverlay {ov.as_posix()} -c ' + ORIG); assert '-ivfsoverlay' in cmd
s = D / 'compile.cmd'; s.write_text(cmd)
p = subprocess.run(['cmd', '/c', str(s)], cwd=str(R / 'work/build-phase4'), capture_output=True, text=True, errors='replace')
a = (O / 'phase61/build-61e4dm/e4dm/p61_sio2.cpp.obj').read_bytes(); b = new.read_bytes() if new.exists() else b''
ts = range(8, 12) if a[2:4] == b'\xff\xff' else range(4, 8)
eq = len(a) == len(b) and all(a[i] == b[i] or i in ts for i in range(len(a)))
print('rc', p.returncode, (p.stdout + p.stderr)[-300:], 'tamanos', len(a), len(b), 'EQUIVALENTE' if eq else 'DISTINTO')
json.dump({'fuente': 'git show 7edebc1:runtime/src/iop/sio2.cpp', 'estado': 'EQUIVALENTE' if eq else 'DISTINTO', 'comando': cmd}, open(LAB / 'sio2_reconstruccion.json', 'w', encoding='utf-8'), indent=1)
