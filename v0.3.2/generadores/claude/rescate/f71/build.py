# Claude rescate F71 - builds the isolated SPSC bench.
#   obj/queue_f61e.obj : work/tekken-phase44-profile/runtime/src/gs/queue.cpp (read only) compiled AT ITS PATH with the phase47
#                        command (outputs/phase47/build/c47/queue.cpp.obj.cmd) -> must equal F61E's ps2runtime.lib member (section dump)
#   bench_exact.exe    : bench.cpp + that object (black box)
#   bench_p70.exe      : bench.cpp -DP70_QUEUE + outputs/claude/rescate/host/queue_p70.cpp (same source + timestamps), same flags
#   extra variants (alternative wake primitives) are built by build_alt.py
import subprocess, hashlib, sys, json
from pathlib import Path
R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro'); Q = R / 'work/tekken-phase44-profile'; HERE = R / 'outputs/claude/rescate/f71'
CL = r'C:\Program Files\LLVM\bin\clang++.exe'; OD = r'C:\Program Files\LLVM\bin\llvm-objdump.exe'
(HERE / 'obj').mkdir(exist_ok=True)
QF = ['-DPS2_GPU', '-DPS2_WIN_QUEUE_WAKEUP=1', f'-I{(Q / "runtime/include").as_posix()}', f'-I{(R / "work/deps/wgpu-windows/include").as_posix()}', '-O3', '-DP45_VU_SPIN_US=20',
      '-DP47_SPSC_FULLWAIT_FIX=1', '-DNDEBUG', '-std=gnu++20', '-D_DLL', '-D_MT', '-Xclang', '--dependent-lib=msvcrt', '-Wall', '-Wextra']
def run(cmd, log):
    r = subprocess.run(cmd, capture_output=True, text=True); (HERE / 'obj' / log).write_text(' '.join(cmd) + chr(10) + r.stdout + r.stderr); assert r.returncode == 0, r.stderr[-2000:]
run([CL] + QF + ['-o', str(HERE / 'obj/queue_f61e.obj'), '-c', (Q / 'runtime/src/gs/queue.cpp').as_posix()], 'queue_f61e.log')
dump = lambda p: hashlib.sha256(b''.join(subprocess.run([OD, '-s', '-r', str(p)], capture_output=True).stdout.splitlines(True)[2:])).hexdigest()
d = dump(HERE / 'obj/queue_f61e.obj'); assert d == 'dc798028e72a2a6b844da45450d147e71ce10c8d10120ae3726bc2d45bf2e580', d
run([CL] + QF + ['-DP70_QUEUE=1', '-w', f'-I{(Q / "runtime/src/gs").as_posix()}', '-o', str(HERE / 'obj/queue_p70.obj'), '-c', str(R / 'outputs/claude/rescate/host/queue_p70.cpp')], 'queue_p70.log')
BF = ['-O2', '-std=gnu++20', '-D_DLL', '-D_MT', '-Xclang', '--dependent-lib=msvcrt', '-w', f'-I{(Q / "runtime/src/gs").as_posix()}']
run([CL] + BF + ['-o', str(HERE / 'obj/bench.obj'), '-c', str(HERE / 'bench.cpp')], 'bench.log')
run([CL] + BF + ['-DP70_QUEUE=1', '-o', str(HERE / 'obj/bench_p70.obj'), '-c', str(HERE / 'bench.cpp')], 'bench_p70.log')
LK = ['-fuse-ld=lld', '-lwinmm']
run([CL] + [str(HERE / 'obj/bench.obj'), str(HERE / 'obj/queue_f61e.obj'), '-o', str(HERE / 'bench_exact.exe')] + LK, 'link_exact.log')
run([CL] + [str(HERE / 'obj/bench_p70.obj'), str(HERE / 'obj/queue_p70.obj'), '-o', str(HERE / 'bench_p70.exe')] + LK, 'link_p70.log')
h = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
res = {'queue_f61e_section_dump': d, 'queue_f61e_obj': h(HERE / 'obj/queue_f61e.obj'), 'queue_p70_src': h(R / 'outputs/claude/rescate/host/queue_p70.cpp'), 'bench_src': h(HERE / 'bench.cpp'),
       'bench_exact_exe': h(HERE / 'bench_exact.exe'), 'bench_p70_exe': h(HERE / 'bench_p70.exe')}
(HERE / 'build.json').write_text(json.dumps(res, indent=1)); print(json.dumps(res, indent=1))
