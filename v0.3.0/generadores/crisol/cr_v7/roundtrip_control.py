# _F67_STORAGE_GUARD_
# Crisol CR1, control de la recarga (C != D en S16-S18). Para cada estado: el MISMO ciclo guardar(+60)/cargar/continuar(+90) con
# CAPTURE_V7 (A' -> C') y con F12-V7 (B -> C), frente a la continuación directa D (F12-V7) = F (CAPTURE_V7, ya demostrado igual).
# Analiza bytes distintos por región (cabecera+CPU, RAM EE, resto) y direcciones de RAM. Temporales propios, se borran al terminar.
import json, sys
from pathlib import Path
P = Path(__file__).resolve().parent
sys.argv = [sys.argv[0], sys.argv[1]] + sys.argv[2:]
import importlib.util
spec = importlib.util.spec_from_file_location('eq', P / 'equiv_v7.py')
src = (P / 'equiv_v7.py').read_text(encoding='utf-8').split('res = json.loads')[0]   # solo definiciones (sin bucle principal)
g = {'__file__': str(P / 'equiv_v7.py'), '__name__': 'eqdefs'}; exec(compile(src, 'equiv_v7_defs', 'exec'), g)
TMP, CAP, V7, store, CAMP, camp, atlas, run, sha, rm = (g[k] for k in ('TMP', 'CAP', 'V7', 'store', 'CAMP', 'camp', 'atlas', 'run', 'sha', 'rm'))
RAM0 = None
def diffmap(a, b):
    x, y = Path(a).read_bytes(), Path(b).read_bytes()
    assert len(x) == len(y)
    # localizar RAM: tras magic(8)+version(4)+tag 'ee' ; buscamos por estructura: el bloque de 32 MiB que empieza tras g_cpu
    d = [i for i in range(len(x)) if x[i] != y[i]] if len(x) < 0 else None
    import numpy as np
    xa, ya = np.frombuffer(x, np.uint8), np.frombuffer(y, np.uint8); idx = np.nonzero(xa != ya)[0]
    return idx
out = {}
for s in (sys.argv[2:] or ['S16', 'S17', 'S18', 'S01']):
    rc = atlas[s]; logical = next(k for k, v in camp.items() if v['SHA256'] == rc['state_sha256'])
    obj, _ = store.resolve(CAMP, logical); assert sha(obj) == rc['state_sha256']; f0 = rc['frame']
    o = {k: TMP / f'{s}_rt_{k}.state' for k in ('A', 'Cc', 'B', 'Cv', 'D')}
    r = {'A': run(CAP, obj, 61, f0 + 60, o['A'], 'A-CAP+60'), 'B': run(V7, obj, 61, f0 + 60, o['B'], 'B-V7+60')}
    r['Cc'] = run(CAP, o['A'], 31, f0 + 90, o['Cc'], 'C-CAP(A)+30'); r['Cv'] = run(V7, o['B'], 31, f0 + 90, o['Cv'], 'C-V7(B)+30')
    r['D'] = run(V7, obj, 91, f0 + 90, o['D'], 'D-V7+90')
    res = {'runs': r, 'A_eq_B': r['A'].get('sha256') == r['B'].get('sha256'), 'Ccap_eq_Cv7': r['Cc'].get('sha256') == r['Cv'].get('sha256'), 'Ccap_eq_D': r['Cc'].get('sha256') == r['D'].get('sha256')}
    idx = diffmap(o['Cc'], o['D'])
    res['bytes_distintos_recarga_vs_directa'] = int(len(idx))
    if len(idx):
        import numpy as np
        runs = np.split(idx, np.nonzero(np.diff(idx) > 64)[0] + 1)
        res['rangos'] = [[int(z[0]), int(z[-1]), int(len(z))] for z in runs[:40]]; res['n_rangos'] = len(runs)
    for k in o: rm(o[k])
    out[s] = res; print(s, {k: v for k, v in res.items() if k != 'runs' and k != 'rangos'}, res.get('rangos', [])[:6], flush=True)
(P / 'roundtrip_control.json').write_text(json.dumps(out, indent=1))
assert not any(TMP.iterdir())
