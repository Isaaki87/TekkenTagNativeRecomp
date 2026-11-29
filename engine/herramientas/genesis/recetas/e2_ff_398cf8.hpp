// GENESIS (variante de laboratorio de la cabecera de fase 33): las 22 palabras guest literales se sustituyen por una verificacion SHA-256
// del rango guest (resumenes publicables, sin codigo del juego) y una copia en tiempo de ejecucion de la RAM del usuario ya verificada.
// Semantica de code_matches() identica a la original (salvo colision SHA-256).
// Phase33 — experimental E2: exact fast-forward of the frame-wait loop L_00398CF8 (unit_0016): one iteration costs 12 budget units
// (loop call + pseudo-random leaf + flag test); n iterations advance the guest LCG x -> 5x+1 n times and leave the flag/link registers as the loop would.
// Derived literally from the phase32 prototype (work/phase32-e2-ff/e2_ff.hpp): same activation conditions,
// same arithmetic, same preempt point. Included ONLY when PS2_EE_E2_FASTFORWARD=1 (default OFF).
// PS2_EE_E2_STATS=1 adds counters; it is used only by diagnostic/harness builds, never by the measured binary.
//
#pragma once
#include <climits>
#include <cstdint>
#include <cstring>
#include "ps2/memory.hpp"

namespace e2ff {

// Guest ranges 0x398CE8..0x398D1F (56 B) and 0x35C678..0x35C697 (32 B), verified by SHA-256 (no literal guest words).
inline constexpr std::uint32_t kLoopBase = 0x00398CE8u;
inline constexpr std::uint32_t kLoopBytes = 56u;
inline constexpr std::uint32_t kLeafBase = 0x0035C678u;
inline constexpr std::uint32_t kLeafBytes = 32u;

// SHA-256 minimo (FIPS 180-4) para la verificacion de identidad del codigo guest.
struct Sha256 { std::uint8_t d[32]; };
inline Sha256 sha256(const std::uint8_t *p, std::size_t n) {
    static constexpr std::uint32_t K[64] = {0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    std::uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    const auto ror = [](std::uint32_t x, int r) { return (x >> r) | (x << (32 - r)); };
    std::uint8_t buf[128] = {}; const std::size_t blocks = (n + 9 + 63) / 64; std::memcpy(buf, p, n); buf[n] = 0x80;
    const std::uint64_t bits = static_cast<std::uint64_t>(n) * 8u; for (int i = 0; i < 8; ++i) buf[blocks * 64 - 1 - i] = static_cast<std::uint8_t>(bits >> (8 * i));
    for (std::size_t blk = 0; blk < blocks; ++blk) {
        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i) w[i] = (std::uint32_t(buf[blk * 64 + 4 * i]) << 24) | (std::uint32_t(buf[blk * 64 + 4 * i + 1]) << 16) | (std::uint32_t(buf[blk * 64 + 4 * i + 2]) << 8) | buf[blk * 64 + 4 * i + 3];
        for (int i = 16; i < 64; ++i) w[i] = w[i - 16] + (ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3)) + w[i - 7] + (ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10));
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t t1 = hh + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
            const std::uint32_t t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    Sha256 r; for (int i = 0; i < 8; ++i) for (int j = 0; j < 4; ++j) r.d[4 * i + j] = static_cast<std::uint8_t>(h[i] >> (24 - 8 * j)); return r;
}
inline constexpr std::uint8_t kLoopSha256[32] = {0x2aU, 0x77U, 0xb7U, 0xb5U, 0xbfU, 0x82U, 0x04U, 0x25U, 0x4eU, 0xd4U, 0x55U, 0x04U, 0xbeU, 0x61U, 0x8eU, 0xcaU, 0x03U, 0xd2U, 0x23U, 0xf9U, 0x95U, 0x55U, 0xe9U, 0x6aU, 0x1cU, 0xa9U, 0x62U, 0x2fU, 0x91U, 0x05U, 0x79U, 0xf0U};
inline constexpr std::uint8_t kLeafSha256[32] = {0x53U, 0x25U, 0x78U, 0x4dU, 0xd5U, 0xc2U, 0x7cU, 0x62U, 0xebU, 0xc3U, 0x14U, 0x9dU, 0x67U, 0xa0U, 0xf4U, 0x14U, 0x0bU, 0x32U, 0x3dU, 0xa7U, 0xcfU, 0x9eU, 0xbbU, 0x3cU, 0xadU, 0x51U, 0x41U, 0x13U, 0x4cU, 0xafU, 0xc2U, 0x4eU};
struct Verified { bool ok = false; std::uint8_t loop[kLoopBytes], leaf[kLeafBytes]; };
inline Verified &verified() { static Verified v; return v; }
inline constexpr std::uint32_t kLoopPc = 0x00398CF8u, kLinkPc = 0x00398D00u;
inline constexpr std::uint32_t kFlagOffset = 25728u, kRngOffset = 26044u;
inline constexpr std::int32_t kCostPerIteration = 12;

