"""VU0 EXPRESS F2 (VX2: V-A exacta) - compila vu_micro VX con la receta isor exacta (PGO, overlay) y enlaza con la receta del candidato B1CR (salida propia).
Puertas estaticas: comparar_emision (isor vs VX, funcion a funcion), regresion_objeto (RSQRT protegido), recuento de stmxcsr/ldmxcsr."""
import pathlib, json, subprocess, hashlib, re
L = pathlib.Path(__file__).resolve().parent; O = L.parent; F5 = O / 'cache_hierro_f5'
B = L / 'build2'; B.mkdir(exist_ok=True); (B / 'bin').mkdir(exist_ok=True)
sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
ov = json.loads((F5 / 'build/isor/overlay.json').read_text())
for rt in ov['roots']:
    if rt['name'].endswith('vu0_exact.inc'): rt['external-contents'] = str(L / 'src/pipeline_vx2.inc')
    elif rt['name'].endswith('vu_micro.cpp'): rt['external-contents'] = str(L / 'src/runtime_vx.cpp')
assert sum(str(L) in r['external-contents'] for r in ov['roots']) == 2
(B / 'overlay.json').write_text(json.dumps(ov, indent=2))
cc = (F5 / 'build/isor/compile.cmd').read_text()
cc = cc.replace(str(F5 / 'build/isor/vu_micro.obj'), str(B / 'vu_micro.obj')).replace(str(F5 / 'build/isor/overlay.json'), str(B / 'overlay.json'))
assert str(B / 'vu_micro.obj') in cc and str(B / 'overlay.json') in cc
(B / 'compile.cmd').write_text(cc)
p = subprocess.run(['cmd', '/c', str(B / 'compile.cmd')], capture_output=True, text=True, errors='replace'); (B / 'compile.log').write_text(p.stdout + p.stderr)
assert p.returncode == 0 and (B / 'vu_micro.obj').exists(), p.stderr[-2000:]
lk = (F5 / 'candidato/link.cmd').read_text(); CAND = str(F5 / 'candidato')
assert lk.count(str(F5 / 'build/isor/vu_micro.obj')) == 1
lk = lk.replace(str(F5 / 'build/isor/vu_micro.obj'), str(B / 'vu_micro.obj')).replace(CAND + '\\bin\\TekkenTag.exe', str(B / 'bin/TekkenTag.exe')).replace(CAND + '\\ps2run', str(B / 'ps2run'))
assert CAND not in lk; (B / 'link.cmd').write_text(lk)
p = subprocess.run(['cmd', '/c', str(B / 'link.cmd')], capture_output=True, text=True, errors='replace'); (B / 'link.log').write_text(p.stdout + p.stderr)
assert p.returncode == 0 and (B / 'bin/TekkenTag.exe').exists(), p.stderr[-2000:]
info = {'vu_micro_obj': sha(B / 'vu_micro.obj'), 'exe': sha(B / 'bin/TekkenTag.exe'), 'candidato_intacto': sha(F5 / 'candidato/bin/TekkenTag.exe') == 'ee951a8dd6e0b8d12df9ed8581aefd811d7f6444774826637d4378d9efc5a44b',
        'isor_obj': sha(F5 / 'build/isor/vu_micro.obj')}
(B / 'construir.json').write_text(json.dumps(info, indent=1)); print(json.dumps(info, indent=1))
