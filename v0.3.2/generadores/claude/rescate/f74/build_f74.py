# Claude rescate F74 - integration candidate: F61E + FIX=2 only.
#  1. queue_f74.cpp = the bytes of work/tekken-phase44-profile/runtime/src/gs/queue.cpp (F61E member source, read only) with the single
#     F71_FIX=2 line substituted in place (line endings and every other byte preserved).
#  2. queue.cpp.obj compiled with the exact phase47 command, AT THE ORIGINAL SOURCE PATH through a clang VFS overlay (the original file is
#     not touched), so anonymous-namespace names and everything else match the F61E member; only Ring::wait_for_work may differ.
#  3. ps2runtime.lib = copy of F61E's library with ONLY the member queue.cpp.obj replaced (llvm-ar r on the copy).
#  4. Link = F61E's link.cmd with only the output paths and the ps2runtime.lib path changed (same objects, same order, same flags).
# Output: outputs/claude/rescate/build/f74_candidate (+ f74/build.json). F61E and every original stay untouched.
# F74 promotion: with F74_FROM_COMMIT=<sha> and F74_OUT=<dir>, the source is taken from `git show <sha>:runtime/src/gs/queue.cpp`
# (CRLF as checked out) instead of being generated, and the build goes to <dir>; the result must reproduce the F74 hashes.
import subprocess, hashlib, json, re, shutil
from pathlib import Path
R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro'); Q = R / 'work/tekken-phase44-profile'; HERE = R / 'outputs/claude/rescate/f74'
import os
E = R / 'outputs/phase61/build-61e4dm/e4dm'; O = Path(os.environ['F74_OUT']) if os.environ.get('F74_OUT') else R / 'outputs/claude/rescate/build/f74_candidate'
FROM = os.environ.get('F74_FROM_COMMIT')
CL = r'C:\Program Files\LLVM\bin\clang++.exe'; AR = r'C:\Program Files\LLVM\bin\llvm-ar.exe'; OD = r'C:\Program Files\LLVM\bin\llvm-objdump.exe'
h = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
dump = lambda p: hashlib.sha256(b''.join(subprocess.run([OD, '-s', '-r', str(p)], capture_output=True).stdout.splitlines(True)[2:])).hexdigest()
SRC = Q / 'runtime/src/gs/queue.cpp'
assert h(E / 'ps2run.exe') == '3af9e39d3b100b3d74e9e6daacb2b2b22f2c98b766ee3d0baa382520046639c8', 'F61E exe changed'
OLD = b'    const auto woken = [&] { return posted_.load() != seen || head_.load() != tail_.load(); };'
NEW = b'    const auto woken = [&] { consumer_waiting_.store(1); return posted_.load() != seen || head_.load() != tail_.load(); };   // F71_FIX=2: re-arm before each check'
b = SRC.read_bytes(); assert b.count(OLD) == 1
HERE.mkdir(exist_ok=True)
if FROM:
    LF, CRLF = bytes([10]), bytes([13, 10])   # the blob is stored LF; the checked-out (and compiled) file is CRLF
    src_from_commit = subprocess.run(['git', '-C', str(Q), 'show', f'{FROM}:runtime/src/gs/queue.cpp'], capture_output=True, check=True).stdout.replace(CRLF, LF).replace(LF, CRLF)
    # clang derives the anonymous-namespace hash from the overlay's external file path, so the path is part of the recipe:
    # the committed source must be byte-identical to f74/queue_f74.cpp and is compiled from that same path
    assert src_from_commit == (HERE / 'queue_f74.cpp').read_bytes(), 'committed source differs from f74/queue_f74.cpp'
    O.mkdir(parents=True, exist_ok=False); (O / 'queue_from_commit.cpp').write_bytes(src_from_commit); QSRC = HERE / 'queue_f74.cpp'
else:
    (HERE / 'queue_f74.cpp').write_bytes(b.replace(OLD, NEW)); QSRC = HERE / 'queue_f74.cpp'
    O.mkdir(parents=True, exist_ok=False)
