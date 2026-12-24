"""CIERRE F3 - miembros de ps2runtime.lib (F74) no reproducidos con build-phase4: se prueban recetas candidatas por orden
  R1 = receta F74 (vif_hierro_f1/construir.sh: arbol tekken-phase44-profile/runtime, -DPS2_WIN_QUEUE_WAKEUP=1 -DP45_VU_SPIN_US=20 -DP47_SPSC_FULLWAIT_FIX=1)
  R1v = R1 + -DPS2_VU0_GENERATED del arbol phase44 (como build-phase4)
  R2 = phase28/B0/runtime-<ruta>.cpp.cmd ;  queue: comando literal de phase74/F74/compile-queue-f74.log
Comparacion ignorando solo TimeDateStamp COFF."""
import json, pathlib, re, subprocess
R = pathlib.Path(r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro'); O = R / 'outputs'; LAB = O / 'cierre_f3'; CL = LAB / 'limpio/runtime'; CL.mkdir(parents=True, exist_ok=True)
BS = chr(92); CXX = r'"C:\Program Files\LLVM\bin\clang++.exe"'; ENV = str(O / 'phase9/scripts/env.cmd')
W = '%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/work/tekken-phase44-profile/runtime'
FL = (f'-DPS2_GPU -DPS2_WIN_QUEUE_WAKEUP=1 -I{W}/include -I{W}/src -I%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/work/deps/wgpu-windows/include '
      '-O3 -DP45_VU_SPIN_US=20 -DP47_SPSC_FULLWAIT_FIX=1 -DNDEBUG -std=gnu++20 -D_DLL -D_MT -Xclang --dependent-lib=msvcrt')
VU0 = '-DPS2_VU0_GENERATED=\\"%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/work/tekken-phase44-profile/generated/vu0/vu0_exact.inc\\"'
lib = json.load(open(LAB / 'libs_reconstruccion.json', encoding='utf-8'))['ps2runtime']
def coff_eq(a, b):
    ts = range(8, 12) if a[2:4] == b'\xff\xff' else range(4, 8)
    return len(a) == len(b) and all(a[i] == b[i] or i in ts for i in range(len(a)))
def run(cmd, new, member):
    s = new.with_suffix('.cmd'); s.write_text('@echo off\n' + cmd + '\n')
    p = subprocess.run(['cmd', '/c', str(s)], cwd=str(R / 'work/build-phase4'), capture_output=True, text=True, errors='replace')
    if p.returncode or not new.exists(): return 'FALLO ' + (p.stdout + p.stderr)[-160:].replace('\n', ' ')
    return 'EQUIVALENTE' if coff_eq(member, new.read_bytes()) else f'DISTINTO ({len(member)}/{new.stat().st_size})'
out = []
for m in lib:
    if m['estado'] == 'EQUIVALENTE': out.append({'i': m['i'], 'miembro': m['miembro'], 'receta': 'build-phase4', 'estado': 'EQUIVALENTE'}); continue
    member = (LAB / 'miembros/ps2runtime' / f"{m['i']:03d}_{m['miembro']}").read_bytes()
    rel = m['edge'].split('runtime/src/', 1)[1][:-4] if 'runtime/src/' in m['edge'] else None
    cands = []
    if m['miembro'] == 'queue.cpp.obj':
        q = (O / 'phase74/F74/compile-queue-f74.log').read_text(errors='replace').splitlines()[0].replace(r'C:\Program Files\LLVM\bin\clang++.exe', CXX, 1)
        cands.append(('F74-queue', q))
    if rel:
        cands += [('R1', f'call "{ENV}" {CXX} {FL} -o "{{o}}" -c {W}/src/{rel}'), ('R1v', f'call "{ENV}" {CXX} {FL} {VU0} -o "{{o}}" -c {W}/src/{rel}')]
        b0 = O / 'phase28/B0' / ('runtime-' + rel.replace('/', '_') + '.cmd')
        if b0.exists(): cands.append(('R2-B0', b0.read_text(errors='replace')))
    r = {'i': m['i'], 'miembro': m['miembro'], 'intentos': []}
    for tag, c in cands:
        new = CL / f"{m['i']:03d}_{tag}_{m['miembro']}"
        if '{o}' in c: cmd = c.replace('{o}', str(new))
        else:
            o = re.search(r'-o\s+("[^"]+"|\S+)', c).group(1); cmd = c.replace(o, f'"{new}"')
            if not cmd.lstrip().startswith(('call', '@echo')): cmd = f'call "{ENV}" ' + cmd
        e = run(cmd, new, member); r['intentos'].append({'receta': tag, 'estado': e, 'comando': cmd[-900:]})
        if e == 'EQUIVALENTE': r['receta'] = tag; break
    r['estado'] = 'EQUIVALENTE' if r.get('receta') else 'NO_REPRODUCIDO'; out.append(r)
    print(m['i'], m['miembro'], r['estado'], r.get('receta', ''), [x['estado'][:40] for x in r['intentos']])
json.dump(out, open(LAB / 'runtime_reconstruccion.json', 'w', encoding='utf-8'), indent=1)
print('ps2runtime', sum(x['estado'] == 'EQUIVALENTE' for x in out), '/', len(out))
