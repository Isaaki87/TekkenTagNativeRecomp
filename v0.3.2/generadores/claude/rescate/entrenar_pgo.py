# _F67_STORAGE_GUARD_
__import__('runpy').run_path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/storage-tools/preflight.py', init_globals={'PRODUCER': __file__})
# Claude rescate - PGO training runs with build/instr (instrumented VU0 TU). Writes one .profraw per run (LLVM_PROFILE_FILE) + log. No savestate.
#   practice : Practice rival-select state f1529 (485CC image), 302 frames, F65 env
#   brasil   : Brasil arcade combat state f50871 (7A849 image), 302 frames, same env
import os, subprocess, re, json
from pathlib import Path
R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro'); B = R / 'outputs/claude/rescate/build/instr'; O = B / 'prof'
ENV = {'PS2_BACKEND': 'vulkan', 'PS2_VU0_MODE': 'on', 'PS2_NATIVE_OUTPUT': '1', 'PS2_PACER_MODE': 'interpolated', 'PS2_PACER_RATEFIX': '1', 'PS2_PACER_TARGET_MS': '70'}
ST = {'practice': R / 'outputs/phase61/sesiones/20261111-143857-captura/estados/estado-f1529-01.state', 'brasil': R / 'outputs/phase61/sesiones/20261111-133300-captura/estados/estado-f50871-01.state'}
out = {}
for name, st in ST.items():
    raw = O / f'{name}.profraw'; env = {k: v for k, v in os.environ.items() if not k.startswith('PS2_')} | ENV | {'LLVM_PROFILE_FILE': str(raw)}
    with (O / f'{name}.log').open('wb') as f:
        r = subprocess.run([str(B / 'ps2run.exe'), str(R / 'outputs/extracted/SLUS_200.01'), '--disc', r'C:\recopilaciones\Tekken Tag Tournament (USA) (v2.00)\ISO\SLUS-20001 (2.00).iso', '--load-state', str(st), '--run', '302', '--window'],
                           cwd=str(B), env=env, stdout=f, stderr=subprocess.STDOUT, timeout=1800)
    t = (O / f'{name}.log').read_text(errors='replace')
    out[name] = {'rc': r.returncode, 'profraw_bytes': raw.stat().st_size if raw.exists() else None, 'p20_write': re.findall(r'\[p20-profile\][^\n]*', t), 'vu0_stats': re.findall(r'\[vu0-stats\][^\n]*', t), 'stop': re.findall(r'\[ee\] stopped[^\n]*', t)}
    print(name, json.dumps(out[name]), flush=True)
(O / 'training.json').write_text(json.dumps(out, indent=1))
