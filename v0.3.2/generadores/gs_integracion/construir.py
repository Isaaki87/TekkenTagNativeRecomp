"""GS VIII integracion — build (copia literal de reloj_hierro_f5/construir.py; salidas en gs_integracion/build/<variante>/; RC2 y F5 solo lectura). Recompila window.cpp y/o gpu.cpp con los
comandos exactos de RC2 (window.cmd / gpu.cmd) y re-enlazar con link.cmd de RC2. Todas las salidas van a estabilidad_f3/build/<variante>/;
los objetos no recompilados se toman de RC2 (solo lectura; se verifica que el build de RC2 no cambia).
Uso: python construir3.py <variante> --window SRC [-D...] [--gpu SRC [-D...]]"""
import hashlib, json, pathlib, subprocess, sys, datetime
LAB = pathlib.Path(__file__).resolve().parent; O = LAB.parent
RC2B = O / 'technical_preview_2_rc2/build'
VIRT = {'window': r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro\work\tekken-phase38-asynclog\host\window.cpp',
        'gpu': r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro\work\phase4-source\runtime\src\gs\gpu\gpu.cpp'}
name = sys.argv[1]; spec = {}; cur = None
for a in sys.argv[2:]:
    if a in ('--window', '--gpu'): cur = a[2:]; spec[cur] = {'src': None, 'defs': []}
    elif spec[cur]['src'] is None: spec[cur]['src'] = pathlib.Path(a).resolve()
    else: spec[cur]['defs'].append(a)
D = LAB / 'build' / name; D.mkdir(parents=True, exist_ok=False); (D / 'bin').mkdir()
sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
protect = {p.name: sha(p) for p in RC2B.iterdir() if p.is_file()}
fwd = lambda p: str(p).replace('\\', '/')
steps = []
for unit, s in spec.items():
    ov = D / f'{unit}-overlay.json'
    ov.write_text(json.dumps({"version": 0, "case-sensitive": "false", "use-external-names": False, "roots": [{"type": "file", "name": VIRT[unit], "external-contents": str(s['src'])}]}), encoding='utf-8')
    c = (RC2B / f'{unit}.cmd').read_text()
    c = c.replace(str(RC2B / f'{unit}-overlay.json'), str(ov)).replace(fwd(RC2B) + f'/{unit}.obj', fwd(D / f'{unit}.obj'))
    if s['defs']: c = c.replace(' -O3 -DNDEBUG -std=gnu++20', ' ' + ' '.join(s['defs']) + ' -O3 -DNDEBUG -std=gnu++20', 1)
    assert fwd(D / f'{unit}.obj') in c and str(ov) in c and (not s['defs'] or s['defs'][0] in c)
    (D / f'{unit}.cmd').write_text(c); steps.append(f'{unit}.cmd')
lc = (RC2B / 'link.cmd').read_text()
exe_rc2 = str(O / 'technical_preview_2_rc2/TekkenTagNativeRecomp-v0.1.0-RC2-win64/bin/TekkenTag.exe')
lc = lc.replace(exe_rc2, str(D / 'bin/TekkenTag.exe'))
for unit in spec: lc = lc.replace(str(RC2B / f'{unit}.obj'), str(D / f'{unit}.obj'))
for k in ('ps2run.map', 'ps2run.lib', 'ps2run.pdb'): lc = lc.replace(str(RC2B / k), str(D / k))
assert exe_rc2 not in lc and str(RC2B / 'ps2run') not in lc and all(str(RC2B / f'{u}.obj') not in lc for u in spec)
(D / 'link.cmd').write_text(lc); steps.append('link.cmd')
log = D / 'build.log'
with log.open('w', encoding='utf-8') as f:
    f.write(f'{datetime.datetime.now().isoformat()} variante={name} ' + json.dumps({u: {'src': str(s['src']), 'sha': sha(s['src']), 'defs': s['defs']} for u, s in spec.items()}) + '\n')
    for step in steps:
        r = subprocess.run(['cmd', '/c', str(D / step)], capture_output=True, text=True, errors='replace')
        f.write(f'== {step} rc={r.returncode}\n{r.stdout[-3000:]}\n{r.stderr[-8000:]}\n')
        if r.returncode: f.close(); print(open(log, encoding='utf-8').read()[-5000:]); raise SystemExit(f'{step} fallo')
assert {p.name: sha(p) for p in RC2B.iterdir() if p.is_file()} == protect, 'RC2 build modificado'
res = {'variante': name, 'unidades': {u: {'fuente_sha256': sha(s['src']), 'defs': s['defs'], 'obj': sha(D / f'{u}.obj')} for u, s in spec.items()},
       'exe': sha(D / 'bin/TekkenTag.exe'), 'rc2_build_intacto': True}
(D / 'resultado.json').write_text(json.dumps(res, indent=1), encoding='utf-8'); print(json.dumps(res, indent=1))