enum Reason : unsigned { kFast, kWatch, kDepth, kAddress, kPadTrace, kCode, kBudget, kFlagExit, kReasons };
enum Slice : unsigned { kSliceContinue, kSliceUnwind, kSliceOriginal };

#if defined(PS2_EE_E2_STATS) && PS2_EE_E2_STATS
struct Stats { std::uint64_t slices = 0, iterations = 0, reason[kReasons] = {}; };
Stats &stats();                                    // defined by the diagnostic translation unit
#define PS2_E2_STAT(x) (x)
#else
#define PS2_E2_STAT(x) ((void)0)
#endif

struct Affine { std::uint32_t a, b; };             // x -> a*x + b (mod 2^32), uint64_t arithmetic truncated: no UB
inline Affine compose(Affine f, Affine g) {
    return {static_cast<std::uint32_t>(static_cast<std::uint64_t>(f.a) * g.a),
            static_cast<std::uint32_t>(static_cast<std::uint64_t>(f.a) * g.b + f.b)};
}
inline std::uint32_t lcg_advance(std::uint32_t x, std::uint64_t n) {
    Affine r{1u, 0u}, p{5u, 1u};
    while (n) {
        if (n & 1u) r = compose(p, r);
        p = compose(p, p);
        n >>= 1;
    }
    return static_cast<std::uint32_t>(static_cast<std::uint64_t>(r.a) * x + r.b);
}
inline bool padtraced(std::uint32_t a) {
    const std::uint32_t p = a & 0x1FFFFFFFu;
    return p + 3u >= 0x008BC780u && p < 0x008BC880u;
}
inline bool code_matches() {
    Verified &v = verified();
    if (v.ok) return std::memcmp(ps2::g_ram + kLoopBase, v.loop, kLoopBytes) == 0 && std::memcmp(ps2::g_ram + kLeafBase, v.leaf, kLeafBytes) == 0;
    const Sha256 a = sha256(ps2::g_ram + kLoopBase, kLoopBytes), b = sha256(ps2::g_ram + kLeafBase, kLeafBytes);
    if (std::memcmp(a.d, kLoopSha256, 32) != 0 || std::memcmp(b.d, kLeafSha256, 32) != 0) return false;
    std::memcpy(v.loop, ps2::g_ram + kLoopBase, kLoopBytes); std::memcpy(v.leaf, ps2::g_ram + kLeafBase, kLeafBytes); v.ok = true; return true;
}
inline Reason eligible(const ps2::Cpu &c, std::uint32_t depth) {
    if (ps2::g_watch_on) return kWatch;
    if (depth >= ps2::kMaxDepth) return kDepth;
    const std::uint32_t gp = c.r[28].w[0], flag = gp - kFlagOffset, rng = gp - kRngOffset;
    if (flag > ps2::kRamSize - 4u || rng > ps2::kRamSize - 4u) return kAddress;
    if (ps2::g_pad_readtrace && (padtraced(flag) || padtraced(rng))) return kPadTrace;
    if (c.budget < INT_MIN + kCostPerIteration) return kBudget;
    if (!code_matches()) return kCode;
    return kFast;
}

// One preempt slice of the loop, entered at L_00398CF8. kSliceOriginal: run the original code from here on.
inline Slice slice(ps2::Cpu &c, std::uint32_t depth) {
    Reason why = eligible(c, depth);
    std::uint32_t flagv = 0;
    if (why == kFast) {
        std::memcpy(&flagv, ps2::g_ram + (c.r[28].w[0] - kFlagOffset), 4);
        const std::uint64_t r3 = static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(flagv)));
        if (r3 != c.r[16].d[0]) why = kFlagExit;
    }
    PS2_E2_STAT(++stats().reason[why]);
    if (why != kFast) return kSliceOriginal;
    const std::uint32_t rng = c.r[28].w[0] - kRngOffset;
    const std::int32_t b = c.budget;
    const std::uint32_t n = b >= 0 ? static_cast<std::uint32_t>(b) / 12u + 1u : 1u;
    std::uint32_t x;
    std::memcpy(&x, ps2::g_ram + rng, 4);
    ps2::st32(rng, lcg_advance(x, n));
    c.r[2].sd[0] = static_cast<std::int32_t>(0x10000000u);
    c.r[3].sd[0] = static_cast<std::int32_t>(flagv);
    c.r[31].sd[0] = static_cast<std::int32_t>(kLinkPc);
    c.pc = kLinkPc;
    c.budget = static_cast<std::int32_t>(static_cast<std::int64_t>(b) - static_cast<std::int64_t>(kCostPerIteration) * n);
    PS2_E2_STAT((stats().iterations += n, ++stats().slices));
    return ps2::preempt(c) ? kSliceUnwind : kSliceContinue;
}

}  // namespace e2ff
