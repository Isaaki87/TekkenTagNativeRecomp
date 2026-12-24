"""CIERRE F3 - consolidacion de las FUENTES PROPIAS de v0.2.0 a partir de las dependencias exactas (-MD) de TODOS los objetos del enlace completo
(F2 rebuild, unidades, miembros ps2game/ps2runtime, p61_sio2 de 7edebc1, sueltos). Clasifica cada fichero:
  proyecto (se publica), generado_del_juego (NO se publica: traduccion del juego), tercero (registro por hash), toolchain (registro por hash).
El componente GPL de PCSX2 dentro de pipeline_vx2.inc (generado) se publica aparte. Uso: python c3_fuentes.py deps | paquete"""
import hashlib, json, os, pathlib, re, shutil, subprocess, sys, zipfile
ROOT = pathlib.Path(r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro'); O = ROOT / 'outputs'; LAB = O / 'cierre_f3'; DD = LAB / 'deps'
sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
GAME = re.compile(r'(\\generated\\|\\game\\|unit_\d{4}\.cpp$|\\vu1_\d{3}\.cpp$|vu1_table\.cpp$|\\table\.cpp$|generated\.hpp$|units\.hpp$|pipeline_[a-z0-9]+\.inc$|doblefilo\.cpp$|gen61|vu0_exact\.inc$|\.vu1\.|_prog_)', re.I)
def parse_d(p):
    t = p.read_text(errors='replace').replace('\\\n', ' ').replace('\\\r\n', ' ')
    body = t.split(':', 2)[-1] if t[1:2] == ':' else t.split(': ', 1)[-1]
    out = []
    for tok in re.findall(r'(?:[^\s\\]|\\.)+', body.replace('\\ ', '\x00')):
        tok = tok.replace('\x00', ' ').replace('\\\\', '\\')
        if len(tok) > 3: out.append(tok)
    return out
if sys.argv[1] == 'deps':
    DD.mkdir(exist_ok=True)
    rt = json.load(open(LAB / 'runtime_reconstruccion.json', encoding='utf-8'))
    for r in rt:
        if r.get('receta') in (None, 'build-phase4'): continue
        if r['receta'] == 'F74-queue': c = 'call "' + str(O / 'phase9/scripts/env.cmd') + '" ' + (O / 'phase74/F74/compile-queue-f74.log').read_text(errors='replace').splitlines()[0].replace(r'C:\Program Files\LLVM\bin\clang++.exe', r'"C:\Program Files\LLVM\bin\clang++.exe"', 1)
        else:
            m = [x for x in json.load(open(LAB / 'libs_reconstruccion.json', encoding='utf-8'))['ps2runtime'] if x['i'] == r['i']][0]
            c = (O / 'phase28/B0' / ('runtime-' + m['edge'].split('runtime/src/', 1)[1][:-4].replace('/', '_') + '.cmd')).read_text(errors='replace')
            if not c.lstrip().startswith(('call', '@echo')): c = 'call "' + str(O / 'phase9/scripts/env.cmd') + '" ' + c
        c = '\n'.join(l for l in c.splitlines() if l.strip() and not l.strip().lower().startswith('@echo'))
        obj = re.search(r'-o\s+("[^"]+"|\S+)', c).group(1); tmp = DD / f"rt{r['i']:03d}.obj"
        cmd = c.replace(obj, f'"{tmp}"', 1) + f' -MD -MF "{tmp}.d"'; s = DD / f"rt{r['i']:03d}.cmd"; s.write_text('@echo off\n' + cmd + '\n')
        p = subprocess.run(['cmd', '/c', str(s)], cwd=str(ROOT / 'work/build-phase4'), capture_output=True, text=True, errors='replace'); print(r['i'], r['miembro'], p.returncode)
        if tmp.exists(): tmp.unlink()
    for name in ('sio2',):
        c = (LAB / 'sio2/compile.cmd').read_text(); obj = (LAB / 'sio2/p61_sio2.cpp.obj').as_posix(); tmp = DD / 'sio2.obj'
        (DD / 'sio2.cmd').write_text(c.replace(obj, tmp.as_posix()).rstrip() + f' -MD -MF "{tmp}.d"\n'); subprocess.run(['cmd', '/c', str(DD / 'sio2.cmd')], cwd=str(ROOT / 'work/build-phase4'), capture_output=True); tmp.unlink()
elif sys.argv[1] == 'paquete':
    dfiles = list((O / 'cierre_f2/rebuild').glob('*.d')) + list((LAB / 'limpio').rglob('*.d')) + list(DD.glob('*.d'))
    files = {}
    for d in dfiles:
        for f in parse_d(d):
            p = pathlib.Path(f.replace('/', os.sep))
            if not p.is_absolute(): p = (ROOT / 'work/build-phase4' / p)
            try: p = p.resolve()
            except OSError: continue
            if p.exists() and p.is_file(): files.setdefault(str(p), set()).add(d.name)
    files[str(LAB / 'sio2/sio2_7edebc1.cpp')] = {'sio2'}
    OUT = O / 'cierre_final/fuentes_v020'; assert not OUT.exists(); man = []
    for f in sorted(files):
        s = f.lower(); p = pathlib.Path(f)
        if 'program files' in s or 'windows kits' in s or 'microsoft visual studio' in s: cl = 'toolchain'
        elif '\\work\\deps\\' in s: cl = 'tercero'
        elif GAME.search(f): cl = 'generado_del_juego'
        else: cl = 'proyecto'
        e = {'ruta': f, 'clase': cl, 'bytes': p.stat().st_size, 'sha256': sha(p)}
        if cl == 'proyecto':
            rel = p.relative_to(ROOT) if s.startswith(str(ROOT).lower()) else pathlib.Path('externo') / p.relative_to(p.anchor)
            dst = OUT / 'src' / rel; dst.parent.mkdir(parents=True, exist_ok=True); shutil.copy2(p, dst); e['paquete'] = str(dst.relative_to(OUT)).replace('\\', '/')
        man.append(e)
    # componente GPL de PCSX2 dentro del pipeline VU0 generado: se publica aparte (lineas con SPDX GPL hasta el final de exact_mul4_ref)
    v = (O / 'vu0_express_f1/src/pipeline_vx2.inc').read_text(errors='replace').splitlines()
    i0 = next(i for i, l in enumerate(v) if 'GPL-3.0-or-later' in l); i1 = next(i for i in range(i0, len(v)) if v[i].startswith('}') and i > i0 + 10)
    while not v[i1 + 1].startswith(('static', '//', '#')) and i1 + 1 < len(v): i1 += 1
    g = OUT / 'src/gpl/pcsx2_microvu_exact_mul_vx2.inc'; g.parent.mkdir(parents=True); g.write_text('\n'.join(v[i0:i1 + 1]) + '\n', encoding='utf-8')
    man.append({'ruta': f'outputs/vu0_express_f1/src/pipeline_vx2.inc lineas {i0 + 1}-{i1 + 1}', 'clase': 'proyecto_gpl_extraido', 'paquete': 'src/gpl/pcsx2_microvu_exact_mul_vx2.inc', 'sha256': sha(g)})
    # recetas exactas de construccion
    S = OUT / 'build'; S.mkdir()
    for f in (O / 'filo_suave_f4/build/C7/link.cmd', O / 'technical_preview_2_rc2/build/units.rsp', O / 'phase9/scripts/env.cmd', LAB / 'sio2/compile.cmd', LAB / 'sio2/overlay.json'):
        shutil.copy2(f, S / f.name)
    for f in sorted(LAB.glob('c3_*.py')) + sorted((O / 'cierre_f2').glob('c2_*.py')): shutil.copy2(f, S / f.name)
    for f in ('libs_reconstruccion.json', 'runtime_reconstruccion.json', 'unidades_reconstruccion.json', 'sueltos_reconstruccion.json', 'sio2_reconstruccion.json', 'reenlace_completo.json'): shutil.copy2(LAB / f, S / f)
    shutil.copy2(O / 'cierre_f2/recompilacion.json', S / 'recompilacion_f2.json')
    cnt = {}
    for e in man: cnt[e['clase']] = cnt.get(e['clase'], 0) + 1
    json.dump({'version': '0.2.0', 'motor_sha256': '1eae89cbeb5e65c2e5739393bf5d46a7fd41ffa311134cdc25bab7694b66ba76', 'clases': cnt, 'ficheros': man}, open(OUT / 'MANIFIESTO_FUENTES.json', 'w', encoding='utf-8'), indent=1)
    print(cnt)
    big = [(e['bytes'], e['ruta'][60:]) for e in man if e['clase'] == 'proyecto' and e['bytes'] > 300000]
    print('proyecto > 300 KB (revisar):', sorted(big, reverse=True)[:20])
    print('generado_del_juego:', sorted({pathlib.Path(e['ruta']).name for e in man if e['clase'] == 'generado_del_juego'})[:40])
