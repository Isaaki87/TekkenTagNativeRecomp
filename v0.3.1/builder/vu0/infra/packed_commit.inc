// SPDX-License-Identifier: MIT
// Keep MAC classification in packed registers through publication. MOVMSK
// only extracts bits; no host floating arithmetic or rounding is involved.
static inline __attribute__((always_inline)) unsigned reverse4(unsigned x) {
    return ((x&1u)<<3)|((x&2u)<<1)|((x&4u)>>1)|((x&8u)>>3);
}
static inline __attribute__((always_inline,target("avx2"))) void commit_packed(Vu0Regs &r,const UpperOut &o) {
    if(o.target<0)return;
    const auto v=_mm_loadu_si128((const __m128i*)o.value.w);
    if(o.target>0){
        Reg128 &dst=o.target==kAcc?r.acc:r.vf[o.target];
        const auto mask=_mm_cmpgt_epi32(_mm_and_si128(_mm_set1_epi32(o.dest),_mm_setr_epi32(8,4,2,1)),_mm_setzero_si128());
        const auto old=_mm_loadu_si128((const __m128i*)dst.w);
        _mm_storeu_si128((__m128i*)dst.w,_mm_blendv_epi8(old,v,mask));
    }
    if(!o.flags)return;
    const auto zero=_mm_cmpeq_epi32(_mm_and_si128(v,_mm_set1_epi32(0x7f800000)),_mm_setzero_si128());
    const auto saturated=_mm_cmpeq_epi32(_mm_and_si128(v,_mm_set1_epi32(0x7fffffff)),_mm_set1_epi32(0x7fffffff));
    const unsigned z=reverse4(_mm_movemask_ps(_mm_castsi128_ps(zero)))&o.dest;
    const unsigned s=reverse4(_mm_movemask_ps(_mm_castsi128_ps(v)))&o.dest;
    const unsigned ov=reverse4(_mm_movemask_ps(_mm_castsi128_ps(saturated)))&o.dest;
    r.mac=z|(s<<4)|(ov<<12);
    std::uint32_t status=(r.status&0xff0u)|(z!=0)|((s!=0)<<1)|((ov!=0)<<3);
    status|=(status&15u)<<6;
    r.status=(status&~0x30u)|(r.status&0x30u);
}
