// SPDX-License-Identifier: GPL-3.0-or-later
// Experimental AOT adaptation of microVU's vector execution strategy.
// New integer implementation: exact donor semantics, including exponent 255.
// PCSX2 reference: 1ccd6a8dc3574771c138849039d71951a3a1c175,
// microVU_Misc.inl SSE_MULPS and microVU_Execute.inl register entry/exit.
static inline __attribute__((always_inline,target("avx2,fma"))) __m128i select128(__m128i mask, __m128i yes, __m128i no) {
    return _mm_or_si128(_mm_and_si128(mask, yes), _mm_andnot_si128(mask, no));
}
static inline __attribute__((always_inline,target("avx2,fma"))) Reg128 broadcast_mul(std::uint32_t x) {
    Reg128 r; for (int i=0;i<4;++i) r.w[i]=x; return r;
}
static inline __attribute__((always_inline,target("avx2,fma"))) Reg128 exact_mul4_ref(Reg128 a, Reg128 b) {
    const __m128i av=_mm_loadu_si128((const __m128i*)a.w), bv=_mm_loadu_si128((const __m128i*)b.w);
    const __m128i zero=_mm_setzero_si128(), frac=_mm_set1_epi32(0x7fffff), hidden=_mm_set1_epi32(0x800000);
    const __m128i sign=_mm_and_si128(_mm_xor_si128(av,bv),_mm_set1_epi32((int)0x80000000u));
    const __m128i ea=_mm_and_si128(_mm_srli_epi32(av,23),_mm_set1_epi32(255));
    const __m128i eb=_mm_and_si128(_mm_srli_epi32(bv,23),_mm_set1_epi32(255));
    const __m128i ma=_mm_or_si128(_mm_and_si128(av,frac),hidden), mb=_mm_or_si128(_mm_and_si128(bv,frac),hidden);
    const __m128i even=_mm_mul_epu32(ma,mb), odd=_mm_mul_epu32(_mm_srli_si128(ma,4),_mm_srli_si128(mb,4));
    // Each 48-bit product has at most one normalization bit.
    const __m128i ne=_mm_srli_epi64(even,47), no=_mm_srli_epi64(odd,47);
    const __m128i ve=select128(_mm_sub_epi64(zero,ne),_mm_srli_epi64(even,24),_mm_srli_epi64(even,23));
    const __m128i vo=select128(_mm_sub_epi64(zero,no),_mm_srli_epi64(odd,24),_mm_srli_epi64(odd,23));
    const __m128i mant=_mm_unpacklo_epi32(_mm_shuffle_epi32(ve,0x88),_mm_shuffle_epi32(vo,0x88));
    const __m128i norm=_mm_unpacklo_epi32(_mm_shuffle_epi32(ne,0x88),_mm_shuffle_epi32(no,0x88));
    const __m128i exp=_mm_add_epi32(_mm_sub_epi32(_mm_add_epi32(ea,eb),_mm_set1_epi32(127)),norm);
    __m128i result=_mm_or_si128(sign,_mm_or_si128(_mm_slli_epi32(exp,23),_mm_and_si128(mant,frac)));
    result=select128(_mm_cmpgt_epi32(exp,_mm_set1_epi32(255)),_mm_or_si128(sign,_mm_set1_epi32(0x7fffffff)),result);
    const __m128i flush=_mm_or_si128(_mm_or_si128(_mm_cmpeq_epi32(ea,zero),_mm_cmpeq_epi32(eb,zero)),_mm_cmpgt_epi32(_mm_set1_epi32(1),exp));
    result=select128(flush,sign,result);
    Reg128 r; _mm_storeu_si128((__m128i*)r.w,result); return r;
}
