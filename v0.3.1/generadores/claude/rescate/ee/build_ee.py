# Claude rescate EE - builds isolated variants that recompile the 54 generated game units (ps2game.lib members unit_*.cpp)
# with copies of the runtime headers fpu.hpp / vu.hpp mapped through a clang VFS overlay. Originals (work/phase4-source,
# F61E, ps2game.lib) are never modified. The recompiled unit objects are linked BEFORE ps2game.lib, so the lib members are not used.
# VU0 micro object = build/fast3/vu_micro.obj (v3 reference) for every variant.
#   ucnt : diagnostic counters (COP1 vs macro fp:: calls), original unit flags
#   uref : units recompiled with the ORIGINAL headers and the original flags (control: must equal ps2game.lib contents)
#   uctl : units with -mavx2 -mfma -ffp-contract=off, original headers (comparable control for the fast variants)
#   umac : uctl flags + vu.hpp macro helpers on the v3 4-lane kernels (fpu.hpp scalar unchanged)
#   ufpu : umac + fpu.hpp scalar add/sub/mul on the v3 kernels (COP1 and every remaining fp:: user in the units)
#   *cnt : same + RESCATE_COUNT fast/fallback counters ; *chk : in-game check mode (both paths, original result kept, bit compare)
# Usage: build_ee.py <variant>
import subprocess, json, hashlib, sys, shutil, re, time
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro'); W = R / 'work/tekken-phase62b-alpha';  # F61E tree (7edebc1 == b079deb for generated/ and runtime/include; unit_0016 carries the e2ff slice)
HERE = R / 'outputs/claude/rescate/ee'
CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
tag = sys.argv[1]; RELINK = '--relink' in sys.argv  # relink an already compiled variant (same objects)
FAST = ['-mavx2', '-mfma', '-ffp-contract=off']
V = {'ucnt': ({'fpu.hpp': 'cnt_fpu.hpp', 'vu.hpp': 'cnt_vu.hpp'}, [], ['cnt_defs.cpp']),
     'uref': ({}, [], []),
     'uctl': ({}, FAST, []),
     'umac': ({'vu.hpp': 'fast_vu.hpp'}, FAST, []),
     'ufpu': ({'vu.hpp': 'fast_vu.hpp', 'fpu.hpp': 'fast_fpu.hpp'}, FAST, []),
     'umaccnt': ({'vu.hpp': 'fast_vu.hpp'}, FAST + ['-DRESCATE_COUNT=1'], ['fast_cnt_defs.cpp']),
     'ufpucnt': ({'vu.hpp': 'fast_vu.hpp', 'fpu.hpp': 'fast_fpu.hpp'}, FAST + ['-DRESCATE_COUNT=1'], ['fast_cnt_defs.cpp']),
     'umacchk': ({'vu.hpp': 'fast_vu.hpp'}, FAST + ['-DRESCATE_CHECK=1'], ['fast_cnt_defs.cpp']),     # in-game check: fast vs original on every macro helper call
     'ufpuchk': ({'vu.hpp': 'fast_vu.hpp', 'fpu.hpp': 'fast_fpu.hpp'}, FAST + ['-DRESCATE_CHECK=1'], ['fast_cnt_defs.cpp'])}  # + every scalar fp::add/sub/mul
ov_map, extra_flags, extra_src = V[tag]
O = R / 'outputs/claude/rescate/build' / tag; O.mkdir(parents=True, exist_ok=RELINK); (O / 'obj').mkdir(exist_ok=RELINK)
h = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
roots = []
for name, src in ov_map.items():
    cp = O / ('hdr_' + name); shutil.copyfile(HERE / src, cp)
    roots.append({'type': 'file', 'name': str(W / 'runtime/include/ps2' / name).replace('/', '\\'), 'external-contents': str(cp)})
flags = ['-DPS2_GPU', f'-I{W.as_posix()}/generated/tekkentag', f'-I{W.as_posix()}/runtime/include', '-O3', '-DNDEBUG', '-std=gnu++20', '-D_DLL', '-D_MT',
         '-Xclang', '--dependent-lib=msvcrt', '-Wno-unused-label', '-Wno-unused-variable', '-DPS2_EE_E2_FASTFORWARD=1'] + extra_flags  # define read only by unit_0016 (F61E/C50 recipe, phase33 E2)
if roots:
    (O / 'overlay.json').write_text(json.dumps({'version': 0, 'case-sensitive': 'false', 'roots': roots}, indent=2)); flags += ['-ivfsoverlay', str(O / 'overlay.json')]
