// SPDX-License-Identifier: MIT
// Four-lane integer implementation of the project's PS2 fp::add contract.
// No host floating point operations, MXCSR changes or FMA contraction.
static inline __attribute__((always_inline,target("avx2"))) Reg128 exact_add4(Reg128 a, Reg128 b) {
    const auto z=_mm_setzero_si128(), one=_mm_set1_epi32(1);
    const auto abs=_mm_set1_epi32(0x7fffffff), frac=_mm_set1_epi32(0x7fffff);
    const auto signmask=_mm_set1_epi32((int)0x80000000u), hidden=_mm_set1_epi32(0x800000);
    auto av=_mm_loadu_si128((const __m128i*)a.w), bv=_mm_loadu_si128((const __m128i*)b.w);
    auto blend=[](__m128i m,__m128i y,__m128i n){return _mm_or_si128(_mm_and_si128(m,y),_mm_andnot_si128(m,n));};
    auto ae=_mm_and_si128(_mm_srli_epi32(av,23),_mm_set1_epi32(255));
    auto be=_mm_and_si128(_mm_srli_epi32(bv,23),_mm_set1_epi32(255));
    av=blend(_mm_cmpeq_epi32(ae,z),_mm_and_si128(av,signmask),av);
    bv=blend(_mm_cmpeq_epi32(be,z),_mm_and_si128(bv,signmask),bv);
    auto aa=_mm_and_si128(av,abs), ba=_mm_and_si128(bv,abs);
    const auto original_a=av, original_b=bv;
    const auto az=_mm_cmpeq_epi32(aa,z), bz=_mm_cmpeq_epi32(ba,z);
    const auto swap=_mm_cmpgt_epi32(ba,aa);
    auto high=blend(swap,bv,av), low=blend(swap,av,bv);
    auto ha=_mm_and_si128(high,abs), la=_mm_and_si128(low,abs);
    auto e=_mm_srli_epi32(ha,23);
    const auto diff=_mm_sub_epi32(e,_mm_srli_epi32(la,23));
    auto ma=_mm_slli_epi32(_mm_or_si128(_mm_and_si128(ha,frac),hidden),1);
    auto mb=_mm_srlv_epi32(_mm_slli_epi32(_mm_or_si128(_mm_and_si128(la,frac),hidden),1),diff);
    mb=_mm_andnot_si128(_mm_cmpgt_epi32(diff,_mm_set1_epi32(25)),mb);
    const auto subtract=_mm_srai_epi32(_mm_xor_si128(high,low),31);
    auto sum=_mm_add_epi32(ma,mb), delta=_mm_sub_epi32(ma,mb);
    // Normalize cancellation using a packed binary search. Zero is masked
    // separately, so no undefined scalar count-leading-zero operation exists.
    auto shift=z, norm=delta;
    #define NORMALIZE(N,BOUND) {auto m=_mm_cmpgt_epi32(_mm_set1_epi32(BOUND),norm); norm=blend(m,_mm_slli_epi32(norm,N),norm);shift=_mm_add_epi32(shift,_mm_and_si128(m,_mm_set1_epi32(N)));}
    NORMALIZE(16,0x100); NORMALIZE(8,0x10000); NORMALIZE(4,0x100000); NORMALIZE(2,0x400000); NORMALIZE(1,0x800000);
    #undef NORMALIZE
    // fp::add normalizes ma to bit 24 (not bit 23).
    const auto needs=_mm_cmpgt_epi32(_mm_set1_epi32(0x1000000),norm);
    norm=blend(needs,_mm_slli_epi32(norm,1),norm);
    shift=_mm_add_epi32(shift,_mm_and_si128(needs,one));
    const auto carry=_mm_cmpgt_epi32(sum,_mm_set1_epi32(0x1ffffff));
    sum=blend(carry,_mm_srli_epi32(sum,1),sum);
    auto mant=blend(subtract,norm,sum);
    e=blend(subtract,_mm_sub_epi32(e,shift),_mm_add_epi32(e,_mm_and_si128(carry,one)));
    const auto sign=_mm_and_si128(high,signmask);
    auto result=_mm_or_si128(sign,_mm_or_si128(_mm_slli_epi32(e,23),_mm_and_si128(_mm_srli_epi32(mant,1),frac)));
    result=blend(_mm_cmpgt_epi32(e,_mm_set1_epi32(255)),_mm_or_si128(sign,abs),result);
    result=blend(_mm_cmpgt_epi32(one,e),sign,result);
    result=blend(_mm_and_si128(subtract,_mm_cmpeq_epi32(delta,z)),z,result);
    result=blend(az,original_b,result);
    result=blend(bz,blend(az,_mm_and_si128(original_a,original_b),original_a),result);
    Reg128 r;_mm_storeu_si128((__m128i*)r.w,result);return r;
}
static inline __attribute__((always_inline,target("avx2"))) Reg128 exact_sub4(Reg128 a,Reg128 b){for(int i=0;i<4;++i)b.w[i]^=0x80000000u;return exact_add4(a,b);}
