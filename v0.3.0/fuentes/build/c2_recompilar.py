"""CIERRE F2 - recompila desde cero cada objeto del enlace del motor cand9 con su script productor ORIGINAL (solo cambia -o al directorio
limpio rebuild/ y se anade -MD -MF para obtener la lista exacta de fuentes/cabeceras). Compara SHA-256 con el objeto enlazado en cand9.
No modifica ningun laboratorio. Uso: python c2_recompilar.py"""
import hashlib, json, pathlib, re, subprocess, time
O = pathlib.Path(r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro\outputs'); LAB = O / 'cierre_f2'; RB = LAB / 'rebuild'; RB.mkdir(exist_ok=True)
sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
BS = chr(92)
J = [('main.obj', 'technical_preview_2_rc2/build/main.obj', 'technical_preview_2_rc2/build/main.cmd'),
     ('window.obj', 'gs_integracion/build/fx5f5/window.obj', 'gs_integracion/build/fx5f5/window.cmd'),
     ('vu_micro.obj', 'vu0_express_f1/build2/vu_micro.obj', 'vu0_express_f1/build2/compile.cmd'),
     ('vu1_table.cpp.obj', 'phase61/build-61e4dm/e4dm/vu1_table.cpp.obj', 'phase61/build-61e4dm/e4dm/compile-vu1.cmd'),
     ('p61_sio2.cpp.obj', 'phase61/build-61e4dm/e4dm/p61_sio2.cpp.obj', 'phase61/build-61e4dm/e4dm/compile-sio2.cmd'),
     ('p61_vu1_doblefilo.obj', 'doble_filo/a1/build/p61_vu1_doblefilo.obj', 'doble_filo/a1/build/compile_a1.cmd'),
     ('gpu_aa7.obj', 'filo_suave_f4/build/gpu_aa7.obj', 'filo_suave_f4/build/gpu_aa7.cmd'),
     ('system_v7.obj', 'crisol/cr_v7/build/system_v7.obj', 'crisol/cr_v7/build/compile_system_v7.cmd'),
     ('libs_v7.obj', 'crisol/cr_v7/build/libs_v7.obj', 'crisol/cr_v7/build/compile_libs_v7.cmd'),
     ('gs_wgsl_esc.obj', 'escalado_f7/build/gs_wgsl_esc.obj', 'escalado_f7/build/gs_wgsl_esc.cmd'),
     ('gs_c1.obj', 'doble_filo/c1/build/gs_c1.obj', 'doble_filo/c1/build/compile_gs.cmd'),
     ('blit_esc.obj', 'escalado_f7/build/blit_esc.obj', 'escalado_f7/build/blit_esc.cmd'),
     ('unit_0002.obj', 'technical_preview_2_rc2/build/unit_0002.obj', 'technical_preview_2_rc2/build/unit_0002.cmd'),
     ('unit_0023.obj', 'technical_preview_2_rc2/build/unit_0023.obj', 'technical_preview_2_rc2/build/unit_0023.cmd')]
res = []
for name, obj, cmd in J:
    o = O / obj; c = (O / cmd).read_text(errors='replace'); r = {'objeto': obj, 'script': cmd, 'sha_cand9': sha(o)}
    pats = [str(o), str(o).replace(BS, '/')]
    hit = [p for p in pats if p.lower() in c.lower()]
    if not hit: r['estado'] = 'SCRIPT_NO_PRODUCE_ESTE_OBJETO'; res.append(r); print(name, r['estado']); continue
    new = RB / name; dep = RB / (name + '.d')
    i = c.lower().index(hit[0].lower()); c2 = c[:i] + str(new) + c[i + len(hit[0]):]
    line = [l for l in c2.splitlines() if str(new) in l][0]; c2 = c2.replace(line, line.rstrip() + f' -MD -MF "{dep}"')
    s = RB / (name + '.cmd'); s.write_text(c2); t0 = time.time()
    p = subprocess.run(['cmd', '/c', str(s)], capture_output=True, text=True, errors='replace')
    r['segundos'] = round(time.time() - t0, 1); r['rc'] = p.returncode
    if p.returncode or not new.exists(): r['estado'] = 'FALLO'; r['error'] = (p.stdout + p.stderr)[-600:]
    else:
        r['sha_limpio'] = sha(new); r['estado'] = 'IDENTICO' if r['sha_limpio'] == r['sha_cand9'] else 'DISTINTO'
        d = dep.read_text(errors='replace').replace(BS + '\n', ' ') if dep.exists() else ''
        r['dependencias'] = sorted(set(x.replace(BS + ' ', ' ') for x in re.split(r'(?<!\\)\s+', d.split(':', 1)[1] if ':' in d[3:] else d) if x and not x.endswith(':')))
        prof = re.findall(r'-fprofile-use=(\S+)', c); ovl = re.findall(r'-ivfsoverlay[= ]"?([^" ]+)', c)
        r['pgo'] = prof; r['overlays'] = ovl
    res.append(r); print(name, r['estado'], r.get('segundos'), len(r.get('dependencias', [])), 'deps', r.get('error', '')[-200:])
json.dump(res, open(LAB / 'recompilacion.json', 'w', encoding='utf-8'), indent=1)
