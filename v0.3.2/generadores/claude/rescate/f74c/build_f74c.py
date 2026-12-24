# Claude rescate F74C - layout control "F61E+80 B": the ORIGINAL F61E queue source (no FIX=2) plus an inert, never-called 80-byte
# code pad appended at the end of the file, so that the queue object's code grows like F74's and everything linked after it shifts
# the same way. Same recipe as f74/build_f74.py otherwise (phase47 command at the original path through a VFS overlay, copy of
# F61E's ps2runtime.lib with only queue.cpp.obj replaced, F61E link.cmd with only output/library paths changed).
# The pad is a naked function made of int3 bytes; nothing references it (it is kept by 'used'), so it is never executed.
# Usage: build_f74c.py [pad_bytes=80]   Output: outputs/claude/rescate/build/f74c_pad<N>
import subprocess, hashlib, json, re, shutil, sys
from pathlib import Path
R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro'); Q = R / 'work/tekken-phase44-profile'; HERE = R / 'outputs/claude/rescate/f74c'
E = R / 'outputs/phase61/build-61e4dm/e4dm'; PAD = int(sys.argv[1]) if len(sys.argv) > 1 else 80; O = R / f'outputs/claude/rescate/build/f74c_pad{PAD}'
CL = r'C:\Program Files\LLVM\bin\clang++.exe'; AR = r'C:\Program Files\LLVM\bin\llvm-ar.exe'; OD = r'C:\Program Files\LLVM\bin\llvm-objdump.exe'
h = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
dump = lambda p: hashlib.sha256(b''.join(subprocess.run([OD, '-s', '-r', str(p)], capture_output=True).stdout.splitlines(True)[2:])).hexdigest()
SRC = Q / 'runtime/src/gs/queue.cpp'
assert h(E / 'ps2run.exe') == '3af9e39d3b100b3d74e9e6daacb2b2b22f2c98b766ee3d0baa382520046639c8'
pad = ('\r\n// Claude rescate F74C (layout control only): inert code pad, never called; int3 bytes so any accidental execution traps.\r\n'
       f'extern "C" __attribute__((naked, used, noinline)) void claude_f74c_layout_pad() {{ __asm__ volatile(".fill {PAD}, 1, 0xCC"); }}\r\n').encode()
HERE.mkdir(exist_ok=True); src_bytes = SRC.read_bytes(); (HERE / f'queue_pad{PAD}.cpp').write_bytes(src_bytes + pad)
O.mkdir(parents=True, exist_ok=False); (O / 'obj').mkdir()
(O / 'overlay.json').write_text(json.dumps({'version': 0, 'case-sensitive': 'false', 'roots': [{'type': 'file', 'name': str(SRC), 'external-contents': str(HERE / f'queue_pad{PAD}.cpp')}]}, indent=1))
QF = ['-DPS2_GPU', '-DPS2_WIN_QUEUE_WAKEUP=1', f'-I{(Q / "runtime/include").as_posix()}', f'-I{(R / "work/deps/wgpu-windows/include").as_posix()}', '-O3', '-DP45_VU_SPIN_US=20',
      '-DP47_SPSC_FULLWAIT_FIX=1', '-DNDEBUG', '-std=gnu++20', '-D_DLL', '-D_MT', '-Xclang', '--dependent-lib=msvcrt', '-Wall', '-Wextra']
def run(cmd, log, cwd=None):
    r = subprocess.run(cmd, capture_output=True, text=True, cwd=cwd); (O / log).write_text(' '.join(cmd) + chr(10) + r.stdout + r.stderr); assert r.returncode == 0, r.stderr[-2000:]
run([CL] + QF + ['-ivfsoverlay', str(O / 'overlay.json'), '-o', str(O / 'obj/queue.cpp.obj'), '-c', SRC.as_posix()], 'compile-queue-pad.log')
shutil.copyfile(E / 'ps2runtime.lib', O / 'ps2runtime.lib')
members = subprocess.run([AR, 't', str(O / 'ps2runtime.lib')], capture_output=True, text=True).stdout.split()
run([AR, 'r', str(O / 'ps2runtime.lib'), 'queue.cpp.obj'], 'ar.log', cwd=str(O / 'obj'))
assert subprocess.run([AR, 't', str(O / 'ps2runtime.lib')], capture_output=True, text=True).stdout.split() == members
lk = (E / 'link.cmd').read_text(); lib = str(E / 'ps2runtime.lib'); assert lk.count(lib) == 1; lk = lk.replace(lib, str(O / 'ps2runtime.lib'))
lk, n = re.subn(r'[A-Za-z]:[\\/][^\s"]*?ps2run\.(exe|map|lib|pdb)', lambda m: str(O / ('ps2run.' + m.group(1))), lk); assert n == 4
(O / 'link.cmd').write_text(lk)
with (O / 'link.log').open('w') as f: r = subprocess.run(['cmd', '/d', '/c', str(O / 'link.cmd')], cwd=R / 'work/build-phase4', stdout=f, stderr=subprocess.STDOUT)
assert r.returncode == 0, (O / 'link.log').read_text()[-3000:]
for dll in ('SDL2.dll', 'wgpu_native.dll'): shutil.copyfile(E / dll, O / dll)
res = {'pad_bytes': PAD, 'source_original_sha256': h(SRC), 'queue_pad_cpp_sha256': h(HERE / f'queue_pad{PAD}.cpp'), 'queue_obj_sha256': h(O / 'obj/queue.cpp.obj'),
       'queue_section_dump': dump(O / 'obj/queue.cpp.obj'), 'ps2runtime_sha256': h(O / 'ps2runtime.lib'), 'exe_sha256': h(O / 'ps2run.exe')}
(O / 'build.json').write_text(json.dumps(res, indent=1)); print(json.dumps(res, indent=1))
