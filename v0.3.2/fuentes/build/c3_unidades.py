"""CIERRE F3 - recompila desde cero las 54 unidades EE de units.rsp (enlace de cand9) con su receta original:
 - doble_filo/ediv/build/obj/*  -> linea '> ' exacta de doble_filo/ediv/build/construir.log que produce ese objeto
 - claude/rescate/build/umac/obj/* -> compile_cmd_example.txt de umac con la unidad sustituida (misma receta para todas, build.json)
 - technical_preview_2_rc2/build/unit_00xx.obj -> su .cmd
Salida en cierre_f3/limpio/unidades, comparacion ignorando solo TimeDateStamp COFF."""
import concurrent.futures as cf, hashlib, json, pathlib, re, subprocess
O = pathlib.Path(r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro\outputs'); LAB = O / 'cierre_f3'; CL = LAB / 'limpio/unidades'; CL.mkdir(parents=True, exist_ok=True)
BS = chr(92); ENV = str(O / 'phase9/scripts/env.cmd')
units = [t.strip('"') for t in re.findall(r'"[^"]+"|\S+', (O / 'technical_preview_2_rc2/build/units.rsp').read_text())]
ediv = [l[2:] for l in (O / 'doble_filo/ediv/build/construir.log').read_text(errors='replace').splitlines() if l.startswith('> ') and ' -c ' in l]
umac = (O / 'claude/rescate/build/umac/compile_cmd_example.txt').read_text().strip()
def coff_eq(a, b):
    ts = range(8, 12) if a[2:4] == b'\xff\xff' else range(4, 8)
    return len(a) == len(b) and all(a[i] == b[i] or i in ts for i in range(len(a)))
def recipe(u):
    w = u.replace('/', BS); name = pathlib.Path(w).name
    if 'doble_filo' in w:
        c = [l for l in ediv if ('-o ' + w) in l]; assert len(c) == 1, (u, len(c)); return 'ediv', c[0], w
    if 'umac' in w:
        src = name.replace('.cpp.obj', '.cpp'); c = umac.replace(BS + 'obj' + BS + 'unit_0000.cpp.obj', BS + 'obj' + BS + name).replace(BS + 'unit_0000.cpp', BS + src)
        assert c.count(name) == 1 and c.count(src) == 2, u; return 'umac', f'call "{ENV}" "{c.split(".exe ", 1)[0]}.exe" {c.split(".exe ", 1)[1]}', w
    t = (O / 'technical_preview_2_rc2/build' / name.replace('.obj', '.cmd')).read_text(); line = [l for l in t.splitlines() if w in l][0]; return 'tp2', line, w
def job(i_u):
    i, u = i_u; kind, c, w = recipe(u); new = CL / f'{i:02d}_{pathlib.Path(w).name}'
    c2 = c.replace(w, str(new)); s = CL / f'{i:02d}.cmd'; s.write_text('@echo off\n' + c2 + f' -MD -MF "{new}.d"\n')
    p = subprocess.run(['cmd', '/c', str(s)], capture_output=True, text=True, errors='replace')
    r = {'i': i, 'unidad': u, 'receta': kind, 'comando': c}
    if p.returncode or not new.exists(): r['estado'] = 'FALLO'; r['error'] = (p.stdout + p.stderr)[-300:]; return r
    a = pathlib.Path(w).read_bytes(); b = new.read_bytes()
    r['estado'] = 'EQUIVALENTE' if coff_eq(a, b) else f'DISTINTO ({len(a)}/{len(b)})'; return r
with cf.ThreadPoolExecutor(4) as ex: res = sorted(ex.map(job, enumerate(units)), key=lambda r: r['i'])
json.dump(res, open(LAB / 'unidades_reconstruccion.json', 'w', encoding='utf-8'), indent=1)
for r in res:
    if r['estado'] != 'EQUIVALENTE': print(r['i'], r['unidad'], r['estado'], r.get('error', '')[-200:])
print('unidades', sum(r['estado'] == 'EQUIVALENTE' for r in res), '/', len(res), {k: sum(r['receta'] == k for r in res) for k in ('ediv', 'umac', 'tp2')})