(O / 'overlay.json').write_text(json.dumps({'version': 0, 'case-sensitive': 'false', 'roots': [{'type': 'file', 'name': str(SRC), 'external-contents': str(QSRC)}]}, indent=1))
QF = ['-DPS2_GPU', '-DPS2_WIN_QUEUE_WAKEUP=1', f'-I{(Q / "runtime/include").as_posix()}', f'-I{(R / "work/deps/wgpu-windows/include").as_posix()}', '-O3', '-DP45_VU_SPIN_US=20',
      '-DP47_SPSC_FULLWAIT_FIX=1', '-DNDEBUG', '-std=gnu++20', '-D_DLL', '-D_MT', '-Xclang', '--dependent-lib=msvcrt', '-Wall', '-Wextra']   # outputs/phase47/build/c47/queue.cpp.obj.cmd
def run(cmd, log, cwd=None):
    r = subprocess.run(cmd, capture_output=True, text=True, cwd=cwd); (O / log).write_text(' '.join(cmd) + chr(10) + r.stdout + r.stderr); assert r.returncode == 0, r.stderr[-2000:]
# control: the same command WITHOUT the overlay must reproduce the F61E member (proves the recipe), then the F74 object with the overlay
run([CL] + QF + ['-o', str(O / 'queue_ctl_repro.obj'), '-c', SRC.as_posix()], 'compile-queue-ctl.log')
assert dump(O / 'queue_ctl_repro.obj') == 'dc798028e72a2a6b844da45450d147e71ce10c8d10120ae3726bc2d45bf2e580'
(O / 'obj').mkdir(); run([CL] + QF + ['-ivfsoverlay', str(O / 'overlay.json'), '-o', str(O / 'obj/queue.cpp.obj'), '-c', SRC.as_posix()], 'compile-queue-f74.log')
shutil.copyfile(E / 'ps2runtime.lib', O / 'ps2runtime.lib')
members = subprocess.run([AR, 't', str(O / 'ps2runtime.lib')], capture_output=True, text=True).stdout.split()
assert members.count('queue.cpp.obj') == 1
run([AR, 'r', str(O / 'ps2runtime.lib'), 'queue.cpp.obj'], 'ar.log', cwd=str(O / 'obj'))
assert subprocess.run([AR, 't', str(O / 'ps2runtime.lib')], capture_output=True, text=True).stdout.split() == members, 'member order/list changed'
lk = (E / 'link.cmd').read_text()
lib = str(E / 'ps2runtime.lib'); assert lk.count(lib) == 1; lk = lk.replace(lib, str(O / 'ps2runtime.lib'))
lk, n = re.subn(r'[A-Za-z]:[\\/][^\s"]*?ps2run\.(exe|map|lib|pdb)', lambda m: str(O / ('ps2run.' + m.group(1))), lk); assert n == 4, n
(O / 'link.cmd').write_text(lk)
with (O / 'link.log').open('w') as f: r = subprocess.run(['cmd', '/d', '/c', str(O / 'link.cmd')], cwd=R / 'work/build-phase4', stdout=f, stderr=subprocess.STDOUT)
assert r.returncode == 0, (O / 'link.log').read_text()[-3000:]
for dll in ('SDL2.dll', 'wgpu_native.dll'): shutil.copyfile(E / dll, O / dll)
res = {'source_original': str(SRC), 'source_original_sha256': h(SRC), 'queue_f74_cpp_sha256': h(HERE / 'queue_f74.cpp'), 'queue_ctl_repro_section_dump': dump(O / 'queue_ctl_repro.obj'),
       'queue_f74_obj_sha256': h(O / 'obj/queue.cpp.obj'), 'queue_f74_section_dump': dump(O / 'obj/queue.cpp.obj'), 'ps2runtime_f61e_sha256': h(E / 'ps2runtime.lib'),
       'ps2runtime_f74_sha256': h(O / 'ps2runtime.lib'), 'f61e_exe_sha256': h(E / 'ps2run.exe'), 'f74_exe_sha256': h(O / 'ps2run.exe'), 'members': len(members)}
res['source_used'] = str(QSRC); res['source_used_sha256'] = h(QSRC); res['from_commit'] = FROM
(O / 'build.json' if FROM else HERE / 'build.json').write_text(json.dumps(res, indent=1)); print(json.dumps(res, indent=1))
