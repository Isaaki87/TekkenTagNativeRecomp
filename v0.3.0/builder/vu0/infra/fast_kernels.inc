// ---- Claude rescate (experimental, outputs/claude/rescate): guarded exact fast path for the PS2 fp::mul / fp::add contract ----
// No MXCSR change: the hardware op runs in the default round-to-nearest mode and is corrected to truncation (round toward zero) with an
// exact error term (mul: TwoProduct via FMA; add: Fast2Sum with |hi| >= |lo|). Before adding, the smaller operand loses exactly the bits
// PS2 drops (all below its single guard bit; the whole operand when the exponent difference is >= 25), so hardware and PS2 add the same
// two values. Any lane outside the proven domain sends the whole vector to the original exact kernel (*_ref).
// v3 (zero lanes handled explicitly). Validated offline (outputs/claude/rescate/fastpath): 0 mismatches vs the project's exact kernels over
// 175M 4-lane vectors in seven input families (incl. zeros/denormals, edges, cancellation).
#ifdef RESCATE_COUNT
extern unsigned long long g_rescate_k[8];  // mul fast, mul fallback, add fast, add fallback, mul fb w/ zero lane, mul fb other, add fb w/ zero lo, add fb other
#define RK(i) (++g_rescate_k[i])
#else
#define RK(i) ((void)0)
#endif
static inline __attribute__((always_inline,target("avx2,fma"))) __m128 rescate_rz_fix(__m128 r, __m128 err) {
    const __m128i ri = _mm_castps_si128(r), ei = _mm_castps_si128(err);
    const __m128i nonzero = _mm_xor_si128(_mm_cmpeq_epi32(_mm_and_si128(ei, _mm_set1_epi32(0x7fffffff)), _mm_setzero_si128()), _mm_set1_epi32(-1));
    const __m128i away = _mm_and_si128(_mm_srai_epi32(_mm_xor_si128(ri, ei), 31), nonzero);   // error opposite to the result: RN rounded away
    return _mm_castsi128_ps(_mm_add_epi32(ri, away));                                          // -1 on the bits = one ulp toward zero
}
static inline __attribute__((always_inline,target("avx2,fma"))) Reg128 exact_mul4(Reg128 a, Reg128 b) {
    const __m128i av = _mm_loadu_si128((const __m128i*)a.w), bv = _mm_loadu_si128((const __m128i*)b.w), e255 = _mm_set1_epi32(255), z = _mm_setzero_si128();
    const __m128i ea = _mm_and_si128(_mm_srli_epi32(av, 23), e255), eb = _mm_and_si128(_mm_srli_epi32(bv, 23), e255);
    const __m128i e = _mm_sub_epi32(_mm_add_epi32(ea, eb), _mm_set1_epi32(127));
    // v3 domain: zero-exponent lanes give PS2's signed zero (handled below); other lanes: exponents < 255, ea+eb-127 in [25,253]
    const __m128i zl = _mm_or_si128(_mm_cmpeq_epi32(ea, z), _mm_cmpeq_epi32(eb, z));
    const __m128i bad = _mm_andnot_si128(zl, _mm_or_si128(_mm_or_si128(_mm_cmpeq_epi32(ea, e255), _mm_cmpeq_epi32(eb, e255)),
                                     _mm_or_si128(_mm_cmpgt_epi32(_mm_set1_epi32(25), e), _mm_cmpgt_epi32(e, _mm_set1_epi32(253)))));
    if (__builtin_expect(!_mm_testz_si128(bad, bad), 0)) { RK(1);
#ifdef RESCATE_COUNT
        { if (!_mm_testz_si128(zl, zl)) RK(4); else RK(5); }
#endif
        return exact_mul4_ref(a, b); }
    RK(0);
    const __m128 x = _mm_castsi128_ps(av), y = _mm_castsi128_ps(bv), p = _mm_mul_ps(x, y), err = _mm_fmsub_ps(x, y, p);   // err = exact - p
    const __m128i sign = _mm_and_si128(_mm_xor_si128(av, bv), _mm_set1_epi32((int)0x80000000u));
    Reg128 r; _mm_storeu_si128((__m128i*)r.w, select128(zl, sign, _mm_castps_si128(rescate_rz_fix(p, err)))); return r;
}
static inline __attribute__((always_inline,target("avx2,fma"))) Reg128 exact_add4(Reg128 a, Reg128 b) {
    const __m128i av = _mm_loadu_si128((const __m128i*)a.w), bv = _mm_loadu_si128((const __m128i*)b.w), abs = _mm_set1_epi32(0x7fffffff), e255 = _mm_set1_epi32(255);
    const __m128i ea = _mm_and_si128(_mm_srli_epi32(av, 23), e255), eb = _mm_and_si128(_mm_srli_epi32(bv, 23), e255);
    const __m128i swap = _mm_cmpgt_epi32(_mm_and_si128(bv, abs), _mm_and_si128(av, abs));
    const __m128i hi = select128(swap, bv, av), lo = select128(swap, av, bv), ehi = select128(swap, eb, ea), elo = select128(swap, ea, eb);
    const __m128i diff = _mm_sub_epi32(ehi, elo);
    const __m128i cnt = _mm_max_epi32(_mm_sub_epi32(diff, _mm_set1_epi32(1)), _mm_setzero_si128());
    __m128i keep = _mm_sllv_epi32(_mm_set1_epi32(-1), cnt);
    keep = _mm_andnot_si128(_mm_cmpgt_epi32(diff, _mm_set1_epi32(24)), keep);
    keep = _mm_or_si128(keep, _mm_set1_epi32((int)0x80000000u));
    const __m128i lo2 = _mm_and_si128(lo, keep);
    // v3 domain: lanes whose smaller operand flushes to zero return the larger operand (a&b sign if both zero); others: exponents <= 253, emax >= 25
    const __m128i zlo = _mm_cmpeq_epi32(elo, _mm_setzero_si128());
    const __m128i zres = select128(_mm_cmpeq_epi32(ehi, _mm_setzero_si128()), _mm_and_si128(_mm_and_si128(av, bv), _mm_set1_epi32((int)0x80000000u)), hi);
    const __m128i bad = _mm_andnot_si128(zlo, _mm_or_si128(_mm_or_si128(_mm_cmpgt_epi32(ea, _mm_set1_epi32(253)), _mm_cmpgt_epi32(eb, _mm_set1_epi32(253))),
                                     _mm_cmpgt_epi32(_mm_set1_epi32(25), ehi)));
    if (__builtin_expect(!_mm_testz_si128(bad, bad), 0)) { RK(3);
#ifdef RESCATE_COUNT
        { if (!_mm_testz_si128(zlo, zlo)) RK(6); else RK(7); }
#endif
        return exact_add4_ref(a, b); }
    RK(2);
    const __m128 h = _mm_castsi128_ps(hi), l = _mm_castsi128_ps(lo2), sm = _mm_add_ps(h, l), err = _mm_sub_ps(l, _mm_sub_ps(sm, h));
    Reg128 r; _mm_storeu_si128((__m128i*)r.w, select128(zlo, zres, _mm_castps_si128(rescate_rz_fix(sm, err)))); return r;
}
