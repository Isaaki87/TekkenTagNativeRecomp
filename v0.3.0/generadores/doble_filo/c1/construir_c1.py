# DOBLE FILO C1 build: combined A1+B1 recipe + three changed objects (gs.cpp, gpu.cpp, gs_wgsl). Mechanical patches with asserts.
# Sources are compiled at their ORIGINAL virtual paths through -ivfsoverlay (same as the F12 gpu.obj recipe), so relative includes and
# anonymous-namespace naming follow the originals. Nothing under work/ or outputs/forja is modified.
import pathlib,subprocess,hashlib,json
R=pathlib.Path(__file__).resolve().parent;O=R.parent.parent;W=O.parent/'work'
SRC=R/'src';SRC.mkdir(exist_ok=False);B=R/'build';B.mkdir(exist_ok=True)
def sha(p):return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
def rep(s,old,new,count=1):
    assert s.count(old)==count,(s.count(old),old[:90]);return s.replace(old,new)
info={}
# ---- gs.cpp ----
GS=W/'phase4-source/runtime/src/gs/gs.cpp';gs=GS.read_text(encoding='utf-8');info['gs_orig_sha256']=sha(GS)
gs=rep(gs,'DisplayRegs display_regs() { return DisplayRegs{g_pmode, g_smode2, ',
       'DisplayRegs display_regs() { return DisplayRegs{g_pmode, g_smode2 | (g_odd_field ? (1ull << 63) : 0ull), ')  # C1: field parity rides in unused SMODE2 bit 63
gs=rep(gs,'bool present(const DisplayRegs &r) {\n','namespace gpu { void c1_field_parity(std::uint32_t odd); }  // C1\nbool present(const DisplayRegs &r) {\n')
gs=rep(gs,'    return gpu::present(src);\n','    gpu::c1_field_parity(static_cast<std::uint32_t>(r.smode2 >> 63));  // C1\n    return gpu::present(src);\n')
gs=rep(gs,'        if (!cpu_raster()) return gpu::display(src, rgba, width, height);\n',
       '        gpu::c1_field_parity(static_cast<std::uint32_t>(r.smode2 >> 63));  // C1\n        if (!cpu_raster()) return gpu::display(src, rgba, width, height);\n')
(SRC/'gs_c1.cpp').write_text(gs,encoding='utf-8',newline='')
# ---- gpu.cpp (F12 effective source gpu_forja.cpp) ----
GP=O/'forja/src/gpu_forja.cpp';gp=GP.read_text(encoding='utf-8');info['gpu_orig_sha256']=sha(GP)
gp=rep(gp,'std::uint32_t g_field = 0, g_last_width = 0, g_last_height = 0;\n',
 'std::uint32_t g_field = 0, g_last_width = 0, g_last_height = 0;\n'
 '// C1: field-mode presentation. PS2_C1_FIELDS=off (F12 line doubling) | mezcla (default: each field at its parity + existing 50% mix\n'
 '// with the previous field) | paridad (own lines from the current field, other lines from the previous field, no mix).\n'
 'std::uint32_t g_c1_odd = 0;\n'
 'std::uint32_t c1_mode() { static const std::uint32_t m = [] { const char *e = std::getenv("PS2_C1_FIELDS"); if (e && std::strcmp(e, "off") == 0) return 0u; if (e && std::strcmp(e, "paridad") == 0) return 2u; return 1u; }(); return m; }\n'
 'std::uint32_t c1_invert() { static const std::uint32_t v = std::getenv("PS2_C1_INVERT") ? 1u : 0u; return v; }\n'
 'std::uint32_t c1_param(bool halved, bool weave_ok) { if (!halved) return 0u; const std::uint32_t m = c1_mode(); if (m == 0u) return 1u; const std::uint32_t p = (g_c1_odd ^ c1_invert()) & 1u; return (m == 2u && weave_ok ? 4u : 2u) + p; }\n')
gp=rep(gp,'bool present(const DisplaySource &src) {','void c1_field_parity(std::uint32_t odd) { g_c1_odd = odd & 1u; }  // C1\n\nbool present(const DisplaySource &src) {')
gp=rep(gp,'    const bool blend = src.halved && g_have_previous && g_last_width == src.width && g_last_height == src.height && !weave_off;\n'
          '    const std::uint32_t param = push_params({src.fbp, src.fbw, src.psm, src.dbx, src.dby, src.width, src.height, src.halved ? 1u : 0u, current});\n',
          '    const bool same = g_have_previous && g_last_width == src.width && g_last_height == src.height;\n'
          '    const std::uint32_t c1 = c1_param(src.halved, same);  // C1\n'
          '    const bool blend = src.halved && same && !weave_off && c1 < 4u;\n'
          '    const std::uint32_t param = push_params({src.fbp, src.fbw, src.psm, src.dbx, src.dby, src.width, src.height, c1, current, previous});\n')
gp=rep(gp,'push_params({src.fbp, src.fbw, src.psm, src.dbx, src.dby, src.width, src.height, src.halved ? 1u : 0u});',
          'push_params({src.fbp, src.fbw, src.psm, src.dbx, src.dby, src.width, src.height, c1_param(src.halved, false)});',count=2)
