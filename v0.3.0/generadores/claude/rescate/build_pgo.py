# Claude rescate - PGO retraining of the VU0 translation unit only (vu_micro.cpp, F61E source reconstructed in src/base.cpp).
# Same recipe as F65/F61E (outputs/phase65/F65perf_compile.cmd + link-fixed), only the profile flag changes:
#   instr : -fprofile-generate=<build/instr/prof> -DP20_TRAIN=1 (writes the .profraw at the existing [vu0-stats] exit hook), links clang_rt.profile
#   pgo2  : -fprofile-use=<build/pgo2/new.profdata> (merged from the instr training .profraw files listed after the tag)
# Usage: build_pgo.py instr | build_pgo.py pgo2 <profraw...>      Writes only under outputs/claude/rescate/build/<tag>/.
import subprocess, json, hashlib, sys, shutil, struct
from pathlib import Path
R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro'); P65 = R / 'outputs/phase65'; E = R / 'outputs/phase61/build-61e4dm/e4dm'
LLVM = Path(r'C:/Program Files/LLVM'); OLD = '%USERPROFILE%/Documents/Codex/2026-11-07/referenced-chatgpt-conversation-this-is-an-3/outputs/phase20/profiles/pipeline/merged-both.profdata'
tag = sys.argv[1]; O = R / 'outputs/claude/rescate/build' / tag; O.mkdir(parents=True, exist_ok=False); SRC = R / 'outputs/claude/rescate/src/base.cpp'
h = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
def run(cmdfile, log):
    with (O / log).open('w') as f: r = subprocess.run(['cmd', '/d', '/c', str(cmdfile)], cwd=R / 'work/build-phase4', stdout=f, stderr=subprocess.STDOUT)
    assert r.returncode == 0, (O / log).read_text()[-3000:]
ov = json.loads((P65 / 'F65perf_overlay.json').read_text())
for r_ in ov['roots']:
    if r_['name'].endswith('vu_micro.cpp'): r_['external-contents'] = str(SRC)
(O / 'overlay.json').write_text(json.dumps(ov, indent=2))
cc = (P65 / 'F65perf_compile.cmd').read_text().replace(str(P65 / 'F65perf_vu_micro.obj'), str(O / 'vu_micro.obj')).replace(str(P65 / 'F65perf_overlay.json'), str(O / 'overlay.json'))
assert ('-fprofile-use=' + OLD) in cc
res = {'tag': tag, 'source_sha256': h(SRC)}
if tag == 'instr':
    (O / 'prof').mkdir(); cc = cc.replace('-fprofile-use=' + OLD, f'-fprofile-generate={(O / "prof").as_posix()} -DP20_TRAIN=1')
elif tag == 'pgo2':
    raws = [Path(p).resolve() for p in sys.argv[2:]]; assert raws
    with (O / 'merge.log').open('w') as f: r = subprocess.run([str(LLVM / 'bin/llvm-profdata.exe'), 'merge', '-o', str(O / 'new.profdata')] + [str(p) for p in raws], stdout=f, stderr=subprocess.STDOUT)
    assert r.returncode == 0, (O / 'merge.log').read_text()
    show = subprocess.run([str(LLVM / 'bin/llvm-profdata.exe'), 'show', '--all-functions', str(O / 'new.profdata')], capture_output=True, text=True).stdout
    res |= {'profraw': {str(p): h(p) for p in raws}, 'profdata_sha256': h(O / 'new.profdata'), 'functions_485CC': show.count('485CC'), 'functions_7A849': show.count('7A849')}
    cc = cc.replace('-fprofile-use=' + OLD, f'-fprofile-use={(O / "new.profdata").as_posix()}')
else: raise SystemExit('tag must be instr or pgo2')
(O / 'compile.cmd').write_text(cc); run(O / 'compile.cmd', 'compile.log')
lk = (P65 / 'F65perf_link-fixed.cmd').read_text().replace(str(P65 / 'F65perf_vu_micro.obj'), str(O / 'vu_micro.obj')).replace(str(P65 / 'F65perf_ps2run'), str(O / 'ps2run'))
if tag == 'instr':
    # append the profile runtime at the end of the (last) link command line, never between -Xlinker and its argument
    rt = next((LLVM / 'lib/clang').glob('*/lib/windows/clang_rt.profile-x86_64.lib')); lines = lk.rstrip().split('\n'); lines[-1] = lines[-1] + f' "{rt}"'; lk = '\n'.join(lines) + '\n'
(O / 'link.cmd').write_text(lk); run(O / 'link.cmd', 'link.log')
for dll in ('SDL2.dll', 'wgpu_native.dll'): shutil.copyfile(E / dll, O / dll)
res |= {'obj_sha256': h(O / 'vu_micro.obj'), 'exe_sha256': h(O / 'ps2run.exe'),
        'compile_warnings': [l for l in (O / 'compile.log').read_text(errors='replace').splitlines() if 'warning' in l.lower() and 'deprecat' not in l.lower()][:20]}
(O / 'build.json').write_text(json.dumps(res, indent=2)); print(json.dumps(res, indent=2))
