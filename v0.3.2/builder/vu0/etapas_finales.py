# SPDX-License-Identifier: GPL-3.0-or-later
"""Final VU0 stages of this project: pipeline_g2b.inc -> pipeline_vx2.inc (AVX2+FMA) -> pipeline_vx2_sse41.inc.
b1c_f4.inc and vxa.inc hold project helper code only; every translated program comes from the local g2b file."""
import pathlib, re
H = pathlib.Path(__file__).resolve().parent
N = 'vu0_native_7A849CC518A9087B'; B = 'vu0_b1c_7A849CC518A9087B'
def uno(t, a, b, n=1):
    c = t.count(a)
    if c != n: raise SystemExit(f'VU0: {c} matches instead of {n}: {a[:80]}')
    return t.replace(a, b)
def avx2(g):
    helpers = (H / 'b1c_f4.inc').read_text(encoding='utf-8'); vxa = (H / 'vxa.inc').read_text(encoding='utf-8')
    a = g.index('static VU0_NATIVE_TARGET Vu0Metrics ' + N + '_592()'); b = g.index('static const std::uint8_t vu0_code_485CC1C0F513796D')
    r = re.sub(r'\b(upper_aot|lower_aot)\b', r'\1_f4', g[a:b])
    r = uno(r, 'static VU0_NATIVE_TARGET Vu0Metrics ' + N + '(std::uint32_t entry)', 'static VU0_NATIVE_TARGET Vu0Metrics ' + N + '_f4_inner(std::uint32_t entry)')
    cuerpos = r[:r.index('\n', r.index('_f4_inner(std::uint32_t entry)'))].replace(N, B)
    sel = ('// ---- CACHE DE HIERRO F5: selector B1C (PS2_VU0_B1C=0 -> G2b) ----\nstatic int g_b1c_sel=-1;\n'
           '__attribute__((noinline,cold)) static int b1c_sel_init() noexcept {const char* v=std::getenv("PS2_VU0_B1C");g_b1c_sel=(v&&std::strcmp(v,"0")==0)?0:1;std::fprintf(stderr,"[vu0] B1C 7A849 %s%c",g_b1c_sel?"on":"off",10);return g_b1c_sel;}\n')
    g = uno(g, 'static int g_p50_variant=0;\n', cuerpos + '\n' + vxa + '\n' + sel + 'static int g_p50_variant=0;\n')
    g = uno(g, 'if(g_p50_variant==0){[[clang::noinline]] return ' + N + '(entry);}',
            'if(g_p50_variant==0){int s=g_b1c_sel;if(__builtin_expect(s<0,0))s=b1c_sel_init();if(s){[[clang::noinline]] return ' + B + '(entry);}[[clang::noinline]] return ' + N + '(entry);}')
    m = 'static const std::uint8_t vu0_code_7A849CC518A9087B'; k = g.index(m)
    old = '            vu::rsqrt(r, r.vf[fs].w[fsf], r.vf[ft].w[ftf]);'
    helpers = uno(helpers, old, '            { E02B_HOST; vu::rsqrt(r, r.vf[fs].w[fsf], r.vf[ft].w[ftf]); }   // F6 B1C-R: fp::rsqrt (dos redondeos double) depende del modo; RN del host')
    return g[:k] + helpers + '\n' + g[k:]
def sse41(p):
    for a, b, n in [('p = _mm_mul_ps(x, y), err = _mm_fmsub_ps(x, y, p);', 'p = ::ps2::vu0_sse41::truncated_product(x, y);', 1),
                    ('select128(zl, sign, _mm_castps_si128(rescate_rz_fix(p, err)))', 'select128(zl, sign, _mm_castps_si128(p))', 1),
                    ('_mm_sllv_epi32(_mm_set1_epi32(-1), cnt)', '::ps2::vu0_sse41::shift_ones_left(cnt)', 2),
                    ('target("avx2,fma")', 'target("ssse3,sse4.1")', 0), ('_mm_sllv_epi32(', '::ps2::vu0_sse41::shift<true>(', 0),
                    ('_mm_srlv_epi32(', '::ps2::vu0_sse41::shift<false>(', 0), ('extern bool g_vu0_reference;', '', 1),
                    ('void run(int n,std::uint32_t address);', '', 1), ('#define P50_IMAGE_MATCH(code) p50_image_match(code)', '', 1)]:
        p = uno(p, a, b, n) if n else p.replace(a, b)
    if re.search(r'_mm256_\w+|_mm_fm\w+|_mm_[sr][rl]lv\w+|avx2', p): raise SystemExit('VU0: unexpected AVX2 left in the SSE4.1 version')
    return p
