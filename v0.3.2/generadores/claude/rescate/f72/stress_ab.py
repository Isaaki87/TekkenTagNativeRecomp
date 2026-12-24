# _F67_STORAGE_GUARD_
__import__('runpy').run_path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/storage-tools/preflight.py', init_globals={'PRODUCER': __file__})
# Claude rescate F72 - A/B under CPU pressure: for each tag, f72/stress.exe <threads> runs in the background for the whole game run
# (Practice, long window, same command/env as medir_ee.py), then stops. Output: runs_f72s/ (logs + traces), stress log per run.
# Usage: stress_ab.py <threads> <tag> [<tag> ...]      (logs only; PS2_STATE_ESTIMATED_BYTES=0)
import os, sys, subprocess
from pathlib import Path
HERE = Path(__file__).parent; RS = HERE.parent
th = sys.argv[1]
for tag in sys.argv[2:]:
    st = subprocess.Popen([str(HERE / 'stress.exe'), th, '75'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    env = os.environ | {'EE_LONG': '1', 'MEDIR_OUT': os.environ.get('F72_STRESS_OUT', 'runs_f72s'), 'PS2_STATE_ESTIMATED_BYTES': '0'}
    r = subprocess.run([sys.executable, str(RS / 'medir_ee.py'), tag], cwd=str(RS), env=env, capture_output=True, text=True)
    st.terminate(); out, _ = st.communicate(timeout=30)
    print(tag, 'stress threads', th, '|', [l for l in r.stdout.splitlines() if l.startswith('{')][-1][:150], flush=True)
