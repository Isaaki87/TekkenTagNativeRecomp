// ---- ESPEJO-02B (laboratorio): soporte de modo flotante hardware ----
static thread_local unsigned g_e02b_host_csr = 0x1F80u;
struct E02bHostScope { unsigned m; E02bHostScope() : m(_mm_getcsr()) { _mm_setcsr(g_e02b_host_csr); } ~E02bHostScope() { _mm_setcsr(m); } };
#define E02B_HOST E02bHostScope e02b_host_scope_
static constexpr unsigned kE02bMode = 0xFFC0u;   // excepciones enmascaradas | RZ | FTZ | DAZ

static inline __attribute__((always_inline,target("avx2,fma"))) Reg128 exact_mul4_f4(Reg128 a, Reg128 b) {
    
    const __m128i av = _mm_loadu_si128((const __m128i*)a.w), bv = _mm_loadu_si128((const __m128i*)b.w), abs = _mm_set1_epi32(0x7fffffff);
    const __m128i big = _mm_max_epu32(_mm_and_si128(av, abs), _mm_and_si128(bv, abs));
    const __m128i in255 = _mm_cmpeq_epi32(_mm_max_epu32(big, _mm_set1_epi32(0x7f800000)), big);
    const __m128 p = _mm_mul_ps(_mm_castsi128_ps(av), _mm_castsi128_ps(bv));
    const __m128i ovf = _mm_cmpeq_epi32(_mm_and_si128(_mm_castps_si128(p), abs), _mm_set1_epi32(0x7f7fffff));
    const __m128i bad = _mm_or_si128(in255, ovf);
    
    if (__builtin_expect(!_mm_testz_si128(bad, bad), 0)) { RK(1); return exact_mul4_ref(a, b); }
    RK(0); Reg128 r; _mm_storeu_si128((__m128i*)r.w, _mm_castps_si128(p)); return r;
}
static inline __attribute__((always_inline,target("avx2,fma"))) Reg128 exact_add4_f4(Reg128 a, Reg128 b) {
    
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
    const __m128 s = _mm_add_ps(_mm_castsi128_ps(hi), _mm_castsi128_ps(lo2));
    const __m128i bad = _mm_or_si128(_mm_cmpeq_epi32(ehi, e255), _mm_cmpeq_epi32(_mm_and_si128(_mm_castps_si128(s), abs), _mm_set1_epi32(0x7f7fffff)));
    
    if (__builtin_expect(!_mm_testz_si128(bad, bad), 0)) { RK(3); return exact_add4_ref(a, b); }
    RK(2); Reg128 r; _mm_storeu_si128((__m128i*)r.w, _mm_castps_si128(s)); return r;
}

