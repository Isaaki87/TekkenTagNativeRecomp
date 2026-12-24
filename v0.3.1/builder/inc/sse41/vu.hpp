#pragma once

#include "cpu.hpp"
#include "fpu.hpp"

#include <cstdint>
#include <cstdlib>
// ---- Claude rescate EE (experimental, outputs/claude/rescate/ee): v3 exact fast path core shared by the vu.hpp / fpu.hpp copies ----
// Same kernels as rescate/fastpath/fast_kernels.inc (v3): hardware round-to-nearest op + exact error term (mul: FMA TwoProduct, add:
// Fast2Sum on the pre-masked smaller operand) corrected to truncation; zero lanes handled explicitly; no MXCSR change.
// Difference with the VU0 micro version: the domain guard is evaluated only on the lanes selected by `en` (dest mask / lane 0 for the
// scalar COP1 path); the kernel returns false when any selected lane is outside the proven domain and the caller then runs the original
// scalar code (fp::mul / fp::add reference). Values of unselected lanes are never stored.
// Compile with -ffp-contract=off. Select the specialized kernels only on supported hosts.
#ifndef RESCATE_V3_CORE
#define RESCATE_V3_CORE
#include <immintrin.h>
#include "vu0_sse41.hpp"
#ifdef _MSC_VER
#include <intrin.h>
#endif
#include <cpuid.h>
#ifdef _MSC_VER
#undef __cpuid
#endif
#if defined(RESCATE_CHECK) && !defined(RESCATE_COUNT)
#define RESCATE_COUNT 1
#endif
#ifdef RESCATE_COUNT
#include <cstdio>
extern "C" unsigned long long g_rescate_eek[16];  // [0] macro helper fast [1] macro helper fallback [2] check compared [3] check mismatches ; [4] cop1 mul fast [5] mul fallback [6] add fast [7] add fallback ; [8] cop1 check compared [9] cop1 check mismatches
#define RESCATE_K(i) (++g_rescate_eek[i])
#else
#define RESCATE_K(i) ((void)0)
#endif
namespace ps2::rescate_v3 {
inline __m128i sel(__m128i m, __m128i a, __m128i b) { return _mm_or_si128(_mm_and_si128(m, a), _mm_andnot_si128(m, b)); }
inline __m128i rz_fix(__m128 r, __m128 err) {
    const __m128i ri = _mm_castps_si128(r), ei = _mm_castps_si128(err);
    const __m128i nonzero = _mm_xor_si128(_mm_cmpeq_epi32(_mm_and_si128(ei, _mm_set1_epi32(0x7fffffff)), _mm_setzero_si128()), _mm_set1_epi32(-1));
    const __m128i away = _mm_and_si128(_mm_srai_epi32(_mm_xor_si128(ri, ei), 31), nonzero);
    return _mm_add_epi32(ri, away);
}
inline bool has_avx2_fma() {
    static const bool supported = [] {
        if (std::getenv("PS2_CPU_BASELINE") || std::getenv("PS2_CPU_NO_AVX"))
            return false;
        unsigned eax, ebx, ecx, edx;
        constexpr unsigned required = bit_AVX | bit_OSXSAVE | bit_FMA |
                                      bit_SSE3 | bit_SSSE3 | bit_SSE41 | bit_SSE42;
        if (!__get_cpuid(1, &eax, &ebx, &ecx, &edx) || (ecx & required) != required)
            return false;
        if (!__get_cpuid_count(7, 0, &eax, &ebx, &ecx, &edx) || !(ebx & bit_AVX2))
            return false;
        // Only execute XGETBV after CPUID confirms OSXSAVE.
        __asm__("xgetbv" : "=a"(eax), "=d"(edx) : "c"(0));
        return (eax & 6) == 6; // OS saves both XMM and YMM state.
    }();
    return supported;
}
// COP2 macro kernel level, resolved once: 2 = AVX2/FMA3, 1 = SSSE3 + SSE4.1 (no VEX, FMA or XGETBV), 0 = original scalar bodies.
// PS2_COP2_SCALAR keeps the scalar COP2 bodies on a non-AVX2 run (F2 behaviour) for same-binary A/B comparisons.
inline int cop2_level() {
    static const int level = [] {
        if (has_avx2_fma())
            return 2;
        if (std::getenv("PS2_CPU_BASELINE") || std::getenv("PS2_COP2_SCALAR"))
            return 0;
        unsigned eax, ebx, ecx, edx;
        constexpr unsigned required = bit_SSSE3 | bit_SSE41;
        return __get_cpuid(1, &eax, &ebx, &ecx, &edx) && (ecx & required) == required ? 1 : 0;
    }();
    return level;
}

// a*b per lane with the fp::mul contract; false if a selected lane is outside the domain
__attribute__((target("avx2,fma"), noinline)) inline bool mul4(__m128i av, __m128i bv, __m128i en, __m128i &out) {
    const __m128i e255 = _mm_set1_epi32(255), z = _mm_setzero_si128();
    const __m128i ea = _mm_and_si128(_mm_srli_epi32(av, 23), e255), eb = _mm_and_si128(_mm_srli_epi32(bv, 23), e255);
    const __m128i e = _mm_sub_epi32(_mm_add_epi32(ea, eb), _mm_set1_epi32(127));
    const __m128i zl = _mm_or_si128(_mm_cmpeq_epi32(ea, z), _mm_cmpeq_epi32(eb, z));
    const __m128i bad = _mm_and_si128(en, _mm_andnot_si128(zl, _mm_or_si128(_mm_or_si128(_mm_cmpeq_epi32(ea, e255), _mm_cmpeq_epi32(eb, e255)),
                                     _mm_or_si128(_mm_cmpgt_epi32(_mm_set1_epi32(25), e), _mm_cmpgt_epi32(e, _mm_set1_epi32(253))))));
    if (__builtin_expect(!_mm_testz_si128(bad, bad), 0)) return false;
    const __m128 x = _mm_castsi128_ps(av), y = _mm_castsi128_ps(bv), p = _mm_mul_ps(x, y), err = _mm_fmsub_ps(x, y, p);
    const __m128i sign = _mm_and_si128(_mm_xor_si128(av, bv), _mm_set1_epi32((int)0x80000000u));
    out = sel(zl, sign, rz_fix(p, err));
    return true;
}
// a+b per lane with the fp::add contract (callers implement fp::sub(a,b) as add4(a, b ^ sign), exactly like fp::sub)
__attribute__((target("avx2,fma"), noinline)) inline bool add4(__m128i av, __m128i bv, __m128i en, __m128i &out) {
    const __m128i abs = _mm_set1_epi32(0x7fffffff), e255 = _mm_set1_epi32(255);
    const __m128i ea = _mm_and_si128(_mm_srli_epi32(av, 23), e255), eb = _mm_and_si128(_mm_srli_epi32(bv, 23), e255);
    const __m128i swap = _mm_cmpgt_epi32(_mm_and_si128(bv, abs), _mm_and_si128(av, abs));
    const __m128i hi = sel(swap, bv, av), lo = sel(swap, av, bv), ehi = sel(swap, eb, ea), elo = sel(swap, ea, eb);
    const __m128i diff = _mm_sub_epi32(ehi, elo);
    const __m128i cnt = _mm_max_epi32(_mm_sub_epi32(diff, _mm_set1_epi32(1)), _mm_setzero_si128());
    __m128i keep = _mm_sllv_epi32(_mm_set1_epi32(-1), cnt);
    keep = _mm_andnot_si128(_mm_cmpgt_epi32(diff, _mm_set1_epi32(24)), keep);
    keep = _mm_or_si128(keep, _mm_set1_epi32((int)0x80000000u));
    const __m128i lo2 = _mm_and_si128(lo, keep);
    const __m128i zlo = _mm_cmpeq_epi32(elo, _mm_setzero_si128());
    const __m128i zres = sel(_mm_cmpeq_epi32(ehi, _mm_setzero_si128()), _mm_and_si128(_mm_and_si128(av, bv), _mm_set1_epi32((int)0x80000000u)), hi);
    const __m128i bad = _mm_and_si128(en, _mm_andnot_si128(zlo, _mm_or_si128(_mm_or_si128(_mm_cmpgt_epi32(ea, _mm_set1_epi32(253)), _mm_cmpgt_epi32(eb, _mm_set1_epi32(253))),
                                     _mm_cmpgt_epi32(_mm_set1_epi32(25), ehi))));
    if (__builtin_expect(!_mm_testz_si128(bad, bad), 0)) return false;
    const __m128 h = _mm_castsi128_ps(hi), l = _mm_castsi128_ps(lo2), sm = _mm_add_ps(h, l), err = _mm_sub_ps(l, _mm_sub_ps(sm, h));
    out = sel(zlo, zres, rz_fix(sm, err));
    return true;
}
inline __m128i neg(__m128i v) { return _mm_xor_si128(v, _mm_set1_epi32((int)0x80000000u)); }
// dest field -> lane mask (lane i enabled when dest & (8 >> i), as vu::lane)
inline __m128i dest_mask(unsigned dest) {
    const __m128i bits = _mm_setr_epi32(8, 4, 2, 1);
    return _mm_cmpeq_epi32(_mm_and_si128(_mm_set1_epi32((int)dest), bits), bits);
}

// ---- F3 (Silicio de Hierro): SSSE3 + SSE4.1 specialisation of mul4 / add4 ----
// Identical lane algebra and domain guards; only the two AVX2/FMA3 primitives are replaced by the exact F2 primitives:
//  * _mm_fmsub_ps(x, y, p)                     -> vu0_sse41::multiply_residual (exact binary64 product minus p, one rounding)
//  * _mm_sllv_epi32(_mm_set1_epi32(-1), cnt)   -> vu0_sse41::shift_ones_left (exact -(2^n), 0 for n >= 32)
// The cores are always_inline inside the noinline, __vectorcall entry points (vectors stay in XMM registers across the
// call; the generic Win64 ABI would pass every __m128i through memory). MAC is fused into one call.
#define RV3_SSE41_CORE __attribute__((always_inline, target("ssse3,sse4.1"))) inline
#define RV3_SSE41_ENTRY __attribute__((noinline, target("ssse3,sse4.1"))) inline
RV3_SSE41_CORE bool mul_core_sse41(__m128i av, __m128i bv, __m128i en, __m128i &out) {
    const __m128i e255 = _mm_set1_epi32(255), z = _mm_setzero_si128();
    const __m128i ea = _mm_and_si128(_mm_srli_epi32(av, 23), e255), eb = _mm_and_si128(_mm_srli_epi32(bv, 23), e255);
    const __m128i e = _mm_sub_epi32(_mm_add_epi32(ea, eb), _mm_set1_epi32(127));
    const __m128i zl = _mm_or_si128(_mm_cmpeq_epi32(ea, z), _mm_cmpeq_epi32(eb, z));
    const __m128i bad = _mm_and_si128(en, _mm_andnot_si128(zl, _mm_or_si128(_mm_or_si128(_mm_cmpeq_epi32(ea, e255), _mm_cmpeq_epi32(eb, e255)),
                                     _mm_or_si128(_mm_cmpgt_epi32(_mm_set1_epi32(25), e), _mm_cmpgt_epi32(e, _mm_set1_epi32(253))))));
    if (__builtin_expect(!_mm_testz_si128(bad, bad), 0)) return false;
    // rz_fix(x * y, fmsub(x, y, x * y)) is the product truncated toward zero (exact binary64 product, 29 bits cleared)
    const __m128 t = ::ps2::vu0_sse41::truncated_product(_mm_castsi128_ps(av), _mm_castsi128_ps(bv));
    const __m128i sign = _mm_and_si128(_mm_xor_si128(av, bv), _mm_set1_epi32((int)0x80000000u));
    out = sel(zl, sign, _mm_castps_si128(t));
    return true;
}
RV3_SSE41_CORE bool add_core_sse41(__m128i av, __m128i bv, __m128i en, __m128i &out) {
    const __m128i abs = _mm_set1_epi32(0x7fffffff), e255 = _mm_set1_epi32(255);
    const __m128i ea = _mm_and_si128(_mm_srli_epi32(av, 23), e255), eb = _mm_and_si128(_mm_srli_epi32(bv, 23), e255);
    const __m128i swap = _mm_cmpgt_epi32(_mm_and_si128(bv, abs), _mm_and_si128(av, abs));
    const __m128i hi = sel(swap, bv, av), lo = sel(swap, av, bv), ehi = sel(swap, eb, ea), elo = sel(swap, ea, eb);
    const __m128i diff = _mm_sub_epi32(ehi, elo);
    const __m128i cnt = _mm_max_epi32(_mm_sub_epi32(diff, _mm_set1_epi32(1)), _mm_setzero_si128());
    __m128i keep = ::ps2::vu0_sse41::shift_ones_left(cnt);
    keep = _mm_andnot_si128(_mm_cmpgt_epi32(diff, _mm_set1_epi32(24)), keep);
    keep = _mm_or_si128(keep, _mm_set1_epi32((int)0x80000000u));
    const __m128i lo2 = _mm_and_si128(lo, keep);
    const __m128i zlo = _mm_cmpeq_epi32(elo, _mm_setzero_si128());
    const __m128i zres = sel(_mm_cmpeq_epi32(ehi, _mm_setzero_si128()), _mm_and_si128(_mm_and_si128(av, bv), _mm_set1_epi32((int)0x80000000u)), hi);
    const __m128i bad = _mm_and_si128(en, _mm_andnot_si128(zlo, _mm_or_si128(_mm_or_si128(_mm_cmpgt_epi32(ea, _mm_set1_epi32(253)), _mm_cmpgt_epi32(eb, _mm_set1_epi32(253))),
                                     _mm_cmpgt_epi32(_mm_set1_epi32(25), ehi))));
    if (__builtin_expect(!_mm_testz_si128(bad, bad), 0)) return false;
    const __m128 h = _mm_castsi128_ps(hi), l = _mm_castsi128_ps(lo2), sm = _mm_add_ps(h, l), err = _mm_sub_ps(l, _mm_sub_ps(sm, h));
    out = sel(zlo, zres, rz_fix(sm, err));
    return true;
}
RV3_SSE41_ENTRY bool __vectorcall mul4_sse41(__m128i av, __m128i bv, __m128i en, __m128i &out) { return mul_core_sse41(av, bv, en, out); }
RV3_SSE41_ENTRY bool __vectorcall add4_sse41(__m128i av, __m128i bv, __m128i en, __m128i &out) { return add_core_sse41(av, bv, en, out); }
// acc + [neg] (a * b): same order of guards and operations as `mul4(a, b) && add4(acc, NEG(p))`
template <bool Neg>
RV3_SSE41_ENTRY bool __vectorcall mac4_sse41(__m128i acc, __m128i av, __m128i bv, __m128i en, __m128i &out) {
    __m128i p;
    if (!mul_core_sse41(av, bv, en, p)) return false;
    return add_core_sse41(acc, Neg ? neg(p) : p, en, out);
}
#undef RV3_SSE41_CORE
#undef RV3_SSE41_ENTRY
}
#endif

