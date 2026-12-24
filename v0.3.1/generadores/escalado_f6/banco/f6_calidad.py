"""ESCALADO EFICIENTE F6 — calidad de presentacion con REFERENCIA PROGRESIVA y SSIM float64.
1) Imagenes reales (modo campo) de las 6 escenas v2b con escalado_f5/build/ex2.exe (sin cambios; solo lectura de capturas del almacen).
2) Referencia progresiva: se deshace el doblado de lineas de la presentacion de campos con la paridad real de cada cuadro
   (filas Y = p*Sy + 2j), obteniendo la imagen de campo nativa (640*Sx x 224*Sy) sin duplicados. REF = x4 + area.
3) Filtros de escalado_f6/build/filtros6.exe (copia de F2): 0 F0 actual, 1 area, 4 EASU, 8 AUTOMATICO POR EJE. Salidas 16:9 y 4:3.
4) Metricas en float64 (PSNR, SSIM 7x7, nitidez, parpadeo en exceso). Uso: python f6_calidad.py <scratch>"""
import hashlib, json, os, pathlib, subprocess, sys, statistics as st
import numpy as np
F6 = pathlib.Path(__file__).resolve().parent.parent; O = F6.parent; P = O.parent; S = pathlib.Path(sys.argv[1]); S.mkdir(parents=True, exist_ok=True)
camp = json.loads((P / 'storage/savestates-v1/campaigns/d1cap-v2b-20261203.json').read_text(encoding='utf-8-sig'))
env = dict(os.environ); env['PATH'] = str(P / 'work/deps/wgpu-windows/lib') + os.pathsep + env['PATH']
EX2 = O / 'escalado_f5/build/ex2.exe'; FIL = F6 / 'build/filtros6.exe'
MODOS = {'1': (1, 1), '2x1': (2, 1), '2': (2, 2), '3x2': (3, 2), '3': (3, 3), '4x3': (4, 3), '4': (4, 4)}
SAL = {'720p_16x9': (1280, 720), '1080p_16x9': (1920, 1080), '1080p_4x3': (1440, 1080)}
FN = {0: 'F0', 1: 'area', 4: 'EASU', 8: 'auto_eje'}
SC = ('templo', 'nieve', 'brasil', 'fuego', 'seleccion', 'control'); K = (2, 3, 4)
def busy():
    r = subprocess.run(['tasklist'], capture_output=True, text=True).stdout.lower(); return any(n in r for n in ('tekken', 'ps2run', 'recomp'))
# 1+2) imagenes de campo nativas
for sc in SC:
    sha = camp['Entries'][f'p2/{sc}.d1cap']['SHA256'].lower(); cp = P / f'storage/savestates-v1/objects/{sha}.blob'
    assert hashlib.sha256(cp.read_bytes()).hexdigest() == sha
    d = S / sc; d.mkdir(exist_ok=True)
    for m, (sx, sy) in MODOS.items():
        assert not busy(); e = dict(env); e['EX2_IMG_DIR'] = d.as_posix()
        r = subprocess.run([str(EX2), 'validar', str(cp), 'B', m, str(d / f'v_{m}.json')], env=e, capture_output=True, text=True); assert r.returncode == 0, r.stderr[-300:]
        im = json.loads((d / f'v_{m}.json').read_text())['imagenes']
        for k in K:
            w, h = im[k]['wh']; p = im[k]['paridad']; assert im[k]['campo'] == 1
            W, H = w, h; assert (W, H) == (640 * sx, 448 * sy); f = d / f'img_x{m}_{k}_{W}x{H}.rgba'
            a = np.fromfile(f, dtype=np.uint8).reshape(H, W, 4)
            rows = np.minimum(p * sy + 2 * np.arange(H // 2), H - 1)
            a[rows].tofile(d / f'campo_{m}_{k}.rgba')
        for f in d.glob(f'img_x{m}_*.rgba'): f.unlink()
    print('imagenes', sc, flush=True)
# 3+4) filtros y metricas float64
def luma(p, w, h): a = np.fromfile(p, dtype=np.uint8).reshape(h, w, 4)[..., :3].astype(np.float64) / 255.0; return a @ np.array([0.299, 0.587, 0.114])
def box7(x):
    c = np.pad(x, 3, mode='edge').cumsum(0).cumsum(1); c = np.pad(c, ((1, 0), (1, 0))); return (c[7:, 7:] - c[:-7, 7:] - c[7:, :-7] + c[:-7, :-7]) / 49.0
def ssim(a, b):
    ma, mb = box7(a), box7(b); va = box7(a * a) - ma * ma; vb = box7(b * b) - mb * mb; cv = box7(a * b) - ma * mb
    return float(np.mean(((2 * ma * mb + 1e-4) * (2 * cv + 9e-4)) / ((ma * ma + mb * mb + 1e-4) * (va + vb + 9e-4))))
def grad(a): return float(np.mean(np.abs(np.diff(a, axis=0))) + np.mean(np.abs(np.diff(a, axis=1))))
def psnr(a, b): return float(min(120, 10 * np.log10(1 / max(np.mean((a - b) ** 2), 1e-12))))
out = []; T = S / 'tmp'; T.mkdir(exist_ok=True)
for o, (ow, oh) in SAL.items():
    for sc in SC:
        jobs, keys = [], []
        for m, (sx, sy) in MODOS.items():
            for f in FN:
                for k in K:
                    p = T / f'o_{m}_{f}_{k}.rgba'; jobs.append((S / sc / f'campo_{m}_{k}.rgba', 640 * sx, 224 * sy, ow, oh, f, 1, p)); keys.append((m, f, k, p))
        jf = T / 'j.txt'; jf.write_text('\n'.join(' '.join(map(str, j)) for j in jobs) + '\n')
        r = subprocess.run([str(FIL), str(jf), str(T / 'j.csv')], capture_output=True, text=True, env=env); assert r.returncode == 0, (r.stdout[-300:], r.stderr[-300:])
        Y = {}
        for m, f, k, p in keys: Y[(m, f, k)] = luma(p, ow, oh); assert np.isfinite(Y[(m, f, k)]).all(); p.unlink()
        ref = [Y[('4', 1, k)] for k in K]
        for m in MODOS:
            for f in FN:
                seq = [Y[(m, f, k)] for k in K]
                out.append({'salida': o, 'escena': sc, 'modo': m, 'filtro': FN[f], 'psnr': float(np.mean([psnr(a, b) for a, b in zip(seq, ref)])),
                            'ssim': float(np.mean([ssim(a, b) for a, b in zip(seq, ref)])), 'nitidez': float(np.mean([grad(a) / grad(b) for a, b in zip(seq, ref)])),
                            'parpadeo_exceso': float(np.mean([np.mean(np.abs((b2 - b1) - (r2 - r1))) for b1, b2, r1, r2 in zip(seq, seq[1:], ref, ref[1:])])) * 255})
        print(o, sc, flush=True)
(F6 / 'evidencia/calidad_f6.json').write_text(json.dumps(out, indent=1))
for o in SAL:
    for m in MODOS:
        print(o, m, '  '.join(f"{fl}: %.2f dB %.4f nit %.2f parp %.3f" % tuple(st.mean(r[q] for r in out if r['salida'] == o and r['modo'] == m and r['filtro'] == fl) for q in ('psnr', 'ssim', 'nitidez', 'parpadeo_exceso')) for fl in FN.values()))
