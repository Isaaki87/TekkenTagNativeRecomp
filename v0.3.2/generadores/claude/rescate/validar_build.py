# _F67_STORAGE_GUARD_
__import__('runpy').run_path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/storage-tools/preflight.py', init_globals={'PRODUCER': __file__})
# Claude rescate - fidelity gate for build/<tag> (default pgo2): PS2_VU0_MODE=check on Practice f1529 for 12 frames
# (every native call re-run on the reference interpreter and compared: CPU incl. VU0 regs/flags, 4 KB VU0 memory, steps/ticks/stalls; abort on mismatch).
# Also Brasil f50871 12 frames in check mode (7A849 image). Logs only.
import os, subprocess, re, json
from pathlib import Path
R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro'); B = R / 'outputs/claude/rescate/build' / (__import__('sys').argv[1] if len(__import__('sys').argv) > 1 else 'pgo2'); O = R / 'outputs/claude/rescate/validacion'; O.mkdir(exist_ok=True)
ENV = {'PS2_BACKEND': 'vulkan', 'PS2_VU0_MODE': 'check', 'PS2_NATIVE_OUTPUT': '1', 'PS2_PACER_MODE': 'interpolated', 'PS2_PACER_RATEFIX': '1', 'PS2_PACER_TARGET_MS': '70'}
ST = {'practice': R / 'outputs/phase61/sesiones/20261111-143857-captura/estados/estado-f1529-01.state', 'brasil': R / 'outputs/phase61/sesiones/20261111-133300-captura/estados/estado-f50871-01.state'}
res = {}
for name, st in ST.items():
    log = O / f'check-{B.name}-{name}.log'
    with log.open('wb') as f:
        r = subprocess.run([str(B / 'ps2run.exe'), str(R / 'outputs/extracted/SLUS_200.01'), '--disc', r'C:\recopilaciones\Tekken Tag Tournament (USA) (v2.00)\ISO\SLUS-20001 (2.00).iso', '--load-state', str(st), '--run', '12', '--window'],
                           cwd=str(B), env={k: v for k, v in os.environ.items() if not k.startswith('PS2_')} | ENV, stdout=f, stderr=subprocess.STDOUT, timeout=1800)
    t = log.read_text(errors='replace')
    res[name] = {'rc': r.returncode, 'mismatch_lines': re.findall(r'\[vu0-mismatch\][^\n]*', t)[:5], 'vu0_stats': re.findall(r'\[vu0-stats\][^\n]*', t), 'stop': re.findall(r'\[ee\] stopped[^\n]*', t)}
    print(name, json.dumps(res[name]), flush=True)
(O / f'check-{B.name}.json').write_text(json.dumps(res, indent=1))