units = sorted((W / 'generated/tekkentag').glob('unit_*.cpp')); assert len(units) == 54, len(units)
srcs = [(u, O / 'obj' / (u.name + '.obj')) for u in units] + [(HERE / s, O / 'obj' / (s + '.obj')) for s in extra_src]
def cc(p):
    s, o = p; cmd = [CLANG] + flags + ['-o', str(o), '-c', str(s)]
    r = subprocess.run(cmd, capture_output=True, text=True); return s.name, r.returncode, r.stderr[-3000:], cmd
t0 = time.time()
if RELINK: out = [(s.name, 0, '', []) for s, _ in srcs]; assert all(o.exists() for _, o in srcs)
else:
    with ThreadPoolExecutor(12) as ex: out = list(ex.map(cc, srcs))
if not RELINK: (O / 'compile.log').write_text('\n'.join(f'{n} rc={rc}\n{err}' for n, rc, err, _ in out)); (O / 'compile_cmd_example.txt').write_text(' '.join(out[0][3]))
bad = [n for n, rc, _, _ in out if rc]; assert not bad, bad
F3 = R / 'outputs/claude/rescate/build/fast3'
VU = F3 / 'vu_micro.obj'
if tag.endswith(('cnt', 'chk')):  # diagnostic only: fast3 vu_micro copy whose dump_vu0_stats() also calls rescate_ee_report()
    (O / 'vu').mkdir(exist_ok=RELINK); rt = (F3 / 'runtime.cpp').read_text(); a = 'void dump_vu0_stats() {'; assert rt.count(a) == 1
    (O / 'vu/runtime.cpp').write_text(rt.replace(a, 'extern "C" void rescate_ee_report();' + chr(10) + a + ' rescate_ee_report();'))
    ovj = json.loads((F3 / 'overlay.json').read_text())
    for r_ in ovj['roots']:
        if r_['name'].endswith('vu_micro.cpp'): r_['external-contents'] = str(O / 'vu/runtime.cpp')
    (O / 'vu/overlay.json').write_text(json.dumps(ovj, indent=2))
    c = (F3 / 'compile.cmd').read_text().replace(str(F3 / 'vu_micro.obj'), str(O / 'vu/vu_micro.obj')).replace(str(F3 / 'overlay.json'), str(O / 'vu/overlay.json'))
    (O / 'vu/compile.cmd').write_text(c)
    with (O / 'vu/compile.log').open('w') as f: rr = subprocess.run(['cmd', '/d', '/c', str(O / 'vu/compile.cmd')], cwd=R / 'work/build-phase4', stdout=f, stderr=subprocess.STDOUT)
    assert rr.returncode == 0; VU = O / 'vu/vu_micro.obj'
lk = (F3 / 'link.cmd').read_text()
for ext in ('map', 'exe', 'lib', 'pdb'): lk = lk.replace(str(F3 / ('ps2run.' + ext)), str(O / ('ps2run.' + ext)))
assert str(F3 / 'vu_micro.obj') in lk and lk.count(str(O)) == 4
lk = lk.replace(str(F3 / 'vu_micro.obj'), str(VU))
(O / 'objs.rsp').write_text('\n'.join('"' + o.as_posix() + '"' for _, o in srcs))
game = '"' + str(R / 'outputs/phase61/build-61e4dm/e4dm/ps2game.lib').replace('/', '\\') + '"'; assert lk.count(game) == 1
lk = lk.replace(game, '@"' + str(O / 'objs.rsp') + '" ' + game)
(O / 'link.cmd').write_text(lk)
with (O / 'link.log').open('w') as f: r = subprocess.run(['cmd', '/d', '/c', str(O / 'link.cmd')], cwd=R / 'work/build-phase4', stdout=f, stderr=subprocess.STDOUT)
assert r.returncode == 0, (O / 'link.log').read_text()[-3000:]
for dll in ('SDL2.dll', 'wgpu_native.dll'): shutil.copyfile(F3 / dll, O / dll)
res = {'tag': tag, 'overlay': ov_map, 'extra_flags': extra_flags, 'compile_s': round(time.time() - t0, 1), 'exe_sha256': h(O / 'ps2run.exe'),
       'headers_sha256': {n: h(O / ('hdr_' + n)) for n in ov_map}, 'warnings': sum('warning' in e for _, _, e, _ in out),
       'units_sha256': {s.name: h(o) for s, o in srcs}}
(O / 'build.json').write_text(json.dumps(res, indent=1)); print(json.dumps({k: res[k] for k in ('tag', 'compile_s', 'exe_sha256', 'warnings')}))
