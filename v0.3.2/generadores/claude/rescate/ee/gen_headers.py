# Claude rescate EE - generates fast_vu.hpp / fast_fpu.hpp (copies of the F61E runtime headers with the v3 fast path).
# Sources are read from the F61E tree (work/tekken-phase62b-alpha, read only); outputs live next to this script.
from pathlib import Path
import hashlib
HERE = Path(__file__).parent; INC = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/work/tekken-phase62b-alpha/runtime/include/ps2')
NL = chr(10)
core = (HERE / 'v3_core.inc').read_text()
vu = (INC / 'vu.hpp').read_text(); fpu = (INC / 'fpu.hpp').read_text()
def cut(s, a, b, new):
    i = s.index(a); j = s.index(b); assert s.count(a) == 1 and s.count(b) == 1 and i < j; return s[:i] + new + NL + s[j:]
anchor = '#include <cstdint>' + NL + NL + 'namespace ps2::vu {'; assert vu.count(anchor) == 1
v = vu.replace(anchor, '#include <cstdint>' + NL + core + NL + 'namespace ps2::vu {')
v = cut(v, 'inline void add(Vu0Regs &v,', 'inline void max(Vu0Regs &v,', (HERE / 'fast_vu_helpers.inc').read_text())
v = cut(v, 'inline void adda(Vu0Regs &v,', 'inline void opmula(Vu0Regs &v,', (HERE / 'fast_vu_acc.inc').read_text())
(HERE / 'fast_vu.hpp').write_text(v, newline=NL)
a2 = '#include <utility>' + NL; assert fpu.count(a2) == 1
f = fpu.replace(a2, a2 + core + NL)
for old, new in [('inline std::uint32_t add(std::uint32_t a, std::uint32_t b) {', 'inline std::uint32_t add_ref(std::uint32_t a, std::uint32_t b) {'),
                 ('inline std::uint32_t mul(std::uint32_t a, std::uint32_t b) {', 'inline std::uint32_t mul_ref(std::uint32_t a, std::uint32_t b) {')]:
    assert f.count(old) == 1; f = f.replace(old, new)
sub = 'inline std::uint32_t sub(std::uint32_t a, std::uint32_t b) { return add(a, b ^ kSign); }'; assert f.count(sub) == 1
f = f.replace(sub, '')   # re-declared after the fast add below (same body)
wrap = '''// ---- Claude rescate EE: scalar COP1 add/sub/mul on lane 0 of the v3 kernels; fallback = original code (add_ref / mul_ref) ----
inline std::uint32_t add(std::uint32_t a, std::uint32_t b) {
    __m128i r;
    if (__builtin_expect(rescate_v3::add4(_mm_cvtsi32_si128(static_cast<int>(a)), _mm_cvtsi32_si128(static_cast<int>(b)), _mm_cvtsi32_si128(-1), r), 1)) {
        RESCATE_K(6); return static_cast<std::uint32_t>(_mm_cvtsi128_si32(r)); }
    RESCATE_K(7); return add_ref(a, b);
}
inline std::uint32_t sub(std::uint32_t a, std::uint32_t b) { return add(a, b ^ kSign); }
inline std::uint32_t mul(std::uint32_t a, std::uint32_t b) {
    __m128i r;
    if (__builtin_expect(rescate_v3::mul4(_mm_cvtsi32_si128(static_cast<int>(a)), _mm_cvtsi32_si128(static_cast<int>(b)), _mm_cvtsi32_si128(-1), r), 1)) {
        RESCATE_K(4); return static_cast<std::uint32_t>(_mm_cvtsi128_si32(r)); }
    RESCATE_K(5); return mul_ref(a, b);
}
'''
wrap = '#ifndef RESCATE_CHECK' + NL + wrap + '#else' + NL + (HERE / 'fast_fpu_check.inc').read_text() + '#endif' + NL
a3 = 'inline double to_double(std::uint32_t x) {'; assert f.count(a3) == 1
f = f.replace(a3, wrap + NL + a3)
(HERE / 'fast_fpu.hpp').write_text(f, newline=NL)
for n in ('fast_vu.hpp', 'fast_fpu.hpp'): print(n, hashlib.sha256((HERE / n).read_bytes()).hexdigest())
