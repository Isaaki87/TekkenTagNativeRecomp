"""ESCALADO EFICIENTE F6 — (a) tejido de campos C1 "paridad" (fmode 4/5) y (b) contenido supermuestreado persistente tras cargar estados.
(a) ex2 tejido con F6_TEJIDO=1 y PS2_C1_FIELDS=paridad: 3 presentaciones (p=0 A, p=1 B, p=0 A). Para cada modo exige:
    c1 = 2, 5, 4; filas propias ((Y/Sy)&1 == p) con etiquetas del campo actual y mapeo identico al convencional x_Sy (palabra, ky) y kx = X%Sx;
    filas ajenas = filas de la salida anterior, bit a bit.
(b) ex2 persistencia: estado etiquetado con distribucion ORIGEN cargado en DESTINO y releido. Corregido: misma distribucion -> copia exacta;
    distinta -> todas las submuestras = muestra 0 de origen. Defecto F4 (F5_WS_LEGACY): submuestras con geometria de otra distribucion.
Uso: python f6_tejido.py <scratch>   Salida: evidencia/tejido.json, evidencia/persistencia.json"""
import json, os, pathlib, subprocess, sys
import numpy as np
L = pathlib.Path(__file__).resolve().parent.parent; O = L.parent; P = O.parent; S = pathlib.Path(sys.argv[1]) / 'tej'; S.mkdir(parents=True, exist_ok=True)
camp = json.loads((P / 'storage/savestates-v1/campaigns/d1cap-v2b-20261203.json').read_text(encoding='utf-8-sig'))
cp = P / f"storage/savestates-v1/objects/{camp['Entries']['p2/templo.d1cap']['SHA256'].lower()}.blob"
env = dict(os.environ); env['PATH'] = str(P / 'work/deps/wgpu-windows/lib') + os.pathsep + env['PATH']; env['EX2_IMG_DIR'] = S.as_posix()
def busy():
    r = subprocess.run(['tasklist'], capture_output=True, text=True).stdout.lower(); return any(n in r for n in ('tekken', 'ps2run', 'recomp'))
def ex2(mode, m, extra):
    assert not busy(); e = dict(env); e.update(extra)
    r = subprocess.run([str(L / 'build/ex2.exe'), mode, str(cp), 'B', m, str(S / 'x.json')], env=e, capture_output=True, text=True)
    assert r.returncode == 0, (mode, m, r.returncode, r.stderr[-400:]); return r.stderr
MOD = {'1': (1, 1), '2': (2, 2), '3': (3, 3), '4': (4, 4), '2x1': (2, 1), '1x2': (1, 2), '3x2': (3, 2), '4x3': (4, 3)}
out = {}; c1s = {}
for m, (sx, sy) in MOD.items():
    err = ex2('tejido', m, {'F6_TEJIDO': '1', 'PS2_C1_FIELDS': 'paridad'})
    c1s[m] = [l.split()[2] for l in err.splitlines() if l.startswith('[f6] tejido')]
    H, W = 448 * sy, 640 * sx
    out[m] = [np.fromfile(S / f'tej_{m}_{i}_{W}x{H}.rgba', dtype=np.uint32).reshape(H, W) & 0xFFFFFF for i in range(3)]
res = []
for m, (sx, sy) in MOD.items():
    ref = out[str(sy) if sy > 1 else '1']; cols = (np.arange(640 * sx) // sx) * sy
    for i in (1, 2):
        a = out[m][i]; prev = out[m][i - 1]; p = i & 1; H = a.shape[0]
        own = ((np.arange(H) // sy) & 1) == p
        word, k, bit = (a >> 4) & 0x7FFFF, a & 15, a >> 23
        r_ = ref[i][:, cols]; rw, rk = (r_ >> 4) & 0x7FFFF, r_ & 15
        kx, ky = k % sx, k // sx
        res.append({'modo': m, 'presentacion': i, 'paridad': p, 'c1': c1s[m][i] if i < len(c1s[m]) else None,
                    'filas_propias': int(own.sum()), 'filas_ajenas': int((~own).sum()),
                    'propias_etiqueta_actual': bool((bit[own] == (1 if i == 1 else 0)).all()),
                    'ajenas_igual_salida_anterior': bool((a[~own] == prev[~own]).all()),
                    'ajenas_etiqueta_anterior': bool((bit[~own] == (0 if i == 1 else 1)).all()),
                    'kx_ok': bool((kx == (np.arange(640 * sx)[None, :] % sx)).all()),
                    'palabra_igual_conv': bool((word == rw).all()), 'ky_igual_conv': bool((ky == rk // sy).all()), 'bit_igual_conv': bool((bit == (r_ >> 23)).all())})
(L / 'evidencia/tejido.json').write_text(json.dumps({'c1_por_modo': c1s, 'casos': res}, indent=1))
ok = all(all(v for kk, v in r.items() if isinstance(v, bool)) for r in res)
print('TEJIDO', 'PASA' if ok else 'FALLA', len(res), 'casos;', c1s)
for r in res:
    if not all(v for v in r.values() if isinstance(v, bool)): print('  fallo', r)
# (b) persistencia
PER = [('3x2', '2x3'), ('2x1', '1x2'), ('4x3', '3x4'), ('3x2', '3x2'), ('2', '3x2'), ('3x2', '3'), ('4', '2x1')]
pr = []
for a_, b_ in PER:
    for leg in (False, True):
        if a_ == b_ and leg: continue
        ex2('persistencia', b_, {'F6_ORIGEN': a_, **({'F5_WS_LEGACY': '1'} if leg else {})})
        ax, ay = (int(q) for q in (a_.split('x') if 'x' in a_ else (a_, a_))); bx, by = (int(q) for q in (b_.split('x') if 'x' in b_ else (b_, b_)))
        nb = bx * by; v = np.fromfile(S / f'pers_{a_}_{b_}.bin', dtype=np.uint32).reshape(-1, nb)
        w = np.arange(v.shape[0])[:, None]; kb = np.arange(nb)[None, :]
        if (ax, ay) == (bx, by): esperado = ((w << 4) | kb) & 0xFFFFFF
        else: esperado = np.broadcast_to((w << 4) & 0xFFFFFF, v.shape)
        ka = v & 15
        # desplazamiento (en pixeles GS) entre la posicion de la submuestra de ORIGEN almacenada y la posicion de destino que ocupa
        dx = (ka % ax + 0.5) / ax - (kb % bx + 0.5) / bx; dy = (ka // ax + 0.5) / ay - (kb // bx + 0.5) / by
        despl = float(np.sqrt(dx * dx + dy * dy).mean()); geo_mal = int((np.abs(dx) + np.abs(dy) > 1e-9).sum())
        pr.append({'origen': a_, 'destino': b_, 'codigo': 'F4 (defecto)' if leg else 'corregido', 'palabras': int(v.shape[0]), 'submuestras': int(v.size),
                   'igual_esperado_corregido': int((v == esperado).sum()), 'submuestras_desplazadas': geo_mal, 'desplazamiento_medio_px': despl,
                   'muestra0_exacta': bool(((v[:, 0] >> 4) == np.arange(v.shape[0])).all())})
        print(pr[-1], flush=True)
(L / 'evidencia/persistencia.json').write_text(json.dumps(pr, indent=1))
