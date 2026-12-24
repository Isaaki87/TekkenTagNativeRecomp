// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <immintrin.h>

namespace ps2::vu0_sse41 {

template<bool Left, int Bits>
__attribute__((always_inline, target("ssse3,sse4.1"))) inline __m128i
shift_step(__m128i value, __m128i counts) {
    const auto bit = _mm_set1_epi32(Bits);
    const auto test = _mm_cmpeq_epi32(_mm_and_si128(counts, bit), bit);
    const auto shifted = Left ? _mm_slli_epi32(value, Bits) : _mm_srli_epi32(value, Bits);
    return _mm_blendv_epi8(value, shifted, test);
}

template<bool Left>
__attribute__((always_inline, target("ssse3,sse4.1"))) inline __m128i
shift(__m128i value, __m128i counts) {
    value = shift_step<Left, 1>(value, counts);
    value = shift_step<Left, 2>(value, counts);
    value = shift_step<Left, 4>(value, counts);
    value = shift_step<Left, 8>(value, counts);
    value = shift_step<Left, 16>(value, counts);
    const auto valid = _mm_cmpeq_epi32(_mm_srli_epi32(counts, 5), _mm_setzero_si128());
    return _mm_and_si128(value, valid);
}

// Exact replacement of _mm_sllv_epi32(_mm_set1_epi32(-1), counts) (F2 mask variant, shared with COP2 in F3).
// -(2^n) is exactly representable in binary32 and fits int32 through n=31; counts >= 32 give 0 as in AVX2.
__attribute__((always_inline, target("ssse3,sse4.1"))) inline __m128i
shift_ones_left(__m128i counts) {
    const auto masked = _mm_and_si128(counts, _mm_set1_epi32(31));
    const auto bits = _mm_add_epi32(_mm_set1_epi32(-1082130432), _mm_slli_epi32(masked, 23));
    const auto power = _mm_cvttps_epi32(_mm_castsi128_ps(bits));
    const auto valid = _mm_cmpeq_epi32(_mm_srli_epi32(counts, 5), _mm_setzero_si128());
    return _mm_and_si128(power, valid);
}

// F3 E2: product truncated toward zero, i.e. rz_fix(x * y, fmsub(x, y, x * y)) of the fast kernels.
// Domain (checked by the callers before the result is used): exponents of x and y are 1..254 and the
// biased product exponent ea + eb - 127 is in [25, 253], so the exact product is a normal binary32-range value.
// The product of two 24-bit significands is exact in binary64 (48 bits). Clearing the 29 low significand bits
// of that normal binary64 value truncates it to 24 bits toward zero, and the conversion of a value that is
// already representable in binary32 is exact under any MXCSR rounding mode. Out-of-domain lanes give values
// that the callers discard.
__attribute__((always_inline, target("ssse3,sse4.1"))) inline __m128
truncated_product(__m128 a, __m128 b) {
    const auto keep = _mm_castsi128_pd(_mm_set1_epi64x(~0x1fffffffll));
    const auto low = _mm_and_pd(_mm_mul_pd(_mm_cvtps_pd(a), _mm_cvtps_pd(b)), keep);
    const auto high = _mm_and_pd(_mm_mul_pd(_mm_cvtps_pd(_mm_movehl_ps(a, a)), _mm_cvtps_pd(_mm_movehl_ps(b, b))), keep);
    return _mm_movelh_ps(_mm_cvtpd_ps(low), _mm_cvtpd_ps(high));
}

__attribute__((always_inline, target("ssse3,sse4.1"))) inline __m128
multiply_residual(__m128 a, __m128 b, __m128 product) {
    // The existing fast kernel checks the operands and product range first.
    // In that range the product of two binary32 significands is exact in binary64.
    // Its rounded binary32 product is close enough for exact subtraction (Sterbenz).
    const auto low = _mm_sub_pd(_mm_mul_pd(_mm_cvtps_pd(a), _mm_cvtps_pd(b)), _mm_cvtps_pd(product));
    const auto high = _mm_sub_pd(
        _mm_mul_pd(_mm_cvtps_pd(_mm_movehl_ps(a, a)), _mm_cvtps_pd(_mm_movehl_ps(b, b))),
        _mm_cvtps_pd(_mm_movehl_ps(product, product)));
    return _mm_movelh_ps(_mm_cvtpd_ps(low), _mm_cvtpd_ps(high));
}

} // namespace ps2::vu0_sse41
