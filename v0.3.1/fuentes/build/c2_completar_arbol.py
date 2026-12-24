"""CIERRE F2 - anade al arbol las dependencias de vif_x/dmac_x (recompilados desde construir.sh de VIF DE HIERRO F1) y los scripts de enlace."""
import json, os, pathlib, re, shutil, hashlib
ROOT = pathlib.Path(r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro'); LAB = ROOT / 'outputs/cierre_f2'; A = LAB / 'arbol'; BS = chr(92)
sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
d = json.load(open(LAB / 'arbol_manifiesto.json', encoding='utf-8')); man = d['manifiesto']; known = {m['ruta'] for m in man}
for n in ('vif_x', 'dmac_x'):
    t = (LAB / 'rebuild' / f'{n}.obj.d').read_text(errors='replace').replace(BS + '\n', ' ')
    body = t.split(': ', 1)[1] if ': ' in t else t
    for x in re.split(r'(?<!\\)\s+', body):
        if not x: continue
        p = pathlib.Path(x.replace(BS + ' ', ' ').replace('/', os.sep))
        if not p.exists() or str(p) in known: continue
        s = str(p).lower(); known.add(str(p))
        if 'program files' in s or 'windows kits' in s or 'microsoft visual studio' in s: man.append({'ruta': str(p), 'clase': 'toolchain', 'sha256': sha(p)}); continue
        if 'work' + BS + 'deps' in s: man.append({'ruta': str(p), 'clase': 'dependencia_tercero', 'sha256': sha(p)}); continue
        dst = A / 'proyecto' / p.relative_to(ROOT); dst.parent.mkdir(parents=True, exist_ok=True); shutil.copy2(p, dst)
        man.append({'ruta': str(p), 'clase': 'proyecto', 'arbol': str(dst.relative_to(LAB)), 'sha256': sha(p)})
s = A / 'scripts/vif_hierro_f1'; s.mkdir(parents=True, exist_ok=True); shutil.copy2(ROOT / 'outputs/vif_hierro_f1/construir.sh', s / 'construir.sh')
s = A / 'scripts/enlace'; s.mkdir(parents=True, exist_ok=True); shutil.copy2(ROOT / 'outputs/filo_suave_f4/build/C7/link.cmd', s / 'link_cand7_C7.cmd')
shutil.copy2(ROOT / 'outputs/technical_preview_2_rc2/build/units.rsp', s / 'units.rsp'); shutil.copy2(ROOT / 'outputs/phase9/scripts/env.cmd', s / 'env.cmd')
cnt = {}
for m in man: cnt[m.get('clase', m.get('estado'))] = cnt.get(m.get('clase', m.get('estado')), 0) + 1
d['resultado']['arbol_clases'] = cnt; d['resultado']['objetos_vif_dmac'] = 'EQUIVALENTE (solo marca de tiempo COFF)'
json.dump(d, open(LAB / 'arbol_manifiesto.json', 'w', encoding='utf-8'), indent=1); print(cnt)
