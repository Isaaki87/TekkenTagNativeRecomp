"""ESCALADO EFICIENTE F6 — localiza y verifica las fuentes GS exactas del motor cand4 (vif_hierro_f1/build/X/TekkenTag.exe):
recompila cada objeto enlazado con su comando literal (solo cambia la ruta -o, hacia escalado_f6/build/repro) y compara byte a byte."""
import pathlib, subprocess, hashlib, json
O = pathlib.Path(__file__).resolve().parent.parent.parent; F6 = O / 'escalado_f6/build/repro'; F6.mkdir(parents=True, exist_ok=True)
items = {'gpu': ('gs_integracion/build/fx5f5/gpu.cmd', 'gs_integracion/build/fx5f5/gpu.obj', 'gs_integracion/src/gpu_fx5.cpp'),
         'gs_wgsl': ('doble_filo/c1/build/compile_wgsl.cmd', 'doble_filo/c1/build/gs_wgsl_c1.obj', 'doble_filo/c1/src/gs_wgsl_c1.cpp'),
         'gs': ('doble_filo/c1/build/compile_gs.cmd', 'doble_filo/c1/build/gs_c1.obj', 'doble_filo/c1/src/gs_c1.cpp')}
sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
res = {}
for k, (cmd, obj, src) in items.items():
    t = (O / cmd).read_text(); orig = (O / obj).as_posix()
    assert t.count(orig) == 1, (k, t.count(orig))
    out = (F6 / f'{k}.obj').as_posix(); c = F6 / f'{k}.cmd'; c.write_text(t.replace(orig, out))
    r = subprocess.run(['cmd', '/c', str(c)], capture_output=True, text=True)
    a = (O / obj).read_bytes(); b = pathlib.Path(out).read_bytes() if pathlib.Path(out).exists() else b''
    res[k] = {'fuente': src, 'fuente_sha256': sha(O / src), 'obj_enlazado_sha256': sha(O / obj), 'obj_reproducido_sha256': hashlib.sha256(b).hexdigest(), 'identico': a == b, 'rc': r.returncode, 'bytes': [len(a), len(b)]}
    print(k, res[k]['identico'], r.returncode, len(a), len(b), r.stderr[-300:] if r.returncode else '', flush=True)
res['blit_wgsl'] = {'fuente': 'work/build-phase4/blit_wgsl.cpp', 'fuente_sha256': sha(O.parent / 'work/build-phase4/blit_wgsl.cpp'), 'nota': 'miembro de phase74/F74/ps2runtime.lib'}
res['motor_cand4'] = {'exe': 'vif_hierro_f1/build/X/TekkenTag.exe', 'sha256': sha(O / 'vif_hierro_f1/build/X/TekkenTag.exe')}
(O / 'escalado_f6/evidencia/cand4_fuentes.json').write_text(json.dumps(res, indent=1))
