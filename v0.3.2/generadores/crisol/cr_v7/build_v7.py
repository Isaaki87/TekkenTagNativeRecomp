# _F67_STORAGE_GUARD_
# Operación Crisol CR1: F12-V7 diagnóstica. Receta EXACTA de F12 (outputs/forja/build/f12/link.cmd) + dos objetos delante de ps2runtime.lib:
#   system_v7.obj = system.cpp de phase28 (origen verificado del miembro de F12) con kStateVersion 6->7 (lectura 2..6 intacta)
#   libs_v7.obj   = outputs/captura_fase2g/libs-v7.cpp (= libs.cpp phase28 + hard_timer_bases_state; solo adiciones)
# Paso 0: la orden phase28 reproduce los miembros system/libs de F12 (desensamblado normalizado idéntico); si no, aborta.
import hashlib, json, re, subprocess, sys
from pathlib import Path
P = Path(__file__).resolve().parent; O = P.parent.parent; R = O.parent
ENV = O / 'phase9/scripts/env.cmd'; CL = r'C:\Program Files\LLVM\bin\clang++.exe'; OD = r'C:\Program Files\LLVM\bin\llvm-objdump.exe'; AR = r'C:\Program Files\LLVM\bin\llvm-ar.exe'
T = R / 'work/tekken-phase28-b0-entry48'
SRC = {'system': T / 'runtime/src/system.cpp', 'libs': T / 'runtime/src/iop/libs.cpp'}
F12 = O / 'forja/build/f12'; LIB = O / 'phase74/F74/ps2runtime.lib'
h = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
FL = ['-DPS2_GPU', f'-DPS2_VU0_GENERATED="{(T / "generated/vu0/vu0_exact.inc").as_posix()}"', f'-I{(T / "runtime/include").as_posix()}',
      f'-I{(R / "work/deps/wgpu-windows/include").as_posix()}', '-O3', '-DNDEBUG', '-std=gnu++20', '-D_DLL', '-D_MT', '-Xclang', '--dependent-lib=msvcrt', '-Wall', '-Wextra']
B = P / 'build'; B.mkdir(exist_ok=False)
def run(cmd, log):
    with open(log, 'w') as f: r = subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT)
    assert r.returncode == 0, Path(log).read_text(errors='replace')[-3000:]
def compile_(k, out, ext=None):
    cmd = ['cmd', '/d', '/c', str(ENV), CL] + FL + ['-o', str(out)]
    if ext:
        ov = B / f'overlay_{k}.json'; ov.write_text(json.dumps({'version': 0, 'case-sensitive': 'false', 'roots': [{'type': 'file', 'name': str(SRC[k]), 'external-contents': str(ext)}]}))
        cmd += ['-ivfsoverlay', str(ov)]
    cmd += ['-c', SRC[k].as_posix()]
    (B / f'compile_{out.stem}.cmd').write_text(' '.join(f'"{c}"' if ' ' in c else c for c in cmd)); run(cmd, B / f'compile_{out.stem}.log')
def dis(p):
    t = '\n'.join(subprocess.run([OD, '-d', '--no-show-raw-insn', str(p)], capture_output=True, text=True).stdout.splitlines()[3:])
    return hashlib.sha256(re.sub(r'\?A0x[0-9a-f]{8}', '?A0x', t).encode()).hexdigest()
res = {'paso0': {}}
mx = B / 'miembros_f12'; mx.mkdir()
subprocess.run([AR, 'x', str(LIB), 'system.cpp.obj', 'libs.cpp.obj'], cwd=mx, check=True)
for k in SRC:
    compile_(k, B / f'{k}_rep.obj')
    a, b = dis(mx / f'{k}.cpp.obj'), dis(B / f'{k}_rep.obj')
    res['paso0'][k] = {'miembro_sha256': h(mx / f'{k}.cpp.obj'), 'rep_sha256': h(B / f'{k}_rep.obj'), 'desensamblado_identico': a == b}
    assert a == b, f'{k}: la receta no reproduce el miembro de F12'
# Fuentes v7 (CRLF preservado)
s = SRC['system'].read_bytes(); old = b'constexpr std::uint32_t kStateVersion = 6;'; assert s.count(old) == 1
(P / 'system_v7.cpp').write_bytes(s.replace(old, b'constexpr std::uint32_t kStateVersion = 7;'))
l7 = O / 'captura_fase2g/libs-v7.cpp'; (P / 'libs_v7.cpp').write_bytes(l7.read_bytes())
compile_('system', B / 'system_v7.obj', P / 'system_v7.cpp'); compile_('libs', B / 'libs_v7.obj', P / 'libs_v7.cpp')
for x in ('system_rep.obj', 'libs_rep.obj'): (B / x).unlink()
for x in mx.glob('*'): x.unlink()
mx.rmdir()
c = (F12 / 'link.cmd').read_text(); n = c.count(str(F12)); assert n >= 3, n
c = c.replace(str(F12), str(B)).replace(f'"{LIB}"', f'"{B / "system_v7.obj"}" "{B / "libs_v7.obj"}" "{LIB}"', 1)
assert str(B / 'system_v7.obj') in c and str(F12 / 'gpu.obj') not in c
c = c.replace(str(B / 'gpu.obj'), str(F12 / 'gpu.obj'))   # gpu.obj de F12 se usa tal cual (lectura)
(B / 'link.cmd').write_text(c); run(['cmd', '/d', '/c', str(B / 'link.cmd')], B / 'link.log')
for x in ('ps2run.lib', 'ps2run.pdb'):
    if (B / x).exists(): (B / x).unlink()
res.update({'system_v7_cpp_sha256': h(P / 'system_v7.cpp'), 'libs_v7_cpp_sha256': h(P / 'libs_v7.cpp'), 'libs_v7_origen': str(l7), 'libs_v7_origen_sha256': h(l7),
            'system_v7_obj_sha256': h(B / 'system_v7.obj'), 'libs_v7_obj_sha256': h(B / 'libs_v7.obj'), 'exe_sha256': h(B / 'ps2run.exe'), 'f12_exe_sha256': h(F12 / 'ps2run.exe'),
            'avisos': sum(len(re.findall('warning', f.read_text(errors='replace'))) for f in B.glob('compile_*.log'))})
(P / 'build_v7.json').write_text(json.dumps(res, indent=1)); print(json.dumps(res, indent=1))