static inline __attribute__((always_inline,target("avx2,fma"))) Reg128 exact_sub4_f4(Reg128 a,Reg128 b){for(int i=0;i<4;++i)b.w[i]^=0x80000000u;return exact_add4_f4(a,b);}
static inline __attribute__((always_inline,target("avx2,fma"))) UpperOut upper_aot_f4(Vu0Regs &r, std::uint32_t w) {
    const unsigned dest = (w >> 21) & 15u, ft = (w >> 16) & 31u, fs = (w >> 11) & 31u, fd = (w >> 6) & 31u, bc = w & 3u;
    const Reg128 s = r.vf[fs], t = r.vf[ft], acc = r.acc;
    const std::uint32_t b = t.w[bc];
    const unsigned funct = w & 63u;
    if (funct < 0x3C) {
        switch (funct) {
        case 0x00: case 0x01: case 0x02: case 0x03: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_add4_f4(s, broadcast_mul(b));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::add(s.w[i], b); });}
        case 0x04: case 0x05: case 0x06: case 0x07: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_sub4_f4(s, broadcast_mul(b));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::sub(s.w[i], b); });}
        case 0x08: case 0x09: case 0x0A: case 0x0B: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_add4_f4(acc, exact_mul4_f4(s, broadcast_mul(b)));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::add(acc.w[i], fp::mul(s.w[i], b)); });}
        case 0x0C: case 0x0D: case 0x0E: case 0x0F: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_sub4_f4(acc, exact_mul4_f4(s, broadcast_mul(b)));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::sub(acc.w[i], fp::mul(s.w[i], b)); });}
        case 0x10: case 0x11: case 0x12: case 0x13: return lanes(fd, dest, false, [&](int i) { return fp::max(s.w[i], b); });
        case 0x14: case 0x15: case 0x16: case 0x17: return lanes(fd, dest, false, [&](int i) { return fp::min(s.w[i], b); });
        case 0x18: case 0x19: case 0x1A: case 0x1B: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_mul4_f4(s, broadcast_mul(b));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::mul(s.w[i], b); });}
        case 0x1C: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_mul4_f4(s, broadcast_mul(r.q));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::mul(s.w[i], r.q); });}
        case 0x1D: return lanes(fd, dest, false, [&](int i) { return fp::max(s.w[i], r.i); });
        case 0x1E: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_mul4_f4(s, broadcast_mul(r.i));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::mul(s.w[i], r.i); });}
        case 0x1F: return lanes(fd, dest, false, [&](int i) { return fp::min(s.w[i], r.i); });
        case 0x20: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_add4_f4(s, broadcast_mul(r.q));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::add(s.w[i], r.q); });}
        case 0x21: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_add4_f4(acc, exact_mul4_f4(s, broadcast_mul(r.q)));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::add(acc.w[i], fp::mul(s.w[i], r.q)); });}
        case 0x22: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_add4_f4(s, broadcast_mul(r.i));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::add(s.w[i], r.i); });}
        case 0x23: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_add4_f4(acc, exact_mul4_f4(s, broadcast_mul(r.i)));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::add(acc.w[i], fp::mul(s.w[i], r.i)); });}
        case 0x24: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_sub4_f4(s, broadcast_mul(r.q));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::sub(s.w[i], r.q); });}
        case 0x25: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_sub4_f4(acc, exact_mul4_f4(s, broadcast_mul(r.q)));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::sub(acc.w[i], fp::mul(s.w[i], r.q)); });}
        case 0x26: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_sub4_f4(s, broadcast_mul(r.i));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::sub(s.w[i], r.i); });}
        case 0x27: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_sub4_f4(acc, exact_mul4_f4(s, broadcast_mul(r.i)));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::sub(acc.w[i], fp::mul(s.w[i], r.i)); });}
        case 0x28: {if(__builtin_popcount(dest)>=2 && fs!=0 && ft!=0){const Reg128 packed=exact_add4_f4(s, t);return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::add(s.w[i], t.w[i]); });}
        case 0x29: {if(__builtin_popcount(dest)>=2 && fs!=0 && ft!=0){const Reg128 packed=exact_add4_f4(acc, exact_mul4_f4(s, t));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::add(acc.w[i], fp::mul(s.w[i], t.w[i])); });}
        case 0x2A: {if(__builtin_popcount(dest)>=2 && fs!=0 && ft!=0){const Reg128 packed=exact_mul4_f4(s, t);return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::mul(s.w[i], t.w[i]); });}
        case 0x2B: return lanes(fd, dest, false, [&](int i) { return fp::max(s.w[i], t.w[i]); });
        case 0x2C: {if(__builtin_popcount(dest)>=2 && fs!=0 && ft!=0){const Reg128 packed=exact_sub4_f4(s, t);return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::sub(s.w[i], t.w[i]); });}
        case 0x2D: {if(__builtin_popcount(dest)>=2 && fs!=0 && ft!=0){const Reg128 packed=exact_sub4_f4(acc, exact_mul4_f4(s, t));return lanes(fd, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(fd, dest, true, [&](int i) { return fp::sub(acc.w[i], fp::mul(s.w[i], t.w[i])); });}
        case 0x2E: {
            UpperOut o;
            o.target = static_cast<int>(fd);
            o.dest = 0xEu;
            o.flags = true;
            o.value.w[0] = fp::sub(acc.w[0], fp::mul(s.w[1], t.w[2]));
            o.value.w[1] = fp::sub(acc.w[1], fp::mul(s.w[2], t.w[0]));
            o.value.w[2] = fp::sub(acc.w[2], fp::mul(s.w[0], t.w[1]));
            return o;
        }
        case 0x2F: return lanes(fd, dest, false, [&](int i) { return fp::min(s.w[i], t.w[i]); });
        default: return UpperOut{};
        }
    }
    const unsigned index = ((w >> 6) & 31u) * 4u + (funct & 3u);
    switch (index) {
    case 0x00: case 0x01: case 0x02: case 0x03: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_add4_f4(s, broadcast_mul(b));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::add(s.w[i], b); });}
    case 0x04: case 0x05: case 0x06: case 0x07: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_sub4_f4(s, broadcast_mul(b));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::sub(s.w[i], b); });}
    case 0x08: case 0x09: case 0x0A: case 0x0B: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_add4_f4(acc, exact_mul4_f4(s, broadcast_mul(b)));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::add(acc.w[i], fp::mul(s.w[i], b)); });}
    case 0x0C: case 0x0D: case 0x0E: case 0x0F: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_sub4_f4(acc, exact_mul4_f4(s, broadcast_mul(b)));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::sub(acc.w[i], fp::mul(s.w[i], b)); });}
    case 0x10: case 0x11: case 0x12: case 0x13: {
        static const int kFrac[4] = {0, 4, 12, 15};
        return lanes(ft, dest, false, [&](int i) { return fp::from_fixed(s.sw[i], kFrac[index & 3u]); });
    }
    case 0x14: case 0x15: case 0x16: case 0x17: {
        static const int kFrac[4] = {0, 4, 12, 15};
        return lanes(ft, dest, false, [&](int i) { return fp::to_fixed(s.w[i], kFrac[index & 3u]); });
    }
    case 0x18: case 0x19: case 0x1A: case 0x1B: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_mul4_f4(s, broadcast_mul(b));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::mul(s.w[i], b); });}
    case 0x1C: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_mul4_f4(s, broadcast_mul(r.q));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::mul(s.w[i], r.q); });}
    case 0x1D: return lanes(ft, dest, false, [&](int i) { return s.w[i] & fp::kAbs; });
    case 0x1E: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_mul4_f4(s, broadcast_mul(r.i));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::mul(s.w[i], r.i); });}
    case 0x1F: {
        UpperOut o;
        o.has_clip = true;
        o.clip = vuops::clip_value(r, s, t.w[3]);
        return o;
    }
    case 0x20: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_add4_f4(s, broadcast_mul(r.q));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::add(s.w[i], r.q); });}
    case 0x21: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_add4_f4(acc, exact_mul4_f4(s, broadcast_mul(r.q)));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::add(acc.w[i], fp::mul(s.w[i], r.q)); });}
    case 0x22: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_add4_f4(s, broadcast_mul(r.i));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::add(s.w[i], r.i); });}
    case 0x23: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_add4_f4(acc, exact_mul4_f4(s, broadcast_mul(r.i)));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::add(acc.w[i], fp::mul(s.w[i], r.i)); });}
    case 0x24: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_sub4_f4(s, broadcast_mul(r.q));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::sub(s.w[i], r.q); });}
    case 0x25: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_sub4_f4(acc, exact_mul4_f4(s, broadcast_mul(r.q)));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::sub(acc.w[i], fp::mul(s.w[i], r.q)); });}
    case 0x26: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_sub4_f4(s, broadcast_mul(r.i));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::sub(s.w[i], r.i); });}
    case 0x27: {if(__builtin_popcount(dest)>=2 && fs!=0){const Reg128 packed=exact_sub4_f4(acc, exact_mul4_f4(s, broadcast_mul(r.i)));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::sub(acc.w[i], fp::mul(s.w[i], r.i)); });}
    case 0x28: {if(__builtin_popcount(dest)>=2 && fs!=0 && ft!=0){const Reg128 packed=exact_add4_f4(s, t);return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::add(s.w[i], t.w[i]); });}
    case 0x29: {if(__builtin_popcount(dest)>=2 && fs!=0 && ft!=0){const Reg128 packed=exact_add4_f4(acc, exact_mul4_f4(s, t));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::add(acc.w[i], fp::mul(s.w[i], t.w[i])); });}
    case 0x2A: {if(__builtin_popcount(dest)>=2 && fs!=0 && ft!=0){const Reg128 packed=exact_mul4_f4(s, t);return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::mul(s.w[i], t.w[i]); });}
    case 0x2C: {if(__builtin_popcount(dest)>=2 && fs!=0 && ft!=0){const Reg128 packed=exact_sub4_f4(s, t);return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::sub(s.w[i], t.w[i]); });}
    case 0x2D: {if(__builtin_popcount(dest)>=2 && fs!=0 && ft!=0){const Reg128 packed=exact_sub4_f4(acc, exact_mul4_f4(s, t));return lanes(kAcc, dest, true, [&](int i) { return packed.w[i]; }); }return lanes(kAcc, dest, true, [&](int i) { return fp::sub(acc.w[i], fp::mul(s.w[i], t.w[i])); });}
    case 0x2E: {
        UpperOut o;
        o.target = kAcc;
        o.dest = 0xEu;
        o.flags = true;
        o.value.w[0] = fp::mul(s.w[1], t.w[2]);
        o.value.w[1] = fp::mul(s.w[2], t.w[0]);
        o.value.w[2] = fp::mul(s.w[0], t.w[1]);
        return o;
    }
    default: return UpperOut{};
    }
}
static inline __attribute__((always_inline)) void lower_aot_f4(Unit &u, std::uint32_t w, std::uint32_t pc, std::uint32_t &npc, bool &branch) {
    Vu0Regs &r = *u.regs;
    const unsigned dest = (w >> 21) & 15u, it = (w >> 16) & 15u, is = (w >> 11) & 15u, id = (w >> 6) & 15u;
    const std::uint32_t ft = (w >> 16) & 31u, fs = (w >> 11) & 31u;
    const std::int32_t imm11 = static_cast<std::int32_t>(w << 21) >> 21;
    const auto clip_flags = [&]() { return u.pipe ? u.pipe->clip() : r.clip; };
    const auto status_flags = [&]() { return u.pipe ? u.pipe->status() : r.status; };
    const auto mac_flags_now = [&]() { return u.pipe ? u.pipe->mac() : r.mac; };
    const auto branch_to = [&](std::uint32_t target) {
        npc = target & u.code_mask;
        branch = true;
    };
    const auto bvi = [&](unsigned k) -> std::uint16_t { return u.branch_vi ? u.branch_vi[k] : r.vi[k]; };
    if ((w >> 25) == 0x40u) {
        const unsigned funct = w & 63u;
        if (funct < 0x3C) {
            switch (funct) {
            case 0x30: store_vi(r, id, r.vi[is] + r.vi[it]); break;
            case 0x31: store_vi(r, id, r.vi[is] - r.vi[it]); break;
            case 0x32: store_vi(r, it, r.vi[is] + static_cast<std::uint32_t>(static_cast<std::int32_t>(((w >> 6) & 31u) << 27) >> 27)); break;
            case 0x34: store_vi(r, id, r.vi[is] & r.vi[it]); break;
            case 0x35: store_vi(r, id, r.vi[is] | r.vi[it]); break;
            default:
                if (g_reported++ < 32) std::fprintf(stderr, "[vu] lower op 0x%08X at 0x%04X\n", w, pc);
                break;
            }
            return;
        }
        const unsigned index = ((w >> 6) & 31u) * 4u + (funct & 3u);
        const unsigned fsf = (w >> 21) & 3u, ftf = (w >> 23) & 3u;
        switch (index) {
        case 0x30: if (ft) for (int i = 0; i < 4; ++i) if (dest & (8u >> i)) r.vf[ft].w[i] = r.vf[fs].w[i]; break;
        case 0x31: if (ft) { const Reg128 s = r.vf[fs]; for (int i = 0; i < 4; ++i) if (dest & (8u >> i)) r.vf[ft].w[i] = s.w[(i + 1) & 3]; } break;
        case 0x34: {
            const std::uint8_t *q = qword(u, r.vi[is]);
            if (ft) for (int i = 0; i < 4; ++i) if (dest & (8u >> i)) std::memcpy(&r.vf[ft].w[i], q + i * 4, 4);
            store_vi(r, is, r.vi[is] + 1u);
            break;
        }
        case 0x35: {
            std::uint8_t *q = qword(u, r.vi[it]);
            for (int i = 0; i < 4; ++i) if (dest & (8u >> i)) std::memcpy(q + i * 4, &r.vf[fs].w[i], 4);
            store_vi(r, it, r.vi[it] + 1u);
            break;
        }
        case 0x36: {
            store_vi(r, is, r.vi[is] - 1u);
            const std::uint8_t *q = qword(u, r.vi[is]);
            if (ft) for (int i = 0; i < 4; ++i) if (dest & (8u >> i)) std::memcpy(&r.vf[ft].w[i], q + i * 4, 4);
            break;
        }
        case 0x37: {
            store_vi(r, it, r.vi[it] - 1u);
            std::uint8_t *q = qword(u, r.vi[it]);
            for (int i = 0; i < 4; ++i) if (dest & (8u >> i)) std::memcpy(q + i * 4, &r.vf[fs].w[i], 4);
            break;
        }
        case 0x38: {
            const std::uint32_t before = u.pipe ? u.pipe->begin_q(r) : r.q;
            vu::div(r, r.vf[fs].w[fsf], r.vf[ft].w[ftf]);
            if (u.pipe) u.pipe->end_q(r, before, q_delay_of(u, pc, 7));
            break;
        }
        case 0x39: {
            const std::uint32_t before = u.pipe ? u.pipe->begin_q(r) : r.q;
            vu::sqrt(r, r.vf[ft].w[ftf]);
            if (u.pipe) u.pipe->end_q(r, before, q_delay_of(u, pc, 7));
            break;
        }
        case 0x3A: {
            const std::uint32_t before = u.pipe ? u.pipe->begin_q(r) : r.q;
            vu::rsqrt(r, r.vf[fs].w[fsf], r.vf[ft].w[ftf]);
            if (u.pipe) u.pipe->end_q(r, before, q_delay_of(u, pc, 13));
            break;
        }
        case 0x3B: if (u.pipe) u.pipe->flush_q(r); break;
        case 0x3C: store_vi(r, it, r.vf[fs].w[fsf]); break;
        case 0x3D: if (ft) { const std::uint32_t v = static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int16_t>(r.vi[is]))); for (int i = 0; i < 4; ++i) if (dest & (8u >> i)) r.vf[ft].w[i] = v; } break;
        case 0x3E: {
            const std::uint8_t *q = qword(u, r.vi[is]);
            for (int i = 0; i < 4; ++i)
                if (dest & (8u >> i)) {
                    std::uint16_t v;
                    std::memcpy(&v, q + i * 4, 2);
                    store_vi(r, it, v);
                    break;
                }
            break;
        }
        case 0x3F: {
            std::uint8_t *q = qword(u, r.vi[is]);
            const std::uint32_t v = r.vi[it];
            for (int i = 0; i < 4; ++i) if (dest & (8u >> i)) std::memcpy(q + i * 4, &v, 4);
            break;
        }
        case 0x40:
            r.r = vu::rand_next(r.r);
            if (ft) for (int i = 0; i < 4; ++i) if (dest & (8u >> i)) r.vf[ft].w[i] = r.r | fp::kOne;
            break;
        case 0x41: if (ft) for (int i = 0; i < 4; ++i) if (dest & (8u >> i)) r.vf[ft].w[i] = (r.r & 0x7FFFFFu) | fp::kOne; break;
        case 0x42: r.r = r.vf[fs].w[fsf] & 0x7FFFFFu; break;
        case 0x43: r.r = (r.r ^ r.vf[fs].w[fsf]) & 0x7FFFFFu; break;
        case 0x64: if (ft) for (int i = 0; i < 4; ++i) if (dest & (8u >> i)) r.vf[ft].w[i] = r.p; break;
        case 0x68: store_vi(r, it, g_top[u.n]); break;
        case 0x69: store_vi(r, it, g_itop[u.n]); break;
        case 0x6C: xgkick(u, r.vi[is]); break;
        case 0x70: case 0x71: case 0x72: case 0x73: { E02B_HOST;
            const float x = u2f(r.vf[fs].w[0]), y = u2f(r.vf[fs].w[1]), z = u2f(r.vf[fs].w[2]);
            const float sum = x * x + y * y + z * z;
            float p = sum;
            if (index == 0x71) p = sum != 0.0f ? 1.0f / sum : 3.4e38f;
            if (index == 0x72) p = std::sqrt(sum);
            if (index == 0x73) p = sum != 0.0f ? 1.0f / std::sqrt(sum) : 3.4e38f;
            r.p = f2u(p);
            break;
        }
        case 0x74: { E02B_HOST; r.p = f2u(std::atan2(u2f(r.vf[fs].w[1]), u2f(r.vf[fs].w[0]))); break;
 }
        case 0x75: { E02B_HOST; r.p = f2u(std::atan2(u2f(r.vf[fs].w[2]), u2f(r.vf[fs].w[0]))); break;
 }
        case 0x76: { E02B_HOST; r.p = f2u(u2f(r.vf[fs].w[0]) + u2f(r.vf[fs].w[1]) + u2f(r.vf[fs].w[2]) + u2f(r.vf[fs].w[3])); break;
 }
        case 0x78: { E02B_HOST; r.p = f2u(std::sqrt(std::fabs(u2f(r.vf[fs].w[fsf])))); break;
 }
        case 0x79: { E02B_HOST; const float v = std::sqrt(std::fabs(u2f(r.vf[fs].w[fsf]))); r.p = f2u(v != 0.0f ? 1.0f / v : 3.4e38f); break; }
        case 0x7A: { E02B_HOST; const float v = u2f(r.vf[fs].w[fsf]); r.p = f2u(v != 0.0f ? 1.0f / v : 3.4e38f); break; }
        case 0x7B: break;
        case 0x7C: { E02B_HOST; r.p = f2u(std::sin(u2f(r.vf[fs].w[fsf]))); break;
 }
        case 0x7D: { E02B_HOST; r.p = f2u(std::atan(u2f(r.vf[fs].w[fsf]))); break;
 }
        case 0x7E: { E02B_HOST; r.p = f2u(std::exp(-u2f(r.vf[fs].w[fsf]))); break;
 }
        default:
            if (g_reported++ < 32) std::fprintf(stderr, "[vu] lower special 0x%X (0x%08X) at 0x%04X\n", index, w, pc);
            break;
        }
        return;
    }
    const std::uint32_t target = pc + 8u + static_cast<std::uint32_t>(imm11) * 8u;
    switch (w >> 25) {
    case 0x00: {
        const std::uint8_t *q = qword(u, r.vi[is] + static_cast<std::uint32_t>(imm11));
        if (ft) for (int i = 0; i < 4; ++i) if (dest & (8u >> i)) std::memcpy(&r.vf[ft].w[i], q + i * 4, 4);
        break;
    }
    case 0x01: {
        std::uint8_t *q = qword(u, r.vi[it] + static_cast<std::uint32_t>(imm11));
        for (int i = 0; i < 4; ++i) if (dest & (8u >> i)) std::memcpy(q + i * 4, &r.vf[fs].w[i], 4);
        break;
    }
    case 0x04: {
        const std::uint8_t *q = qword(u, r.vi[is] + static_cast<std::uint32_t>(imm11));
        for (int i = 0; i < 4; ++i)
            if (dest & (8u >> i)) {
                std::uint16_t v;
                std::memcpy(&v, q + i * 4, 2);
                store_vi(r, it, v);
                break;
            }
        break;
    }
    case 0x05: {
        std::uint8_t *q = qword(u, r.vi[is] + static_cast<std::uint32_t>(imm11));
        const std::uint32_t v = r.vi[it];
        for (int i = 0; i < 4; ++i) if (dest & (8u >> i)) std::memcpy(q + i * 4, &v, 4);
        break;
    }
    case 0x08: store_vi(r, it, r.vi[is] + (((w >> 10) & 0x7800u) | (w & 0x7FFu))); break;
    case 0x09: store_vi(r, it, r.vi[is] - (((w >> 10) & 0x7800u) | (w & 0x7FFu))); break;
    case 0x10: store_vi(r, 1, (clip_flags() & 0xFFFFFFu) == (w & 0xFFFFFFu) ? 1u : 0u); break;
    case 0x11:
        r.clip = w & 0xFFFFFFu;
        if (u.pipe) u.pipe->set_clip(r.clip, u.pipe->now() - 4u);
        break;
    case 0x12: store_vi(r, 1, (clip_flags() & w & 0xFFFFFFu) ? 1u : 0u); break;
    case 0x13: store_vi(r, 1, ((clip_flags() | w) & 0xFFFFFFu) == 0xFFFFFFu ? 1u : 0u); break;
    case 0x14: store_vi(r, it, (status_flags() & 0xFFFu) == ((((w >> 10) & 0x800u) | (w & 0x7FFu))) ? 1u : 0u); break;
    case 0x15:
        if (u.pipe) {
            u.fsset = static_cast<std::int32_t>((((w >> 10) & 0x800u) | (w & 0x7FFu)) & 0xFC0u);
            break;
        }
        r.status = (status_flags() & 0x3Fu) | ((((w >> 10) & 0x800u) | (w & 0x7FFu)) & 0xFC0u);
        break;
    case 0x16: store_vi(r, it, status_flags() & (((w >> 10) & 0x800u) | (w & 0x7FFu))); break;
    case 0x17: store_vi(r, it, (status_flags() & 0xFFFu) | (((w >> 10) & 0x800u) | (w & 0x7FFu))); break;
    case 0x18: store_vi(r, it, (mac_flags_now() & 0xFFFFu) == r.vi[is] ? 1u : 0u); break;
    case 0x1A: store_vi(r, it, mac_flags_now() & r.vi[is]); break;
    case 0x1B: store_vi(r, it, (mac_flags_now() & 0xFFFFu) | r.vi[is]); break;
    case 0x1C: store_vi(r, it, clip_flags() & 0xFFFu); break;
    case 0x20: branch_to(target); break;
    case 0x21: store_vi(r, it, (pc + 16u) / 8u); branch_to(target); break;
    case 0x24: branch_to(static_cast<std::uint32_t>(r.vi[is]) * 8u); break;
    case 0x25: { const std::uint32_t t = static_cast<std::uint32_t>(r.vi[is]) * 8u; store_vi(r, it, (pc + 16u) / 8u); branch_to(t); break; }
    case 0x28: if (bvi(is) == bvi(it)) branch_to(target); break;
    case 0x29: if (bvi(is) != bvi(it)) branch_to(target); break;
    case 0x2C: if (static_cast<std::int16_t>(bvi(is)) < 0) branch_to(target); break;
    case 0x2D: if (static_cast<std::int16_t>(bvi(is)) > 0) branch_to(target); break;
    case 0x2E: if (static_cast<std::int16_t>(bvi(is)) <= 0) branch_to(target); break;
    case 0x2F: if (static_cast<std::int16_t>(bvi(is)) >= 0) branch_to(target); break;
    default:
        if (g_reported++ < 32) std::fprintf(stderr, "[vu] lower 0x%08X at 0x%04X\n", w, pc);
        break;
    }
}