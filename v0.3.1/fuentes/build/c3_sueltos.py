"""CIERRE F3 - objetos pendientes de F2: p61_sio2.cpp.obj (phase61, su build61.py lo compilaba con cwd=work/build-phase4),
profile_win.cpp.obj (phase28/B0/host-profile_win.cpp.cmd) y version.res (technical_preview_2_rc2/build/resource.cmd).
Se prueba el directorio de trabajo historico (work/build-phase4) y el del script. Comparacion ignorando solo TimeDateStamp COFF."""
import hashlib, json, pathlib, subprocess
R = pathlib.Path(r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro'); O = R / 'outputs'; LAB = O / 'cierre_f3'; CL = LAB / 'limpio/sueltos'; CL.mkdir(parents=True, exist_ok=True)
BS = chr(92)
J = [('p61_sio2.cpp.obj', 'phase61/build-61e4dm/e4dm/p61_sio2.cpp.obj', 'phase61/build-61e4dm/e4dm/compile-sio2.cmd'),
     ('profile_win.cpp.obj', 'phase28/B0/host/profile_win.cpp.obj', 'phase28/B0/host-profile_win.cpp.cmd'),
     ('version.res', 'technical_preview_2_rc2/build/version.res', 'technical_preview_2_rc2/build/resource.cmd')]
def coff_eq(a, b, res=False):
    if res: return a == b
    ts = range(8, 12) if a[2:4] == b'\xff\xff' else range(4, 8)
    return len(a) == len(b) and all(a[i] == b[i] or i in ts for i in range(len(a)))
out = []
for name, obj, cmd in J:
    o = O / obj; c = (O / cmd).read_text(errors='replace'); hit = [p for p in (str(o), o.as_posix()) if p in c]; assert hit, name
    for cwd in (R / 'work/build-phase4', (O / cmd).parent):
        new = CL / f'{cwd.name}_{name}'; s = CL / f'{cwd.name}_{name}.cmd'; s.write_text(c.replace(hit[0], str(new) if BS in hit[0] else new.as_posix()))
        p = subprocess.run(['cmd', '/c', str(s)], cwd=str(cwd), capture_output=True, text=True, errors='replace')
        r = {'objeto': obj, 'script': cmd, 'cwd': str(cwd), 'rc': p.returncode}
        if p.returncode or not new.exists(): r['estado'] = 'FALLO'; r['error'] = (p.stdout + p.stderr)[-300:]
        else:
            a, b = o.read_bytes(), new.read_bytes(); r['estado'] = 'EQUIVALENTE' if coff_eq(a, b, name.endswith('.res')) else f'DISTINTO ({len(a)}/{len(b)})'
        out.append(r); print(name, cwd.name, r['estado'], r.get('error', '')[-150:])
        if r['estado'] == 'EQUIVALENTE': break
json.dump(out, open(LAB / 'sueltos_reconstruccion.json', 'w', encoding='utf-8'), indent=1)
