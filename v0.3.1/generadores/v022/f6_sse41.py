"""F6 (Claude 2) - phase B: SSE4.1 retrocompat (0.2.2 commits 047e40d/c9965f8/8645c75/c5f3ebf) ported onto the published
v0.2.1 build chain. Historical sources and objects are read only; everything is written under work/f6.
  units : the 54 EE unit recipes of cierre_f3 (= v0.2.1) without -mavx2 -mfma, with -march=x86-64, and the EE headers
          vu.hpp + vu0_sse41.hpp of 0.2.2 c5f3ebf (the v0.2.1 unit header hdr_vu.hpp is byte-identical to 0.2.2 f7ecaed).
  vu0   : VU0 Express (runtime_vx.cpp + pipeline_vx2.inc, same recipe and PGO profile) + the 0.2.2 SSE4.1 table: a second
          copy of the same generated pipeline specialised for SSSE3/SSE4.1 with the c5f3ebf primitive substitutions.
  link  : v0.2.1 recipe (f6_base.base_link_cmd) with the new units and vu_micro.obj.
Usage: python f6_sse41.py src|units|vu0|link|all"""
import concurrent.futures as cf, hashlib, json, pathlib, re, shutil, subprocess, sys
F6 = pathlib.Path(__file__).resolve().parent; sys.path.insert(0, str(F6)); import f6_base
R = pathlib.Path(r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro'); O = R / 'outputs'
GIT = F6.parent / 'ttnr-f2'; S = F6 / 'src'; OBJ = F6 / 'obj'; OUT = F6 / 'sse41'
BS = '\\'; sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
P62 = str(R / 'work/tekken-phase62b-alpha/runtime/include/ps2')
VX = O / 'vu0_express_f1'

def git_show(rev, path):
    return subprocess.run(['git', '-C', str(GIT), 'show', f'{rev}:{path}'], capture_output=True, check=True).stdout

def sub(t, a, b, n=1):
    c = t.count(a); assert c == n, (c, a[:120]); return t.replace(a, b)

def step_src():
    (S / 'ee').mkdir(parents=True, exist_ok=True); (S / 'vu0/inc/ps2').mkdir(parents=True, exist_ok=True)
    inc = 'engine/fuentes/motor/runtime/include/ps2/'
    # Guard: the v0.2.1 unit header is the 0.2.2 base header.
    assert git_show('f7ecaed', inc + 'vu.hpp').replace(b'\r\n', b'\n') == (O / 'claude/rescate/build/umac/hdr_vu.hpp').read_bytes().replace(b'\r\n', b'\n')
    (S / 'ee/vu.hpp').write_bytes(git_show('c5f3ebf', inc + 'vu.hpp')); (S / 'ee/vu0_sse41.hpp').write_bytes(git_show('c5f3ebf', inc + 'vu0_sse41.hpp'))
    (S / 'vu0/inc/ps2/vu0_sse41.hpp').write_bytes(git_show('c5f3ebf', inc + 'vu0_sse41.hpp'))
    # VU0: same generated program, SSSE3/SSE4.1 primitives (rules of 0.2.2 construir_motor.py c9965f8 + c5f3ebf).
    p = (VX / 'src/pipeline_vx2.inc').read_text(encoding='utf-8')
    rules = [('p = _mm_mul_ps(x, y), err = _mm_fmsub_ps(x, y, p);', 'p = ::ps2::vu0_sse41::truncated_product(x, y);', 1),
             ('select128(zl, sign, _mm_castps_si128(rescate_rz_fix(p, err)))', 'select128(zl, sign, _mm_castps_si128(p))', 1),
             ('_mm_sllv_epi32(_mm_set1_epi32(-1), cnt)', '::ps2::vu0_sse41::shift_ones_left(cnt)', 2),
             ('target("avx2,fma")', 'target("ssse3,sse4.1")', None), ('_mm_sllv_epi32(', '::ps2::vu0_sse41::shift<true>(', None),
             ('_mm_srlv_epi32(', '::ps2::vu0_sse41::shift<false>(', None), ('extern bool g_vu0_reference;', '', 1),
             ('void run(int n,std::uint32_t address);', '', 1), ('#define P50_IMAGE_MATCH(code) p50_image_match(code)', '', 1)]
    for a, b, n in rules:
        c = p.count(a); assert c and (n is None or c == n), (c, a); p = p.replace(a, b)
    left = re.findall(r'_mm256_\w+|_mm_fm\w+|_mm_[sr][rl]lv\w+|avx2', p); assert not left, left
    (S / 'vu0/pipeline_vx2_sse41.inc').write_text(p, encoding='utf-8', newline='\n')
    # VU0 runtime: VX V-B guards kept; the native table is chosen once in vx_init (AVX2+FMA -> VX, else SSSE3+SSE4.1 -> sse41).
    t = (VX / 'src/runtime_vx.cpp').read_text(encoding='utf-8')
    t = sub(t, '#include <immintrin.h>\n', '#include <immintrin.h>\n#ifdef _MSC_VER\n#include <intrin.h>\n#endif\n#include <cpuid.h>\n#ifdef _MSC_VER\n#undef __cpuid\n#endif\n#include "ps2/vu0_sse41.hpp"  // 0.2.2 retrocompat (same include order as 0.2.2 vu.hpp)\n')
    t = sub(t, '// ---- VU0 EXPRESS F1, V-B: guardas', '''#ifdef PS2_VU0_SSE41_GENERATED
#undef VU0_NATIVE_TARGET
#define VU0_NATIVE_TARGET __attribute__((target("ssse3,sse4.1")))
namespace sse41 {
#include PS2_VU0_SSE41_GENERATED
}
#undef VU0_NATIVE_TARGET
#endif
// ---- 0.2.2 retrocompat (port onto VU0 Express): host-selected native table ----
struct Vu0NativeTable { const Vu0NativeImage* images; unsigned count; int (*match)(const std::uint8_t*); const char* level; };
static bool vx_has_avx2_fma() {  // same test as 0.2.2 rescate_v3::has_avx2_fma
 if (std::getenv("PS2_CPU_BASELINE") || std::getenv("PS2_CPU_NO_AVX")) return false;
 unsigned eax, ebx, ecx, edx;
 constexpr unsigned required = bit_AVX | bit_OSXSAVE | bit_FMA | bit_SSE3 | bit_SSSE3 | bit_SSE41 | bit_SSE42;
 if (!__get_cpuid(1, &eax, &ebx, &ecx, &edx) || (ecx & required) != required) return false;
 if (!__get_cpuid_count(7, 0, &eax, &ebx, &ecx, &edx) || !(ebx & bit_AVX2)) return false;
 __asm__("xgetbv" : "=a"(eax), "=d"(edx) : "c"(0));
 return (eax & 6) == 6;
}
static Vu0NativeTable vu0_native_table() {
 if (vx_has_avx2_fma()) return {g_vu0_images, g_vu0_image_count, [](const std::uint8_t* code) { return P50_IMAGE_MATCH(code); }, "avx2"};
#ifdef PS2_VU0_SSE41_GENERATED
 unsigned eax, ebx, ecx, edx; constexpr unsigned required = bit_SSSE3 | bit_SSE41;
 if (!std::getenv("PS2_CPU_BASELINE") && __get_cpuid(1, &eax, &ebx, &ecx, &edx) && (ecx & required) == required)
  return {sse41::g_vu0_images, sse41::g_vu0_image_count, sse41::p50_image_match, "sse41"};
#endif
 return {nullptr, 0, nullptr, "none"};
}
static Vu0NativeTable g_vx_table{};
// ---- VU0 EXPRESS F1, V-B: guardas''')
    t = sub(t, '''#ifdef PS2_VU0_AVX2
#ifdef _WIN32
 bool yes=IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE)!=0;
#else
 bool yes=__builtin_cpu_supports("avx2");
#endif
 std::fprintf(stderr,"[vu0] AVX2 availability %d; exact integer operations\\n",yes);if(!yes){g_vx_mode=0;return 0;}
#endif
''', ''' g_vx_table=vu0_native_table();
 std::fprintf(stderr,"[vu0] AVX2 availability %d; native level %s; exact integer operations\\n",g_vx_table.level[0]=='a'?1:0,g_vx_table.level);
 if(!g_vx_table.images){g_vx_mode=0;return 0;}
''')
    t = sub(t, 'for(unsigned i=0;i<g_vu0_image_count;++i)if(P50_IMAGE_MATCH(g_vu0_images[i].code)==0){cached=&g_vu0_images[i];break;}',
            'for(unsigned i=0;i<g_vx_table.count;++i)if(g_vx_table.match(g_vx_table.images[i].code)==0){cached=&g_vx_table.images[i];break;}')
    t = sub(t, 'static_cast<unsigned>(image-g_vu0_images)%8u', 'static_cast<unsigned>(image-g_vx_table.images)%8u')
    (S / 'vu0/runtime_vx_f6.cpp').write_text(t, encoding='utf-8', newline='\n')
    print('src ok', {p.name: sha(p)[:12] for p in sorted(S.rglob('*')) if p.is_file()})

def unit_recipes():
    return json.load(open(O / 'cierre_f3/unidades_reconstruccion.json', encoding='utf-8'))

def step_units():
    D = OBJ / 'units'; D.mkdir(parents=True, exist_ok=True); ov_cache = {}
    def overlay(path):
        if path in ov_cache: return ov_cache[path]
        j = json.load(open(path)); roots = j['roots']; hit = 0
        for r in roots:
            if r['name'].lower() == (P62 + BS + 'vu.hpp').lower(): r['external-contents'] = str(S / 'ee/vu.hpp'); hit += 1
        assert hit == 1, path
        roots.append({'type': 'file', 'name': P62 + BS + 'vu0_sse41.hpp', 'external-contents': str(S / 'ee/vu0_sse41.hpp')})
        new = D / ('ov_' + pathlib.Path(path).parent.name + '_' + pathlib.Path(path).name); new.write_text(json.dumps(j, indent=1))
        ov_cache[path] = str(new); return str(new)
    jobs = []
    for r in unit_recipes():
        c = r['comando']; ovs = re.findall(r'-ivfsoverlay\s+"?([^ "]+)"?', c); assert len(ovs) == 1, r['unidad']
        c = c.replace(ovs[0], overlay(ovs[0]))
        c = sub(c, ' -mavx2', ''); c = sub(c, ' -mfma', ''); c = sub(c, ' -ffp-contract=off', ' -march=x86-64 -ffp-contract=off')
        w = r['unidad'].replace('/', BS); new = D / f"{r['i']:02d}_{pathlib.Path(w).name}"; c = sub(c, w, str(new))
        jobs.append((r['i'], r['unidad'], new, c))
    def run(j):
        i, u, new, c = j; s = D / f'{i:02d}.cmd'; s.write_text('@echo off\n' + c + '\n')
        p = subprocess.run(['cmd', '/c', str(s)], capture_output=True, text=True, errors='replace')
        return i, u, str(new), p.returncode == 0 and new.exists(), (p.stdout + p.stderr)[-400:]
    with cf.ThreadPoolExecutor(6) as ex: res = sorted(ex.map(run, jobs))
    bad = [x for x in res if not x[3]]
    for x in bad: print('FAIL', x[1], x[4])
    json.dump([{'i': i, 'unit': u, 'obj': o, 'ok': ok} for i, u, o, ok, _ in res], open(D / 'units.json', 'w'), indent=1)
    print('units', sum(x[3] for x in res), '/', len(res)); assert not bad

def step_vu0():
    D = OBJ / 'vu0'; D.mkdir(parents=True, exist_ok=True)
    c = (VX / 'build2/compile.cmd').read_text()
    j = json.load(open(VX / 'build2/overlay.json')); n = 0
    for r in j['roots']:
        if r['name'].lower().endswith(BS + 'vu_micro.cpp'): r['external-contents'] = str(S / 'vu0/runtime_vx_f6.cpp'); n += 1
    assert n == 1; (D / 'overlay.json').write_text(json.dumps(j, indent=1))
    c = sub(c, str(VX / 'build2/overlay.json'), str(D / 'overlay.json')); c = sub(c, str(VX / 'build2/vu_micro.obj'), str(D / 'vu_micro.obj'))
    c = sub(c, ' -DPS2_VU0_AVX2', f' -DPS2_VU0_AVX2 -DPS2_VU0_SSE41_GENERATED=\\"{(S / "vu0/pipeline_vx2_sse41.inc").as_posix()}\\" -I{(S / "vu0/inc").as_posix()}')
    (D / 'compile.cmd').write_text(c)
    p = subprocess.run(['cmd', '/c', str(D / 'compile.cmd')], capture_output=True, text=True, errors='replace'); (D / 'compile.log').write_text(p.stdout + p.stderr)
    assert p.returncode == 0 and (D / 'vu_micro.obj').exists(), (p.stdout + p.stderr)[-3000:]
    warn = len(re.findall(r'warning:', p.stdout + p.stderr)); print('vu0 ok', sha(D / 'vu_micro.obj')[:12], 'warnings', warn)

def link_cmd(out, units_dir=OBJ / 'units', vu0=OBJ / 'vu0/vu_micro.obj', extra=None):
    lk = f6_base.base_link_cmd(out)
    rsp = (O / 'cierre_f3/enlace/units.rsp').read_text(); units = json.load(open(units_dir / 'units.json'))
    for u in units:
        old = (O / 'cierre_f3/limpio/unidades' / f"{u['i']:02d}_{pathlib.PurePath(u['unit'].replace(BS, '/')).name}").as_posix()
        rsp = sub(rsp, old, pathlib.Path(u['obj']).as_posix())
    out.mkdir(parents=True, exist_ok=True); (out / 'units.rsp').write_text(rsp)
    lk = sub(lk, str(O / 'cierre_f3/enlace/units.rsp'), str(out / 'units.rsp'))
    lk = sub(lk, str(O / 'cierre_f2/rebuild/vu_micro.obj'), str(vu0))
    for a, b in (extra or {}).items(): lk = sub(lk, a, b)
    return lk

def step_link():
    lk = link_cmd(OUT); (OUT / 'link.cmd').write_text(lk)
    p = subprocess.run(['cmd', '/c', str(OUT / 'link.cmd')], capture_output=True, text=True, errors='replace'); (OUT / 'link.log').write_text(p.stdout + p.stderr)
    exe = OUT / 'TekkenTag.exe'; assert p.returncode == 0 and exe.exists(), (p.stdout + p.stderr)[-2000:]
    for d in ('SDL2.dll', 'wgpu_native.dll', 'msvcp140.dll', 'msvcp140_atomic_wait.dll', 'vcruntime140.dll', 'vcruntime140_1.dll'):
        if not (OUT / d).exists(): shutil.copy2(f6_base.PUB.parent / d, OUT / d)
    print('link ok', sha(exe), exe.stat().st_size)

if __name__ == '__main__':
    st = sys.argv[1]
    for name in (['src', 'units', 'vu0', 'link'] if st == 'all' else [st]): globals()['step_' + name]()
