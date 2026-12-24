# _F67_STORAGE_GUARD_
# Operación Crisol CR1: equivalencia de continuación de los 19 estados Arcade v7 en F12-V7.
# Por estado S (frame f0, resuelto y verificado con state_store.Store.resolve; nunca se escribe en el almacén):
#   A  CAPTURE_V7 (378cc7b…)  carga S, guarda en f0+60            B  F12-V7 carga S, guarda en f0+60      -> A == B (todos los bytes)
#   C  F12-V7 carga el estado B (v7 escrito por F12-V7), guarda en f0+90
#   D  F12-V7 carga S, guarda en f0+90 sin interrupción         F  CAPTURE_V7 carga S, guarda en f0+90  -> C == D == F
# Sin inputs, sin bridge de captura. Los .state de salida son temporales propios en el scratchpad: se registran tamaño+SHA y se
# eliminan tras comparar (solo archivos exactos creados por este run). Presupuesto: pico <= 3 estados x 46,3 MB ~ 140 MB.
import hashlib, json, os, subprocess, sys, time
from pathlib import Path
P = Path(__file__).resolve().parent; O = P.parent.parent; R = O.parent
sys.path.insert(0, str(R / 'storage-tools')); from state_store import Store
CAP = O / 'captura_final/ps2run.exe'; V7 = P / 'build/ps2run.exe'
EXP = {CAP: '378cc7b05838468209bbe0b0d491f75d63899fc9dab3106bdc6ef92982155205', V7: json.loads((P / 'build_v7.json').read_text())['exe_sha256']}
ELF = O / 'extracted/SLUS_200.01'; ISO = r'C:\recopilaciones\Tekken Tag Tournament (USA) (v2.00)\ISO\SLUS-20001 (2.00).iso'
CAMP = 'arcade-20261118-205640-c5724ff92de2'
TMP = Path(sys.argv[1]); TMP.mkdir(parents=True, exist_ok=True); assert not any(TMP.iterdir()), 'temporal no vacío'
SOLO = sys.argv[2:]   # opcional: lista de estados
ENVB = dict(os.environ, PS2_BACKEND='vulkan', PS2_VU0_MODE='on', PS2_NATIVE_OUTPUT='1', PS2_PACER_MODE='interpolated', PS2_PACER_RATEFIX='1', PS2_PACER_TARGET_MS='70', PS2_SCALE='1')
ENVB['PATH'] = str(O / 'phase74/F74') + ';' + ENVB.get('PATH', '')   # SDL2/wgpu de F74 (mismos que usa F12)
WORK = TMP.parent / (TMP.name + '_cwd'); WORK.mkdir(exist_ok=True)
for k in ('PS2_CAPTURE_BRIDGE_DIR', 'PS2_CAPTURE_VERIFY_ONCE', 'PS2_BENCH', 'PS2_GPU_PROFILE'): ENVB.pop(k, None)
def sha(p):
    d = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(4 << 20), b''): d.update(b)
    return d.hexdigest()
for e, hx in EXP.items(): assert sha(e) == hx, e
store = Store(R / 'storage/savestates-v1', 1610612736)
camp = json.loads((R / 'storage/savestates-v1/campaigns' / f'{CAMP}.json').read_text())['Entries']
atlas = {d.name[-3:]: json.loads((d / 'recipe.json').read_text()) for d in sorted((O / 'forja_ii/runs').glob('atlas-v7-S*'))}
log = open(P / 'equiv_v7.log', 'a', encoding='utf-8')
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); log.write(s + '\n'); log.flush()
def run(exe, state, n, save_frame, out, tag):
    cmd = [str(exe), str(ELF), '--disc', ISO, '--load-state', str(state), '--run', str(n), '--save-state', f'{save_frame}:{out}', '--window']
    t = time.time(); r = subprocess.run(cmd, cwd=WORK, env=ENVB, capture_output=True, text=True, errors='replace', timeout=240)
    lines = [l for l in (r.stdout + r.stderr).splitlines() if l.startswith(('[state]', '[ee] stopped', '[ee] frames'))]
    ok = r.returncode == 0 and Path(out).exists()
    rec = {'tag': tag, 'exe_sha256': EXP[exe], 'rc': r.returncode, 's': round(time.time() - t, 1), 'save_frame': save_frame, 'run': n, 'lineas': lines[-6:]}
    if ok: rec.update(bytes=Path(out).stat().st_size, sha256=sha(out))
    return rec
