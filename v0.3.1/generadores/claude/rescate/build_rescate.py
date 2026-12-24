# Claude rescate: build the VU0 runtime object (vu_micro) with EXACTLY the F65 recipe (outputs/phase65/F65perf_compile.cmd: clang O3, AVX2,
# historical PGO profile, P40 flags, VFS overlay) but pointing the overlay at our own sources, then link like F65perf_link-fixed.cmd.
#   base   : reconstructed F61E runtime (F65 patches reversed, both give the same file) -> its .text/.rdata must equal F61E's vu_micro object
#   dup    : base + env-gated differential-duplication diagnostic (PS2_DIAG_VU0_DUP)
# Writes only into outputs/claude/rescate/build/<tag>/ (objects, exe copy of F61E inputs by reference in the link line, logs). No game run.
# Usage: build_rescate.py <tag> <source.cpp>
import subprocess, json, hashlib, struct, sys, shutil
from pathlib import Path
R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro'); P65 = R / 'outputs/phase65'; E = R / 'outputs/phase61/build-61e4dm/e4dm'
tag, src = sys.argv[1], Path(sys.argv[2]).resolve(); O = R / 'outputs/claude/rescate/build' / tag; O.mkdir(parents=True, exist_ok=False)
h = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
def coff(p):
    b = Path(p).read_bytes(); n = struct.unpack_from('<H', b, 2)[0]; opt = struct.unpack_from('<H', b, 16)[0]; out = {}
    for i in range(n):
        o = 20 + opt + 40 * i; name = b[o:o + 8].rstrip(b'\0').decode(errors='replace'); size, ptr = struct.unpack_from('<II', b, o + 16)
        out.setdefault(name, []).append(b[ptr:ptr + size] if ptr else b'')
    return out
ov = json.loads((P65 / 'F65perf_overlay.json').read_text())
for r in ov['roots']:
    if r['name'].endswith('vu_micro.cpp'): r['external-contents'] = str(src)
    # the generated VU0 include keeps F65's file (F61E pipeline; F65 verified _592 identical to the original)
(O / 'overlay.json').write_text(json.dumps(ov, indent=2))
cc = (P65 / 'F65perf_compile.cmd').read_text().replace(str(P65 / 'F65perf_vu_micro.obj'), str(O / 'vu_micro.obj')).replace(str(P65 / 'F65perf_overlay.json'), str(O / 'overlay.json'))
assert str(O / 'vu_micro.obj') in cc and str(O / 'overlay.json') in cc
(O / 'compile.cmd').write_text(cc)
with (O / 'compile.log').open('w') as f: r = subprocess.run(['cmd', '/d', '/c', str(O / 'compile.cmd')], cwd=R / 'work/build-phase4', stdout=f, stderr=subprocess.STDOUT)
assert r.returncode == 0, (O / 'compile.log').read_text()[-3000:]
lk = (P65 / 'F65perf_link-fixed.cmd').read_text().replace(str(P65 / 'F65perf_vu_micro.obj'), str(O / 'vu_micro.obj')).replace(str(P65 / 'F65perf_ps2run'), str(O / 'ps2run'))
assert str(O / 'vu_micro.obj') in lk and str(O / 'ps2run.exe') in lk
(O / 'link.cmd').write_text(lk)
with (O / 'link.log').open('w') as f: r = subprocess.run(['cmd', '/d', '/c', str(O / 'link.cmd')], cwd=R / 'work/build-phase4', stdout=f, stderr=subprocess.STDOUT)
assert r.returncode == 0, (O / 'link.log').read_text()[-3000:]
for dll in ('SDL2.dll', 'wgpu_native.dll'): shutil.copyfile(E / dll, O / dll)
ref = E / 'vu_micro.cpp.obj'; a, b = coff(ref), coff(O / 'vu_micro.obj')
res = {'tag': tag, 'source': str(src), 'source_sha256': h(src), 'obj_sha256': h(O / 'vu_micro.obj'), 'exe_sha256': h(O / 'ps2run.exe'),
       'f61e_vu_micro_obj_sha256': h(ref), 'text_rdata_equal_f61e': all(a.get(n) == b.get(n) for n in a if n.startswith('.text') or n.startswith('.rdata')),
       'sections_differing_from_f61e': sorted({n for n in set(a) | set(b) if a.get(n) != b.get(n)})[:20],
       'pgo_warnings': [l for l in (O / 'compile.log').read_text(errors='replace').splitlines() if 'profile' in l.lower() and 'warning' in l.lower()][:10]}
(O / 'build.json').write_text(json.dumps(res, indent=2)); print(json.dumps(res, indent=2))
