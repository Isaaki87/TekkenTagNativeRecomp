"""ESCALADO EFICIENTE F6 — comprueba que el parche cand5-ESC COMPILA con los comandos literales de cand4 (solo cambian la fuente
superpuesta y la ruta -o, hacia escalado_f6/build/cand5). No enlaza ni empaqueta: la integracion requiere autorizacion."""
import hashlib, json, pathlib, subprocess
F6 = pathlib.Path(__file__).resolve().parent.parent; O = F6.parent; C = F6 / 'build/cand5'
res = {}
ov = json.loads((O / 'gs_integracion/build/fx5f5/gpu-overlay.json').read_text())
ov['roots'][0]['external-contents'] = str(C / 'gpu_esc.cpp'); (C / 'gpu-overlay-esc.json').write_text(json.dumps(ov))
jobs = {'gpu_esc': ('gs_integracion/build/fx5f5/gpu.cmd', [((O / 'gs_integracion/build/fx5f5/gpu-overlay.json').__str__(), str(C / 'gpu-overlay-esc.json')),
                                                          ((O / 'gs_integracion/build/fx5f5/gpu.obj').as_posix(), (C / 'gpu_esc.obj').as_posix())]),
        'gs_wgsl_esc': ('doble_filo/c1/build/compile_wgsl.cmd', [((O / 'doble_filo/c1/src/gs_wgsl_c1.cpp').as_posix(), (C / 'gs_wgsl_esc.cpp').as_posix()),
                                                                 ((O / 'doble_filo/c1/build/gs_wgsl_c1.obj').as_posix(), (C / 'gs_wgsl_esc.obj').as_posix())])}
for k, (cmd, reps) in jobs.items():
    t = (O / cmd).read_text()
    for a, b in reps: assert t.count(a) == 1, (k, a); t = t.replace(a, b)
    c = C / f'{k}.cmd'; c.write_text(t); r = subprocess.run(['cmd', '/c', str(c)], capture_output=True, text=True)
    o = C / f'{k}.obj'
    res[k] = {'rc': r.returncode, 'obj_sha256': hashlib.sha256(o.read_bytes()).hexdigest() if o.exists() else None, 'avisos_error': [l for l in r.stderr.splitlines() if 'error' in l.lower()][:5]}
    print(k, res[k], flush=True)
(F6 / 'evidencia/cand5_compilacion.json').write_text(json.dumps(res, indent=1))
