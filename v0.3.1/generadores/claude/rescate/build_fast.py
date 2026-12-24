# Claude rescate - in-game prototype of the guarded exact fast path for VU0 MUL/ADD (no MXCSR change, v2b validated offline).
# Builds vu_micro with the F65/F61E recipe through a VFS overlay of BOTH the runtime source and a COPY of the generated VU0 include
# (outputs/phase65/F65perf_pipeline.inc, = F61E pipeline). Originals are never modified.
#   ctl  : include copy with target("avx2") -> target("avx2,fma"), runtime VU0_NATIVE_TARGET likewise, -ffp-contract=off; ORIGINAL kernels
#   fast : same as ctl + exact_mul4/exact_add4 replaced by guarded fast paths (fallback = original kernels renamed *_ref)
# -ffp-contract=off prevents Clang from fusing any other float expression now that FMA is available (semantics of all other code unchanged).
# Usage: build_fast.py ctl|fast
import subprocess, json, hashlib, sys, shutil, re
from pathlib import Path
R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro'); P65 = R / 'outputs/phase65'; E = R / 'outputs/phase61/build-61e4dm/e4dm'
tag = sys.argv[1]; assert tag in ('ctl', 'fast', 'fastcnt', 'fastcnt2', 'fast3', 'fast3cnt')  # fast3* = v3 kernels  # fastcnt = fast + RESCATE_COUNT counters (diagnostic)
O = R / 'outputs/claude/rescate/build' / tag; O.mkdir(parents=True, exist_ok=False)
h = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
inc = (P65 / 'F65perf_pipeline.inc').read_bytes().decode()
n_t = inc.count('target("avx2")'); inc = inc.replace('target("avx2")', 'target("avx2,fma")')
src = (R / 'outputs/claude/rescate/src/base.cpp').read_bytes().decode()
old_t = '#define VU0_NATIVE_TARGET __attribute__((target("avx2")))'; assert src.count(old_t) == 1
src = src.replace(old_t, '#define VU0_NATIVE_TARGET __attribute__((target("avx2,fma")))  // Claude rescate: FMA for the exact fast path (-ffp-contract=off)')
if tag in ('fast', 'fastcnt', 'fastcnt2', 'fast3', 'fast3cnt'):
    for name in ('exact_mul4', 'exact_add4'):
        d = f'Reg128 {name}(Reg128 a, Reg128 b) {{'; assert inc.count(d) == 1, name; inc = inc.replace(d, f'Reg128 {name}_ref(Reg128 a, Reg128 b) {{')
    anchor = 'static inline __attribute__((always_inline,target("avx2,fma"))) Reg128 exact_sub4('; assert inc.count(anchor) == 1
    fast = (R / 'outputs/claude/rescate/fastpath/fast_kernels.inc').read_text()
    inc = inc.replace(anchor, fast + '\n' + anchor)
if tag in ('fastcnt', 'fastcnt2', 'fast3cnt'):
    o2 = '    std::fprintf(stderr,"[vu0-stats] native calls'; assert src.count(o2) == 1
    NL, BS = chr(10), chr(92)
    src = src.replace(o2, '#ifdef RESCATE_COUNT' + NL + '    std::fprintf(stderr,"[rescate-kernels] mul fast %llu fallback %llu add fast %llu fallback %llu | mul fb zero-lane %llu other %llu | add fb zero-lo %llu other %llu' + BS + 'n",g_rescate_k[0],g_rescate_k[1],g_rescate_k[2],g_rescate_k[3],g_rescate_k[4],g_rescate_k[5],g_rescate_k[6],g_rescate_k[7]);' + NL + '#endif' + NL + o2)
    o3 = 'extern std::uint64_t g_vu0_native_calls,'; assert src.count(o3) == 1
    src = src.replace(o3, 'extern unsigned long long g_rescate_k[8];' + NL + o3)
    src = src.replace('bool g_vu0_reference=false;', 'bool g_vu0_reference=false;' + NL + 'unsigned long long g_rescate_k[8]={};', 1)
(O / 'pipeline.inc').write_bytes(inc.encode()); (O / 'runtime.cpp').write_bytes(src.encode())
ov = json.loads((P65 / 'F65perf_overlay.json').read_text())
for r_ in ov['roots']:
    r_['external-contents'] = str(O / ('runtime.cpp' if r_['name'].endswith('vu_micro.cpp') else 'pipeline.inc'))
(O / 'overlay.json').write_text(json.dumps(ov, indent=2))
cc = (P65 / 'F65perf_compile.cmd').read_text().replace(str(P65 / 'F65perf_vu_micro.obj'), str(O / 'vu_micro.obj')).replace(str(P65 / 'F65perf_overlay.json'), str(O / 'overlay.json'))
assert ' -O3 ' in cc; cc = cc.replace(' -O3 ', ' -O3 -ffp-contract=off ' + ('-DRESCATE_COUNT=1 ' if tag in ('fastcnt', 'fastcnt2', 'fast3cnt') else ''), 1)
(O / 'compile.cmd').write_text(cc)
with (O / 'compile.log').open('w') as f: r = subprocess.run(['cmd', '/d', '/c', str(O / 'compile.cmd')], cwd=R / 'work/build-phase4', stdout=f, stderr=subprocess.STDOUT)
assert r.returncode == 0, (O / 'compile.log').read_text()[-4000:]
lk = (P65 / 'F65perf_link-fixed.cmd').read_text().replace(str(P65 / 'F65perf_vu_micro.obj'), str(O / 'vu_micro.obj')).replace(str(P65 / 'F65perf_ps2run'), str(O / 'ps2run'))
(O / 'link.cmd').write_text(lk)
with (O / 'link.log').open('w') as f: r = subprocess.run(['cmd', '/d', '/c', str(O / 'link.cmd')], cwd=R / 'work/build-phase4', stdout=f, stderr=subprocess.STDOUT)
assert r.returncode == 0, (O / 'link.log').read_text()[-3000:]
for dll in ('SDL2.dll', 'wgpu_native.dll'): shutil.copyfile(E / dll, O / dll)
warn = [l for l in (O / 'compile.log').read_text(errors='replace').splitlines() if 'warning' in l.lower() and 'deprecat' not in l.lower()]
res = {'tag': tag, 'target_attrs_changed': n_t, 'pipeline_sha256': h(O / 'pipeline.inc'), 'runtime_sha256': h(O / 'runtime.cpp'), 'obj_sha256': h(O / 'vu_micro.obj'),
       'exe_sha256': h(O / 'ps2run.exe'), 'pgo_mismatch_warnings': sum('hash mismatch' in l for l in warn), 'warnings_sample': warn[:6]}
(O / 'build.json').write_text(json.dumps(res, indent=2)); print(json.dumps(res, indent=2))
