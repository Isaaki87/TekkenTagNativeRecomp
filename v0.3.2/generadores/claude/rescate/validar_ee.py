# _F67_STORAGE_GUARD_
__import__('runpy').run_path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/storage-tools/preflight.py', init_globals={'PRODUCER': __file__})
# Claude rescate EE - in-game fidelity gate for the EE FPU / macro VU0 variants (logs only; raw frames are hashed and deleted at once).
#   chk  <tag>        : run a *chk build (both paths on every macro helper / scalar fp op, original result kept, bit compare) per scenario
#   frames <tags...>  : dump raw frames every K frames per scenario, keep only their SHA-256 (frames deleted right after hashing)
# Scenarios (read-only states): practice = select f1529 (302 frames, the benchmark window) ; vs = f1529 + confirm presses (select -> VS -> load)
#   brasil = combat f50871 ; escuela = outputs/phase2/windows/combate.state ; templo = outputs/phase22/states/long-final-1-conservative.state
# Usage: validar_ee.py chk umacchk | validar_ee.py frames uref fast3 umac ufpu      (PS2_STATE_ESTIMATED_BYTES=0)
import os, sys, subprocess, re, json, hashlib, shutil
from pathlib import Path
R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro'); B = R / 'outputs/claude/rescate/build'; O = R / 'outputs/claude/rescate/validacion_ee'; O.mkdir(exist_ok=True)
ENV = {'PS2_BACKEND': 'vulkan', 'PS2_VU0_MODE': 'on', 'PS2_NATIVE_OUTPUT': '1', 'PS2_PACER_MODE': 'interpolated', 'PS2_PACER_RATEFIX': '1', 'PS2_PACER_TARGET_MS': '70'}
P61 = R / 'outputs/phase61/sesiones'
press = (R / 'outputs/phase63c/compat/presses-seleccion-confirmar.txt').read_text().split()
SC = {'practice': (P61 / '20261111-143857-captura/estados/estado-f1529-01.state', 302, []),
      'vs': (P61 / '20261111-143857-captura/estados/estado-f1529-01.state', 600, press),
      'brasil': (P61 / '20261111-133300-captura/estados/estado-f50871-01.state', 300, []),
      'escuela': (R / 'outputs/phase2/windows/combate.state', 300, []),
      'templo': (R / 'outputs/phase22/states/long-final-1-conservative.state', 300, [])}
GAME = [str(R / 'outputs/extracted/SLUS_200.01'), '--disc', r'C:\recopilaciones\Tekken Tag Tournament (USA) (v2.00)\ISO\SLUS-20001 (2.00).iso', '--window']
h = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
mode, tags = sys.argv[1], sys.argv[2:]
only = os.environ.get('VEE_SCENARIOS'); scen = {k: v for k, v in SC.items() if not only or k in only.split(',')}
res_path = O / f'{mode}.json'; res = json.loads(res_path.read_text()) if res_path.exists() else {}
for tag in tags:
    exe = R / 'outputs/phase61/build-61e4dm/e4dm/ps2run.exe' if tag == 'f61e' else B / tag / 'ps2run.exe'
    for name, (st, n, extra) in scen.items():
        log = O / f'{mode}-{tag}-{name}.log'; cmd = [str(exe)] + GAME + ['--load-state', str(st), '--run', str(n)] + extra
        fd = None
        if mode == 'frames':
            fd = O / f'_frames-{tag}-{name}'; fd.mkdir(exist_ok=False); cmd += ['--frames-dir', str(fd), '--frame-every', '25']
        p70 = {}
        if os.environ.get('VEE_P70') == '1': td = O / f'_p70-{tag}-{name}'; td.mkdir(exist_ok=True); p70 = {'PS2_P70_TRACE': str(td)}   # host diagnostic builds: trace active
        with log.open('wb') as f:
            r = subprocess.run(cmd, cwd=str(exe.parent), env={k: v for k, v in os.environ.items() if not k.startswith('PS2_')} | ENV | p70, stdout=f, stderr=subprocess.STDOUT, timeout=3600)
        t = log.read_text(errors='replace')
        row = {'exe_sha256': h(exe), 'state_sha256': h(st), 'rc': r.returncode, 'stop': re.findall(r'\[ee\] stopped[^\n]*', t), 'vu0_stats': re.findall(r'\[vu0-stats\][^\n]*', t),
               'rescate': re.findall(r'\[rescate-(?:ee|chk)\][^\n]*', t)[:25], 'cmd': cmd}
        if fd is not None:
            frames = sorted(fd.iterdir()); row['frames'] = {p.name: h(p) for p in frames}
            shutil.rmtree(fd)   # own temporary: hashes kept, pixels dropped
        res[f'{tag}/{name}'] = row; res_path.write_text(json.dumps(res, indent=1))
        print(tag, name, row['rc'], row['stop'], row['rescate'][:3] if mode == 'chk' else len(row.get('frames', {})), flush=True)