def first_diff(a, b):
    with open(a, 'rb') as fa, open(b, 'rb') as fb:
        off = 0
        while True:
            x, y = fa.read(1 << 20), fb.read(1 << 20)
            if x != y:
                for i in range(min(len(x), len(y))):
                    if x[i] != y[i]: return off + i
                return off + min(len(x), len(y))
            if not x: return None
            off += len(x)
def rm(p):
    p = Path(p)
    if p.exists() and p.parent == TMP: p.unlink()
res = json.loads((P / 'equiv_v7.json').read_text()) if (P / 'equiv_v7.json').exists() else {}
for s, rc in atlas.items():
    if SOLO and s not in SOLO: continue
    if s in res and res[s].get('veredicto'): continue
    logical = next(k for k, v in camp.items() if v['SHA256'] == rc['state_sha256'])
    obj, ent = store.resolve(CAMP, logical); assert sha(obj) == rc['state_sha256'] == ent['SHA256']
    f0 = rc['frame']; o = {k: TMP / f'{s}_{k}.state' for k in 'ABCDF'}
    r = {'estado': s, 'logico': logical, 'sha256': rc['state_sha256'], 'frame': f0, 'runs': {}}
    r['runs']['A'] = run(CAP, obj, 61, f0 + 60, o['A'], 'A-CAP+60')
    r['runs']['B'] = run(V7, obj, 61, f0 + 60, o['B'], 'B-V7+60')
    r['AB_igual'] = 'sha256' in r['runs']['A'] and r['runs']['A'].get('sha256') == r['runs']['B'].get('sha256')
    if not r['AB_igual'] and o['A'].exists() and o['B'].exists(): r['AB_primera_diferencia'] = first_diff(o['A'], o['B'])
    rm(o['A'])
    if o['B'].exists(): r['runs']['C'] = run(V7, o['B'], 31, f0 + 90, o['C'], 'C-V7(B)+30')
    rm(o['B'])
    r['runs']['D'] = run(V7, obj, 91, f0 + 90, o['D'], 'D-V7+90')
    r['runs']['F'] = run(CAP, obj, 91, f0 + 90, o['F'], 'F-CAP+90')
    hs = {k: r['runs'][k].get('sha256') for k in 'CDF' if k in r['runs']}
    r['CD_igual'] = hs.get('C') is not None and hs.get('C') == hs.get('D'); r['DF_igual'] = hs.get('D') is not None and hs.get('D') == hs.get('F')
    if not r['DF_igual'] and o['D'].exists() and o['F'].exists(): r['DF_primera_diferencia'] = first_diff(o['D'], o['F'])
    if not r['CD_igual'] and o['C'].exists() and o['D'].exists(): r['CD_primera_diferencia'] = first_diff(o['C'], o['D'])
    for k in 'CDF': rm(o[k])
    r['veredicto'] = 'PASS' if r['AB_igual'] and r['CD_igual'] and r['DF_igual'] else 'FAIL'
    res[s] = r; (P / 'equiv_v7.json').write_text(json.dumps(res, indent=1))
    say(s, f0, r['veredicto'], 'AB', r['AB_igual'], 'CD', r['CD_igual'], 'DF', r['DF_igual'], [(k, v['rc'], v['s'], v.get('sha256', '-')[:12]) for k, v in r['runs'].items()])
assert not any(TMP.iterdir()), 'quedan temporales'
say('total', sum(v['veredicto'] == 'PASS' for v in res.values()), '/', len(res))
