# Claude rescate F72 - A/B arms for the in-game validation of F71_FIX=2. Every arm = an existing link recipe + an explicitly linked
# gs queue object (placed right after window.cpp.obj, before the libraries, so the ps2runtime.lib member is not used).
#   base F = F61E (outputs/phase61/build-61e4dm/e4dm/link.cmd)      base U = umac (outputs/claude/rescate/build/umac/link.cmd)
#   <b>ctl  : F71 exact queue object (outputs/claude/rescate/f71/obj/queue_f61e.obj, section dump == F61E member, re-verified here)
#   <b>fix  : queue_fix2.cpp (the original + the single F71_FIX=2 line), same phase47 flags
#   <b>ictl : instrumented host window (build/hq70/window.cpp.obj: P70_TRACE + P70_QUEUE) + queue_p72.cpp (no fix)
#   <b>ifix : same + -DP72_FIX2=1
# Nothing else differs inside a pair. Usage: build_f72.py [arm ...]  (default: all eight)
import subprocess, hashlib, json, re, shutil, sys
from pathlib import Path
R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro'); Q = R / 'work/tekken-phase44-profile'; HERE = R / 'outputs/claude/rescate/f72'
E = R / 'outputs/phase61/build-61e4dm/e4dm'; UM = R / 'outputs/claude/rescate/build/umac'; HQ = R / 'outputs/claude/rescate/build/hq70'
CL = r'C:\Program Files\LLVM\bin\clang++.exe'; OD = r'C:\Program Files\LLVM\bin\llvm-objdump.exe'
QF = ['-DPS2_GPU', '-DPS2_WIN_QUEUE_WAKEUP=1', f'-I{(Q / "runtime/include").as_posix()}', f'-I{(Q / "runtime/src/gs").as_posix()}', f'-I{(R / "work/deps/wgpu-windows/include").as_posix()}',
      '-O3', '-DP45_VU_SPIN_US=20', '-DP47_SPSC_FULLWAIT_FIX=1', '-DNDEBUG', '-std=gnu++20', '-D_DLL', '-D_MT', '-Xclang', '--dependent-lib=msvcrt', '-w']
h = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
dump = lambda p: hashlib.sha256(b''.join(subprocess.run([OD, '-s', '-r', str(p)], capture_output=True).stdout.splitlines(True)[2:])).hexdigest()
EXACT = R / 'outputs/claude/rescate/f71/obj/queue_f61e.obj'; assert dump(EXACT) == 'dc798028e72a2a6b844da45450d147e71ce10c8d10120ae3726bc2d45bf2e580'
(HERE / 'obj').mkdir(exist_ok=True)
def cc(src, out, extra):
    cmd = [CL] + QF + extra + ['-o', str(out), '-c', str(src)]; r = subprocess.run(cmd, capture_output=True, text=True)
    out.with_suffix('.log').write_text(' '.join(cmd) + chr(10) + r.stdout + r.stderr); assert r.returncode == 0, r.stderr[-2000:]
QOBJ = {'ctl': EXACT, 'fix': HERE / 'obj/queue_fix2.obj', 'ictl': HERE / 'obj/queue_p72.obj', 'ifix': HERE / 'obj/queue_p72_fix2.obj'}
cc(HERE / 'queue_fix2.cpp', QOBJ['fix'], []); cc(HERE / 'queue_p72.cpp', QOBJ['ictl'], ['-DP70_QUEUE=1']); cc(HERE / 'queue_p72.cpp', QOBJ['ifix'], ['-DP70_QUEUE=1', '-DP72_FIX2=1'])
arms = sys.argv[1:] or [b + k for b in ('F', 'U') for k in ('ctl', 'fix', 'ictl', 'ifix')]
res = json.loads((HERE / 'build.json').read_text()) if (HERE / 'build.json').exists() else {}
for arm in arms:
    base, kind = arm[0], arm[1:]
    O = R / 'outputs/claude/rescate/build' / f'f72_{arm}'; O.mkdir(parents=True, exist_ok=False)
    lk = ((E if base == 'F' else UM) / 'link.cmd').read_text()
    win = str(E / 'window.cpp.obj'); assert lk.count(win) == 1
    new_win = str(HQ / 'window.cpp.obj') if kind.startswith('i') else win
    lk = lk.replace(win, new_win + '" "' + str(QOBJ[kind]))
    lk, n = re.subn(r'[A-Za-z]:[\\/][^\s"]*?ps2run\.(exe|map|lib|pdb)', lambda m: str(O / ('ps2run.' + m.group(1))), lk); assert n == 4, n
    (O / 'link.cmd').write_text(lk)
    with (O / 'link.log').open('w') as f: r = subprocess.run(['cmd', '/d', '/c', str(O / 'link.cmd')], cwd=R / 'work/build-phase4', stdout=f, stderr=subprocess.STDOUT)
    assert r.returncode == 0, (O / 'link.log').read_text()[-3000:]
    for dll in ('SDL2.dll', 'wgpu_native.dll'): shutil.copyfile(E / dll, O / dll)
    mp = (O / 'ps2run.map').read_text(errors='replace'); qline = [l for l in mp.splitlines() if 'post@Ring@queue' in l][0].split()[-1]
    res[arm] = {'dir': str(O), 'exe_sha256': h(O / 'ps2run.exe'), 'window_obj': new_win, 'window_obj_sha256': h(new_win), 'queue_obj': str(QOBJ[kind]), 'queue_obj_sha256': h(QOBJ[kind]),
                'queue_section_dump': dump(QOBJ[kind]), 'map_queue_from': qline}
    print(arm, json.dumps(res[arm]))
res['sources'] = {'queue_fix2.cpp': h(HERE / 'queue_fix2.cpp'), 'queue_p72.cpp': h(HERE / 'queue_p72.cpp'), 'gen_p72.py': h(HERE / 'gen_p72.py')}
(HERE / 'build.json').write_text(json.dumps(res, indent=1))