namespace ps2::vu {

inline bool lane(unsigned dest, int i) { return dest & (8u >> i); }

template <typename F>
inline void apply(Vu0Regs &v, unsigned dest, unsigned fd, F f) {
    Reg128 r = v.vf[fd];
    for (int i = 0; i < 4; ++i)
        if (lane(dest, i)) r.w[i] = f(i);
    if (fd) v.vf[fd] = r;
}

inline void macro_flags(Vu0Regs &v, const Reg128 &r, unsigned dest) {
    std::uint32_t mac = 0;
    for (int i = 0; i < 4; ++i) {
        if (!lane(dest, i)) continue;
        const std::uint32_t bit = 3u - static_cast<std::uint32_t>(i);
        const std::uint32_t x = r.w[i];
        if (!(x & 0x7F800000u)) mac |= 1u << bit;
        if (x & 0x80000000u) mac |= 1u << (bit + 4);
        if ((x & 0x7FFFFFFFu) == 0x7FFFFFFFu) mac |= 1u << (bit + 12);
    }
    v.mac = mac;
    std::uint32_t status = v.status & 0xFF0u;
    if (mac & 0x000Fu) status |= 0x1u;
    if (mac & 0x00F0u) status |= 0x2u;
    if (mac & 0xF000u) status |= 0x8u;
    status |= (status & 0xFu) << 6;
    v.status = (status & ~0x30u) | (v.status & 0x30u);
}

template <typename F>
inline void arith(Vu0Regs &v, unsigned dest, unsigned fd, F f) {
    Reg128 r = v.vf[fd];
    for (int i = 0; i < 4; ++i)
        if (lane(dest, i)) r.w[i] = f(i);
    macro_flags(v, r, dest);
    if (fd) v.vf[fd] = r;
}

template <typename F>
inline void arith_acc(Vu0Regs &v, unsigned dest, F f) {
    Reg128 r = v.acc;
    for (int i = 0; i < 4; ++i)
        if (lane(dest, i)) r.w[i] = f(i);
    macro_flags(v, r, dest);
    v.acc = r;
}

// ---- Claude rescate EE: macro VU0 helpers on the v3 4-lane kernels (copy of vu.hpp; the original remains untouched) ----
// Each helper reads every operand (vf[fs], vf[ft] / broadcast t, acc) before any write, exactly like the original lambdas (which read the
// live registers while the result is built in a copy). The kernels compute all four lanes; the domain guard looks only at the dest lanes;
// unselected lanes keep the previous destination value (blend), MAC/status flags are derived from the blended result on the dest lanes,
// vf0 is never written (fd == 0). If any dest lane is outside the proven domain, the helper runs its original body unchanged.
// Not converted (original code kept): opmula / opmsub (1 call site each), max/min/abs/move/mr32/ftoi/itof/clip/div/sqrt/rsqrt/mfir.
inline __m128i rv3_ld(const Reg128 &r) { return _mm_load_si128(reinterpret_cast<const __m128i *>(r.w)); }
inline void rv3_flags(Vu0Regs &v, __m128i x, __m128i en) {
    const __m128i rx = _mm_shuffle_epi32(x, 0x1B);   // lane i -> position 3-i, so movemask bit (3-i) = lane i, as `bit = 3 - i`
    const __m128i ren = _mm_shuffle_epi32(en, 0x1B);
    const __m128i zf = _mm_and_si128(ren, _mm_cmpeq_epi32(_mm_and_si128(rx, _mm_set1_epi32(0x7F800000)), _mm_setzero_si128()));
    const __m128i sf = _mm_and_si128(ren, _mm_srai_epi32(rx, 31));
    const __m128i abs = _mm_set1_epi32(0x7FFFFFFF);
    const __m128i of = _mm_and_si128(ren, _mm_cmpeq_epi32(_mm_and_si128(rx, abs), abs));
    const std::uint32_t mac = static_cast<std::uint32_t>(_mm_movemask_ps(_mm_castsi128_ps(zf))) |
                              (static_cast<std::uint32_t>(_mm_movemask_ps(_mm_castsi128_ps(sf))) << 4) |
                              (static_cast<std::uint32_t>(_mm_movemask_ps(_mm_castsi128_ps(of))) << 12);
    v.mac = mac;   // status update copied verbatim from macro_flags
    std::uint32_t status = v.status & 0xFF0u;
    if (mac & 0x000Fu) status |= 0x1u;
    if (mac & 0x00F0u) status |= 0x2u;
    if (mac & 0xF000u) status |= 0x8u;
    status |= (status & 0xFu) << 6;
    v.status = (status & ~0x30u) | (v.status & 0x30u);
}
inline void rv3_store(Vu0Regs &v, unsigned fd, __m128i en, __m128i res) {
    const __m128i r = rescate_v3::sel(en, res, rv3_ld(v.vf[fd]));
    rv3_flags(v, r, en);
    if (fd) _mm_store_si128(reinterpret_cast<__m128i *>(v.vf[fd].w), r);
}
inline void rv3_store_acc(Vu0Regs &v, __m128i en, __m128i res) {
    const __m128i r = rescate_v3::sel(en, res, rv3_ld(v.acc));
    rv3_flags(v, r, en);
    _mm_store_si128(reinterpret_cast<__m128i *>(v.acc.w), r);
}
#define RV3_FS rv3_ld(v.vf[fs])
#define RV3_FT rv3_ld(v.vf[ft])
#define RV3_T _mm_set1_epi32(static_cast<int>(t))
#define RV3_ACC rv3_ld(v.acc)
// one kernel: OUT = K(A, B)
#define RV3_ONE(K, A, B, STORE, SLOW) { const __m128i en = rescate_v3::dest_mask(dest); __m128i o;                         \
    const int isa_ = rescate_v3::cop2_level();                                                                                     \
    if (__builtin_expect(isa_ == 2 ? rescate_v3::K(A, B, en, o) : (isa_ == 1 && rescate_v3::K##_sse41(A, B, en, o)), 1)) { RESCATE_K(0); STORE; return; } RESCATE_K(1); SLOW; }
// multiply-accumulate: OUT = add4(acc, [neg] mul4(A, B))
#define RV3_MAC(NEG, A, B, STORE, SLOW) { const __m128i en = rescate_v3::dest_mask(dest); __m128i p, o;                     \
    const int isa_ = rescate_v3::cop2_level();                                                                                     \
    if (__builtin_expect(isa_ == 2 ? (rescate_v3::mul4(A, B, en, p) && rescate_v3::add4(RV3_ACC, NEG(p), en, o))                    \
                                   : (isa_ == 1 && rescate_v3::mac4_sse41<NEG##_SSE41>(RV3_ACC, A, B, en, o)), 1)) { RESCATE_K(0); STORE; return; } \
    RESCATE_K(1); SLOW; }
#ifdef RESCATE_CHECK
// in-game check mode (diagnostic): the fast path runs on the live registers, they are restored, the ORIGINAL body runs (its result is
// kept) and the two complete results (vf[32], acc, mac, status) are compared bit for bit.
inline void rv3_check(const Vu0Regs &ref, const Vu0Regs &fast, bool ok, const char *what) {
    if (!ok) return;
    ++g_rescate_eek[2];
    bool same = ref.mac == fast.mac && ref.status == fast.status && !__builtin_memcmp(ref.acc.w, fast.acc.w, 16);
    for (int r = 0; r < 32 && same; ++r) same = !__builtin_memcmp(ref.vf[r].w, fast.vf[r].w, 16);
    if (!same && g_rescate_eek[3]++ < 20) std::fprintf(stderr, "[rescate-chk] macro mismatch %s mac %x/%x status %x/%x\n", what, ref.mac, fast.mac, ref.status, fast.status);
}
#undef RV3_ONE
#undef RV3_MAC
#define RV3_ONE(K, A, B, STORE, SLOW) { const __m128i en = rescate_v3::dest_mask(dest); __m128i o; const Vu0Regs saved_ = v;     const int isa_ = rescate_v3::cop2_level(); const bool ok_ = isa_ == 2 ? rescate_v3::K(A, B, en, o) : (isa_ == 1 && rescate_v3::K##_sse41(A, B, en, o)); if (ok_) { RESCATE_K(0); STORE; } else RESCATE_K(1); const Vu0Regs fast_ = v; v = saved_; SLOW; rv3_check(v, fast_, ok_, __func__); }
#define RV3_MAC(NEG, A, B, STORE, SLOW) { const __m128i en = rescate_v3::dest_mask(dest); __m128i p, o; const Vu0Regs saved_ = v;     const int isa_ = rescate_v3::cop2_level(); const bool ok_ = isa_ == 2 ? (rescate_v3::mul4(A, B, en, p) && rescate_v3::add4(RV3_ACC, NEG(p), en, o)) : (isa_ == 1 && rescate_v3::mac4_sse41<NEG##_SSE41>(RV3_ACC, A, B, en, o)); if (ok_) { RESCATE_K(0); STORE; } else RESCATE_K(1);     const Vu0Regs fast_ = v; v = saved_; SLOW; rv3_check(v, fast_, ok_, __func__); }
#endif
#define RV3_POS(x) (x)
#define RV3_NEG(x) rescate_v3::neg(x)
#define RV3_POS_SSE41 false
#define RV3_NEG_SSE41 true

inline void add(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, unsigned ft) {
    RV3_ONE(add4, RV3_FS, RV3_FT, rv3_store(v, fd, en, o), arith(v, dest, fd, [&](int i) { return fp::add(v.vf[fs].w[i], v.vf[ft].w[i]); }))
}
inline void addbc(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, std::uint32_t t) {
    RV3_ONE(add4, RV3_FS, RV3_T, rv3_store(v, fd, en, o), arith(v, dest, fd, [&](int i) { return fp::add(v.vf[fs].w[i], t); }))
}
inline void sub(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, unsigned ft) {
    RV3_ONE(add4, RV3_FS, rescate_v3::neg(RV3_FT), rv3_store(v, fd, en, o), arith(v, dest, fd, [&](int i) { return fp::sub(v.vf[fs].w[i], v.vf[ft].w[i]); }))
}
inline void subbc(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, std::uint32_t t) {
    RV3_ONE(add4, RV3_FS, rescate_v3::neg(RV3_T), rv3_store(v, fd, en, o), arith(v, dest, fd, [&](int i) { return fp::sub(v.vf[fs].w[i], t); }))
}
inline void mul(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, unsigned ft) {
    RV3_ONE(mul4, RV3_FS, RV3_FT, rv3_store(v, fd, en, o), arith(v, dest, fd, [&](int i) { return fp::mul(v.vf[fs].w[i], v.vf[ft].w[i]); }))
}
inline void mulbc(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, std::uint32_t t) {
    RV3_ONE(mul4, RV3_FS, RV3_T, rv3_store(v, fd, en, o), arith(v, dest, fd, [&](int i) { return fp::mul(v.vf[fs].w[i], t); }))
}
inline void madd(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, unsigned ft) {
    RV3_MAC(RV3_POS, RV3_FS, RV3_FT, rv3_store(v, fd, en, o), arith(v, dest, fd, [&](int i) { return fp::add(v.acc.w[i], fp::mul(v.vf[fs].w[i], v.vf[ft].w[i])); }))
}
inline void maddbc(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, std::uint32_t t) {
    RV3_MAC(RV3_POS, RV3_FS, RV3_T, rv3_store(v, fd, en, o), arith(v, dest, fd, [&](int i) { return fp::add(v.acc.w[i], fp::mul(v.vf[fs].w[i], t)); }))
}
inline void msub(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, unsigned ft) {
    RV3_MAC(RV3_NEG, RV3_FS, RV3_FT, rv3_store(v, fd, en, o), arith(v, dest, fd, [&](int i) { return fp::sub(v.acc.w[i], fp::mul(v.vf[fs].w[i], v.vf[ft].w[i])); }))
}
inline void msubbc(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, std::uint32_t t) {
    RV3_MAC(RV3_NEG, RV3_FS, RV3_T, rv3_store(v, fd, en, o), arith(v, dest, fd, [&](int i) { return fp::sub(v.acc.w[i], fp::mul(v.vf[fs].w[i], t)); }))
}

inline void max(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, unsigned ft) {
    apply(v, dest, fd, [&](int i) { return fp::max(v.vf[fs].w[i], v.vf[ft].w[i]); });
}
inline void maxbc(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, std::uint32_t t) {
    apply(v, dest, fd, [&](int i) { return fp::max(v.vf[fs].w[i], t); });
}
inline void mini(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, unsigned ft) {
    apply(v, dest, fd, [&](int i) { return fp::min(v.vf[fs].w[i], v.vf[ft].w[i]); });
}
inline void minibc(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, std::uint32_t t) {
    apply(v, dest, fd, [&](int i) { return fp::min(v.vf[fs].w[i], t); });
}

// ---- Claude rescate EE: accumulator-writing macro helpers on the v3 kernels (fallback = original body) ----
inline void adda(Vu0Regs &v, unsigned dest, unsigned fs, unsigned ft) {
    RV3_ONE(add4, RV3_FS, RV3_FT, rv3_store_acc(v, en, o), arith_acc(v, dest, [&](int i) { return fp::add(v.vf[fs].w[i], v.vf[ft].w[i]); }))
}
inline void addabc(Vu0Regs &v, unsigned dest, unsigned fs, std::uint32_t t) {
    RV3_ONE(add4, RV3_FS, RV3_T, rv3_store_acc(v, en, o), arith_acc(v, dest, [&](int i) { return fp::add(v.vf[fs].w[i], t); }))
}
inline void suba(Vu0Regs &v, unsigned dest, unsigned fs, unsigned ft) {
    RV3_ONE(add4, RV3_FS, rescate_v3::neg(RV3_FT), rv3_store_acc(v, en, o), arith_acc(v, dest, [&](int i) { return fp::sub(v.vf[fs].w[i], v.vf[ft].w[i]); }))
}
inline void subabc(Vu0Regs &v, unsigned dest, unsigned fs, std::uint32_t t) {
    RV3_ONE(add4, RV3_FS, rescate_v3::neg(RV3_T), rv3_store_acc(v, en, o), arith_acc(v, dest, [&](int i) { return fp::sub(v.vf[fs].w[i], t); }))
}
inline void mula(Vu0Regs &v, unsigned dest, unsigned fs, unsigned ft) {
    RV3_ONE(mul4, RV3_FS, RV3_FT, rv3_store_acc(v, en, o), arith_acc(v, dest, [&](int i) { return fp::mul(v.vf[fs].w[i], v.vf[ft].w[i]); }))
}
inline void mulabc(Vu0Regs &v, unsigned dest, unsigned fs, std::uint32_t t) {
    RV3_ONE(mul4, RV3_FS, RV3_T, rv3_store_acc(v, en, o), arith_acc(v, dest, [&](int i) { return fp::mul(v.vf[fs].w[i], t); }))
}
inline void madda(Vu0Regs &v, unsigned dest, unsigned fs, unsigned ft) {
    RV3_MAC(RV3_POS, RV3_FS, RV3_FT, rv3_store_acc(v, en, o), arith_acc(v, dest, [&](int i) { return fp::add(v.acc.w[i], fp::mul(v.vf[fs].w[i], v.vf[ft].w[i])); }))
}
inline void maddabc(Vu0Regs &v, unsigned dest, unsigned fs, std::uint32_t t) {
    RV3_MAC(RV3_POS, RV3_FS, RV3_T, rv3_store_acc(v, en, o), arith_acc(v, dest, [&](int i) { return fp::add(v.acc.w[i], fp::mul(v.vf[fs].w[i], t)); }))
}
inline void msuba(Vu0Regs &v, unsigned dest, unsigned fs, unsigned ft) {
    RV3_MAC(RV3_NEG, RV3_FS, RV3_FT, rv3_store_acc(v, en, o), arith_acc(v, dest, [&](int i) { return fp::sub(v.acc.w[i], fp::mul(v.vf[fs].w[i], v.vf[ft].w[i])); }))
}
inline void msubabc(Vu0Regs &v, unsigned dest, unsigned fs, std::uint32_t t) {
    RV3_MAC(RV3_NEG, RV3_FS, RV3_T, rv3_store_acc(v, en, o), arith_acc(v, dest, [&](int i) { return fp::sub(v.acc.w[i], fp::mul(v.vf[fs].w[i], t)); }))
}

inline void opmula(Vu0Regs &v, unsigned fs, unsigned ft) {
    const Reg128 s = v.vf[fs], t = v.vf[ft];
    v.acc.w[0] = fp::mul(s.w[1], t.w[2]);
    v.acc.w[1] = fp::mul(s.w[2], t.w[0]);
    v.acc.w[2] = fp::mul(s.w[0], t.w[1]);
    macro_flags(v, v.acc, 14u);
}

inline void opmsub(Vu0Regs &v, unsigned fd, unsigned fs, unsigned ft) {
    const Reg128 s = v.vf[fs], t = v.vf[ft];
    Reg128 r = v.vf[fd];
    r.w[0] = fp::sub(v.acc.w[0], fp::mul(s.w[1], t.w[2]));
    r.w[1] = fp::sub(v.acc.w[1], fp::mul(s.w[2], t.w[0]));
    r.w[2] = fp::sub(v.acc.w[2], fp::mul(s.w[0], t.w[1]));
    macro_flags(v, r, 14u);
    if (fd) v.vf[fd] = r;
}

inline void abs(Vu0Regs &v, unsigned dest, unsigned ft, unsigned fs) {
    apply(v, dest, ft, [&](int i) { return v.vf[fs].w[i] & fp::kAbs; });
}
inline void move(Vu0Regs &v, unsigned dest, unsigned ft, unsigned fs) {
    apply(v, dest, ft, [&](int i) { return v.vf[fs].w[i]; });
}
inline void mr32(Vu0Regs &v, unsigned dest, unsigned ft, unsigned fs) {
    const Reg128 s = v.vf[fs];
    apply(v, dest, ft, [&](int i) { return s.w[(i + 1) & 3]; });
}
inline void ftoi(Vu0Regs &v, unsigned dest, unsigned ft, unsigned fs, int fraction) {
    apply(v, dest, ft, [&](int i) { return fp::to_fixed(v.vf[fs].w[i], fraction); });
}
inline void itof(Vu0Regs &v, unsigned dest, unsigned ft, unsigned fs, int fraction) {
    apply(v, dest, ft, [&](int i) { return fp::from_fixed(v.vf[fs].sw[i], fraction); });
}

inline void clip(Vu0Regs &v, unsigned fs, unsigned ft) {
    const std::int32_t w = fp::key(v.vf[ft].w[3] & fp::kAbs);
    std::uint32_t flags = 0;
    for (int i = 0; i < 3; ++i) {
        const std::int32_t x = fp::key(v.vf[fs].w[i]);
        if (x > w) flags |= 1u << (i * 2);
        if (x < -w) flags |= 2u << (i * 2);
    }
    v.clip = ((v.clip << 6) | flags) & 0xFFFFFFu;
}

inline void div(Vu0Regs &v, std::uint32_t s, std::uint32_t t) {
    const fp::Result r = fp::div(s, t);
    v.q = r.value;
    v.status = (v.status & ~0x30u) | (r.invalid ? 0x20u : 0u);
}
inline void sqrt(Vu0Regs &v, std::uint32_t t) { v.q = fp::sqrt(t); }
inline void rsqrt(Vu0Regs &v, std::uint32_t s, std::uint32_t t) {
    const fp::Result r = fp::rsqrt(s, t);
    v.q = r.value;
    v.status = (v.status & ~0x30u) | (r.invalid ? 0x20u : 0u);
}

inline void mfir(Vu0Regs &v, unsigned dest, unsigned ft, unsigned is) {
    const std::uint32_t value = static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int16_t>(v.vi[is])));
    apply(v, dest, ft, [&](int) { return value; });
}

inline void set_vi(Vu0Regs &v, unsigned index, std::uint32_t value) {
    if (index) v.vi[index] = static_cast<std::uint16_t>(value);
}

inline std::uint32_t rand_next(std::uint32_t r) {
    const std::uint32_t bit = ((r >> 4) ^ (r >> 22)) & 1u;
    return ((r << 1) | bit) & 0x7FFFFFu;
}

}
