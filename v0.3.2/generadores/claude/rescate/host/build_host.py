# Claude rescate host diagnostic - builds host variants on top of the umac objects (build/umac: v3 VU0 micro + macro VU0 v3 units).
#   hctl : host/window.cpp of the F61E tree recompiled unchanged with the F61E flags at the F61E source path (VFS overlay) -> control
#   hp70 : window_p70.cpp (= same source + P70_TRACE hooks, -DP70_TRACE=1); tracing is only active with PS2_P70_TRACE=<dir>
# Only window.cpp.obj is replaced in build/umac/link.cmd; F61E, fast3, umac and every original stay untouched.
# Usage: build_host.py hctl|hp70
import subprocess, json, hashlib, sys, shutil
from pathlib import Path
R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro'); T = R / 'work/tekken-phase62b-alpha'; HERE = R / 'outputs/claude/rescate/host'
UM = R / 'outputs/claude/rescate/build/umac'; E = R / 'outputs/phase61/build-61e4dm/e4dm'
tag = sys.argv[1]; assert tag in ('hctl', 'hp70', 'qctl', 'hq70')   # qctl = hp70 host + queue_ctl.obj ; hq70 = P70_QUEUE host + queue_p70.obj
O = R / 'outputs/claude/rescate/build' / tag; O.mkdir(parents=True, exist_ok=False)
h = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
F61E_SRC = R / 'work/tekken-phase38-asynclog/host/window.cpp'   # path the F61E object was compiled at (anonymous-namespace hash)
flags = ['-DPS2_GPU', '-DPS2_PROFILE', '-DPS2_WINDOW', '-DPS2_DIAG_ASYNC_LOG=1', '-DP57_TRACE=1', '-DP59_PACER=1', '-DP61_VU1_EXTRA=1',
         f'-I{(T / "runtime/include").as_posix()}', f'-I{(T / "host").as_posix()}', '-isystem', f'{(R / "work/deps/SDL2-2.30.0/include").as_posix()}',
         '-O3', '-DNDEBUG', '-std=gnu++20', '-D_DLL', '-D_MT', '-Xclang', '--dependent-lib=msvcrt', '-w']
if tag == 'hctl':
    (O / 'overlay.json').write_text(json.dumps({'version': 0, 'case-sensitive': 'false', 'roots': [{'type': 'file', 'name': str(F61E_SRC), 'external-contents': str(T / 'host/window.cpp')}]}, indent=1))
    src = F61E_SRC; flags += ['-ivfsoverlay', str(O / 'overlay.json')]
else:
    shutil.copyfile(HERE / 'window_p70.cpp', O / 'window_p70.cpp'); src = O / 'window_p70.cpp'; flags += ['-DP70_TRACE=1'] + (['-DP70_QUEUE=1'] if tag == 'hq70' else [])
cmd = [r'C:\Program Files\LLVM\bin\clang++.exe'] + flags + ['-o', str(O / 'window.cpp.obj'), '-c', str(src)]
r = subprocess.run(cmd, capture_output=True, text=True); (O / 'compile.log').write_text(' '.join(cmd) + '\n' + r.stdout + r.stderr); assert r.returncode == 0, r.stderr[-3000:]
extra_obj = ''
if tag in ('qctl', 'hq70'):   # gs queue = F61E member recipe: work/tekken-phase44-profile queue.cpp + phase47 command (identical object verified)
    Q = R / 'work/tekken-phase44-profile'
    qs = Q / 'runtime/src/gs/queue.cpp' if tag == 'qctl' else O / 'queue_p70.cpp'
    if tag == 'hq70': shutil.copyfile(HERE / 'queue_p70.cpp', qs)
    qf = ['-DPS2_GPU', '-DPS2_WIN_QUEUE_WAKEUP=1', f'-I{(Q / "runtime/include").as_posix()}', f'-I{(Q / "runtime/src/gs").as_posix()}', f'-I{(R / "work/deps/wgpu-windows/include").as_posix()}',
          '-O3', '-DP45_VU_SPIN_US=20', '-DP47_SPSC_FULLWAIT_FIX=1', '-DNDEBUG', '-std=gnu++20', '-D_DLL', '-D_MT', '-Xclang', '--dependent-lib=msvcrt', '-Wall', '-Wextra'] + (['-DP70_QUEUE=1', '-w'] if tag == 'hq70' else [])
    qc = [cmd[0]] + qf + ['-o', str(O / 'queue.cpp.obj'), '-c', str(qs).replace(chr(92), '/')]
    r = subprocess.run(qc, capture_output=True, text=True); (O / 'compile-queue.log').write_text(' '.join(qc) + chr(10) + r.stdout + r.stderr); assert r.returncode == 0, r.stderr[-3000:]
    extra_obj = ' "' + str(O / 'queue.cpp.obj') + '"'
lk = (UM / 'link.cmd').read_text()
old = str(E / 'window.cpp.obj'); assert lk.count(old) == 1, 'window obj not found in umac link'
lk = lk.replace('"' + old + '"', '"' + str(O / 'window.cpp.obj') + '"' + extra_obj)
for ext in ('map', 'exe', 'lib', 'pdb'): lk = lk.replace(str(UM / ('ps2run.' + ext)), str(O / ('ps2run.' + ext)))
assert lk.count(str(O)) == 5 + (1 if extra_obj else 0)
(O / 'link.cmd').write_text(lk)
with (O / 'link.log').open('w') as f: r = subprocess.run(['cmd', '/d', '/c', str(O / 'link.cmd')], cwd=R / 'work/build-phase4', stdout=f, stderr=subprocess.STDOUT)
assert r.returncode == 0, (O / 'link.log').read_text()[-3000:]
for dll in ('SDL2.dll', 'wgpu_native.dll'): shutil.copyfile(UM / dll, O / dll)
res = {'queue_obj_sha256': h(O / 'queue.cpp.obj') if extra_obj else None, 'tag': tag, 'base': 'build/umac', 'source': str(src), 'source_sha256': h(src), 'window_obj_sha256': h(O / 'window.cpp.obj'), 'exe_sha256': h(O / 'ps2run.exe')}
(O / 'build.json').write_text(json.dumps(res, indent=1)); print(json.dumps(res))