(SRC/'gpu_c1.cpp').write_text(gp,encoding='utf-8',newline='')
# ---- gs_wgsl: B1 embedded shader + display() field placement ----
b1=(O/'doble_filo/b1/build/gs_wgsl_b1.cpp').read_text(encoding='utf-8')
b1=rep(b1,'    var sy = gid.y;\n    if (prm(7u) != 0u) {\n        sy = gid.y / 2u;\n    }\n',
 '    var sy = gid.y;\n    let fmode = prm(7u);\n    if (fmode == 1u) {\n        sy = gid.y / 2u;\n    } else if (fmode >= 2u) {\n'
 '        let fp = fmode & 1u;\n        if (fmode >= 4u && ((gid.y / SCALE) & 1u) != fp) {\n'
 '            scratch[prm(8u) + gid.y * w + gid.x] = scratch[prm(9u) + gid.y * w + gid.x];\n            return;\n        }\n'
 '        let off = fp * SCALE;\n        sy = select(0u, (gid.y - off) / 2u, gid.y >= off);\n    }\n')
(SRC/'gs_wgsl_c1.cpp').write_text(b1,encoding='utf-8',newline='')
for f in ['gs_c1.cpp','gpu_c1.cpp','gs_wgsl_c1.cpp']:info[f+'_sha256']=sha(SRC/f)
# ---- compile ----
ENV=r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro\outputs\phase9\scripts\env.cmd'
CL='"C:\\Program Files\\LLVM\\bin\\clang++.exe"'
DEF='-DPS2_GPU "-DPS2_VU0_GENERATED=\\"%s\\"" -I%s -I%s -O3 -DNDEBUG -std=gnu++20 -D_DLL -D_MT -Xclang --dependent-lib=msvcrt -Wall -Wextra'%(
    (W/'phase4-source/generated/vu0/vu0_exact.inc').as_posix(),(W/'phase4-source/runtime/include').as_posix(),(W/'deps/wgpu-windows/include').as_posix())
def overlay(name,virt,real):
    p=B/name;p.write_text(json.dumps({'version':0,'case-sensitive':'false','roots':[{'type':'file','name':str(virt),'external-contents':str(real)}]}),encoding='utf-8');return p
def run(cmdline,name):
    f=B/(name+'.cmd');f.write_text('@echo off\ncall "%s" %s\n'%(ENV,cmdline),encoding='ascii')
    p=subprocess.run(['cmd','/d','/c',str(f)],capture_output=True,text=True);(B/(name+'.log')).write_text(p.stdout+p.stderr,encoding='utf-8')
    assert p.returncode==0,name+' failed: '+(p.stdout+p.stderr)[-2000:]
ov=overlay('overlay_gs.json',GS,SRC/'gs_c1.cpp')
run('%s %s -o %s -ivfsoverlay %s -c %s'%(CL,DEF,(B/'gs_c1.obj').as_posix(),ov,GS.as_posix()),'compile_gs')
GPUV=W/'phase4-source/runtime/src/gs/gpu/gpu.cpp';ov=overlay('overlay_gpu.json',GPUV,SRC/'gpu_c1.cpp')
run('%s %s -o %s -ivfsoverlay %s -c %s'%(CL,DEF,(B/'gpu_c1.obj').as_posix(),ov,GPUV.as_posix()),'compile_gpu')
run('%s %s -DPS2_GS_CONSTANT_ALPHA=1 -o %s -c %s'%(CL,DEF,(B/'gs_wgsl_c1.obj').as_posix(),(SRC/'gs_wgsl_c1.cpp').as_posix()),'compile_wgsl')
for f in ['gs_c1.obj','gpu_c1.obj','gs_wgsl_c1.obj']:info[f+'_sha256']=sha(B/f)
# ---- link: combined recipe, swap gpu.obj and gs_wgsl obj, add gs_c1.obj before ps2runtime.lib ----
L=(O/'doble_filo/b1/build/link_combinada.cmd').read_text();CB=str(O/'doble_filo/b1/build/combinada')
F12GPU=str(O/'forja/build/f12/gpu.obj');B1W=str(O/'doble_filo/b1/build/gs_wgsl_b1.obj');LIB=str(O/'phase74/F74/ps2runtime.lib')
L=rep(L,F12GPU,str(B/'gpu_c1.obj'));L=rep(L,B1W,str(B/'gs_wgsl_c1.obj'));L=rep(L,'"'+LIB+'"','"'+str(B/'gs_c1.obj')+'" "'+LIB+'"')
X=B/'c1';X.mkdir(exist_ok=False)
for nm in ['ps2run.map','ps2run.exe','ps2run.lib','ps2run.pdb']:L=L.replace(CB+'\\'+nm,str(X/nm))
assert CB not in L
f=B/'link_c1.cmd';f.write_text(L,encoding='ascii');p=subprocess.run(['cmd','/d','/c',str(f)],capture_output=True,text=True);(B/'link_c1.log').write_text(p.stdout+p.stderr,encoding='utf-8');assert p.returncode==0,p.stdout+p.stderr
exe=(X/'ps2run.exe').read_bytes();info['exe_sha256']=sha(X/'ps2run.exe');info['shader_fmode_count']=exe.count(b'let fmode = prm(7u);');info['p62b_true']=exe.count(b'const P62B_ALPHA: bool = true;')
info['base_combined_sha256']=sha(O/'doble_filo/b1/build/combinada/ps2run.exe')
(R/'build_c1.json').write_text(json.dumps(info,indent=1),encoding='utf-8');print(json.dumps(info,indent=1))
