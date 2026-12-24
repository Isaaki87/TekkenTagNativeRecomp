"""CIERRE F2 - (1) reenlaza el motor con la receta LITERAL de cand7/cand9 (C7/link.cmd) sustituyendo los objetos recompilados desde cero que
resultaron equivalentes, y compara el PE con cand9 normalizando solo TimeDateStamp/CheckSum/directorio de depuracion (RSDS: GUID, edad, ruta PDB);
(2) reune en arbol/ las fuentes del proyecto que usan esos objetos (dependencias -MD), separando el codigo generado del juego;
(3) busca el componente GPL. No toca ningun laboratorio."""
import hashlib, json, os, pathlib, re, shutil, struct, subprocess
ROOT = pathlib.Path(r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro'); O = ROOT / 'outputs'; LAB = O / 'cierre_f2'
sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
ENGINE = O / 'cierre_f1/paquete/TekkenTagNativeRecomp-v0.2.0-cand9-RL-win64/bin/TekkenTag.exe'; assert sha(ENGINE).startswith('1eae89cb')
cmp_ = {c['objeto']: c['estado'] for c in json.load(open(LAB / 'comparacion_objetos.json', encoding='utf-8'))}
rec = json.load(open(LAB / 'recompilacion.json', encoding='utf-8'))
lk = (O / 'filo_suave_f4/build/C7/link.cmd').read_text(); E = LAB / 'enlace'; E.mkdir(exist_ok=True); sust = []
for r in rec:
    if cmp_.get(r['objeto'], '').startswith('EQUIVALENTE') and r['objeto'] not in ('technical_preview_2_rc2/build/unit_0002.obj', 'technical_preview_2_rc2/build/unit_0023.obj'):
        a = str(O / r['objeto']); assert lk.count(a) == 1, a; lk = lk.replace(a, str(LAB / 'rebuild' / pathlib.Path(r['objeto']).name)); sust.append(r['objeto'])
rsp = (O / 'technical_preview_2_rc2/build/units.rsp').read_text()
for u in ('unit_0002.obj', 'unit_0023.obj'):
    a = (O / 'technical_preview_2_rc2/build' / u).as_posix(); assert rsp.count(a) == 1; rsp = rsp.replace(a, (LAB / 'rebuild' / u).as_posix()); sust.append('technical_preview_2_rc2/build/' + u)
(E / 'units.rsp').write_text(rsp); lk = lk.replace(str(O / 'technical_preview_2_rc2/build/units.rsp'), str(E / 'units.rsp'))
lk = lk.replace(str(O / 'filo_suave_f4/build/C7'), str(E)); (E / 'link.cmd').write_text(lk)
p = subprocess.run(['cmd', '/c', str(E / 'link.cmd')], capture_output=True, text=True, errors='replace'); (E / 'link.log').write_text(p.stdout + p.stderr)
exe = E / 'TekkenTag.exe'; assert p.returncode == 0 and exe.exists(), (p.stdout + p.stderr)[-1500:]
def norm(b):
    b = bytearray(b); pe = struct.unpack_from('<I', b, 0x3C)[0]; b[pe + 8:pe + 12] = bytes(4); opt = pe + 24; b[opt + 64:opt + 68] = bytes(4)
    nsec = struct.unpack_from('<H', b, pe + 6)[0]; osz = struct.unpack_from('<H', b, pe + 20)[0]; dd = opt + 112
    rva, size = struct.unpack_from('<II', b, dd + 6 * 8); secs = pe + 24 + osz
    def off(r):
        for i in range(nsec):
            s = secs + 40 * i; va, vs, raw = struct.unpack_from('<III', b, s + 8)[0], struct.unpack_from('<I', b, s + 8)[0], struct.unpack_from('<I', b, s + 20)[0]
            va = struct.unpack_from('<I', b, s + 12)[0]; vs = struct.unpack_from('<I', b, s + 8)[0]
            if va <= r < va + max(vs, 1): return raw + r - va
    o = off(rva)
    for k in range(size // 28):
        e = o + 28 * k; b[e + 4:e + 8] = bytes(4); typ, sz, _, praw = struct.unpack_from('<IIII', b, e + 12)
        if typ == 2: b[praw:praw + sz] = bytes(sz)        # CodeView RSDS: GUID, edad y ruta PDB
        elif typ in (16,): b[praw:praw + sz] = bytes(sz)  # REPRO hash si existiera
    return bytes(b)
a = ENGINE.read_bytes(); b = exe.read_bytes(); na, nb = norm(a), norm(b)
diff = [i for i in range(min(len(na), len(nb))) if na[i] != nb[i]]
res = {'objetos_sustituidos_por_recompilados': sust, 'sha_cand9': sha(ENGINE), 'sha_reenlazado': sha(exe), 'tamanos': [len(a), len(b)],
       'bytes_distintos_crudos': sum(x != y for x, y in zip(a, b)), 'equivalente_normalizado': len(a) == len(b) and not diff, 'diferencias_normalizadas': diff[:20]}
print(json.dumps({k: v for k, v in res.items() if k != 'objetos_sustituidos_por_recompilados'}, indent=1), len(sust), 'objetos sustituidos')
# (2) arbol de fuentes de los objetos recompilados
A = LAB / 'arbol'; man = []
deps = set(d for r in rec for d in r.get('dependencias', []))
for d in sorted(deps):
    p = pathlib.Path(d.replace('/', os.sep))
    if not p.is_absolute() or not p.exists(): man.append({'ruta': d, 'estado': 'no_resuelta'}); continue
    s = str(p).lower()
    if 'program files' in s or 'windows kits' in s or 'microsoft visual studio' in s: man.append({'ruta': str(p), 'clase': 'toolchain', 'sha256': sha(p)}); continue
    if 'work\\deps' in s: man.append({'ruta': str(p), 'clase': 'dependencia_tercero', 'sha256': sha(p)}); continue
    clase = 'generado_del_juego' if ('generated' in s and 'vu0' not in s) or 'game\\' in s else 'proyecto'
    rel = p.relative_to(ROOT) if str(p).lower().startswith(str(ROOT).lower()) else pathlib.Path('externo') / p.drive.strip(':') / p.relative_to(p.anchor)
    dst = A / clase / rel; dst.parent.mkdir(parents=True, exist_ok=True)
    if not dst.exists(): shutil.copy2(p, dst)
    man.append({'ruta': str(p), 'clase': clase, 'arbol': str(dst.relative_to(LAB)), 'sha256': sha(p)})
for r in rec:
    for f in r.get('pgo', []) + r.get('overlays', []):
        p = pathlib.Path(f.strip('"').replace('/', os.sep))
        if p.exists():
            rel = p.relative_to(ROOT) if str(p).lower().startswith(str(ROOT).lower()) else pathlib.Path('externo') / p.relative_to(p.anchor)
            dst = A / ('pgo' if f in r.get('pgo', []) else 'overlays') / rel; dst.parent.mkdir(parents=True, exist_ok=True)
            if not dst.exists(): shutil.copy2(p, dst)
            man.append({'ruta': str(p), 'clase': 'pgo' if f in r.get('pgo', []) else 'overlay', 'arbol': str(dst.relative_to(LAB)), 'sha256': sha(p)})
    s = A / 'scripts' / pathlib.Path(r['script']).parent; s.mkdir(parents=True, exist_ok=True); shutil.copy2(O / r['script'], s / pathlib.Path(r['script']).name)
gpl = sorted({m['ruta'] for m in man if 'donor' in m['ruta'].lower() or 'pcsx2' in m['ruta'].lower()})
gplobj = sorted({r['objeto'] for r in rec for d in r.get('dependencias', []) if 'donor' in d.lower() or 'pcsx2' in d.lower()})
cnt = {}
for m in man: cnt[m.get('clase', m.get('estado'))] = cnt.get(m.get('clase', m.get('estado')), 0) + 1
res.update({'arbol_clases': cnt, 'gpl_ficheros': gpl, 'gpl_objetos': gplobj})
json.dump({'resultado': res, 'manifiesto': man}, open(LAB / 'arbol_manifiesto.json', 'w', encoding='utf-8'), indent=1)
print(cnt, 'GPL:', gpl, gplobj)
