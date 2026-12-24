#include "ps2/cost.hpp"
#include "gpu.hpp"
#include "d3d11.hpp"
#include "salida.hpp"
#include "salida_wgsl.hpp"
#include "ps2/system.hpp"
#include "ps2/video.hpp"
namespace ps2 { extern bool g_horplus; }

#include <webgpu/webgpu.h>
#ifndef __EMSCRIPTEN__
#include <webgpu/wgpu.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <unordered_map>
#ifdef O1B_TIMING
#include <intrin.h>
#endif

extern const char kGsShader[];
extern const char kBlitShader[];

namespace ps2::gs {
void swizzle_tables(std::vector<std::uint32_t> &out);
}

namespace ps2::gs::gpu {

void init_options();  // shared WebGPU / Direct3D 11 option parsing (defined after init)

namespace {

enum Pipeline { kUpload, kCopyRead, kCopyWrite, kLoadClut, kDisplay, kRaster, kResolve, kSnapshot, kDecode, kPipelines };
const char *const kEntryPoints[kPipelines] = {"upload", "copy_read", "copy_write", "load_clut", "display", "raster", "resolve", "snapshot", "decode"};

constexpr std::uint32_t kParamStride = 256;
constexpr std::uint32_t kClutSlots = 2048;
constexpr std::uint32_t kClutEntries = 512;
constexpr std::uint32_t kPrimWords = 28;
constexpr std::uint32_t kSetupWords = 25;
constexpr std::uint32_t kDecodedWords = 4u << 20;
constexpr std::uint32_t kDecodePrims = 64;

Mode g_mode = Mode::off;
// Silicio F5: native Direct3D 11 backend (PS2_BACKEND=d3d11). Same command stream; only the device layer differs.
#ifdef PS2_HAS_D3D11
bool g_dx = false;
#else
constexpr bool g_dx = false;
#endif
std::uint64_t g_dispatches[kPipelines] = {}, g_submits = 0;

WGPUInstance g_instance = nullptr;
WGPUAdapter g_adapter = nullptr;
WGPUSurface g_surface = nullptr;
WGPUTextureFormat g_surface_format = WGPUTextureFormat_Undefined;
WGPUPresentMode g_present_mode = WGPUPresentMode_Fifo;
std::uint32_t g_surface_width = 0, g_surface_height = 0;
WGPURenderPipeline g_blit = nullptr;
WGPUBindGroup g_blit_group = nullptr;
WGPUBuffer g_blit_params = nullptr;
std::uint32_t g_field = 0, g_last_width = 0, g_last_height = 0;
// C1: field-mode presentation. PS2_C1_FIELDS=off (F12 line doubling) | mezcla (default: each field at its parity + existing 50% mix
// with the previous field) | paridad (own lines from the current field, other lines from the previous field, no mix).
std::uint32_t g_c1_odd = 0;
std::uint32_t c1_mode() { static const std::uint32_t m = [] { const char *e = std::getenv("PS2_C1_FIELDS"); if (e && std::strcmp(e, "off") == 0) return 0u; if (e && std::strcmp(e, "paridad") == 0) return 2u; return 1u; }(); return m; }
std::uint32_t c1_invert() { static const std::uint32_t v = std::getenv("PS2_C1_INVERT") ? 1u : 0u; return v; }
std::uint32_t c1_param(bool halved, bool weave_ok) { if (!halved) return 0u; const std::uint32_t m = c1_mode(); if (m == 0u) return 1u; const std::uint32_t p = (g_c1_odd ^ c1_invert()) & 1u; return (m == 2u && weave_ok ? 4u : 2u) + p; }
bool g_have_previous = false;
std::uint32_t g_sx = 1, g_sy = 1;  // F4: muestras por pixel GS en X e Y
std::uint32_t g_scale = 1, g_copy_words = 1u << 20, g_field_words = 1u << 19;

std::uint32_t field_base(std::uint32_t field) { return g_copy_words + (field & 1u) * g_field_words; }

bool g_timestamps = false;
WGPUQuerySet g_queries = nullptr;
WGPUBuffer g_query_resolve = nullptr, g_query_read = nullptr;
bool g_query_pending = false, g_query_ready = false;
std::uint64_t g_measured_ns = 0, g_measured = 0, g_total_passes = 0;
WGPUDevice g_device = nullptr;
WGPUQueue g_queue = nullptr;
WGPUBuffer g_vram = nullptr, g_tables = nullptr, g_params = nullptr, g_data = nullptr, g_clut = nullptr, g_scratch = nullptr, g_readback = nullptr, g_decoded = nullptr;
std::uint32_t g_decoded_used = 0;
bool g_rendered[512] = {};
bool g_decode = true;
std::uint64_t g_params_size = 0, g_data_size = 0;
WGPUBindGroupLayout g_layout = nullptr;
WGPUPipelineLayout g_pipeline_layout = nullptr;
WGPUBindGroup g_group = nullptr;
WGPUComputePipeline g_pipelines[kPipelines] = {};

struct Command {
    Pipeline pipeline;
    std::uint32_t x, y;
    std::uint32_t param;
    std::uint32_t z = 1;  // G3-O1C: >1 only for decode_batch
};

struct CommandInfo {
    std::size_t index;
    std::uint32_t values[8];
};
std::vector<CommandInfo> g_command_info;
std::FILE *g_profile_out = nullptr;
std::uint64_t g_profile_from = 0, g_profile_to = 0;
WGPUQuerySet g_profile_queries = nullptr;
WGPUBuffer g_profile_resolve = nullptr, g_profile_read = nullptr;

std::vector<Command> g_commands;
std::vector<std::array<std::uint32_t, kParamStride / 4>> g_param_records;
struct Arena {
    std::unique_ptr<std::uint32_t[]> words;
    std::size_t used = 0, capacity = 0;

    std::uint32_t *grow(std::size_t count) {
        if (used + count > capacity) {
            std::size_t next = std::max<std::size_t>(capacity * 2, 1u << 20);
            while (next < used + count) next *= 2;
            auto bigger = std::make_unique_for_overwrite<std::uint32_t[]>(next);
            if (used) std::memcpy(bigger.get(), words.get(), used * 4);
            words = std::move(bigger);
            capacity = next;
        }
        std::uint32_t *at = words.get() + used;
        used += count;
        return at;
    }
    std::size_t size() const { return used; }
    bool empty() const { return !used; }
    void clear() { used = 0; }
    std::uint32_t *data() { return words.get(); }
    std::uint32_t &operator[](std::size_t i) { return words[i]; }
} g_arena;
std::uint32_t g_clut_slot = 0, g_clut_loads = 0, g_texflushes = 0;
// G2 O1a: immutable selector; no retained cache across emit_pre/submit.
bool g_o1a = false;
std::uint64_t g_o1a_seen = 0, g_o1a_skipped = 0;
FILE *g_o1a_audit = nullptr;
std::uint64_t g_o1a_audit_frame = ~0ull, g_o1a_audit_count = 1, g_o1a_draw = 0;
struct O1aBinding { std::uint64_t draw; std::uint32_t slot; };
std::vector<O1aBinding> g_o1a_bindings;
void o1a_audit_submit();
// G3-O1C: experimental decode batching, PS2_GPU_DECODE_BATCH=on. OFF never builds the extra module or pipeline and
// emits exactly the G2-O1a command stream. Descriptors live in the per-submit arena (same buffer, bind group and
// lifetime as the setups they point to): no new binding, no extra storage buffer, no queue write of its own.
bool g_dbatch = false;
WGPUComputePipeline g_decode_batch = nullptr;
constexpr std::uint32_t kDecodeBatchMax = 64, kDecodeBatchWords = 1024;
std::uint64_t g_db_decodes = 0, g_db_jobs = 0, g_db_batches = 0, g_db_single = 0, g_db_rej_words = 0, g_db_rej_format = 0,
              g_db_rej_overlap = 0, g_db_desc_words = 0;
inline WGPUComputePipeline pipeline_for(const Command &c) { return c.z > 1 ? g_decode_batch : g_pipelines[c.pipeline]; }
const char kDecodeBatchWgsl[] = R"WGSL(
// G3-O1C experimental entry, appended to the unchanged original shader only when PS2_GPU_DECODE_BATCH=on.
// prm(0) = arena offset of n descriptors {setup_offset, destination, words, 0}; prm(1) = n; workgroup z = job.
@compute @workgroup_size(64)
fn decode_batch(@builtin(global_invocation_id) gid: vec3<u32>) {
    if (gid.z >= prm(1u)) {
        return;
    }
    let j = prm(0u) + gid.z * 4u;
    let i = gid.x + gid.y * 64u * 1024u;
    if (i >= data[j + 2u]) {
        return;
    }
    let s = load_setup(data[j]);
    let x = i & ((1u << s.tw) - 1u);
    let y = i >> s.tw;
    decoded[data[j + 1u] + i] = convert(s, load_at(addr(s.tf, x, y), 0u));
}
)WGSL";
#ifdef O1C_AUDIT
FILE *g_o1c_audit = nullptr;
std::uint64_t g_o1c_from = ~0ull, g_o1c_count = 0, g_o1c_bytes = 0, g_o1c_records = 0, g_o1c_last_frame = ~0ull;
std::uint32_t g_o1c_in_frame = 0;
bool g_o1c_truncated = false;
#endif
void o1c_audit_decoded(std::uint32_t used);

struct Image {
    bool active = false;
    std::uint32_t dbp = 0, dbw = 0, dpsm = 0, dsax = 0, dsay = 0, rrw = 0, total = 0, done = 0, bpp = 32, lead_bits = 0, id = 0;
    std::vector<std::uint8_t> pending;
} g_image;
std::uint32_t g_image_ids = 0;

struct Range {
    std::uint64_t lo = ~0ull, hi = 0;
    bool overlaps(std::uint64_t a, std::uint64_t b) const { return lo < b && a < hi; }
    void add(std::uint64_t a, std::uint64_t b) {
        lo = std::min(lo, a);
        hi = std::max(hi, b);
    }
};

struct Batch {
    std::vector<std::uint32_t> prims;
    std::vector<std::uint32_t> setups;
    std::vector<std::uint32_t> boxes;
    std::uint64_t key = ~0ull;
    int minx = 1 << 30, miny = 1 << 30, maxx = -1, maxy = -1;
    std::uint32_t fbp = 0, fbw = 0, fpsm = 0, zbp = 0, zpsm = 0;
    bool zte = false, zwrite = false;
    std::uint32_t texflushes = 0;
    int rx0 = 0, ry0 = 0, rx1 = -2, ry1 = -2;
    Range fb_range, z_range;
} g_batch;

struct SetupCache {
    std::uint32_t generation = ~0u, clut = ~0u;
    std::uint64_t attr = ~0ull;
    std::uint32_t setup[kSetupWords] = {};
    std::uint32_t flags = 0;
    std::uint64_t key = 0;
    Range tex;
} g_setup_cache;

struct PreOp {
    bool clut = false;
    std::uint32_t rec[12] = {};
    Range range;
    std::uint32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0, image = 0;
};

// ============ G4-O1b: exact CLUT palette reuse by full content provenance (PS2_GPU_CLUT_O1B=on) ============
// CPU-only model; the GPU shader is unchanged. Every slot = 32 segments x 16 entries and each segment stores the id of
// the exact provenance class that wrote it. A class is (rec[2..9], version of the VRAM pages the load reads), interned
// with a full-key comparison; ids come from one 64-bit monotonic counter and are never reused, so equal ids <=> equal
// class (no hash is ever trusted). Inherited segments are copied from the source slot exactly like load_clut copies its
// 512 entries, so two slots with the same 32 ids hold the same 512 entries. Only CSM1 (4 and 8 bit) is reused; CSM2
// takes the original path and its destination gets fresh (never matching) ids. Reuse is limited to slots alive in the
// current submit; the ring allocation pointer is decoupled from the current slot and never lands on a slot the
// current submit references.
bool g_o1b = false;
constexpr std::uint32_t kO1bMaxWays = 64, kO1bSegs = 32, kO1bClassCap = 1u << 14;
std::uint32_t g_o1b_ways = 32, g_clut_alloc = 0;
std::uint64_t g_o1b_epoch = 1, g_o1b_page[512] = {}, g_o1b_next_id = 1;
std::vector<std::uint64_t> g_o1b_prov;
std::vector<std::uint64_t> g_o1b_hlo, g_o1b_hhi;   // per slot: XOR of rotl(m(id_i), i) over segments 0..15 / 16..31 (filter only)
struct O1bWay { std::uint64_t hash, last; std::uint32_t slot; };
O1bWay g_o1b_way[kO1bMaxWays];
std::uint32_t g_o1b_nways = 0;
std::uint64_t g_o1b_tick = 0;   // 64-bit LRU clock (replacement choice only; never affects exactness)
std::uint64_t g_o1b_ref[kClutSlots / 64] = {};
struct O1bClass { std::uint32_t p[8]; std::uint64_t sig, id; };
std::vector<O1bClass> g_o1b_cls;
std::uint32_t g_o1b_cls_used = 0;
struct O1bStats {
    std::uint64_t seen = 0, hits = 0, hits_current = 0, misses = 0, csm2 = 0, skip_current = 0, hazard = 0, class_resets = 0, invalidations = 0,
                  miss_inherit = 0, touches = 0, dist[12] = {};
} g_o1bs;
std::uint64_t g_dec_cap_rejects = 0, g_dec_jobs = 0;
#ifdef O1B_TIMING
std::uint64_t g_o1b_tsc[6] = {};   // version+class, provenance, search, insert, touch, total-block
double g_o1b_tsc_per_ns = 0.0;
#endif
void emit_all();
void submit(WGPUTextureView present_view);
inline std::uint64_t o1b_mix(std::uint64_t h, std::uint64_t v) { h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2); h *= 0xFF51AFD7ED558CCDull; return h ^ (h >> 31); }
inline std::uint64_t o1b_fresh() { return g_o1b_next_id++; }
inline void o1b_ref(std::uint32_t s) { g_o1b_ref[s >> 6] |= 1ull << (s & 63u); }
inline bool o1b_is_ref(std::uint32_t s) { return (g_o1b_ref[s >> 6] >> (s & 63u)) & 1u; }
inline std::uint64_t o1b_m(std::uint64_t id) { return o1b_mix(0x9E3779B97F4A7C15ull, id); }
inline std::uint64_t o1b_rot(std::uint64_t v, std::uint32_t i) { return i ? (v << i) | (v >> (64u - i)) : v; }
void o1b_rehash(std::uint32_t slot) {
    const std::uint64_t *p = &g_o1b_prov[static_cast<std::size_t>(slot) * kO1bSegs];
    std::uint64_t lo = 0, hi = 0;
    for (std::uint32_t i = 0; i < 16; ++i) lo ^= o1b_rot(o1b_m(p[i]), i);
    for (std::uint32_t i = 16; i < 32; ++i) hi ^= o1b_rot(o1b_m(p[i]), i);
    g_o1b_hlo[slot] = lo; g_o1b_hhi[slot] = hi;
}
void o1b_cache_insert(std::uint32_t slot) {
    const std::uint64_t h = g_o1b_hlo[slot] ^ g_o1b_hhi[slot];
    std::uint32_t at = g_o1b_nways;
    if (at < g_o1b_ways) ++g_o1b_nways;
    else { at = 0; for (std::uint32_t i = 1; i < g_o1b_nways; ++i) if (g_o1b_way[i].last < g_o1b_way[at].last) at = i; }
    g_o1b_way[at] = {h, ++g_o1b_tick, slot};
}
void o1b_submit_reset() {
    if (!g_o1b) return;
    // Every submit is preceded by emit_all/flush_all: nothing pending references a slot except the current one.
    std::memset(g_o1b_ref, 0, sizeof g_o1b_ref);
    g_o1b_nways = 0;
    o1b_ref(g_clut_slot);
    o1b_cache_insert(g_clut_slot);
}
void o1b_touch(const Range &r) {
    if (!g_o1b || r.hi <= r.lo) return;
#ifdef O1B_TIMING
    const std::uint64_t t0 = __rdtsc();
#endif
    ++g_o1bs.touches;
    const std::uint64_t e = ++g_o1b_epoch;   // 64-bit, strictly increasing, never wraps in practice (checked below)
    int n = 0;
    for (std::uint64_t at = r.lo & ~8191ull; at < r.hi && n < 512; at += 8192, ++n) g_o1b_page[(at >> 13) & 511u] = e;
    if (g_o1b_epoch == ~0ull) g_o1b = false;   // unreachable safety net: disable instead of ever comparing wrapped versions
#ifdef O1B_TIMING
    g_o1b_tsc[4] += __rdtsc() - t0;
#endif
}
inline std::uint64_t o1b_sig(const Range &r) {
    std::uint64_t m = 0;
    int n = 0;
    for (std::uint64_t at = r.lo & ~8191ull; at < r.hi && n < 512; at += 8192, ++n) m = std::max(m, g_o1b_page[(at >> 13) & 511u]);
    return m;
}
std::uint64_t o1b_class(const std::uint32_t *p, std::uint64_t sig) {
    if (g_o1b_cls_used * 2 >= kO1bClassCap) {   // clearing only loses reuse: re-interned classes get fresh ids
        for (auto &c : g_o1b_cls) c.id = 0;
        g_o1b_cls_used = 0;
        ++g_o1bs.class_resets;
    }
    std::uint64_t h = o1b_mix(0xC7A55u, sig);
    for (int k = 0; k < 8; ++k) h = o1b_mix(h, p[k]);
    for (std::uint32_t i = static_cast<std::uint32_t>(h) & (kO1bClassCap - 1);; i = (i + 1) & (kO1bClassCap - 1)) {
        O1bClass &c = g_o1b_cls[i];
        if (!c.id) { std::memcpy(c.p, p, sizeof c.p); c.sig = sig; c.id = o1b_fresh(); ++g_o1b_cls_used; return c.id; }
        if (c.sig == sig && std::memcmp(c.p, p, sizeof c.p) == 0) return c.id;
    }
}
void o1b_invalidate_all() {
    if (!g_o1b) return;
    for (auto &x : g_o1b_prov) x = o1b_fresh();
    for (std::uint32_t sl = 0; sl < kClutSlots; ++sl) o1b_rehash(sl);
    const std::uint64_t e = ++g_o1b_epoch;
    for (auto &pg : g_o1b_page) pg = e;
    for (auto &c : g_o1b_cls) c.id = 0;
    g_o1b_cls_used = 0;
    ++g_o1bs.invalidations;
    o1b_submit_reset();
}
std::uint32_t o1b_next() {
    std::uint32_t d = (g_clut_alloc + 1) % kClutSlots;
    if (d == g_clut_slot) { d = (d + 1) % kClutSlots; ++g_o1bs.skip_current; }
    if (o1b_is_ref(d)) {   // never observed by construction (<= 2046 loads per submit); fall back to a submit boundary
        ++g_o1bs.hazard;
        emit_all();
        submit(nullptr);
        d = (g_clut_alloc + 1) % kClutSlots;
        if (d == g_clut_slot) d = (d + 1) % kClutSlots;
        if (o1b_is_ref(d)) std::abort();
    }
    return d;
}
#ifdef O1B_AUDIT
// Independent observer: real bytes read back from the GPU (CLUT slot of every draw, decoded texels of every decoded
// primitive), dictionary-compressed. It does not use the provenance model.
FILE *g_o1b_aud = nullptr;
std::uint64_t g_o1b_aud_from = ~0ull, g_o1b_aud_to = 0, g_o1b_dec_from = ~0ull, g_o1b_dec_to = 0, g_o1b_aud_draws = 0, g_o1b_aud_dec_bytes = 0;
struct O1bAudRec { std::uint32_t slot, dec, words; };
std::vector<O1bAudRec> g_o1b_aud_recs;
std::unordered_map<std::string, std::uint32_t> g_o1b_aud_pal, g_o1b_aud_tex;
bool g_o1b_aud_dec_cut = false;
#endif
void o1b_audit_submit(std::uint32_t used);

bool uploads_overlap(const PreOp &a, const PreOp &b) {
    if (a.image && a.image == b.image) return false;
    if (!a.range.overlaps(b.range.lo, b.range.hi)) return false;
    if (a.rec[0] != b.rec[0] || a.rec[1] != b.rec[1] || a.rec[2] != b.rec[2]) return true;
    return a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1;
}

// Uploads and CLUT loads run before the pending primitive batch unless they touch memory it reads or writes.
std::vector<PreOp> g_pre;
std::vector<Range> g_batch_reads;

int g_tiles_per_row = 128;
std::vector<std::uint32_t> g_tile_count(128 * 128), g_tile_fill(128 * 128);
std::vector<std::uint32_t> g_touched;

WGPUStringView view(const char *s) { return WGPUStringView{s, WGPU_STRLEN}; }

std::uint32_t bits_per_pixel(std::uint32_t psm) {
    switch (psm) {
    case PSMCT24: case PSMZ24: return 24;
    case PSMCT16: case PSMCT16S: case PSMZ16: case PSMZ16S: return 16;
    case PSMT8: case PSMT8H: return 8;
    case PSMT4: case PSMT4HL: case PSMT4HH: return 4;
    default: return 32;
    }
}

void page_size(std::uint32_t psm, std::uint32_t &pw, std::uint32_t &ph) {
    switch (psm) {
    case PSMCT16: case PSMCT16S: case PSMZ16: case PSMZ16S: pw = 64; ph = 64; break;
    case PSMT8: pw = 128; ph = 64; break;
    case PSMT4: pw = 128; ph = 128; break;
    default: pw = 64; ph = 32; break;
    }
}

Range region(std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, int x0, int y0, int x1, int y1) {
    std::uint32_t pw, ph;
    page_size(psm, pw, ph);
    const std::uint64_t per_row = std::max<std::uint32_t>(1, bw * 64 / pw);
    const auto page = [&](int x, int y) {
        return static_cast<std::uint64_t>(bp) * 256 + (static_cast<std::uint64_t>(std::max(x, 0)) / pw + static_cast<std::uint64_t>(std::max(y, 0)) / ph * per_row) * 8192;
    };
    Range r;
    r.add(std::min(page(x0, y0), static_cast<std::uint64_t>(bp) * 256), page(x1, y1) + 8192);
    return r;
}

std::uint32_t z_max(std::uint32_t psm) {
    switch (psm) {
    case PSMZ24: return 0xFFFFFFu;
    case PSMZ16: case PSMZ16S: return 0xFFFFu;
    default: return 0xFFFFFFFFu;
    }
}

std::uint32_t f2u(float f) {
    std::uint32_t v;
    std::memcpy(&v, &f, 4);
    return v;
}

std::uint32_t push_params(const std::initializer_list<std::uint32_t> values) {
    std::array<std::uint32_t, kParamStride / 4> record{};
    std::size_t i = 0;
    for (std::uint32_t v : values) record[i++] = v;
    g_param_records.push_back(record);
    return static_cast<std::uint32_t>(g_param_records.size() - 1);
}

void dispatch_linear(Pipeline p, std::uint32_t items, std::uint32_t param) {
    const std::uint32_t groups = (items + 63) / 64;
    if (!groups) return;
    g_commands.push_back({p, std::min(groups, 1024u), (groups + 1023) / 1024, param});
}

constexpr std::uint32_t kCacheWords = 4u << 20;
constexpr std::size_t kCacheMinBytes = 256;

struct CacheEntry {
    std::uint64_t key;
    std::uint32_t offset, words;
    std::size_t bytes;
    std::uint64_t used;
};

WGPUBuffer g_cache = nullptr;
std::vector<std::uint32_t> g_cache_copy;
std::deque<CacheEntry> g_cache_ring;
std::unordered_multimap<std::uint64_t, CacheEntry *> g_cache_index;
std::unordered_map<std::uint64_t, std::uint32_t> g_cache_seen;
std::uint32_t g_cache_head = 0;
std::uint64_t g_serial = 1;

std::uint64_t content_key(const std::uint8_t *p, std::size_t n) {
    std::uint64_t h = static_cast<std::uint64_t>(n) * 0x9E3779B97F4A7C15ull;
    const auto mix = [&h](std::uint64_t v) {
        h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
        h *= 0xBF58476D1CE4E5B9ull;
    };
    const std::size_t step = std::max<std::size_t>(8, (n / 64) & ~static_cast<std::size_t>(7));
    std::uint64_t v;
    for (std::size_t i = 0; i + 8 <= n; i += step) {
        std::memcpy(&v, p + i, 8);
        mix(v);
    }
    v = 0;
    std::memcpy(&v, p + n - std::min<std::size_t>(n, 8), std::min<std::size_t>(n, 8));
    mix(v);
    return h;
}

bool cache_find(std::uint64_t key, const std::uint8_t *bytes, std::size_t n, std::uint32_t &offset) {
    const auto [first, last] = g_cache_index.equal_range(key);
    for (auto it = first; it != last; ++it) {
        CacheEntry &e = *it->second;
        if (e.bytes != n || std::memcmp(g_cache_copy.data() + e.offset, bytes, n) != 0) continue;
        e.used = g_serial;
        offset = e.offset;
        return true;
    }
    return false;
}

bool cache_insert(std::uint64_t key, const std::uint8_t *bytes, std::size_t n, std::uint32_t &offset) {
    const auto words = static_cast<std::uint32_t>((n + 3) / 4 + 1);
    if (words > kCacheWords / 4) return false;
    const auto evict_front = [] {
        CacheEntry &front = g_cache_ring.front();
        if (front.used == g_serial) return false;
        const auto [first, last] = g_cache_index.equal_range(front.key);
        for (auto it = first; it != last; ++it)
            if (it->second == &front) {
                g_cache_index.erase(it);
                break;
            }
        g_cache_ring.pop_front();
        return true;
    };
    if (g_cache_head + words > kCacheWords) {
        while (!g_cache_ring.empty() && g_cache_ring.front().offset >= g_cache_head)
            if (!evict_front()) return false;
        g_cache_head = 0;
    }
    while (!g_cache_ring.empty() && g_cache_ring.front().offset < g_cache_head + words)
        if (!evict_front()) return false;
    offset = g_cache_head;
    std::uint32_t *to = g_cache_copy.data() + offset;
    to[words - 1] = 0;
    to[words - 2] = 0;
    std::memcpy(to, bytes, n);
#ifdef PS2_HAS_D3D11
    if (g_dx) dx::write(dx::kCache, static_cast<std::uint64_t>(offset) * 4, to, static_cast<std::uint64_t>(words) * 4);
    else
#endif
    wgpuQueueWriteBuffer(g_queue, g_cache, static_cast<std::uint64_t>(offset) * 4, to, static_cast<std::uint64_t>(words) * 4);
    g_cache_ring.push_back({key, offset, words, n, g_serial});
    g_cache_index.emplace(key, &g_cache_ring.back());
    g_cache_head += words;
    return true;
}

std::uint32_t arena_append(const void *bytes, std::size_t size) {
    const std::uint32_t offset = static_cast<std::uint32_t>(g_arena.size());
    const std::size_t words = (size + 3) / 4 + 1;
    std::uint32_t *to = g_arena.grow(words);
    to[words - 2] = 0;
    to[words - 1] = 0;
    std::memcpy(to, bytes, size);
    return offset;
}

float u2f(std::uint32_t u) {
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

struct Span {
    std::int16_t ty, tx0, tx1;
};
std::vector<Span> g_spans;
std::vector<std::uint32_t> g_span_start;

void add_spans(const std::uint32_t *rec, std::uint32_t lo, std::uint32_t hi) {
    const int scx = static_cast<int>(g_sx), scy = static_cast<int>(g_sy);
    const int tx0 = static_cast<int>(lo & 0xFFFFu) * scx / 16, ty0 = static_cast<int>(lo >> 16) * scy / 16;
    const int tx1 = (static_cast<int>(hi & 0xFFFFu) * scx + scx - 1) / 16, ty1 = (static_cast<int>(hi >> 16) * scy + scy - 1) / 16;
    const auto whole = [&] {
        for (int ty = ty0; ty <= ty1; ++ty) g_spans.push_back({static_cast<std::int16_t>(ty), static_cast<std::int16_t>(tx0), static_cast<std::int16_t>(tx1)});
    };
    if (rec[1] != 0 || tx1 - tx0 < 2) {
        whole();
        return;
    }
    const double x[3] = {u2f(rec[4]), u2f(rec[6]), u2f(rec[8])}, y[3] = {u2f(rec[5]), u2f(rec[7]), u2f(rec[9])};
    const double inv = u2f(rec[10]);
    static const int kEdges[3][2] = {{1, 2}, {2, 0}, {0, 1}};
    double m[3], q[3];
    int kind[3];
    for (int e = 0; e < 3; ++e) {
        const int a = kEdges[e][0], b = kEdges[e][1];
        const double ca = (y[a] - y[b]) * inv, cb = (x[b] - x[a]) * inv, cc = (x[a] * y[b] - x[b] * y[a]) * inv;
        if (!std::isfinite(ca) || !std::isfinite(cb) || !std::isfinite(cc)) {
            whole();
            return;
        }
        kind[e] = ca > 0.0 ? 1 : ca < 0.0 ? -1 : 0;
        m[e] = kind[e] ? -cb / ca : cb;
        q[e] = kind[e] ? -cc / ca : cc;
    }
    const double span = 16.0 / static_cast<double>(scx), span_y = 16.0 / static_cast<double>(scy);  // F4: tesela en pixeles por eje
    for (int ty = ty0; ty <= ty1; ++ty) {
        const double y0 = ty * span_y - 1.0, y1 = (ty + 1) * span_y + 1.0;
        double left = -1e30, right = 1e30;
        bool empty = false;
        for (int e = 0; e < 3; ++e) {
            const double a0 = m[e] * y0, a1 = m[e] * y1;
            if (kind[e] == 0) empty = empty || std::max(a0, a1) + q[e] < 0.0;
            else if (kind[e] > 0) left = std::max(left, std::min(a0, a1) + q[e]);
            else right = std::min(right, std::max(a0, a1) + q[e]);
        }
        left -= 1.0;
        right += 1.0;
        if (empty || left > right) continue;
        const int rx0 = std::max(tx0, static_cast<int>(std::floor(std::max(left, -1.0) / span)));
        const int rx1 = std::min(tx1, static_cast<int>(std::floor(std::min(right, 4096.0) / span)));
        if (rx0 <= rx1) g_spans.push_back({static_cast<std::int16_t>(ty), static_cast<std::int16_t>(rx0), static_cast<std::int16_t>(rx1)});
    }
}

bool reads_own_word(const std::uint32_t *rec, const std::uint32_t *setup) {
    const std::uint32_t fpsm = setup[3], tpsm = setup[14];
    if (rec[1] != 1 || (setup[0] & (16u | 16384u)) != 16u || setup[12] != setup[1] || setup[13] != setup[2]) return false;
    float f[6], uv[6];
    std::memcpy(f, rec + 4, sizeof f);
    std::memcpy(uv, rec + 15, sizeof uv);
    const float du = (uv[3] - uv[0]) / 16.0f, dv = (uv[4] - uv[1]) / 16.0f;
    if (f[2] == 0.0f || f[3] == 0.0f || std::fabs(du - f[2]) > 0.0005f * std::fabs(f[2]) || std::fabs(dv - f[3]) > 0.0005f * std::fabs(f[3])) return false;
    const int x0 = static_cast<int>(rec[2] & 0xFFFFu), y0 = static_cast<int>(rec[2] >> 16), x1 = static_cast<int>(rec[3] & 0xFFFFu), y1 = static_cast<int>(rec[3] >> 16);
    const auto texel = [](float a, float b, float origin, float span, int p) {
        return static_cast<int>(std::floor((a + (b - a) * ((static_cast<float>(p) - origin) / span)) / 16.0f));
    };
    for (const int y : {y0, y1})
        if (texel(uv[1], uv[4], f[1], f[3], y) != y) return false;
    const int ox = texel(uv[0], uv[3], f[0], f[2], x0) - x0;
    if (texel(uv[0], uv[3], f[0], f[2], x1) - x1 != ox) return false;
    const auto wide = [](std::uint32_t psm) { return psm == PSMCT32 || psm == PSMCT24 || psm == PSMT8H || psm == PSMT4HL || psm == PSMT4HH; };
    // A 16-bit sprite reading the other half of its word (x ^ 8, a channel shuffle) reads the copy like any other: nothing
    // makes the pixel holding that half read before this one writes, and PCSX2 too reads a draw's texture as it was before it.
    return ox == 0 && (tpsm == fpsm || (wide(fpsm) && wide(tpsm)));
}

bool read_rect(const std::uint32_t *rec, const std::uint32_t *setup, int &u0, int &v0, int &u1, int &v1) {
    const int tw = std::max(1 << (setup[15] & 0xFFu), static_cast<int>(setup[18] >> 16) + 1), th = std::max(1 << (setup[15] >> 8), static_cast<int>(setup[19] >> 16) + 1);
    u0 = v0 = 0;
    u1 = tw - 1;
    v1 = th - 1;
    if (rec[1] != 1 || !(setup[0] & 16u)) return false;
    float uv[6];
    std::memcpy(uv, rec + 15, sizeof uv);
    int a0 = static_cast<int>(std::floor(std::min(uv[0], uv[3]) / 16.0f)) - 1, a1 = static_cast<int>(std::ceil(std::max(uv[0], uv[3]) / 16.0f)) + 1;
    int b0 = static_cast<int>(std::floor(std::min(uv[1], uv[4]) / 16.0f)) - 1, b1 = static_cast<int>(std::ceil(std::max(uv[1], uv[4]) / 16.0f)) + 1;
    const auto clamped = [](std::uint32_t mode, int &lo, int &hi, int size) {
        if (lo >= 0 && hi < size) return true;
        if (mode != 1 || lo + 1 < 0 || hi - 1 >= size) return false;
        lo = std::max(lo, 0);
        hi = std::min(hi, size - 1);
        return true;
    };
    if (!clamped((setup[7] >> 24) & 3u, a0, a1, tw) || !clamped((setup[7] >> 26) & 3u, b0, b1, th)) return false;
    u0 = a0;
    v0 = b0;
    u1 = a1;
    v1 = b1;
    return true;
}

Range pages(std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, int x0, int y0, int x1, int y1) {
    std::uint32_t pw, ph;
    page_size(psm, pw, ph);
    const std::uint64_t per_row = std::max<std::uint32_t>(1, bw * 64 / pw);
    const auto page = [&](int x, int y) {
        return static_cast<std::uint64_t>(bp) * 256 + (static_cast<std::uint64_t>(std::max(x, 0)) / pw + static_cast<std::uint64_t>(std::max(y, 0)) / ph * per_row) * 8192;
    };
    Range r;
    r.add(page(x0, y0), page(x1, y1) + 8192);
    return r;
}

void mark_rendered(const Range &r) {
    o1b_touch(r);
    for (std::uint64_t at = r.lo; at < r.hi; at += 8192) g_rendered[(at >> 13) & 511u] = true;
}

bool rendered(const Range &r) {
    for (std::uint64_t at = r.lo; at < r.hi; at += 8192)
        if (g_rendered[(at >> 13) & 511u]) return true;
    return false;
}

struct Decode {
    std::uint32_t setup, offset, words;
};
std::vector<Decode> g_decodes;

#ifndef N_F1
#define N_F1 1
#endif
#if N_F1
// Forja F1: tabla hash de las decodificaciones del lote, clave = (bit 15 de w[0], w[12..17], w[20], w[22]) como en el bucle original.
constexpr std::uint32_t kF1Slots = 8192, kF1Max = 4096;
struct F1Entry { std::uint64_t hash; std::uint32_t gen, idx; };
F1Entry g_f1[kF1Slots];
std::uint32_t g_f1_gen = 0;
inline std::uint64_t f1_hash(const std::uint32_t *w) {
    std::uint64_t h = 0x9E3779B97F4A7C15ull ^ (w[0] & 32768u);
    for (int k : {12, 13, 14, 15, 16, 17, 20, 22}) { h ^= w[k]; h *= 0xFF51AFD7ED558CCDull; h ^= h >> 29; }
    return h;
}
#endif
void plan_decodes(std::uint32_t prims) {
    Batch &b = g_batch;
    g_decodes.clear();
    if (!g_decode || prims <= kDecodePrims) return;
    const std::uint32_t setups = static_cast<std::uint32_t>(b.setups.size() / kSetupWords);
    static const int kKey[] = {12, 13, 14, 15, 16, 17, 20, 22};
#if N_F1
    if (++g_f1_gen == 0) { for (F1Entry &e : g_f1) e.gen = 0; g_f1_gen = 1; }
#endif
    for (std::uint32_t i = 0; i < setups; ++i) {
        std::uint32_t *w = b.setups.data() + i * kSetupWords;
        if (!(w[0] & 2u)) continue;
        bool shared = false;
#if N_F1
        const std::uint64_t hk = f1_hash(w);
        if (g_decodes.size() <= kF1Max) {
            for (std::uint32_t s = static_cast<std::uint32_t>(hk) & (kF1Slots - 1);; s = (s + 1) & (kF1Slots - 1)) {
                const F1Entry &e = g_f1[s];
                if (e.gen != g_f1_gen) break;
                if (e.hash != hk) continue;
                const Decode &d = g_decodes[e.idx];
                const std::uint32_t *o = b.setups.data() + d.setup * kSetupWords;
                bool same = (o[0] & 32768u) == (w[0] & 32768u);
                for (int k : kKey) same = same && o[k] == w[k];
                if (same) { w[24] = d.offset; shared = true; break; }
            }
        } else
#endif
        for (const Decode &d : g_decodes) {
            const std::uint32_t *o = b.setups.data() + d.setup * kSetupWords;
            bool same = (o[0] & 32768u) == (w[0] & 32768u);
            for (int k : kKey) same = same && o[k] == w[k];
            if (same) {
                w[24] = d.offset;
                shared = true;
                break;
            }
        }
        if (shared) continue;
        const std::uint32_t tw = w[15] & 0xFFu, th = w[15] >> 8;
        const std::uint32_t mu = (w[7] >> 24) & 3u, mv = (w[7] >> 26) & 3u;
        const auto inside = [](std::uint32_t mode, std::uint32_t region, std::uint32_t size) { return mode < 2 || ((region & 0x3FFu) < (1u << size) && (region >> 16) < (1u << size)); };
        if (!inside(mu, w[18], tw) || !inside(mv, w[19], th)) continue;
        const std::uint32_t words = 1u << (tw + th);
        if (g_decoded_used + words > kDecodedWords) { ++g_dec_cap_rejects; continue; }
        if ((g_sx * g_sy) > 1 && rendered(pages(w[12], w[13], w[14], 0, 0, (1 << tw) - 1, (1 << th) - 1))) continue;
        w[24] = g_decoded_used;
#if N_F1
        if (g_decodes.size() < kF1Max) {   // la tabla solo indexa las primeras kF1Max; por encima se usa el recorrido lineal (exacto)
            std::uint32_t s = static_cast<std::uint32_t>(hk) & (kF1Slots - 1);
            while (g_f1[s].gen == g_f1_gen) s = (s + 1) & (kF1Slots - 1);
            g_f1[s] = {hk, g_f1_gen, static_cast<std::uint32_t>(g_decodes.size())};
        }
#endif
        g_decodes.push_back({i, g_decoded_used, words});
        ++g_dec_jobs;
        g_decoded_used += words;
    }
}

// FX5 (GS VI, certificado en GS VIII V3-V5): un vaciado por feedback se omite si las paginas logicas que escribe el lote abierto
// (FB y Z si escribe Z, sobre su caja minima) no se solapan con las del rectangulo de textura del nuevo draw.
namespace fx5 {
using u32 = std::uint32_t;
using u64 = std::uint64_t;
const unsigned char kB32[4][8] = {{0, 1, 4, 5, 16, 17, 20, 21}, {2, 3, 6, 7, 18, 19, 22, 23}, {8, 9, 12, 13, 24, 25, 28, 29}, {10, 11, 14, 15, 26, 27, 30, 31}};
const unsigned char kBZ32[4][8] = {{24, 25, 28, 29, 8, 9, 12, 13}, {26, 27, 30, 31, 10, 11, 14, 15}, {16, 17, 20, 21, 0, 1, 4, 5}, {18, 19, 22, 23, 2, 3, 6, 7}};
const unsigned char kB16[8][4] = {{0, 2, 8, 10}, {1, 3, 9, 11}, {4, 6, 12, 14}, {5, 7, 13, 15}, {16, 18, 24, 26}, {17, 19, 25, 27}, {20, 22, 28, 30}, {21, 23, 29, 31}};
const unsigned char kB16S[8][4] = {{0, 2, 16, 18}, {1, 3, 17, 19}, {8, 10, 24, 26}, {9, 11, 25, 27}, {4, 6, 20, 22}, {5, 7, 21, 23}, {12, 14, 28, 30}, {13, 15, 29, 31}};
const unsigned char kBZ16[8][4] = {{24, 26, 16, 18}, {25, 27, 17, 19}, {28, 30, 20, 22}, {29, 31, 21, 23}, {8, 10, 0, 2}, {9, 11, 1, 3}, {12, 14, 4, 6}, {13, 15, 5, 7}};
const unsigned char kBZ16S[8][4] = {{24, 26, 8, 10}, {25, 27, 9, 11}, {16, 18, 0, 2}, {17, 19, 1, 3}, {28, 30, 12, 14}, {29, 31, 13, 15}, {20, 22, 4, 6}, {21, 23, 5, 7}};
struct Geo { int pw, ph, bw, bh, cols; const unsigned char *t; int cls; };
Geo geo(u32 psm) {
    switch (psm) {
    case 0x02: return {64, 64, 16, 8, 4, &kB16[0][0], 2};
    case 0x0A: return {64, 64, 16, 8, 4, &kB16S[0][0], 3};
    case 0x32: return {64, 64, 16, 8, 4, &kBZ16[0][0], 4};
    case 0x3A: return {64, 64, 16, 8, 4, &kBZ16S[0][0], 5};
    case 0x13: return {128, 64, 16, 16, 8, &kB32[0][0], 6};
    case 0x14: return {128, 128, 32, 16, 4, &kB16[0][0], 7};
    case 0x30: case 0x31: return {64, 32, 8, 8, 8, &kBZ32[0][0], 1};
    default: return {64, 32, 8, 8, 8, &kB32[0][0], 0};   // CT32, CT24, T8H, T4HL, T4HH (y PSM desconocidos, como produccion)
    }
}
inline void set_page(u64 *s, u32 p) { s[(p >> 6) & 7] |= 1ull << (p & 63); }
inline bool has_page(const u64 *s, u32 p) { return (s[(p >> 6) & 7] >> (p & 63)) & 1; }

template <class F> inline void logical_pages(u32 bp, u32 bw, u32 psm, int x0, int y0, int x1, int y1, F &&f) {
    const Geo g = geo(psm);
    const u32 per_row = std::max<u32>(1u, bw * 64u / static_cast<u32>(g.pw));
    for (int py = y0 / g.ph; py <= y1 / g.ph; ++py)
        for (int px = x0 / g.pw; px <= x1 / g.pw; ++px) {
            const u32 first = bp + (static_cast<u32>(px) + static_cast<u32>(py) * per_row) * 32u;
            f((first >> 5) & 511u);
            if (first & 31u) f(((first >> 5) + 1u) & 511u);
        }
}
u64 n_refine = 0;
bool bbox_free(const u32 *setup, const int rect[4]) {
    const Batch &b = g_batch;
    u64 w[8] = {};
    ++n_refine;
    logical_pages(b.fbp, b.fbw, b.fpsm, b.minx, b.miny, b.maxx, b.maxy, [&](u32 q) { set_page(w, q); });
    if (b.zwrite) logical_pages(b.zbp, b.fbw, b.zpsm, b.minx, b.miny, b.maxx, b.maxy, [&](u32 q) { set_page(w, q); });
    bool free = true;
    logical_pages(setup[12], setup[13], setup[14], rect[0], rect[1], rect[2], rect[3], [&](u32 q) { if (has_page(w, q)) free = false; });
    return free;
}
}  // namespace fx5
// FX5 ADAPTATIVO F1: politica de vaciado por feedback. 2 = Optimizado (FX5, predeterminado, igual que v0.2.0); 0 = Compatibilidad
// (sin la omision FX5: regla anterior). 1 (Equilibrado) esta reservado y se trata como 2. Se lee una vez al arrancar.
int fx5_level() {
    static const int level = [] {
        const char *e = std::getenv("PS2_FX5_LEVEL");
        const int v = (e && std::strcmp(e, "0") == 0) ? 0 : 2;
        if (e && std::strcmp(e, "0") != 0 && std::strcmp(e, "2") != 0) std::fprintf(stderr, "[fx5] PS2_FX5_LEVEL=%s no disponible; se usa 2\n", e);
        std::fprintf(stderr, "[fx5] level=%d\n", v);
        return v;
    }();
    return level;
}
std::uint32_t snapshot_batch(std::uint32_t prims, std::uint32_t &lo, std::uint32_t &hi, std::uint32_t &stride, std::uint32_t &run) {
    Batch &b = g_batch;
    lo = hi = stride = run = 0;
    if (g_batch_reads.empty()) return 0;
    const Range fb = pages(b.fbp, b.fbw, b.fpsm, b.minx, b.miny, b.maxx, b.maxy);
    const Range z = pages(b.zbp, b.fbw, b.zpsm, b.minx, b.miny, b.maxx, b.maxy);
    const auto written = [&](const Range &t) { return t.overlaps(fb.lo, fb.hi) || (b.zwrite && t.overlaps(z.lo, z.hi)); };
    bool any = false;
    for (const Range &t : g_batch_reads) any = any || written(t);
    if (!any) return 0;
    std::uint32_t pw, ph;
    page_size(b.fpsm, pw, ph);
    const int per_row = static_cast<int>(std::max<std::uint32_t>(1, b.fbw * 64 / pw));
    const int fx0 = std::max(b.minx, 0) / static_cast<int>(pw), fy0 = std::max(b.miny, 0) / static_cast<int>(ph);
    const int fx1 = b.maxx / static_cast<int>(pw), fy1 = b.maxy / static_cast<int>(ph);
    int px0 = 1 << 30, py0 = 1 << 30, px1 = -1, py1 = -1;
    bool rect = fx1 < per_row;
    Range shared;
    for (std::uint32_t i = 0; i < prims; ++i) {
        const std::uint32_t *rec = b.prims.data() + i * kPrimWords;
        const std::uint32_t *setup = b.setups.data() + rec[0] * kSetupWords;
        if (!(setup[0] & 2u) || reads_own_word(rec, setup)) continue;
        int u0, v0, u1, v1;
        read_rect(rec, setup, u0, v0, u1, v1);
        const Range t = region(setup[12], setup[13], setup[14], u0, v0, u1, v1);
        if (b.zwrite && t.overlaps(z.lo, z.hi)) {
            shared.add(std::max(t.lo, z.lo), std::min(t.hi, z.hi));
            rect = false;
        }
        if (!t.overlaps(fb.lo, fb.hi)) continue;
        shared.add(std::max(t.lo, fb.lo), std::min(t.hi, fb.hi));
        std::uint32_t tpw, tph;
        page_size(setup[14], tpw, tph);
        if (setup[12] != b.fbp || setup[13] != b.fbw || tpw != pw || tph != ph || u1 / static_cast<int>(pw) >= per_row) {
            rect = false;
            continue;
        }
        const int x0 = std::max(u0 / static_cast<int>(pw), fx0), y0 = std::max(v0 / static_cast<int>(ph), fy0);
        const int x1 = std::min(u1 / static_cast<int>(pw), fx1), y1 = std::min(v1 / static_cast<int>(ph), fy1);
        if (x0 > x1 || y0 > y1) continue;
        px0 = std::min(px0, x0);
        py0 = std::min(py0, y0);
        px1 = std::max(px1, x1);
        py1 = std::max(py1, y1);
    }
    if (shared.lo >= shared.hi) return 0;
    if (rect && px1 >= 0) {
        const std::uint64_t base = static_cast<std::uint64_t>(b.fbp) * 256 + (static_cast<std::uint64_t>(px0) + static_cast<std::uint64_t>(py0) * per_row) * 8192;
        if (base + static_cast<std::uint64_t>(py1 - py0 + 1) * per_row * 8192 <= kMemorySize) {
            lo = static_cast<std::uint32_t>(base / 4);
            run = static_cast<std::uint32_t>(px1 - px0 + 1) * 2048u;
            stride = static_cast<std::uint32_t>(per_row) * 2048u;
            const std::uint32_t rows = static_cast<std::uint32_t>(py1 - py0 + 1);
            hi = lo + (rows - 1) * stride + run;
            const std::uint32_t words = rows * run * (g_sx * g_sy);
            dispatch_linear(kSnapshot, words, push_params({lo, words, stride, run}));
            return words;
        }
    }
    lo = static_cast<std::uint32_t>(std::min<std::uint64_t>(shared.lo, kMemorySize) / 4);
    hi = static_cast<std::uint32_t>(std::min<std::uint64_t>(shared.hi, kMemorySize) / 4);
    if (hi <= lo) return 0;
    stride = run = hi - lo;
    const std::uint32_t words = (hi - lo) * (g_sx * g_sy);
    dispatch_linear(kSnapshot, words, push_params({lo, words, stride, run}));
    return words;
}

void note_raster(std::uint32_t prims, std::uint32_t tiles, std::uint32_t entries, std::uint32_t snapshot) {
    if (!g_profile_out) return;
    const Batch &b = g_batch;
    const std::uint32_t *first = b.setups.data();
    std::uint32_t textured = 0;
    for (std::uint32_t i = 0; i < prims; ++i) textured += (b.setups[b.prims[i * kPrimWords] * kSetupWords] & 2u) ? 1u : 0u;
    g_command_info.push_back({g_commands.size(), {prims, tiles, entries, snapshot, b.prims[1], first[3] | (first[14] << 8) | (first[6] << 16), first[0], textured}});
}

void flush_batch() {
    Batch &b = g_batch;
    if (b.prims.empty()) {
        b.key = ~0ull;
        return;
    }
    const std::uint32_t prims = static_cast<std::uint32_t>(b.prims.size() / kPrimWords);
    g_touched.clear();
    g_spans.clear();
    g_span_start.resize(prims + 1);
#ifndef N_F2
#define N_F2 1
#endif
    for (std::uint32_t i = 0; i < prims; ++i) {
        g_span_start[i] = static_cast<std::uint32_t>(g_spans.size());
        add_spans(b.prims.data() + i * kPrimWords, b.boxes[i * 2], b.boxes[i * 2 + 1]);
#if N_F2
        std::uint32_t *const count = g_tile_count.data(); const int tpr = g_tiles_per_row;
        const Span *const sps = g_spans.data(); const std::size_t kend = g_spans.size();
        for (std::size_t k = g_span_start[i]; k < kend; ++k) {
            const Span &sp = sps[k];
            std::uint32_t t = static_cast<std::uint32_t>(sp.ty * tpr + sp.tx0);
            for (int tx = sp.tx0; tx <= sp.tx1; ++tx, ++t)
                if (!count[t]++) g_touched.push_back(t);
        }
#else
        for (std::size_t k = g_span_start[i]; k < g_spans.size(); ++k) {
            const Span &sp = g_spans[k];
            std::uint32_t t = static_cast<std::uint32_t>(sp.ty * g_tiles_per_row + sp.tx0);
            for (int tx = sp.tx0; tx <= sp.tx1; ++tx, ++t)
                if (!g_tile_count[t]++) g_touched.push_back(t);
        }
#endif
    }
    g_span_start[prims] = static_cast<std::uint32_t>(g_spans.size());
    plan_decodes(prims);
    const std::uint32_t prim_offset = arena_append(b.prims.data(), b.prims.size() * 4);
    const std::uint32_t setup_offset = arena_append(b.setups.data(), b.setups.size() * 4);
    // G3-O1C: group only consecutive 1024-texel PSMT4/CPSM0/CSA0 jobs of this same batch, at most 64 per dispatch. Every
    // job of this loop reads the VRAM/CLUT/setups left by the pre-ops already emitted and writes its own decoded range;
    // nothing else is emitted between them, so the raster/upload/snapshot/load_clut boundaries are never crossed.
    for (std::size_t k = 0; k < g_decodes.size();) {
        const auto eligible = [&](const Decode &e) {
            const std::uint32_t *w = b.setups.data() + e.setup * kSetupWords;
            return e.words == kDecodeBatchWords && w[14] == 0x14u && w[16] == 0u && w[17] == 0u;
        };
        std::size_t e = k;
        if (g_dbatch)
            while (e < g_decodes.size() && e - k < kDecodeBatchMax && eligible(g_decodes[e])) ++e;
        if (e - k >= 2) {
            std::uint32_t end = g_decodes[k].offset;
            for (std::size_t q = k; q < e && e - k >= 2; ++q) {
                const Decode &d = g_decodes[q];
                if (d.offset < end || d.offset + d.words > kDecodedWords) { e = k; ++g_db_rej_overlap; }
                else end = d.offset + d.words;
            }
        }
        if (e - k >= 2) {
            const std::uint32_t n = static_cast<std::uint32_t>(e - k);
            std::uint32_t *desc = g_arena.grow(n * 4u);
            const std::uint32_t desc_offset = static_cast<std::uint32_t>(desc - g_arena.data());
            for (std::uint32_t q = 0; q < n; ++q) {
                const Decode &d = g_decodes[k + q];
                desc[q * 4] = setup_offset + d.setup * kSetupWords;
                desc[q * 4 + 1] = d.offset;
                desc[q * 4 + 2] = d.words;
                desc[q * 4 + 3] = 0;
            }
            g_commands.push_back({kDecode, kDecodeBatchWords / 64u, 1u, push_params({desc_offset, n}), n});
            g_db_jobs += n;
            ++g_db_batches;
            g_db_desc_words += n * 4u;
            k = e;
        } else {
            const Decode &d = g_decodes[k];
            if (g_dbatch) {
                if (e - k == 1) ++g_db_single;
                else if (d.words != kDecodeBatchWords) ++g_db_rej_words;
                else ++g_db_rej_format;
            }
            dispatch_linear(kDecode, d.words, push_params({setup_offset + d.setup * kSetupWords, d.offset, d.words}));
            ++k;
        }
    }
    g_db_decodes += g_decodes.size();
    std::uint32_t total = 0;
    for (std::uint32_t t : g_touched) total += g_tile_count[t];
    const std::uint32_t tiles = static_cast<std::uint32_t>(g_touched.size());
    const std::uint32_t tile_offset = static_cast<std::uint32_t>(g_arena.size());
    const std::uint32_t list_offset = tile_offset + tiles * 2 + 2;
    const std::uint32_t list_words = (total + 1) / 2;
    std::uint32_t *grown = g_arena.grow(tiles * 2 + 2 + list_words);
    if (list_words) grown[tiles * 2 + 2 + list_words - 1] = 0;
    std::uint32_t cursor = 0;
    for (std::uint32_t i = 0; i < tiles; ++i) {
        const std::uint32_t t = g_touched[i];
        grown[i * 2] = (t % static_cast<std::uint32_t>(g_tiles_per_row)) | ((t / static_cast<std::uint32_t>(g_tiles_per_row)) << 16);
        grown[i * 2 + 1] = cursor;
        g_tile_fill[t] = cursor;
        cursor += g_tile_count[t];
    }
    grown[tiles * 2] = 0;
    grown[tiles * 2 + 1] = cursor;
    auto *halves = reinterpret_cast<unsigned char *>(grown + tiles * 2 + 2);
#if N_F2
    {
        std::uint32_t *const fill = g_tile_fill.data(); const std::uint32_t *const start = g_span_start.data(); const Span *const sps = g_spans.data();
        const int tpr = g_tiles_per_row;
        for (std::uint32_t i = 0; i < prims; ++i) {
            const auto index = static_cast<std::uint16_t>(i);
            for (std::uint32_t k = start[i]; k < start[i + 1]; ++k) {
                const Span &sp = sps[k];
                std::uint32_t t = static_cast<std::uint32_t>(sp.ty * tpr + sp.tx0);
                for (int tx = sp.tx0; tx <= sp.tx1; ++tx, ++t) std::memcpy(halves + 2u * fill[t]++, &index, 2);
            }
        }
    }
#else
    for (std::uint32_t i = 0; i < prims; ++i) {
        const auto index = static_cast<std::uint16_t>(i);
        for (std::uint32_t k = g_span_start[i]; k < g_span_start[i + 1]; ++k) {
            const Span &sp = g_spans[k];
            std::uint32_t t = static_cast<std::uint32_t>(sp.ty * g_tiles_per_row + sp.tx0);
            for (int tx = sp.tx0; tx <= sp.tx1; ++tx, ++t) std::memcpy(halves + 2u * g_tile_fill[t]++, &index, 2);
        }
    }
#endif
    for (std::uint32_t t : g_touched) g_tile_count[t] = 0;
    std::uint32_t snapshot_lo, snapshot_hi, snapshot_stride, snapshot_run;
    const std::uint32_t snapshot = snapshot_batch(prims, snapshot_lo, snapshot_hi, snapshot_stride, snapshot_run);
    const std::uint32_t param = push_params({tile_offset, prim_offset, setup_offset, tiles, list_offset, snapshot_lo, snapshot_hi, snapshot_stride, snapshot_run});
    note_raster(prims, tiles, total, snapshot);
    g_commands.push_back({kRaster, std::min(tiles, 1024u), (tiles + 1023) / 1024, param});
#ifdef O1B_AUDIT
    if (g_o1b_aud && ps2::frame_count() >= g_o1b_aud_from && ps2::frame_count() < g_o1b_aud_to) {
        for (std::uint32_t i = 0; i < prims; ++i) {
            const std::uint32_t *st = b.setups.data() + b.prims[i * kPrimWords] * kSetupWords;
            const bool decoded = (st[0] & 2u) && st[24] != 0xFFFFFFFFu;
            g_o1b_aud_recs.push_back({st[22], decoded ? st[24] : 0xFFFFFFFFu, 1u << ((st[15] & 0xFFu) + (st[15] >> 8))});
        }
    }
#endif
    if (g_o1a_audit && ps2::frame_count() >= g_o1a_audit_frame && ps2::frame_count() < g_o1a_audit_frame + g_o1a_audit_count) {
        for (std::uint32_t i = 0; i < prims; ++i) {
            const auto si = b.prims[i * kPrimWords];
            const auto *st = b.setups.data() + si * kSetupWords;
            // Only indexed textured primitives consume CLUT; preserve draw order.
            const std::uint32_t psm = st[11];
            (void)psm;
            if (g_o1a_bindings.size() >= 65536) std::abort();
            g_o1a_bindings.push_back({g_o1a_audit_count > 1 ? (ps2::frame_count() << 32) | g_o1a_draw++ : g_o1a_draw++, st[22]});
        }
    }
    mark_rendered(pages(b.fbp, b.fbw, b.fpsm, b.minx, b.miny, b.maxx, b.maxy));
    if (b.zwrite) mark_rendered(pages(b.zbp, b.fbw, b.zpsm, b.minx, b.miny, b.maxx, b.maxy));
    b.prims.clear();
    b.setups.clear();
    b.boxes.clear();
    g_batch_reads.clear();
    b.key = ~0ull;
    b.minx = b.miny = 1 << 30;
    b.maxx = b.maxy = -1;
}

void batch_ranges() {
    Batch &b = g_batch;
    if (b.rx0 == b.minx && b.ry0 == b.miny && b.rx1 == b.maxx && b.ry1 == b.maxy) return;
    b.rx0 = b.minx;
    b.ry0 = b.miny;
    b.rx1 = b.maxx;
    b.ry1 = b.maxy;
    b.fb_range = region(b.fbp, b.fbw, b.fpsm, b.minx, b.miny, b.maxx, b.maxy);
    b.z_range = region(b.zbp, b.fbw, b.zpsm, b.minx, b.miny, b.maxx, b.maxy);
}

bool batch_conflict(const Range &r, bool clut) {
    Batch &b = g_batch;
    if (b.prims.empty()) return false;
    batch_ranges();
    if (b.fb_range.overlaps(r.lo, r.hi)) return true;
    if (b.zte && b.z_range.overlaps(r.lo, r.hi)) return true;
    if (!clut)
        for (const Range &t : g_batch_reads)
            if (t.overlaps(r.lo, r.hi)) return true;
    return false;
}

void emit_pre() {
    std::size_t i = 0;
    while (i < g_pre.size()) {
        const bool clut = g_pre[i].clut;
        std::size_t j = i + 1;
        while (j < g_pre.size() && g_pre[j].clut == clut) {
            bool overlap = false;
            if (!clut)
                for (std::size_t k = i; k < j && !overlap; ++k) overlap = uploads_overlap(g_pre[k], g_pre[j]);
            if (overlap) break;
            ++j;
        }
        const std::uint32_t count = static_cast<std::uint32_t>(j - i);
        std::uint32_t *records = g_arena.grow(count * 12u);
        const std::uint32_t offset = static_cast<std::uint32_t>(records - g_arena.data());
        std::uint32_t total = 0;
        for (std::size_t k = i; k < j; ++k) {
            std::memcpy(records + (k - i) * 12, g_pre[k].rec, sizeof g_pre[k].rec);
            if (!clut) {
                records[(k - i) * 12 + 11] = total;
                total += g_pre[k].rec[7];
            }
        }
        if (clut) g_commands.push_back({kLoadClut, 1, 1, push_params({offset, count})});
        else dispatch_linear(kUpload, total, push_params({offset, count, total}));
        i = j;
    }
    g_pre.clear();
}

void emit_all() {
    emit_pre();
    flush_batch();
}

void queue_pre(const PreOp &op) {
    if (batch_conflict(op.range, op.clut)) emit_all();
    g_pre.push_back(op);
}

void submit(WGPUTextureView present_view);

std::uint64_t queue_upload(const std::uint8_t *bytes, std::size_t size, std::uint32_t lead_bits) {
    Image &im = g_image;
    const std::uint64_t bits = static_cast<std::uint64_t>(size) * 8;
    if (bits <= lead_bits) return 0;
    const std::uint32_t pixels = static_cast<std::uint32_t>(std::min<std::uint64_t>((bits - lead_bits) / im.bpp, im.total - im.done));
    if (!pixels) return 0;
    const std::uint64_t used = lead_bits + static_cast<std::uint64_t>(pixels) * im.bpp;
    PreOp op;
    const auto n = static_cast<std::size_t>((used + 7) / 8);
    std::uint32_t offset = 0, source = 0;
    if (n >= kCacheMinBytes) {
        const std::uint64_t key = content_key(bytes, n);
        bool cached = cache_find(key, bytes, n, offset);
        if (!cached && ++g_cache_seen[key] >= 2) {
            cached = cache_insert(key, bytes, n, offset);
            // The ring cannot evict its oldest entry while the pending submit reads it. A texture drawn every frame
            // is read again before the next insert, so without a submit here the cache would take nothing new
            // once it wraps, and every upload from then on goes through the per-submit buffer.
            if (!cached && !g_cache_ring.empty() && g_cache_ring.front().used == g_serial) {
                emit_all();
                submit(nullptr);
                cached = cache_insert(key, bytes, n, offset);
            }
        }
        if (cached) source = 0x80000000u;
        if (g_cache_seen.size() > 65536) g_cache_seen.clear();
    }
    if (!source) offset = arena_append(bytes, n);
    const std::uint32_t rec[11] = {im.dbp, im.dbw, im.dpsm, im.dsax, im.dsay, im.rrw, im.done, pixels, offset, lead_bits, im.bpp | source};
    std::memcpy(op.rec, rec, sizeof rec);
    const std::uint32_t first = im.done / im.rrw, last = (im.done + pixels - 1) / im.rrw;
    op.range = region(im.dbp, im.dbw, im.dpsm, static_cast<int>(im.dsax), static_cast<int>(im.dsay + first), static_cast<int>(im.dsax + im.rrw - 1),
                      static_cast<int>(im.dsay + last));
    op.x0 = im.dsax;
    op.x1 = im.dsax + im.rrw - 1;
    op.y0 = im.dsay + first;
    op.y1 = im.dsay + last;
    op.image = im.id;
    queue_pre(op);
    o1b_touch(op.range);
    im.done += pixels;
    return used;
}

void finish_image_if_done() {
    Image &im = g_image;
    if (im.done < im.total) return;
    im.active = false;
    im.pending.clear();
    const std::uint32_t psm = im.dpsm;
    if (psm != PSMCT32 && psm != PSMCT16 && psm != PSMCT16S && psm != PSMT8 && psm != PSMT4 && psm != PSMZ32 && psm != PSMZ16 && psm != PSMZ16S) return;
    std::uint32_t pw, ph;
    page_size(psm, pw, ph);
    const std::uint32_t per_row = std::max<std::uint32_t>(1, im.dbw * 64 / pw), rows = im.rrw ? im.total / im.rrw : 0;
    for (std::uint32_t py = (im.dsay + ph - 1) / ph; py < (im.dsay + rows) / ph; ++py)
        for (std::uint32_t px = (im.dsax + pw - 1) / pw; px < (im.dsax + im.rrw) / pw; ++px)
            g_rendered[((im.dbp * 256 + (px + py * per_row) * 8192) >> 13) & 511u] = false;
}

void flush_image() {
    Image &im = g_image;
    if (!im.active || im.pending.empty()) return;
    const std::uint64_t used = queue_upload(im.pending.data(), im.pending.size(), im.lead_bits);
    if (!used) return;
    im.pending.erase(im.pending.begin(), im.pending.begin() + static_cast<std::ptrdiff_t>(used / 8));
    im.lead_bits = static_cast<std::uint32_t>(used % 8);
    finish_image_if_done();
}

void flush_all() {
    flush_image();
    emit_all();
}

void on_error(WGPUDevice const *, WGPUErrorType type, WGPUStringView message, void *, void *) {
    std::fprintf(stderr, "[gpu] error %d: %.*s\n", static_cast<int>(type), static_cast<int>(message.length == WGPU_STRLEN ? std::strlen(message.data) : message.length), message.data);
}

void pump() { cost::Scope scope(10);
    if (g_dx) return;
#ifdef __EMSCRIPTEN__
    browser_yield();
    wgpuInstanceProcessEvents(g_instance);
#else
    if (g_device) wgpuDevicePoll(g_device, true, nullptr);
    else wgpuInstanceProcessEvents(g_instance);
#endif
}

void wait_until(const bool &flag) {
    while (!flag) pump();
}

WGPUBuffer make_buffer(std::uint64_t size, WGPUBufferUsage usage) {
    WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
    d.size = size;
    d.usage = usage;
    return wgpuDeviceCreateBuffer(g_device, &d);
}

void rebuild_group() {
    if (g_group) wgpuBindGroupRelease(g_group);
    WGPUBindGroupEntry e[8] = {};
    WGPUBuffer buffers[8] = {g_vram, g_tables, g_params, g_data, g_clut, g_scratch, g_cache, g_decoded};
    for (int i = 0; i < 8; ++i) {
        e[i] = WGPU_BIND_GROUP_ENTRY_INIT;
        e[i].binding = static_cast<std::uint32_t>(i);
        e[i].buffer = buffers[i];
        e[i].size = i == 2 ? kParamStride : WGPU_WHOLE_SIZE;
    }
    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    d.layout = g_layout;
    d.entryCount = 8;
    d.entries = e;
    g_group = wgpuDeviceCreateBindGroup(g_device, &d);
}

void ensure_capacity() {
    bool changed = false;
    const std::uint64_t data_bytes = std::max<std::uint64_t>(g_arena.size() * 4, 16);
    if (data_bytes > g_data_size) {
        if (g_data) wgpuBufferRelease(g_data);
        g_data_size = std::max<std::uint64_t>(g_data_size * 2, (data_bytes + (4u << 20) - 1) & ~((4ull << 20) - 1));
        g_data = make_buffer(g_data_size, WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);
        changed = true;
    }
    const std::uint64_t param_bytes = std::max<std::uint64_t>(g_param_records.size(), 1) * kParamStride;
    if (param_bytes > g_params_size) {
        if (g_params) wgpuBufferRelease(g_params);
        g_params_size = std::max<std::uint64_t>(g_params_size * 2, std::max<std::uint64_t>(param_bytes, 64 * 1024));
        g_params = make_buffer(g_params_size, WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
        changed = true;
    }
    if (changed || !g_group) rebuild_group();
}

void profile_submit() {
    constexpr std::uint32_t kMax = 2048;
    if (!g_profile_queries) {
        WGPUQuerySetDescriptor qd = WGPU_QUERY_SET_DESCRIPTOR_INIT;
        qd.type = WGPUQueryType_Timestamp;
        qd.count = kMax * 2;
        g_profile_queries = wgpuDeviceCreateQuerySet(g_device, &qd);
        g_profile_resolve = make_buffer(kMax * 16, WGPUBufferUsage_QueryResolve | WGPUBufferUsage_CopySrc);
        g_profile_read = make_buffer(kMax * 16, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
    }
    ensure_capacity();
    wgpuQueueWriteBuffer(g_queue, g_data, 0, g_arena.data(), g_arena.size() * 4);
    wgpuQueueWriteBuffer(g_queue, g_params, 0, g_param_records.data(), g_param_records.size() * kParamStride);
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g_device, nullptr);
    const std::uint32_t n = static_cast<std::uint32_t>(std::min<std::size_t>(g_commands.size(), kMax));
    for (std::uint32_t i = 0; i < g_commands.size(); ++i) {
        const Command &c = g_commands[i];
        WGPUPassTimestampWrites writes = WGPU_PASS_TIMESTAMP_WRITES_INIT;
        writes.querySet = g_profile_queries;
        writes.beginningOfPassWriteIndex = i * 2;
        writes.endOfPassWriteIndex = i * 2 + 1;
        WGPUComputePassDescriptor cd = WGPU_COMPUTE_PASS_DESCRIPTOR_INIT;
        if (i < n) cd.timestampWrites = &writes;
        WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(enc, &cd);
        wgpuComputePassEncoderSetPipeline(pass, pipeline_for(c));
        const std::uint32_t offset = c.param * kParamStride;
        wgpuComputePassEncoderSetBindGroup(pass, 0, g_group, 1, &offset);
        wgpuComputePassEncoderDispatchWorkgroups(pass, c.x, c.y, c.z);
        wgpuComputePassEncoderEnd(pass);
        wgpuComputePassEncoderRelease(pass);
    }
    if (n) {
        wgpuCommandEncoderResolveQuerySet(enc, g_profile_queries, 0, n * 2, g_profile_resolve, 0);
        wgpuCommandEncoderCopyBufferToBuffer(enc, g_profile_resolve, 0, g_profile_read, 0, n * 16);
    }
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, nullptr);
    wgpuQueueSubmit(g_queue, 1, &cmd);
    wgpuCommandBufferRelease(cmd);
    wgpuCommandEncoderRelease(enc);
    if (n) {
        bool done = false;
        WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
        cb.mode = WGPUCallbackMode_AllowProcessEvents;
        cb.callback = [](WGPUMapAsyncStatus, WGPUStringView, void *flag, void *) { *static_cast<bool *>(flag) = true; };
        cb.userdata1 = &done;
        wgpuBufferMapAsync(g_profile_read, WGPUMapMode_Read, 0, n * 16, cb);
        wait_until(done);
        const auto *t = static_cast<const std::uint64_t *>(wgpuBufferGetConstMappedRange(g_profile_read, 0, n * 16));
        std::size_t info = 0;
        for (std::uint32_t i = 0; t && i < n; ++i) {
            while (info < g_command_info.size() && g_command_info[info].index < i) ++info;
            std::fprintf(g_profile_out, "%llu %u %s %llu %u %u", static_cast<unsigned long long>(frame_count()), i, kEntryPoints[g_commands[i].pipeline],
                         static_cast<unsigned long long>(t[i * 2 + 1] > t[i * 2] ? t[i * 2 + 1] - t[i * 2] : 0), g_commands[i].x, g_commands[i].y);
            if (info < g_command_info.size() && g_command_info[info].index == i)
                for (std::uint32_t v : g_command_info[info].values) std::fprintf(g_profile_out, " %u", v);
            std::fprintf(g_profile_out, "\n");
        }
        wgpuBufferUnmap(g_profile_read);
    }
    g_commands.clear();
    g_command_info.clear();
    ++g_serial;
    g_param_records.clear();
    g_arena.clear();
    const std::uint32_t o1c_used = g_decoded_used;
    g_decoded_used = 0;
    g_clut_loads = 0;
    o1a_audit_submit();
    o1c_audit_decoded(o1c_used);
    o1b_audit_submit(o1c_used);
    o1b_submit_reset();
}


// FXAA opcional (Filo Suave F2-F4): segunda pasada sobre textura intermedia con muestreador por hardware. Solo con PS2_FXAA=1.
WGPURenderPipeline g_fx_pipe = nullptr; WGPUSampler g_fx_samp = nullptr; WGPUTexture g_fx_tex = nullptr; WGPUTextureView g_fx_view = nullptr;
WGPUBindGroup g_fx_group = nullptr; std::uint32_t g_fx_w = 0, g_fx_h = 0;
const char *const kFxaaWgsl = R"WGSL(
const TA: f32 = 0.125;
const TR: f32 = 0.25;
@group(0) @binding(0) var src: texture_2d<f32>;
@group(0) @binding(1) var smp: sampler;
struct VO { @builtin(position) p: vec4<f32>, @location(0) uv: vec2<f32> }
@vertex fn vs(@builtin(vertex_index) i: u32) -> VO {
    let x = f32((i << 1u) & 2u); let y = f32(i & 2u);
    var o: VO; o.p = vec4<f32>(x * 2.0 - 1.0, 1.0 - y * 2.0, 0.0, 1.0); o.uv = vec2<f32>(x, y); return o;
}
fn sc(uv: vec2<f32>) -> vec3<f32> { return textureSampleLevel(src, smp, uv, 0.0).rgb; }
fn luma(c: vec3<f32>) -> f32 { return dot(c, vec3<f32>(0.299, 0.587, 0.114)); }
@fragment fn fs(in: VO) -> @location(0) vec4<f32> {
    let ts = 1.0 / vec2<f32>(textureDimensions(src));
    let center = sc(in.uv);
    let nw = luma(sc(in.uv + ts * vec2<f32>(-1.0, -1.0)));
    let ne = luma(sc(in.uv + ts * vec2<f32>(1.0, -1.0)));
    let sw = luma(sc(in.uv + ts * vec2<f32>(-1.0, 1.0)));
    let se = luma(sc(in.uv + ts * vec2<f32>(1.0, 1.0)));
    let m = luma(center);
    let low = min(m, min(min(nw, ne), min(sw, se)));
    let high = max(m, max(max(nw, ne), max(sw, se)));
    if (high - low < max(TA, high * TR)) { return vec4<f32>(center, 1.0); }
    var d = vec2<f32>(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se));
    let reduce = max((nw + ne + sw + se) * 0.03125, 0.0078125);
    d = clamp(d / (min(abs(d.x), abs(d.y)) + reduce), vec2<f32>(-8.0), vec2<f32>(8.0)) * ts;
    let a = 0.5 * (sc(in.uv - d / 6.0) + sc(in.uv + d / 6.0));
    let b = a * 0.5 + 0.25 * (sc(in.uv - d * 0.5) + sc(in.uv + d * 0.5));
    let lb = luma(b);
    return vec4<f32>(clamp(select(b, a, lb < low || lb > high), vec3<f32>(0.0), vec3<f32>(1.0)), 1.0);
}
)WGSL";
void fx_create_pipeline() {
    const char *e = std::getenv("PS2_FXAA"); if (!e || std::strcmp(e, "0") == 0) return;
    WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT; source.code = WGPUStringView{kFxaaWgsl, std::strlen(kFxaaWgsl)};
    WGPUShaderModuleDescriptor md = WGPU_SHADER_MODULE_DESCRIPTOR_INIT; md.nextInChain = &source.chain;
    WGPUShaderModule module = wgpuDeviceCreateShaderModule(g_device, &md);
    WGPUColorTargetState color = WGPU_COLOR_TARGET_STATE_INIT; color.format = g_surface_format;
    WGPUFragmentState fragment = WGPU_FRAGMENT_STATE_INIT; fragment.module = module; fragment.entryPoint = WGPUStringView{"fs", 2}; fragment.targetCount = 1; fragment.targets = &color;
    WGPURenderPipelineDescriptor rd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT; rd.layout = nullptr; rd.vertex.module = module; rd.vertex.entryPoint = WGPUStringView{"vs", 2}; rd.fragment = &fragment;
    g_fx_pipe = wgpuDeviceCreateRenderPipeline(g_device, &rd); wgpuShaderModuleRelease(module);
    WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT; sd.magFilter = WGPUFilterMode_Linear; sd.minFilter = WGPUFilterMode_Linear;
    g_fx_samp = wgpuDeviceCreateSampler(g_device, &sd);
    std::fprintf(stderr, "[fxaa] activo: %s\n", g_fx_pipe ? "si" : "NO");
}
void fx_ensure_texture() {
    if (g_fx_tex && g_fx_w == g_surface_width && g_fx_h == g_surface_height) return;
    if (g_fx_group) wgpuBindGroupRelease(g_fx_group); if (g_fx_view) wgpuTextureViewRelease(g_fx_view); if (g_fx_tex) wgpuTextureRelease(g_fx_tex);
    g_fx_w = std::max(g_surface_width, 1u); g_fx_h = std::max(g_surface_height, 1u);
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT; td.size = {g_fx_w, g_fx_h, 1}; td.format = g_surface_format;
    td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding; g_fx_tex = wgpuDeviceCreateTexture(g_device, &td);
    g_fx_view = wgpuTextureCreateView(g_fx_tex, nullptr);
    WGPUBindGroupEntry be[2] = {WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT}; be[0].binding = 0; be[0].textureView = g_fx_view; be[1].binding = 1; be[1].sampler = g_fx_samp;
    WGPUBindGroupLayout l = wgpuRenderPipelineGetBindGroupLayout(g_fx_pipe, 0);
    WGPUBindGroupDescriptor bd = WGPU_BIND_GROUP_DESCRIPTOR_INIT; bd.layout = l; bd.entryCount = 2; bd.entries = be; g_fx_group = wgpuDeviceCreateBindGroup(g_device, &bd); wgpuBindGroupLayoutRelease(l);
}
// LEGADO F3: filtros de salida y resolucion independiente (salida.hpp). Con el plan vacio no se crea ni se ejecuta nada.
salida::Plan g_sal_plan;
struct SalidaPaso { WGPUTexture tex = nullptr; WGPUTextureView view = nullptr; WGPUBindGroup group = nullptr, origen = nullptr; WGPUBuffer param = nullptr; std::uint32_t w = 0, h = 0; salida::Modo modo = salida::modos; WGPUTextureView fuente = nullptr; };
SalidaPaso g_sal[8]; WGPURenderPipeline g_sal_pipe[salida::modos] = {};
WGPUQuerySet g_sal_q = nullptr; WGPUBuffer g_sal_qr = nullptr, g_sal_qm = nullptr; bool g_sal_qp = false, g_sal_qok = false;
WGPURenderPipeline sal_pipeline(salida::Modo m) {
    if (m == salida::original) return g_blit;
    if (g_sal_pipe[m]) return g_sal_pipe[m];
    const char *texto = m == salida::componer ? kSalidaComponer : kSalidaFiltros;
    static const char *const entrada[salida::modos] = {"fs", "fs", "lx", "ly", "easu", "rcas"};
    WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT; source.code = WGPUStringView{texto, std::strlen(texto)};
    WGPUShaderModuleDescriptor md = WGPU_SHADER_MODULE_DESCRIPTOR_INIT; md.nextInChain = &source.chain;
    WGPUShaderModule module = wgpuDeviceCreateShaderModule(g_device, &md);
    WGPUColorTargetState color = WGPU_COLOR_TARGET_STATE_INIT; color.format = g_surface_format;
    WGPUFragmentState fragment = WGPU_FRAGMENT_STATE_INIT; fragment.module = module; fragment.entryPoint = WGPUStringView{entrada[m], std::strlen(entrada[m])}; fragment.targetCount = 1; fragment.targets = &color;
    WGPURenderPipelineDescriptor rd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT; rd.layout = nullptr; rd.vertex.module = module; rd.vertex.entryPoint = WGPUStringView{"vs", 2}; rd.fragment = &fragment;
    g_sal_pipe[m] = wgpuDeviceCreateRenderPipeline(g_device, &rd); wgpuShaderModuleRelease(module);
    return g_sal_pipe[m];
}
WGPUBindGroup sal_group(WGPURenderPipeline p, std::uint32_t indice, const WGPUBindGroupEntry *e, std::size_t n) {
    WGPUBindGroupLayout l = wgpuRenderPipelineGetBindGroupLayout(p, indice); WGPUBindGroupDescriptor bd = WGPU_BIND_GROUP_DESCRIPTOR_INIT; bd.layout = l; bd.entryCount = n; bd.entries = e;
    WGPUBindGroup g = wgpuDeviceCreateBindGroup(g_device, &bd); wgpuBindGroupLayoutRelease(l); return g;
}
void sal_textura(SalidaPaso &s, std::uint32_t w, std::uint32_t h) {
    if (s.tex && s.w == w && s.h == h) return;
    if (s.view) wgpuTextureViewRelease(s.view); if (s.tex) wgpuTextureRelease(s.tex);
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT; td.size = {w, h, 1}; td.format = g_surface_format; td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopySrc;
    s.tex = wgpuDeviceCreateTexture(g_device, &td); s.view = wgpuTextureCreateView(s.tex, nullptr); s.w = w; s.h = h;
}
// Prepara texturas, constantes y grupos; se llama antes de codificar el envio.
void sal_preparar(const salida::Plan &P) {
    for (std::uint32_t i = 0; i < P.n; ++i) {
        SalidaPaso &s = g_sal[i]; const salida::Paso &q = P.p[i];
        if (i + 1 < P.n) sal_textura(s, q.dw, q.dh);
        if (!s.param) s.param = make_buffer(32, WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
        const salida::Param c = salida::param(P, i); wgpuQueueWriteBuffer(g_queue, s.param, 0, &c, sizeof c);
        if (q.modo == salida::original) { s.modo = q.modo; continue; }
        const WGPUTextureView fuente = q.modo == salida::componer ? nullptr : g_sal[i - 1].view;
        if (s.group && s.modo == q.modo && s.fuente == fuente) continue;
        if (s.group) wgpuBindGroupRelease(s.group); if (s.origen) wgpuBindGroupRelease(s.origen); s.origen = nullptr; s.modo = q.modo; s.fuente = fuente;
        WGPURenderPipeline p = sal_pipeline(q.modo); WGPUBindGroupEntry e[2] = {WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT};
        if (q.modo == salida::componer) {
            e[0].binding = 0; e[0].buffer = s.param; e[0].size = 32; s.origen = sal_group(p, 1, e, 1);
            e[0].buffer = g_scratch; e[0].size = WGPU_WHOLE_SIZE; e[1].binding = 1; e[1].buffer = g_blit_params; e[1].size = 32; s.group = sal_group(p, 0, e, 2);
        } else { e[0].binding = 0; e[0].buffer = s.param; e[0].size = 32; e[1].binding = 1; e[1].textureView = fuente; s.group = sal_group(p, 0, e, 2); }
    }
}
void sal_dibujar(WGPUCommandEncoder enc, const salida::Plan &P, WGPUTextureView final_view, bool medir) {
    for (std::uint32_t i = 0; i < P.n; ++i) {
        const salida::Paso &q = P.p[i]; const bool ultimo = i + 1 == P.n;
        WGPURenderPassColorAttachment c = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT; c.view = ultimo ? final_view : g_sal[i].view; c.loadOp = WGPULoadOp_Clear; c.storeOp = WGPUStoreOp_Store; c.clearValue = WGPUColor{0.0, 0.0, 0.0, 1.0};
        WGPURenderPassDescriptor rd = WGPU_RENDER_PASS_DESCRIPTOR_INIT; rd.colorAttachmentCount = 1; rd.colorAttachments = &c;
        WGPUPassTimestampWrites tw = WGPU_PASS_TIMESTAMP_WRITES_INIT; tw.querySet = g_sal_q; if (i == 0) tw.beginningOfPassWriteIndex = 0; if (ultimo) tw.endOfPassWriteIndex = 1;
        if (medir && (i == 0 || ultimo)) rd.timestampWrites = &tw;
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rd);
        wgpuRenderPassEncoderSetViewport(rp, ultimo ? static_cast<float>(P.ox) : 0.0f, ultimo ? static_cast<float>(P.oy) : 0.0f, static_cast<float>(q.dw), static_cast<float>(q.dh), 0.0f, 1.0f);
        wgpuRenderPassEncoderSetPipeline(rp, sal_pipeline(q.modo)); wgpuRenderPassEncoderSetBindGroup(rp, 0, q.modo == salida::original ? g_blit_group : g_sal[i].group, 0, nullptr);
        if (q.modo == salida::componer) wgpuRenderPassEncoderSetBindGroup(rp, 1, g_sal[i].origen, 0, nullptr);
        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0); wgpuRenderPassEncoderEnd(rp); wgpuRenderPassEncoderRelease(rp);
    }
}
bool sal_medir_inicio() {
    if (!salida::config().gpu || !g_timestamps || g_sal_qp) return false;
    if (!g_sal_q) { WGPUQuerySetDescriptor qd = WGPU_QUERY_SET_DESCRIPTOR_INIT; qd.type = WGPUQueryType_Timestamp; qd.count = 2; g_sal_q = wgpuDeviceCreateQuerySet(g_device, &qd);
        g_sal_qr = make_buffer(16, WGPUBufferUsage_QueryResolve | WGPUBufferUsage_CopySrc); g_sal_qm = make_buffer(16, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst); }
    return true;
}
void sal_medir_leer() {
    if (!g_sal_qok) return;
    if (const auto *t = static_cast<const std::uint64_t *>(wgpuBufferGetConstMappedRange(g_sal_qm, 0, 16)); t && t[1] > t[0]) salida::medir(static_cast<std::uint64_t>(static_cast<double>(t[1] - t[0]) * wgpuQueueGetTimestampPeriod(g_queue)));
    wgpuBufferUnmap(g_sal_qm); g_sal_qok = g_sal_qp = false;
}
void sal_volcar(WGPUTexture tex, std::uint32_t w, std::uint32_t h, const std::string &nombre) {
    const std::uint32_t paso = (w * 4 + 255) & ~255u; WGPUBuffer b = make_buffer(static_cast<std::uint64_t>(paso) * h, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g_device, nullptr); WGPUTexelCopyTextureInfo a = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT; a.texture = tex; WGPUTexelCopyBufferInfo d = WGPU_TEXEL_COPY_BUFFER_INFO_INIT; d.buffer = b; d.layout.bytesPerRow = paso; d.layout.rowsPerImage = h;
    const WGPUExtent3D e = {w, h, 1}; wgpuCommandEncoderCopyTextureToBuffer(enc, &a, &d, &e); WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, nullptr); wgpuQueueSubmit(g_queue, 1, &cmd); wgpuCommandBufferRelease(cmd); wgpuCommandEncoderRelease(enc);
    bool ok = false; WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT; cb.mode = WGPUCallbackMode_AllowProcessEvents; cb.userdata1 = &ok; cb.callback = [](WGPUMapAsyncStatus s, WGPUStringView, void *u, void *) { *static_cast<bool *>(u) = s == WGPUMapAsyncStatus_Success; };
    wgpuBufferMapAsync(b, WGPUMapMode_Read, 0, static_cast<std::size_t>(paso) * h, cb); wgpuDevicePoll(g_device, true, nullptr);
    if (ok) if (const void *p = wgpuBufferGetConstMappedRange(b, 0, static_cast<std::size_t>(paso) * h)) salida::guardar(nombre, w, h, static_cast<const std::uint8_t *>(p), paso);
    wgpuBufferUnmap(b); wgpuBufferRelease(b);
}

// Browsers copy writes above about 1 MiB through a slower path, so large uploads go in pieces.
// Bookkeeping after a submit, shared by the WebGPU and Direct3D 11 paths (moved out of submit unchanged).
void submit_done() {
    g_commands.clear();
    g_command_info.clear();
    ++g_serial;
    g_param_records.clear();
    g_arena.clear();
    const std::uint32_t o1c_used = g_decoded_used;
    g_decoded_used = 0;
    g_clut_loads = 0;
    o1a_audit_submit();
    o1c_audit_decoded(o1c_used);
    o1b_audit_submit(o1c_used);
    o1b_submit_reset();
}

#ifdef PS2_HAS_D3D11
void dx_submit();
#endif
void submit(WGPUTextureView present_view = nullptr) { cost::Scope scope(9);
    if (g_commands.empty() && !present_view) return;
#ifdef PS2_HAS_D3D11
    if (g_dx) {
        dx_submit();
        return;
    }
#endif
    if (g_profile_out && !present_view && g_timestamps && frame_count() >= g_profile_from && frame_count() < g_profile_to) {
        profile_submit();
        return;
    }
    ensure_capacity();
    wgpuQueueWriteBuffer(g_queue, g_data, 0, g_arena.data(), g_arena.size() * 4);
    wgpuQueueWriteBuffer(g_queue, g_params, 0, g_param_records.data(), g_param_records.size() * kParamStride);
    if (g_query_ready) {
        const void *mapped = wgpuBufferGetConstMappedRange(g_query_read, 0, 16);
        if (mapped) {
            std::uint64_t t[2];
            std::memcpy(t, mapped, sizeof t);
            if (t[1] > t[0]) {
                g_measured_ns += t[1] - t[0];
                ++g_measured;
            }
        }
        wgpuBufferUnmap(g_query_read);
        g_query_ready = g_query_pending = false;
    }
    const bool measure = g_timestamps && !g_query_pending;
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g_device, nullptr);
    WGPUPassTimestampWrites writes = WGPU_PASS_TIMESTAMP_WRITES_INIT;
    writes.querySet = g_queries;
    writes.beginningOfPassWriteIndex = 0;
    writes.endOfPassWriteIndex = 1;
    WGPUComputePassDescriptor cd = WGPU_COMPUTE_PASS_DESCRIPTOR_INIT;
    if (measure) cd.timestampWrites = &writes;
    WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(enc, &cd);
    WGPUComputePipeline current = nullptr;
    ++g_submits;
    ++g_total_passes;
    for (const Command &c : g_commands) {
        ++g_dispatches[c.pipeline];
        if (pipeline_for(c) != current) {
            wgpuComputePassEncoderSetPipeline(pass, pipeline_for(c));
            current = pipeline_for(c);
        }
        const std::uint32_t offset = c.param * kParamStride;
        wgpuComputePassEncoderSetBindGroup(pass, 0, g_group, 1, &offset);
        wgpuComputePassEncoderDispatchWorkgroups(pass, c.x, c.y, c.z);
    }
    wgpuComputePassEncoderEnd(pass);
    wgpuComputePassEncoderRelease(pass);
    if (measure) {
        wgpuCommandEncoderResolveQuerySet(enc, g_queries, 0, 2, g_query_resolve, 0);
        wgpuCommandEncoderCopyBufferToBuffer(enc, g_query_resolve, 0, g_query_read, 0, 16);
    }
    const bool sal_ts = present_view && sal_medir_inicio(); WGPUTexture sal_tex = nullptr; const salida::Plan &sal_p = g_sal_plan;
    const bool sal_volcado = present_view && salida::config().dump && frame_count() >= salida::config().dump;
    if (present_view && sal_p.n) {
        if (g_fx_pipe) fx_ensure_texture();
        sal_dibujar(enc, sal_p, g_fx_pipe ? g_fx_view : present_view, sal_ts);
        if (sal_volcado) { static SalidaPaso d; sal_textura(d, g_surface_width, g_surface_height); sal_tex = d.tex; sal_dibujar(enc, sal_p, d.view, false); }
        if (g_fx_pipe) {
            WGPURenderPassColorAttachment c2 = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT; c2.view = present_view; c2.loadOp = WGPULoadOp_Clear; c2.storeOp = WGPUStoreOp_Store; c2.clearValue = WGPUColor{0.0, 0.0, 0.0, 1.0};
            WGPURenderPassDescriptor r2 = WGPU_RENDER_PASS_DESCRIPTOR_INIT; r2.colorAttachmentCount = 1; r2.colorAttachments = &c2;
            WGPURenderPassEncoder p2 = wgpuCommandEncoderBeginRenderPass(enc, &r2); wgpuRenderPassEncoderSetPipeline(p2, g_fx_pipe); wgpuRenderPassEncoderSetBindGroup(p2, 0, g_fx_group, 0, nullptr);
            wgpuRenderPassEncoderDraw(p2, 3, 1, 0, 0); wgpuRenderPassEncoderEnd(p2); wgpuRenderPassEncoderRelease(p2);
        }
    } else if (present_view) for (int copia = 0; copia < (sal_volcado ? 2 : 1); ++copia) {
        WGPURenderPassColorAttachment color = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        color.view = present_view;
        color.loadOp = WGPULoadOp_Clear;
        color.storeOp = WGPUStoreOp_Store;
        color.clearValue = WGPUColor{0.0, 0.0, 0.0, 1.0};
        WGPURenderPassDescriptor rd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rd.colorAttachmentCount = 1;
        rd.colorAttachments = &color;
        if (g_fx_pipe) { fx_ensure_texture(); color.view = g_fx_view; }
        WGPUPassTimestampWrites sal_w = WGPU_PASS_TIMESTAMP_WRITES_INIT; if (sal_ts && !copia) { sal_w.querySet = g_sal_q; sal_w.beginningOfPassWriteIndex = 0; sal_w.endOfPassWriteIndex = 1; rd.timestampWrites = &sal_w; }
        if (copia) { static SalidaPaso d; sal_textura(d, g_surface_width, g_surface_height); sal_tex = d.tex; color.view = d.view; }
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rd);
        const float w = static_cast<float>(g_surface_width), h = static_cast<float>(g_surface_height);
        const float aspect = (g_options.widescreen || ps2::g_horplus) ? 16.0f / 9.0f : 4.0f / 3.0f;
        const float vw = std::min(w, h * aspect), vh = vw / aspect;
        wgpuRenderPassEncoderSetViewport(rp, (w - vw) * 0.5f, (h - vh) * 0.5f, vw, vh, 0.0f, 1.0f);
        wgpuRenderPassEncoderSetPipeline(rp, g_blit);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, g_blit_group, 0, nullptr);
        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
        if (g_fx_pipe && !copia) {
            WGPURenderPassColorAttachment c2 = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT; c2.view = present_view; c2.loadOp = WGPULoadOp_Clear; c2.storeOp = WGPUStoreOp_Store; c2.clearValue = WGPUColor{0.0, 0.0, 0.0, 1.0};
            WGPURenderPassDescriptor r2 = WGPU_RENDER_PASS_DESCRIPTOR_INIT; r2.colorAttachmentCount = 1; r2.colorAttachments = &c2;
            WGPURenderPassEncoder p2 = wgpuCommandEncoderBeginRenderPass(enc, &r2); wgpuRenderPassEncoderSetPipeline(p2, g_fx_pipe); wgpuRenderPassEncoderSetBindGroup(p2, 0, g_fx_group, 0, nullptr);
            wgpuRenderPassEncoderDraw(p2, 3, 1, 0, 0); wgpuRenderPassEncoderEnd(p2); wgpuRenderPassEncoderRelease(p2);
        }
    }
    if (sal_ts) { wgpuCommandEncoderResolveQuerySet(enc, g_sal_q, 0, 2, g_sal_qr, 0); wgpuCommandEncoderCopyBufferToBuffer(enc, g_sal_qr, 0, g_sal_qm, 0, 16); }
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, nullptr);
    wgpuQueueSubmit(g_queue, 1, &cmd);
    wgpuCommandBufferRelease(cmd);
    wgpuCommandEncoderRelease(enc);
    if (sal_ts) {
        g_sal_qp = true; WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT; cb.mode = WGPUCallbackMode_AllowProcessEvents;
        cb.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void *, void *) { if (status == WGPUMapAsyncStatus_Success) g_sal_qok = true; else g_sal_qp = false; };
        wgpuBufferMapAsync(g_sal_qm, WGPUMapMode_Read, 0, 16, cb);
    }
    if (sal_tex) {
        static bool hecho = false;
        if (!hecho) { hecho = true; for (std::uint32_t i = 0; i + 1 < sal_p.n; ++i) sal_volcar(g_sal[i].tex, g_sal[i].w, g_sal[i].h, std::to_string(i)); sal_volcar(sal_tex, g_surface_width, g_surface_height, "final"); }
    }
    if (measure) {
        g_query_pending = true;
        WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
        cb.mode = WGPUCallbackMode_AllowProcessEvents;
        cb.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void *, void *) {
            if (status == WGPUMapAsyncStatus_Success) g_query_ready = true;
            else g_query_pending = false;
        };
        wgpuBufferMapAsync(g_query_read, WGPUMapMode_Read, 0, 16, cb);
    }
#ifdef __EMSCRIPTEN__
    wgpuInstanceProcessEvents(g_instance);
#else
    wgpuDevicePoll(g_device, false, nullptr);
#endif
    submit_done();
}

void read_back(WGPUBuffer source, std::uint64_t bytes, void *out, std::uint64_t offset = 0) {
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g_device, nullptr);
    wgpuCommandEncoderCopyBufferToBuffer(enc, source, offset, g_readback, 0, bytes);
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, nullptr);
    wgpuQueueSubmit(g_queue, 1, &cmd);
    wgpuCommandBufferRelease(cmd);
    wgpuCommandEncoderRelease(enc);
    bool done = false;
    WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    cb.mode = WGPUCallbackMode_AllowProcessEvents;
    cb.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void *flag, void *) {
        if (status != WGPUMapAsyncStatus_Success) std::fprintf(stderr, "[gpu] map failed %d\n", static_cast<int>(status));
        *static_cast<bool *>(flag) = true;
    };
    cb.userdata1 = &done;
    wgpuBufferMapAsync(g_readback, WGPUMapMode_Read, 0, bytes, cb);
    wait_until(done);
    const void *mapped = wgpuBufferGetConstMappedRange(g_readback, 0, bytes);
    if (mapped) std::memcpy(out, mapped, bytes);
    wgpuBufferUnmap(g_readback);
}

void o1c_audit_decoded(std::uint32_t used) {
#ifdef O1C_AUDIT
    // Observer only (audit build): copy the decoded words written by the submit that just ended. Records are
    // {u64 frame, u32 index of submit inside that frame, u32 words} followed by the words. 256 MiB cap, then stop.
    if (!g_o1c_audit) return;
    const std::uint64_t frame = ps2::frame_count();
    if (frame != g_o1c_last_frame) { g_o1c_last_frame = frame; g_o1c_in_frame = 0; }
    const std::uint32_t index = g_o1c_in_frame++;
    if (!used || frame < g_o1c_from || frame >= g_o1c_from + g_o1c_count || g_o1c_truncated) return;
    if (g_o1c_bytes + used * 4ull > (256ull << 20)) { g_o1c_truncated = true; return; }
    std::vector<std::uint32_t> words(used);
    const std::uint64_t chunk = static_cast<std::uint64_t>(g_copy_words) * 4;
    for (std::uint64_t at = 0; at < used * 4ull; at += chunk)
        read_back(g_decoded, std::min<std::uint64_t>(chunk, used * 4ull - at), reinterpret_cast<std::uint8_t *>(words.data()) + at, at);
    const std::uint32_t head[2] = {index, used};
    if (std::fwrite(&frame, 8, 1, g_o1c_audit) != 1 || std::fwrite(head, 4, 2, g_o1c_audit) != 2 ||
        std::fwrite(words.data(), 4, used, g_o1c_audit) != used) std::abort();
    g_o1c_bytes += used * 4ull;
    ++g_o1c_records;
#else
    (void)used;
#endif
}

void o1b_audit_submit(std::uint32_t used) {
#ifdef O1B_AUDIT
    if (!g_o1b_aud || g_o1b_aud_recs.empty()) return;
    std::vector<std::uint32_t> clut(kClutSlots * kClutEntries);
    read_back(g_clut, clut.size() * 4, clut.data());
    std::vector<std::uint32_t> dec;
    const std::uint64_t frame = ps2::frame_count();
    const bool dec_window = frame >= g_o1b_dec_from && frame < g_o1b_dec_to && !g_o1b_aud_dec_cut;
    if (dec_window && used) {
        dec.resize(used);
        const std::uint64_t chunk = static_cast<std::uint64_t>(g_copy_words) * 4;
        for (std::uint64_t at = 0; at < used * 4ull; at += chunk)
            read_back(g_decoded, std::min<std::uint64_t>(chunk, used * 4ull - at), reinterpret_cast<std::uint8_t *>(dec.data()) + at, at);
    }
    std::fputc('S', g_o1b_aud); std::fwrite(&frame, 8, 1, g_o1b_aud);
    for (const O1bAudRec &r : g_o1b_aud_recs) {
        if (r.slot >= kClutSlots) std::abort();
        std::string key(reinterpret_cast<const char *>(clut.data() + static_cast<std::size_t>(r.slot) * kClutEntries), kClutEntries * 4);
        auto it = g_o1b_aud_pal.find(key);
        std::uint32_t pid;
        if (it == g_o1b_aud_pal.end()) {
            pid = static_cast<std::uint32_t>(g_o1b_aud_pal.size());
            g_o1b_aud_pal.emplace(key, pid);
            std::fputc('P', g_o1b_aud); std::fwrite(&pid, 4, 1, g_o1b_aud); std::fwrite(key.data(), 1, key.size(), g_o1b_aud);
        } else pid = it->second;
        std::uint32_t tid = 0xFFFFFFFFu;   // not decoded (alternative path)
        if (r.dec != 0xFFFFFFFFu) {
            tid = 0xFFFFFFFEu;             // decoded, outside the decoded-content window
            if (dec_window && r.dec + static_cast<std::uint64_t>(r.words) <= used) {
                std::string tk(reinterpret_cast<const char *>(dec.data() + r.dec), static_cast<std::size_t>(r.words) * 4);
                auto jt = g_o1b_aud_tex.find(tk);
                if (jt == g_o1b_aud_tex.end()) {
                    tid = static_cast<std::uint32_t>(g_o1b_aud_tex.size());
                    g_o1b_aud_tex.emplace(tk, tid);
                    std::fputc('T', g_o1b_aud); std::fwrite(&tid, 4, 1, g_o1b_aud); std::fwrite(&r.words, 4, 1, g_o1b_aud);
                    std::fwrite(tk.data(), 1, tk.size(), g_o1b_aud);
                    g_o1b_aud_dec_bytes += tk.size();
                    if (g_o1b_aud_dec_bytes > (768ull << 20)) g_o1b_aud_dec_cut = true;
                } else tid = jt->second;
            }
        }
        std::fputc('D', g_o1b_aud); std::fwrite(&pid, 4, 1, g_o1b_aud); std::fwrite(&tid, 4, 1, g_o1b_aud);
        ++g_o1b_aud_draws;
    }
    g_o1b_aud_recs.clear();
#else
    (void)used;
#endif
}

void o1a_audit_submit() {
    if (!g_o1a_audit || g_o1a_bindings.empty()) return;
    std::vector<std::uint32_t> values(kClutSlots * kClutEntries);
    read_back(g_clut, values.size() * 4, values.data());
    for (const auto &b : g_o1a_bindings) {
        if (b.slot >= kClutSlots) std::abort();
        if (std::fwrite(&b.draw, sizeof b.draw, 1, g_o1a_audit) != 1 ||
            std::fwrite(values.data() + b.slot * kClutEntries, 4, kClutEntries, g_o1a_audit) != kClutEntries) std::abort();
    }
    g_o1a_bindings.clear();
}

std::uint32_t make_setup(const State &st, std::uint64_t attr, std::uint32_t *w) {
    const Context &c = st.ctx[(attr >> 9) & 1u];
    std::uint32_t flags = 0;
    if (attr & 0x8u) flags |= 1u;
    if (attr & 0x10u) flags |= 2u;
    if (attr & 0x20u) flags |= 4u;
    if (attr & 0x40u) flags |= 8u;
    if (attr & 0x100u) flags |= 16u;
    if ((c.zbuf >> 32) & 1u) flags |= 32u;
    if (c.test & 1u) flags |= 64u;
    if ((c.test >> 14) & 1u) flags |= 128u;
    if ((c.test >> 15) & 1u) flags |= 256u;
    if ((c.test >> 16) & 1u) flags |= 512u;
    if (st.pabe & 1u) flags |= 1024u;
    if (st.colclamp & 1u) flags |= 2048u;
    if (c.fba & 1u) flags |= 4096u;
    if ((c.tex0 >> 34) & 1u) flags |= 8192u;
    if ((c.tex1 >> 5) & 1u) flags |= 16384u;
    if ((st.texa >> 15) & 1u) flags |= 32768u;
    const std::uint32_t zpsm = 0x30u | (static_cast<std::uint32_t>(c.zbuf >> 24) & 0xFu);
    w[0] = flags;
    w[1] = (static_cast<std::uint32_t>(c.frame) & 0x1FFu) * 32u;
    w[2] = static_cast<std::uint32_t>(c.frame >> 16) & 0x3Fu;
    w[3] = static_cast<std::uint32_t>(c.frame >> 24) & 0x3Fu;
    w[4] = static_cast<std::uint32_t>(c.frame >> 32);
    w[5] = (static_cast<std::uint32_t>(c.zbuf) & 0x1FFu) * 32u;
    w[6] = zpsm;
    w[7] = (static_cast<std::uint32_t>(c.test >> 1) & 7u) | ((static_cast<std::uint32_t>(c.test >> 12) & 3u) << 4) |
           ((static_cast<std::uint32_t>(c.test >> 17) & 3u) << 8) | ((static_cast<std::uint32_t>(c.alpha) & 0xFFu) << 12) |
           ((static_cast<std::uint32_t>(c.tex0 >> 35) & 3u) << 20) | ((static_cast<std::uint32_t>(c.clamp) & 0xFu) << 24) |
           ((static_cast<std::uint32_t>(st.scanmsk) & 3u) << 28);
    w[8] = static_cast<std::uint32_t>(c.test >> 4) & 0xFFu;
    w[9] = static_cast<std::uint32_t>(c.alpha >> 32) & 0xFFu;
    w[10] = (static_cast<std::uint32_t>(c.scissor) & 0x7FFu) | ((static_cast<std::uint32_t>(c.scissor >> 16) & 0x7FFu) << 16);
    w[11] = (static_cast<std::uint32_t>(c.scissor >> 32) & 0x7FFu) | ((static_cast<std::uint32_t>(c.scissor >> 48) & 0x7FFu) << 16);
    w[12] = static_cast<std::uint32_t>(c.tex0) & 0x3FFFu;
    w[13] = static_cast<std::uint32_t>(c.tex0 >> 14) & 0x3Fu;
    w[14] = static_cast<std::uint32_t>(c.tex0 >> 20) & 0x3Fu;
    w[15] = std::min<std::uint32_t>(static_cast<std::uint32_t>(c.tex0 >> 26) & 0xFu, 10u) | (std::min<std::uint32_t>(static_cast<std::uint32_t>(c.tex0 >> 30) & 0xFu, 10u) << 8);
    w[16] = static_cast<std::uint32_t>(c.tex0 >> 51) & 0xFu;
    w[17] = static_cast<std::uint32_t>(c.tex0 >> 56) & 0x1Fu;
    w[18] = (static_cast<std::uint32_t>(c.clamp >> 4) & 0x3FFu) | ((static_cast<std::uint32_t>(c.clamp >> 14) & 0x3FFu) << 16);
    w[19] = (static_cast<std::uint32_t>(c.clamp >> 24) & 0x3FFu) | ((static_cast<std::uint32_t>(c.clamp >> 34) & 0x3FFu) << 16);
    w[20] = (static_cast<std::uint32_t>(st.texa) & 0xFFu) | ((static_cast<std::uint32_t>(st.texa >> 32) & 0xFFu) << 8);
    w[21] = static_cast<std::uint32_t>(st.fogcol) & 0xFFFFFFu;
    w[22] = g_clut_slot;
    w[23] = z_max(zpsm);
    w[24] = 0xFFFFFFFFu;
    return flags;
}

bool texel_rect(const std::uint32_t *setup, const Vertex *v, int count, std::uint32_t prim, bool fst, int rect[4]) {
    const int tw = 1 << (setup[15] & 0xFFu), th = 1 << (setup[15] >> 8);
    float u0 = 1e30f, v0 = 1e30f, u1 = -1e30f, v1 = -1e30f;
    for (int i = 0; i < count; ++i) {
        float u, t;
        if (fst) {
            u = static_cast<float>(v[i].u) / 16.0f;
            t = static_cast<float>(v[i].v) / 16.0f;
        } else {
            const float q = prim == 6 ? v[count - 1].q : v[i].q;
            if (!(q > 0.0f) || !(v[0].q > 0.0f) || !(v[count - 1].q > 0.0f)) return false;
            u = v[i].s / q * static_cast<float>(tw);
            t = v[i].t / q * static_cast<float>(th);
        }
        if (!std::isfinite(u) || !std::isfinite(t)) return false;
        u0 = std::min(u0, u);
        u1 = std::max(u1, u);
        v0 = std::min(v0, t);
        v1 = std::max(v1, t);
    }
    const auto axis = [](std::uint32_t mode, float lo, float hi, int size, std::uint32_t clamp, int &a, int &b) {
        a = static_cast<int>(std::floor(lo)) - 1;
        b = static_cast<int>(std::ceil(hi)) + 1;
        switch (mode) {
        case 0:
            if (a < 0 || b >= size) {
                a = 0;
                b = size - 1;
            }
            return true;
        case 1:
            a = std::clamp(a, 0, size - 1);
            b = std::clamp(b, 0, size - 1);
            return true;
        case 2: {
            const int minv = static_cast<int>(clamp & 0x3FFu), maxv = static_cast<int>(clamp >> 16);
            a = std::clamp(a, minv, std::max(minv, maxv));
            b = std::clamp(b, minv, std::max(minv, maxv));
            return true;
        }
        default: return false;
        }
    };
    int ua, ub, va, vb;
    if (!axis((setup[7] >> 24) & 3u, u0, u1, tw, setup[18], ua, ub) || !axis((setup[7] >> 26) & 3u, v0, v1, th, setup[19], va, vb)) return false;
    rect[0] = std::max(ua, 0);
    rect[1] = std::max(va, 0);
    rect[2] = std::max(ub, 0);
    rect[3] = std::max(vb, 0);
    return true;
}

bool shares_frame(const std::uint32_t *setup, const Batch &b) {
    const auto wide = [](std::uint32_t psm) { return psm == PSMCT32 || psm == PSMCT24 || psm == PSMT8H || psm == PSMT4HL || psm == PSMT4HH; };
    return setup[12] == b.fbp && setup[13] == b.fbw && (setup[14] == b.fpsm || (wide(setup[14]) && wide(b.fpsm)));
}

bool drawn_under(const Batch &b, const int rect[4]) {
    const auto hits = [&](int x0, int y0, int x1, int y1) { return rect[0] <= x1 && x0 <= rect[2] && rect[1] <= y1 && y0 <= rect[3]; };
    const std::size_t prims = b.boxes.size() / 2;
    if (prims > 64) return hits(b.minx, b.miny, b.maxx, b.maxy);
    for (std::size_t i = 0; i < prims; ++i) {
        const std::uint32_t lo = b.boxes[i * 2], hi = b.boxes[i * 2 + 1];
        if (hits(static_cast<int>(lo & 0xFFFFu), static_cast<int>(lo >> 16), static_cast<int>(hi & 0xFFFFu), static_cast<int>(hi >> 16))) return true;
    }
    return false;
}

void attrs(std::uint32_t *rec, int n, const Vertex &v, bool fst, const Vertex *color) {
    const Vertex &c = color ? *color : v;
    rec[12 + n] = c.r | (static_cast<std::uint32_t>(c.g) << 8) | (static_cast<std::uint32_t>(c.b) << 16) | (static_cast<std::uint32_t>(c.a) << 24);
    rec[15 + n * 3] = f2u(fst ? static_cast<float>(v.u) : v.s);
    rec[16 + n * 3] = f2u(fst ? static_cast<float>(v.v) : v.t);
    rec[17 + n * 3] = f2u(fst ? 1.0f : v.q);
    rec[11] |= static_cast<std::uint32_t>(v.f) << (8 * n);
}

#ifdef PS2_HAS_D3D11
// ---- Silicio F5: Direct3D 11 backend. Everything above (batching, plans, caches, parameter records, arena) is shared;
// these functions replace only the WebGPU calls of the public entry points, in the same order and with the same data.
std::vector<dx::Cmd> g_dx_cmds;

void dx_submit() {
    if (g_commands.empty()) return;
    std::uint64_t ns = 0;
    if (dx::poll_timestamp(ns)) {
        g_measured_ns += ns;
        ++g_measured;
    }
    ++g_submits;
    ++g_total_passes;
    g_dx_cmds.clear();
    for (const Command &c : g_commands) {
        ++g_dispatches[c.pipeline];
        g_dx_cmds.push_back({c.z > 1 ? 9u : static_cast<std::uint32_t>(c.pipeline), c.x, c.y, c.z, c.param});
    }
    dx::run(g_dx_cmds.data(), g_dx_cmds.size(), g_param_records.data(), g_param_records.size(), kParamStride, g_arena.data(), g_arena.size() * 4, g_timestamps);
    submit_done();
}

bool init_dx(Mode m) {
    if (const char *scale = std::getenv("PS2_SCALE")) {
        unsigned a = 1, b = 0;
        if (std::sscanf(scale, "%ux%u", &a, &b) < 2) b = a;   // "N" or anisotropic "AxB", as the WebGPU init
        g_sx = std::clamp<std::uint32_t>(a, 1u, 4u); g_sy = std::clamp<std::uint32_t>(b, 1u, 4u);
    }
    g_scale = g_sx == g_sy ? g_sx : (g_sx | (g_sy << 16));
    g_copy_words = (1u << 20) * (g_sx * g_sy);
    g_tiles_per_row = (2048 * static_cast<int>(std::max(g_sx, g_sy)) + 15) / 16;
    g_tile_count.assign(static_cast<std::size_t>(g_tiles_per_row) * g_tiles_per_row, 0);
    g_tile_fill.assign(static_cast<std::size_t>(g_tiles_per_row) * g_tiles_per_row, 0);
    g_field_words = (1u << 19) * (g_sx * g_sy);
    std::vector<std::uint32_t> tables;
    swizzle_tables(tables);
    std::uint64_t bytes[dx::kBufs] = {};
    bytes[dx::kVram] = static_cast<std::uint64_t>(kMemorySize) * (g_sx * g_sy);
    bytes[dx::kTables] = tables.size() * 4;
    bytes[dx::kClut] = static_cast<std::uint64_t>(kClutSlots) * kClutEntries * 4;
    bytes[dx::kScratch] = (static_cast<std::uint64_t>(g_copy_words) + ((std::getenv("PS2_PROG") && std::strcmp(std::getenv("PS2_PROG"), "0") != 0) ? 4ull : 2ull) * g_field_words) * 4;
    bytes[dx::kCache] = static_cast<std::uint64_t>(kCacheWords) * 4;
    bytes[dx::kDecoded] = static_cast<std::uint64_t>(kDecodedWords) * 4;
    if (!dx::init(g_sx, g_sy, bytes, tables.data(), tables.size())) {
        std::fprintf(stderr, "[gpu] Direct3D 11 initialisation failed\n");
        std::exit(4);
    }
    g_dx = true;
    if (std::getenv("PS2_GPU_PROFILE")) std::fprintf(stderr, "[d3d11] PS2_GPU_PROFILE is WebGPU-only: ignored\n");
    if (const char *decode = std::getenv("PS2_DECODE")) g_decode = std::atoi(decode) != 0;
    g_cache_copy.assign(kCacheWords, 0);
    g_timestamps = dx::timestamps();
    if (const char *db = std::getenv("PS2_GPU_DECODE_BATCH"); db && std::strcmp(db, "on") == 0) g_dbatch = true;
    std::fprintf(stderr, "[o1c] decode_batch=%s max_jobs=%u words=%u\n", g_dbatch ? "on" : "off", kDecodeBatchMax, kDecodeBatchWords);
    init_options();
    g_mode = m;
    return true;
}

void dx_wait_idle() {
    flush_all();
    submit();
    dx::wait_idle();
}

struct DxPending {
    dx::Staging *slot = nullptr;
    std::uint8_t *memory = nullptr;
    std::uint32_t offset = 0, bytes = 0, serial = 0;
    bool busy = false;
} g_dx_pending;

bool dx_download_async(std::uint8_t *memory, std::uint32_t offset, std::uint32_t bytes, std::uint32_t serial) {
    if (!g_dx_pending.slot) g_dx_pending.slot = dx::staging_create();
    if (g_dx_pending.busy) {
        if (!dx::staging_take(g_dx_pending.slot, g_dx_pending.memory + g_dx_pending.offset, g_dx_pending.bytes, false)) return false;
        g_dx_pending.busy = false;
    }
    flush_all();
    if ((g_sx * g_sy) != 1) dispatch_linear(kResolve, bytes / 4, push_params({offset / 4}));
    submit();
    dx::staging_copy(g_dx_pending.slot, (g_sx * g_sy) == 1 ? dx::kVram : dx::kScratch, offset, bytes);
    g_dx_pending.memory = memory;
    g_dx_pending.offset = offset;
    g_dx_pending.bytes = bytes;
    g_dx_pending.serial = serial;
    g_dx_pending.busy = true;
    return true;
}

bool dx_finish_download(std::uint32_t serial) {
    if (!g_dx_pending.busy || g_dx_pending.serial != serial) return false;
    const bool done = dx::staging_take(g_dx_pending.slot, g_dx_pending.memory + g_dx_pending.offset, g_dx_pending.bytes, true);
    g_dx_pending.busy = false;
    return done;
}

void dx_download(std::uint8_t *memory, std::uint32_t offset, std::uint32_t bytes) {
    flush_all();
    if ((g_sx * g_sy) != 1) dispatch_linear(kResolve, bytes / 4, push_params({offset / 4}));
    submit();
    dx::read((g_sx * g_sy) == 1 ? dx::kVram : dx::kScratch, offset, bytes, memory + offset);
}

void dx_read_state(std::vector<std::uint32_t> &vram, std::uint32_t &scale, std::vector<std::uint32_t> &clut) {
    flush_all();
    submit();
    scale = g_scale;
    vram.resize(static_cast<std::size_t>(kMemorySize / 4) * (g_sx * g_sy));
    dx::read(dx::kVram, 0, vram.size() * 4, vram.data());
    if (g_sx != g_sy) {   // ESC (propuesta B): anisotropic state saved in v0.1.0 format (scale 1 + sample 0), as the WebGPU read_state
        const std::size_t n = g_sx * g_sy, words = kMemorySize / 4;
        for (std::size_t w = 0; w < words; ++w) vram[w] = vram[w * n];
        vram.resize(words); scale = 1;
    }
    clut.resize(kClutEntries);
    dx::read(dx::kClut, static_cast<std::uint64_t>(g_clut_slot) * kClutEntries * 4, kClutEntries * 4, clut.data());
}

void dx_write_state(const std::vector<std::uint32_t> &vram, std::uint32_t scale, const std::vector<std::uint32_t> &clut) {
    dx_wait_idle();
    o1b_invalidate_all();
    const std::size_t words = kMemorySize / 4;
    const std::uint32_t fx = scale & 0xFFFFu, fy = scale >> 16 ? scale >> 16 : fx;  // N or A|B<<16, as the WebGPU write_state
    const std::uint32_t to = (g_sx * g_sy);
    const bool same = fx == g_sx && fy == g_sy;
    std::fill(std::begin(g_rendered), std::end(g_rendered), same && to > 1);
    if (same && vram.size() == words * to) {
        dx::write(dx::kVram, 0, vram.data(), vram.size() * 4);
    } else {
        const std::size_t stride = vram.size() / words;
        if (stride == 0 || vram.size() != words * stride) { std::fprintf(stderr, "[gpu] GS state with invalid VRAM size; ignored\n"); return; }
        std::vector<std::uint32_t> layers(words * to);
        for (std::size_t w = 0; w < words; ++w)
            for (std::uint32_t k = 0; k < to; ++k) layers[w * to + k] = vram[w * stride];
        dx::write(dx::kVram, 0, layers.data(), layers.size() * 4);
    }
    if (clut.size() >= kClutEntries) dx::write(dx::kClut, static_cast<std::uint64_t>(g_clut_slot) * kClutEntries * 4, clut.data(), kClutEntries * 4);
    dx_wait_idle();
}

std::uint32_t g_dx_surface_width = 0, g_dx_surface_height = 0;

bool dx_attach_surface(const SurfaceTarget &target) {
    if (g_mode != Mode::primary || target.kind != SurfaceTarget::Win32) return false;
    g_dx_surface_width = target.width;
    g_dx_surface_height = target.height;
    const char *fxaa = std::getenv("PS2_FXAA");
    return dx::attach(target.surface, target.width, target.height, fxaa && std::strcmp(fxaa, "0") != 0);
}

void dx_resize_surface(std::uint32_t width, std::uint32_t height) {
    g_dx_surface_width = width;
    g_dx_surface_height = height;
    dx::resize(width, height);
}

bool dx_has_surface() { return dx::has_surface(); }

// dx_present: Direct3D 11 tail of the shared present() below (same blit parameters as WebGPU; optional D3D11-only output filter).
std::uint32_t dx_filter() {
    // PS2_D3D11_FILTER (D3D11 only): sharp (default: same sampling as WebGPU, including the v0.2.1 eje bit), integer, bilinear, lanczos.
    static const std::uint32_t filter = [] {
        const char *f = std::getenv("PS2_D3D11_FILTER");
        if (!f || !std::strcmp(f, "sharp")) return 0u;
        if (!std::strcmp(f, "integer")) return 1u;
        if (!std::strcmp(f, "bilinear")) return 2u;
        if (!std::strcmp(f, "lanczos")) return 3u;
        std::fprintf(stderr, "[d3d11] unknown PS2_D3D11_FILTER=%s: sharp\n", f);
        return 0u;
    }();
    return filter;
}

struct DxCopy {
    dx::Staging *slot = nullptr;
    std::uint64_t order = 0;
    std::uint32_t width = 0, height = 0;
    bool busy = false;
};
DxCopy g_dx_copies[3];
std::uint64_t g_dx_copy_order = 0;
std::vector<std::uint32_t> g_dx_frame;

bool dx_display_async(const DisplaySource &src, std::vector<std::uint32_t> &rgba, std::uint32_t &width, std::uint32_t &height) {
    // Newest finished copy wins; it and every older copy are released (same policy as the WebGPU three-slot ring).
    // Copies finish in submission order, so walk from the newest busy slot down to the first one that is ready.
    DxCopy *newest = nullptr;
    std::uint64_t below = ~0ull;
    for (int n = 0; n < 3 && !newest; ++n) {
        DxCopy *cand = nullptr;
        for (DxCopy &c : g_dx_copies)
            if (c.busy && c.order < below && (!cand || c.order > cand->order)) cand = &c;
        if (!cand) break;
        below = cand->order;
        g_dx_frame.resize(static_cast<std::size_t>(cand->width) * cand->height);
        if (dx::staging_take(cand->slot, g_dx_frame.data(), static_cast<std::uint64_t>(cand->width) * cand->height * 4, false)) newest = cand;
    }
    if (newest) rgba.swap(g_dx_frame);
    if (newest) {
        width = newest->width;
        height = newest->height;
        for (DxCopy &c : g_dx_copies)
            if (c.busy && c.order <= newest->order) c.busy = false;
    }
    DxCopy *slot = nullptr;
    for (DxCopy &c : g_dx_copies)
        if (!c.busy) slot = &c;
    if (slot) {
        if (!slot->slot) slot->slot = dx::staging_create();
        const std::uint64_t bytes = static_cast<std::uint64_t>(src.width) * src.height * (g_sx * g_sy) * 4;
        flush_all();
        const std::uint32_t param = push_params({src.fbp, src.fbw, src.psm, src.dbx, src.dby, src.width, src.height, c1_param(src.halved, false)});
        g_commands.push_back({kDisplay, (src.width * g_sx + 7) / 8, (src.height * g_sy + 7) / 8, param});
        submit();
        dx::staging_copy(slot->slot, dx::kScratch, 0, bytes);
        slot->busy = true;
        slot->order = ++g_dx_copy_order;
        slot->width = src.width * g_sx;
        slot->height = src.height * g_sy;
    }
    return newest != nullptr;
}

bool dx_display(const DisplaySource &src, std::vector<std::uint32_t> &rgba, std::uint32_t &width, std::uint32_t &height) {
    flush_all();
    const std::uint32_t param = push_params({src.fbp, src.fbw, src.psm, src.dbx, src.dby, src.width, src.height, c1_param(src.halved, false)});
    g_commands.push_back({kDisplay, (src.width * g_sx + 7) / 8, (src.height * g_sy + 7) / 8, param});
    submit();
    width = src.width * g_sx;
    height = src.height * g_sy;
    rgba.resize(static_cast<std::size_t>(width) * height);
    dx::read(dx::kScratch, 0, rgba.size() * 4, rgba.data());
    return true;
}
#endif

}

Mode mode() { return g_mode; }

void init_options() {
    if (const char *ob = std::getenv("PS2_GPU_CLUT_O1B"); ob && std::strcmp(ob, "on") == 0) {
        g_o1b = true;
        if (const char *wy = std::getenv("PS2_GPU_CLUT_O1B_WAYS")) g_o1b_ways = std::clamp<std::uint32_t>(static_cast<std::uint32_t>(std::atoi(wy)), 1u, kO1bMaxWays);
        g_o1b_prov.assign(static_cast<std::size_t>(kClutSlots) * kO1bSegs, 0);
        g_o1b_hlo.assign(kClutSlots, 0);
        g_o1b_hhi.assign(kClutSlots, 0);
        g_o1b_cls.assign(kO1bClassCap, O1bClass{});
        g_clut_alloc = g_clut_slot;
        o1b_invalidate_all();
        g_o1bs.invalidations = 0;
    }
    std::fprintf(stderr, "[o1b] mode=%s ways=%u model_bytes=%llu\n", g_o1b ? "on" : "off", g_o1b_ways,
                 (unsigned long long)(g_o1b ? g_o1b_prov.size() * 8 + g_o1b_hlo.size() * 16 + g_o1b_cls.size() * sizeof(O1bClass) + sizeof g_o1b_way + sizeof g_o1b_ref + sizeof g_o1b_page : 0));
#ifdef O1B_TIMING
    { const auto a = std::chrono::steady_clock::now(); const std::uint64_t c = __rdtsc();
      while (std::chrono::steady_clock::now() - a < std::chrono::milliseconds(30)) {}
      g_o1b_tsc_per_ns = static_cast<double>(__rdtsc() - c) / static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - a).count()); }
#endif
#ifdef O1B_AUDIT
    if (const char *ap = std::getenv("PS2_O1B_AUDIT"); ap && *ap) {
        const char *f = std::getenv("PS2_O1B_AUDIT_FROM"), *t = std::getenv("PS2_O1B_AUDIT_TO"), *df = std::getenv("PS2_O1B_AUDIT_DEC_FROM"), *dt = std::getenv("PS2_O1B_AUDIT_DEC_TO");
        if (!f || !t || !df || !dt) std::abort();
        g_o1b_aud_from = std::strtoull(f, nullptr, 10); g_o1b_aud_to = std::strtoull(t, nullptr, 10);
        g_o1b_dec_from = std::strtoull(df, nullptr, 10); g_o1b_dec_to = std::strtoull(dt, nullptr, 10);
        g_o1b_aud = std::fopen(ap, "wb");
        if (!g_o1b_aud) std::abort();
    }
#endif
#ifdef O1C_AUDIT
    if (const char *path = std::getenv("PS2_GPU_DECODED_AUDIT"); path && *path) {
        const char *af = std::getenv("PS2_GPU_DECODED_AUDIT_FRAME"), *ac = std::getenv("PS2_GPU_DECODED_AUDIT_COUNT");
        if (!af || !ac) std::abort();
        g_o1c_from = std::strtoull(af, nullptr, 10);
        g_o1c_count = std::strtoull(ac, nullptr, 10);
        g_o1c_audit = std::fopen(path, "wb");
        if (!g_o1c_audit || g_o1c_count == 0 || g_o1c_count > 64) std::abort();
    }
#endif
    const char *o1a = std::getenv("PS2_GPU_CLUT_O1A");
    g_o1a = o1a && std::strcmp(o1a, "on") == 0;
    const char *audit = std::getenv("PS2_GPU_CLUT_AUDIT");
    if (audit && *audit) {
        const char *af = std::getenv("PS2_GPU_CLUT_AUDIT_FRAME");
        if (!af) std::abort();
        g_o1a_audit_frame = std::strtoull(af, nullptr, 10);
        if (const char *ac = std::getenv("PS2_GPU_CLUT_AUDIT_COUNT")) g_o1a_audit_count = std::clamp<std::uint64_t>(std::strtoull(ac, nullptr, 10), 1, 64);
        g_o1a_audit = std::fopen(audit, "wb");
        if (!g_o1a_audit) std::abort();
        g_o1a_bindings.reserve(65536);
    }
}

bool init(Mode m) {
    if (m == Mode::off) return false;
#ifdef PS2_HAS_D3D11
    if (dx::requested()) return init_dx(m);
#endif
#ifdef __EMSCRIPTEN__
    g_instance = wgpuCreateInstance(nullptr);
#else
    WGPUInstanceExtras extras = {};
    extras.chain.sType = static_cast<WGPUSType>(WGPUSType_InstanceExtras);
    extras.backends = WGPUInstanceBackend_Primary;
    const char *backend = std::getenv("PS2_BACKEND");
    if (backend && std::strcmp(backend, "auto") != 0) {
        if (std::strcmp(backend, "d3d12") == 0) extras.backends = WGPUInstanceBackend_DX12;
        else if (std::strcmp(backend, "vulkan") == 0) extras.backends = WGPUInstanceBackend_Vulkan;
        else { std::fprintf(stderr, "[gpu] invalid PS2_BACKEND=%s\n", backend); std::exit(2); }
    }
    WGPUInstanceDescriptor id = WGPU_INSTANCE_DESCRIPTOR_INIT;
    id.nextInChain = &extras.chain;
    g_instance = wgpuCreateInstance(&id);
#endif
    if (!g_instance) return false;
    WGPUAdapter adapter = nullptr;
    bool adapter_done = false;
    WGPURequestAdapterOptions options = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    options.powerPreference = std::getenv("PS2_GPU_LOW_POWER") ? WGPUPowerPreference_LowPower : WGPUPowerPreference_HighPerformance;
    options.forceFallbackAdapter = std::getenv("PS2_GPU_FALLBACK") != nullptr;
    WGPURequestAdapterCallbackInfo acb = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    acb.mode = WGPUCallbackMode_AllowSpontaneous;
    acb.callback = [](WGPURequestAdapterStatus status, WGPUAdapter a, WGPUStringView, void *out, void *done) {
        if (status == WGPURequestAdapterStatus_Success) *static_cast<WGPUAdapter *>(out) = a;
        *static_cast<bool *>(done) = true;
    };
    acb.userdata1 = &adapter;
    acb.userdata2 = &adapter_done;
    wgpuInstanceRequestAdapter(g_instance, &options, acb);
    while (!adapter_done) pump();
    if (!adapter) {
        std::fprintf(stderr, "[gpu] no adapter\n");
        if (std::getenv("PS2_BACKEND")) std::exit(3);
        return false;
    }
    WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
    if (wgpuAdapterGetInfo(adapter, &info) == WGPUStatus_Success) {
        std::fprintf(stderr, "[gpu] backend=%u %.*s (%.*s)\n", static_cast<unsigned>(info.backendType), static_cast<int>(info.device.length), info.device.data, static_cast<int>(info.description.length), info.description.data);
        if (const char* requested=std::getenv("PS2_BACKEND")) {
            if ((std::strcmp(requested,"d3d12")==0 && info.backendType!=WGPUBackendType_D3D12) ||
                (std::strcmp(requested,"vulkan")==0 && info.backendType!=WGPUBackendType_Vulkan)) {
                std::fprintf(stderr,"[gpu] requested backend mismatch\n");std::exit(5);
            }
        }
        wgpuAdapterInfoFreeMembers(info);
    }
    WGPULimits supported = WGPU_LIMITS_INIT;
    wgpuAdapterGetLimits(adapter, &supported);
    WGPULimits limits = WGPU_LIMITS_INIT;
    limits.maxStorageBufferBindingSize = supported.maxStorageBufferBindingSize;
    limits.maxBufferSize = supported.maxBufferSize;
    WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
    dd.requiredLimits = &limits;
    const WGPUFeatureName timestamp_feature = WGPUFeatureName_TimestampQuery;
    g_timestamps = wgpuAdapterHasFeature(adapter, WGPUFeatureName_TimestampQuery);
    if (g_timestamps) {
        dd.requiredFeatureCount = 1;
        dd.requiredFeatures = &timestamp_feature;
    }
    dd.uncapturedErrorCallbackInfo.callback = on_error;
    bool device_done = false;
    WGPURequestDeviceCallbackInfo dcb = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dcb.mode = WGPUCallbackMode_AllowSpontaneous;
    dcb.callback = [](WGPURequestDeviceStatus status, WGPUDevice d, WGPUStringView message, void *out, void *done) {
        if (status == WGPURequestDeviceStatus_Success) *static_cast<WGPUDevice *>(out) = d;
        else std::fprintf(stderr, "[gpu] device: %.*s\n", static_cast<int>(message.length), message.data);
        *static_cast<bool *>(done) = true;
    };
    dcb.userdata1 = &g_device;
    dcb.userdata2 = &device_done;
    wgpuAdapterRequestDevice(adapter, &dd, dcb);
    while (!device_done) pump();
    g_adapter = adapter;
    if (!g_device) { if(std::getenv("PS2_BACKEND")) std::exit(4); return false; }
    g_queue = wgpuDeviceGetQueue(g_device);

    if (const char *spec = std::getenv("PS2_GPU_PROFILE")) {
        char path[512] = {};
        unsigned long long a = 0, z = 0;
        if (std::sscanf(spec, "%llu,%llu,%511s", &a, &z, path) == 3) {
            g_profile_out = std::fopen(path, "w");
            g_profile_from = a;
            g_profile_to = z;
        }
    }
    if (const char *scale = std::getenv("PS2_SCALE")) {
        unsigned a = 1, b = 0;
        if (std::sscanf(scale, "%ux%u", &a, &b) < 2) b = a;   // "N" convencional o "AxB" anisotropo
        g_sx = std::clamp<std::uint32_t>(a, 1u, 4u); g_sy = std::clamp<std::uint32_t>(b, 1u, 4u);
    }
    g_scale = g_sx == g_sy ? g_sx : (g_sx | (g_sy << 16));
    g_copy_words = (1u << 20) * (g_sx * g_sy);
    g_tiles_per_row = (2048 * static_cast<int>(std::max(g_sx, g_sy)) + 15) / 16;
    g_tile_count.assign(static_cast<std::size_t>(g_tiles_per_row) * g_tiles_per_row, 0);
    g_tile_fill.assign(static_cast<std::size_t>(g_tiles_per_row) * g_tiles_per_row, 0);
    g_field_words = (1u << 19) * (g_sx * g_sy);
    g_vram = make_buffer(static_cast<std::uint64_t>(kMemorySize) * (g_sx * g_sy), WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc | WGPUBufferUsage_CopyDst);
    std::vector<std::uint32_t> tables;
    swizzle_tables(tables);
    g_tables = make_buffer(tables.size() * 4, WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);
    wgpuQueueWriteBuffer(g_queue, g_tables, 0, tables.data(), tables.size() * 4);
    g_clut = make_buffer(static_cast<std::uint64_t>(kClutSlots) * kClutEntries * 4, WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc | WGPUBufferUsage_CopyDst);
    g_scratch = make_buffer((static_cast<std::uint64_t>(g_copy_words) + ((std::getenv("PS2_PROG") && std::strcmp(std::getenv("PS2_PROG"), "0") != 0) ? 4ull : 2ull) * g_field_words) * 4, WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc);
    g_cache = make_buffer(static_cast<std::uint64_t>(kCacheWords) * 4, WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);
#if defined(O1C_AUDIT) || defined(O1B_AUDIT)
    g_decoded = make_buffer(static_cast<std::uint64_t>(kDecodedWords) * 4, WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc);
#else
    g_decoded = make_buffer(static_cast<std::uint64_t>(kDecodedWords) * 4, WGPUBufferUsage_Storage);
#endif
    if (const char *decode = std::getenv("PS2_DECODE")) g_decode = std::atoi(decode) != 0;
    g_cache_copy.assign(kCacheWords, 0);
    g_readback = make_buffer(static_cast<std::uint64_t>(g_copy_words) * 4, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
    if (g_timestamps) {
        WGPUQuerySetDescriptor qd = WGPU_QUERY_SET_DESCRIPTOR_INIT;
        qd.type = WGPUQueryType_Timestamp;
        qd.count = 2;
        g_queries = wgpuDeviceCreateQuerySet(g_device, &qd);
        g_query_resolve = make_buffer(16, WGPUBufferUsage_QueryResolve | WGPUBufferUsage_CopySrc);
        g_query_read = make_buffer(16, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
    }

    WGPUBindGroupLayoutEntry le[8] = {};
    const WGPUBufferBindingType types[8] = {WGPUBufferBindingType_Storage, WGPUBufferBindingType_ReadOnlyStorage, WGPUBufferBindingType_Uniform,
                                            WGPUBufferBindingType_ReadOnlyStorage, WGPUBufferBindingType_Storage, WGPUBufferBindingType_Storage,
                                            WGPUBufferBindingType_ReadOnlyStorage, WGPUBufferBindingType_Storage};
    for (int i = 0; i < 8; ++i) {
        le[i] = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        le[i].binding = static_cast<std::uint32_t>(i);
        le[i].visibility = WGPUShaderStage_Compute;
        le[i].buffer.type = types[i];
        le[i].buffer.hasDynamicOffset = i == 2;
        le[i].buffer.minBindingSize = i == 2 ? kParamStride : 0;
    }
    WGPUBindGroupLayoutDescriptor ld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    ld.entryCount = 8;
    ld.entries = le;
    g_layout = wgpuDeviceCreateBindGroupLayout(g_device, &ld);
    WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pld.bindGroupLayoutCount = 1;
    pld.bindGroupLayouts = &g_layout;
    g_pipeline_layout = wgpuDeviceCreatePipelineLayout(g_device, &pld);

    WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT;
    source.code = view(kGsShader);
    WGPUShaderModuleDescriptor md = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    md.nextInChain = &source.chain;
    WGPUShaderModule module = wgpuDeviceCreateShaderModule(g_device, &md);
    for (int i = 0; i < kPipelines; ++i) {
        WGPUComputePipelineDescriptor cd = WGPU_COMPUTE_PIPELINE_DESCRIPTOR_INIT;
        cd.layout = g_pipeline_layout;
        cd.compute.module = module;
        cd.compute.entryPoint = view(kEntryPoints[i]);
        WGPUConstantEntry constant = WGPU_CONSTANT_ENTRY_INIT;
        WGPUConstantEntry constants[2] = {WGPU_CONSTANT_ENTRY_INIT, WGPU_CONSTANT_ENTRY_INIT};
        constants[0].key = view("SCALE_X"); constants[0].value = static_cast<double>(g_sx);
        constants[1].key = view("SCALE_Y"); constants[1].value = static_cast<double>(g_sy);
        cd.compute.constantCount = 2;
        cd.compute.constants = constants;
        g_pipelines[i] = wgpuDeviceCreateComputePipeline(g_device, &cd);
        if (!g_pipelines[i]) return false;
    }
    wgpuShaderModuleRelease(module);
    if (const char *db = std::getenv("PS2_GPU_DECODE_BATCH"); db && std::strcmp(db, "on") == 0) {
        const std::string text = std::string(kGsShader) + kDecodeBatchWgsl;
        WGPUShaderSourceWGSL bsrc = WGPU_SHADER_SOURCE_WGSL_INIT;
        bsrc.code = view(text.c_str());
        WGPUShaderModuleDescriptor bmd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
        bmd.nextInChain = &bsrc.chain;
        wgpuDevicePushErrorScope(g_device, WGPUErrorFilter_Validation);
        WGPUShaderModule bmod = wgpuDeviceCreateShaderModule(g_device, &bmd);
        WGPUComputePipeline made = nullptr;
        if (bmod) {
            WGPUComputePipelineDescriptor bcd = WGPU_COMPUTE_PIPELINE_DESCRIPTOR_INIT;
            bcd.layout = g_pipeline_layout;
            bcd.compute.module = bmod;
            bcd.compute.entryPoint = view("decode_batch");
            WGPUConstantEntry bconstant = WGPU_CONSTANT_ENTRY_INIT;
            WGPUConstantEntry bconstants[2] = {WGPU_CONSTANT_ENTRY_INIT, WGPU_CONSTANT_ENTRY_INIT};
            bconstants[0].key = view("SCALE_X"); bconstants[0].value = static_cast<double>(g_sx);
            bconstants[1].key = view("SCALE_Y"); bconstants[1].value = static_cast<double>(g_sy);
            bcd.compute.constantCount = 2;
            bcd.compute.constants = bconstants;
            made = wgpuDeviceCreateComputePipeline(g_device, &bcd);
        }
        struct PopResult { bool done = false, error = false; } pop;
        WGPUPopErrorScopeCallbackInfo pcb = WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;
        pcb.mode = WGPUCallbackMode_AllowSpontaneous;
        pcb.callback = [](WGPUPopErrorScopeStatus status, WGPUErrorType type, WGPUStringView, void *u, void *) {
            auto *r = static_cast<PopResult *>(u);
            r->error = status != WGPUPopErrorScopeStatus_Success || type != WGPUErrorType_NoError;
            r->done = true;
        };
        pcb.userdata1 = &pop;
        wgpuDevicePopErrorScope(g_device, pcb);
        while (!pop.done) pump();
        if (bmod) wgpuShaderModuleRelease(bmod);
        if (made && !pop.error) {
            g_decode_batch = made;
            g_dbatch = true;
        } else {
            if (made) wgpuComputePipelineRelease(made);
            std::fprintf(stderr, "[o1c] decode_batch unavailable on this device: original decode path kept\n");
        }
    }
    std::fprintf(stderr, "[o1c] decode_batch=%s max_jobs=%u words=%u\n", g_dbatch ? "on" : "off", kDecodeBatchMax, kDecodeBatchWords);
    ensure_capacity();
    init_options();
    g_mode = m;
    return true;
}

// ===== PROGRESIVO F2 (P1A v2, laboratorio) =====
struct Slot { std::uint32_t dest = ~0u, src = ~0u, cw = 0, ch = 0, tiles = 0; bool valid = false; std::uint64_t period = ~0ull; };
struct Prog {
    std::uint32_t disp_fbp = ~0u, disp_prev = ~0u, disp_w = 0, disp_h = 0; bool disp_field = false;
    int cur = -1; bool in_pass = false; std::uint32_t pass_draws = 0, caps = 0, inval = 0;
    std::uint64_t n = 0, presents = 0, prog = 0, held = 0, fb_noslot = 0, fb_sig = 0, fb_invalid = 0, fb_dim = 0, fb_notfield = 0, captures = 0, invalidations = 0, adv = 0;
    Slot s[2]; FILE *log = nullptr;
};
Prog g_prog;
std::uint32_t slot_base(int i) { return g_copy_words + (2u + static_cast<std::uint32_t>(i)) * g_field_words; }
bool prog_enabled() { static const bool on = [] { const char *e = std::getenv("PS2_PROG"); return e && std::strcmp(e, "0") != 0; }(); return on; }
void prog_invalidate(std::uint32_t fbp) { for (Slot &x : g_prog.s) if (x.valid && x.dest == fbp) { x.valid = false; ++g_prog.invalidations; ++g_prog.inval; } }
bool shown_buffer(std::uint32_t fbp) { return fbp == g_prog.disp_fbp || fbp == g_prog.disp_prev; }
void prog_capture(std::uint32_t dest, std::uint32_t tbp, std::uint64_t tex0) {
    int i = (g_prog.s[0].dest == dest) ? 0 : (g_prog.s[1].dest == dest) ? 1 : (g_prog.s[0].period <= g_prog.s[1].period || g_prog.s[0].period == ~0ull) ? 0 : 1;
    if (g_prog.s[0].period == ~0ull) i = (g_prog.s[1].dest == dest) ? 1 : 0;
    Slot &x = g_prog.s[i];
    const bool dup = x.valid && x.period == g_prog.n;  // segunda captura del mismo bufer en el mismo periodo
    flush_all();
    const std::uint32_t tbw = static_cast<std::uint32_t>(tex0 >> 14) & 0x3Fu, tpsm = static_cast<std::uint32_t>(tex0 >> 20) & 0x3Fu;
    x.dest = dest; x.src = tbp; x.tiles = 1; x.cw = g_prog.disp_w; x.ch = g_prog.disp_h; x.period = g_prog.n; x.valid = !dup;
    const std::uint32_t p = push_params({tbp, tbw, tpsm, 0u, 0u, x.cw, x.ch, 0u, slot_base(i), slot_base(i)});
    g_commands.push_back({kDisplay, (x.cw * g_sx + 7) / 8, (x.ch * g_sy + 7) / 8, p});
    g_prog.cur = i; ++g_prog.caps; ++g_prog.captures;
    if (dup) { ++g_prog.invalidations; ++g_prog.inval; }
}
void prog_note_draw(const Context &c, std::uint64_t attr) {
    if (!prog_enabled() || g_prog.disp_fbp == ~0u) return;
    const std::uint32_t fbp = (static_cast<std::uint32_t>(c.frame) & 0x1FFu) * 32u, tbp = static_cast<std::uint32_t>(c.tex0) & 0x3FFFu;
    const bool tme = (attr >> 4) & 1u;
    const bool passlike = tme && g_prog.disp_field && shown_buffer(fbp) && tbp != fbp && !shown_buffer(tbp) && (tbp & 31u) == 0u;
    if (g_prog.in_pass && g_prog.cur >= 0 && passlike && fbp == g_prog.s[g_prog.cur].dest && tbp == g_prog.s[g_prog.cur].src) { ++g_prog.pass_draws; ++g_prog.s[g_prog.cur].tiles; return; }
    g_prog.in_pass = false;
    if (passlike) {
        prog_capture(fbp, tbp, c.tex0); g_prog.in_pass = true; g_prog.pass_draws = 1;
        return;
    }
    prog_invalidate(fbp);  // cualquier otro dibujo sobre un bufer capturado lo invalida
}
void prog_note_xfer(std::uint32_t dbp) {
    if (!prog_enabled()) return;
    for (Slot &x : g_prog.s) if (x.valid && dbp >= x.dest && dbp < x.dest + 32u * 70u) { x.valid = false; ++g_prog.invalidations; ++g_prog.inval; }
}
// ===== fin PROGRESIVO F2 =====
void draw(const State &st, const Vertex *v, int count) {
    if (g_image.active && !g_image.pending.empty()) flush_image();
    std::uint64_t attr = st.prim;
    if (!(st.prmodecont & 1u)) attr = (st.prim & 7u) | (st.prmode & ~7ull);
    const std::uint32_t prim = static_cast<std::uint32_t>(st.prim) & 7u;
    const Context &c = st.ctx[(attr >> 9) & 1u];
    prog_note_draw(c, attr);  // PROGRESIVO F1
    SetupCache &cache = g_setup_cache;
    if (cache.generation != g_setup_generation || cache.attr != attr || cache.clut != g_clut_slot) {
        cache.generation = g_setup_generation;
        cache.attr = attr;
        cache.clut = g_clut_slot;
        const std::uint32_t *w = cache.setup;
        cache.flags = make_setup(st, attr, cache.setup);
        cache.key = static_cast<std::uint64_t>(w[1]) | (static_cast<std::uint64_t>(w[2]) << 14) | (static_cast<std::uint64_t>(w[3]) << 20) |
                    (static_cast<std::uint64_t>(w[5]) << 26) | (static_cast<std::uint64_t>(w[6]) << 40);
        if (cache.flags & 2u) {
            const std::uint32_t tw = w[15] & 0xFFu, th = w[15] >> 8;
            const int tex_w = std::max(1 << tw, static_cast<int>(w[18] >> 16) + 1), tex_h = std::max(1 << th, static_cast<int>(w[19] >> 16) + 1);
            cache.tex = region(w[12], w[13], w[14], 0, 0, tex_w - 1, tex_h - 1);
        }
    }
    const std::uint32_t *setup = cache.setup;
    const std::uint32_t flags = cache.flags;
    const bool fst = flags & 16u, iip = flags & 1u;
    const int ofx = static_cast<int>(c.xyoffset & 0xFFFFu), ofy = static_cast<int>((c.xyoffset >> 32) & 0xFFFFu);
    const int scax0 = static_cast<int>(setup[10] & 0xFFFFu), scax1 = static_cast<int>(setup[10] >> 16);
    const int scay0 = static_cast<int>(setup[11] & 0xFFFFu), scay1 = static_cast<int>(setup[11] >> 16);
    const auto sx = [&](const Vertex &p) { return (static_cast<float>(p.x) - static_cast<float>(ofx)) / 16.0f; };
    const auto sy = [&](const Vertex &p) { return (static_cast<float>(p.y) - static_cast<float>(ofy)) / 16.0f; };
    const float samples_x = static_cast<float>(g_sx), samples_y = static_cast<float>(g_sy);
    const auto first = [&](float lo) { return static_cast<int>(std::floor(std::ceil(lo * samples_x) / samples_x)); };
    const auto first_y = [&](float lo) { return static_cast<int>(std::floor(std::ceil(lo * samples_y) / samples_y)); };

    std::uint32_t rec[kPrimWords] = {};
    int minx, miny, maxx, maxy;
    switch (prim) {
    case 3: case 4: case 5: {
        if (count < 3) return;
        const float x0 = sx(v[0]), y0 = sy(v[0]), x1 = sx(v[1]), y1 = sy(v[1]), x2 = sx(v[2]), y2 = sy(v[2]);
        const float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
        if (area == 0.0f) return;
        minx = std::max(scax0, first(std::min(x0, std::min(x1, x2))));
        maxx = std::min(scax1, static_cast<int>(std::ceil(std::max(x0, std::max(x1, x2)))) - 1);
        miny = std::max(scay0, first_y(std::min(y0, std::min(y1, y2))));
        maxy = std::min(scay1, static_cast<int>(std::ceil(std::max(y0, std::max(y1, y2)))) - 1);
        rec[1] = 0;
        const float xy[6] = {x0, y0, x1, y1, x2, y2};
        for (int i = 0; i < 6; ++i) rec[4 + i] = f2u(xy[i]);
        rec[10] = f2u(1.0f / area);
        const float sg = area > 0.0f ? 1.0f : -1.0f;
        const auto inclusive = [&](float ax, float ay, float bx, float by) {
            const float gx = (ay - by) * sg, gy = (bx - ax) * sg;
            return gx > 0.0f || (gx == 0.0f && gy > 0.0f);
        };
        rec[27] = (inclusive(x1, y1, x2, y2) ? 1u : 0u) | (inclusive(x2, y2, x0, y0) ? 2u : 0u) | (inclusive(x0, y0, x1, y1) ? 4u : 0u);
        for (int i = 0; i < 3; ++i) attrs(rec, i, v[i], fst, iip ? nullptr : &v[2]);
        rec[24] = v[0].z;
        rec[25] = f2u(static_cast<float>(static_cast<std::int64_t>(v[1].z) - static_cast<std::int64_t>(v[0].z)));
        rec[26] = f2u(static_cast<float>(static_cast<std::int64_t>(v[2].z) - static_cast<std::int64_t>(v[0].z)));
        break;
    }
    case 6: {
        const float x0 = sx(v[0]), y0 = sy(v[0]), x1 = sx(v[1]), y1 = sy(v[1]);
        minx = std::max(scax0, static_cast<int>(std::ceil(std::min(x0, x1))));
        maxx = std::min(scax1, static_cast<int>(std::ceil(std::max(x0, x1))) - 1);
        miny = std::max(scay0, static_cast<int>(std::ceil(std::min(y0, y1))));
        maxy = std::min(scay1, static_cast<int>(std::ceil(std::max(y0, y1))) - 1);
        rec[1] = 1;
        rec[4] = f2u(x0);
        rec[5] = f2u(y0);
        rec[6] = f2u(x1 - x0);
        rec[7] = f2u(y1 - y0);
        attrs(rec, 0, v[0], fst, nullptr);
        attrs(rec, 1, v[1], fst, nullptr);
        rec[24] = v[1].z;
        break;
    }
    case 1: case 2: {
        const float x0 = sx(v[0]), y0 = sy(v[0]), x1 = sx(v[1]), y1 = sy(v[1]);
        const int steps = static_cast<int>(std::max(std::fabs(x1 - x0), std::fabs(y1 - y0)));
        minx = std::max(scax0, static_cast<int>(std::floor(std::min(x0, x1))) - 1);
        maxx = std::min(scax1, static_cast<int>(std::ceil(std::max(x0, x1))) + 1);
        miny = std::max(scay0, static_cast<int>(std::floor(std::min(y0, y1))) - 1);
        maxy = std::min(scay1, static_cast<int>(std::ceil(std::max(y0, y1))) + 1);
        rec[1] = 2;
        rec[4] = f2u(x0);
        rec[5] = f2u(y0);
        rec[6] = f2u(x1);
        rec[7] = f2u(y1);
        rec[8] = static_cast<std::uint32_t>(steps);
        attrs(rec, 0, v[0], fst, iip ? nullptr : &v[1]);
        attrs(rec, 1, v[1], fst, nullptr);
        rec[24] = v[0].z;
        rec[25] = f2u(static_cast<float>(static_cast<std::int64_t>(v[1].z) - static_cast<std::int64_t>(v[0].z)));
        break;
    }
    case 0: {
        const int x = static_cast<int>(sx(v[0])), y = static_cast<int>(sy(v[0]));
        minx = maxx = x;
        miny = maxy = y;
        if (x < scax0 || x > scax1 || y < scay0 || y > scay1) return;
        rec[1] = 3;
        rec[4] = static_cast<std::uint32_t>(x);
        rec[5] = static_cast<std::uint32_t>(y);
        attrs(rec, 0, v[0], fst, nullptr);
        rec[24] = v[0].z;
        break;
    }
    default:
        return;
    }
    minx = std::max(minx, 0);
    miny = std::max(miny, 0);
    maxx = std::min(maxx, 2047);
    maxy = std::min(maxy, 2047);
    if (minx > maxx || miny > maxy) return;

    Batch &b = g_batch;
    const bool zte = flags & 512u;
    const std::uint64_t key = cache.key;
    if (b.key != ~0ull && b.key != key) emit_all();
    const Range &tex = cache.tex;
    if (flags & 2u) {
        if (!b.prims.empty()) {
            batch_ranges();
            const auto written = [&](const Range &t) { return t.overlaps(b.fb_range.lo, b.fb_range.hi) || (b.zwrite && t.overlaps(b.z_range.lo, b.z_range.hi)); };
            int rect[4];
            if (written(tex)) {
                if (!texel_rect(setup, v, count, prim, fst, rect)) {
                    emit_all();
                } else {
                    const Range used = region(setup[12], setup[13], setup[14], rect[0], rect[1], rect[2], rect[3]);
                    const bool small = rect[2] - rect[0] < 64 && rect[3] - rect[1] < 64;
                    const bool cached = b.texflushes == g_texflushes && small && shares_frame(setup, b);
                    const bool frame = !cached && (shares_frame(setup, b) ? drawn_under(b, rect) : used.overlaps(b.fb_range.lo, b.fb_range.hi));
                    if ((frame || (b.zwrite && used.overlaps(b.z_range.lo, b.z_range.hi))) && !(fx5_level() == 2 && fx5::bbox_free(setup, rect))) emit_all();
                }
            }
        }
    }
    if (b.prims.empty()) {
        b.texflushes = g_texflushes;
        b.key = key;
        b.fbp = setup[1];
        b.fbw = setup[2];
        b.fpsm = setup[3];
        b.zbp = setup[5];
        b.zpsm = setup[6];
        b.zte = false;
        b.zwrite = false;
        b.rx1 = -2;
    }
    b.zte = b.zte || zte;
    b.zwrite = b.zwrite || (zte && !(flags & 32u));
    const std::size_t setups = b.setups.size() / kSetupWords;
    std::uint32_t setup_index;
    if (setups && std::memcmp(b.setups.data() + (setups - 1) * kSetupWords, setup, kSetupWords * 4) == 0) {
        setup_index = static_cast<std::uint32_t>(setups - 1);
    } else {
        setup_index = static_cast<std::uint32_t>(setups);
        b.setups.insert(b.setups.end(), setup, setup + kSetupWords);
    }
    if (flags & 2u) {
        if (g_batch_reads.empty() || g_batch_reads.back().lo != tex.lo || g_batch_reads.back().hi != tex.hi) {
            bool known = false;
            for (const Range &t : g_batch_reads) known = known || (t.lo <= tex.lo && tex.hi <= t.hi);
            if (!known) g_batch_reads.push_back(tex);
        }
    }
    rec[0] = setup_index;
    rec[2] = static_cast<std::uint32_t>(minx) | (static_cast<std::uint32_t>(miny) << 16);
    rec[3] = static_cast<std::uint32_t>(maxx) | (static_cast<std::uint32_t>(maxy) << 16);
    b.prims.insert(b.prims.end(), rec, rec + kPrimWords);
    b.boxes.push_back(rec[2]);
    b.boxes.push_back(rec[3]);
    b.minx = std::min(b.minx, minx);
    b.miny = std::min(b.miny, miny);
    b.maxx = std::max(b.maxx, maxx);
    b.maxy = std::max(b.maxy, maxy);
    if (b.prims.size() >= kPrimWords * 65536) emit_all();
}

void image_begin(const State &s) {
    prog_note_xfer(static_cast<std::uint32_t>(s.bitbltbuf >> 32) & 0x3FFFu);  // PROGRESIVO F1
    flush_image();
    Image &im = g_image;
    const std::uint64_t buf = s.bitbltbuf, pos = s.trxpos, reg = s.trxreg;
    im = Image{};
    im.dbp = static_cast<std::uint32_t>(buf >> 32) & 0x3FFFu;
    im.dbw = static_cast<std::uint32_t>(buf >> 48) & 0x3Fu;
    im.dpsm = static_cast<std::uint32_t>(buf >> 56) & 0x3Fu;
    im.dsax = static_cast<std::uint32_t>(pos >> 32) & 0x7FFu;
    im.dsay = static_cast<std::uint32_t>(pos >> 48) & 0x7FFu;
    im.rrw = static_cast<std::uint32_t>(reg) & 0xFFFu;
    im.total = im.rrw * (static_cast<std::uint32_t>(reg >> 32) & 0xFFFu);
    im.bpp = bits_per_pixel(im.dpsm);
    im.id = ++g_image_ids ? g_image_ids : ++g_image_ids;
    im.active = im.total != 0;
}

void image_data(const std::uint8_t *data, std::size_t bytes) {
    Image &im = g_image;
    if (!im.active) return;
    if (im.pending.empty() && !im.lead_bits) {
        const std::uint64_t used = queue_upload(data, bytes, 0);
        const std::size_t whole = static_cast<std::size_t>(used / 8);
        if (im.done < im.total && whole < bytes) im.pending.assign(data + whole, data + bytes);
        im.lead_bits = static_cast<std::uint32_t>(used % 8);
        finish_image_if_done();
        return;
    }
    im.pending.insert(im.pending.end(), data, data + bytes);
}

void local_copy(const State &s) {
    prog_note_xfer(static_cast<std::uint32_t>(s.bitbltbuf >> 32) & 0x3FFFu);  // PROGRESIVO F1
    flush_all();
    const std::uint64_t buf = s.bitbltbuf, pos = s.trxpos, reg = s.trxreg;
    const std::uint32_t w = static_cast<std::uint32_t>(reg) & 0xFFFu, h = static_cast<std::uint32_t>(reg >> 32) & 0xFFFu;
    if (!w || !h) return;
    mark_rendered(pages(static_cast<std::uint32_t>(buf >> 32) & 0x3FFFu, static_cast<std::uint32_t>(buf >> 48) & 0x3Fu, static_cast<std::uint32_t>(buf >> 56) & 0x3Fu,
                        static_cast<int>(pos >> 32) & 0x7FF, static_cast<int>(pos >> 48) & 0x7FF, (static_cast<int>(pos >> 32) & 0x7FF) + static_cast<int>(w) - 1,
                        (static_cast<int>(pos >> 48) & 0x7FF) + static_cast<int>(h) - 1));
    const std::uint32_t read = push_params({static_cast<std::uint32_t>(buf) & 0x3FFFu, static_cast<std::uint32_t>(buf >> 16) & 0x3Fu, static_cast<std::uint32_t>(buf >> 24) & 0x3Fu,
                                            static_cast<std::uint32_t>(pos) & 0x7FFu, static_cast<std::uint32_t>(pos >> 16) & 0x7FFu, w, h});
    const std::uint32_t write = push_params({static_cast<std::uint32_t>(buf >> 32) & 0x3FFFu, static_cast<std::uint32_t>(buf >> 48) & 0x3Fu, static_cast<std::uint32_t>(buf >> 56) & 0x3Fu,
                                             static_cast<std::uint32_t>(pos >> 32) & 0x7FFu, static_cast<std::uint32_t>(pos >> 48) & 0x7FFu, w, h,
                                             static_cast<std::uint32_t>(pos >> 59) & 3u});
    dispatch_linear(kCopyRead, w * h * (g_sx * g_sy), read);
    dispatch_linear(kCopyWrite, w * h * (g_sx * g_sy), write);
}

void load_clut(std::uint64_t tex0, std::uint64_t texclut) {
    flush_image();
    if (g_clut_loads + 2 >= kClutSlots) {
        emit_all();
        submit();
    }
    const std::uint32_t psm = static_cast<std::uint32_t>(tex0 >> 20) & 0x3Fu;
    const std::uint32_t cpsm = (static_cast<std::uint32_t>(tex0 >> 51) & 0xFu) == 0 ? PSMCT32 : static_cast<std::uint32_t>(tex0 >> 51) & 0xFu;
    const std::uint32_t next = g_o1b ? o1b_next() : (g_clut_slot + 1) % kClutSlots;
    const std::uint32_t tc = static_cast<std::uint32_t>(texclut);
    const std::uint32_t cbp = static_cast<std::uint32_t>(tex0 >> 37) & 0x3FFFu, csm = static_cast<std::uint32_t>(tex0 >> 55) & 1u;
    const std::uint32_t cbw = tc & 0x3Fu, cou = (tc >> 6) & 0x3Fu, cov = (tc >> 12) & 0x3FFu;
    PreOp op;
    op.clut = true;
    const std::uint32_t rec[10] = {g_clut_slot, next, cbp, cpsm, csm, static_cast<std::uint32_t>(tex0 >> 56) & 0x1Fu, (psm == PSMT8 || psm == PSMT8H) ? 1u : 0u, cbw, cou, cov};
    std::memcpy(op.rec, rec, sizeof rec);
    op.range = csm ? region(cbp, cbw, cpsm, static_cast<int>(cou * 16), static_cast<int>(cov), static_cast<int>(cou * 16 + 255), static_cast<int>(cov))
                   : region(cbp, 1, cpsm, 0, 0, 15, 15);
    ++g_o1a_seen;
    // Last queued CLUT output is the current generation. No intervening upload,
    // copy, restore or emitted batch is permitted. A conflicting pending batch
    // would cause queue_pre to flush, so never bypass that boundary.
    if (g_o1a && !g_pre.empty()) {
        const PreOp &last = g_pre.back();
        if (last.clut && last.rec[1] == g_clut_slot &&
            std::memcmp(last.rec + 2, op.rec + 2, 8 * sizeof(std::uint32_t)) == 0 &&
            !batch_conflict(op.range, true)) {
            ++g_o1a_skipped;
            return;
        }
    }
    if (g_o1b) {
        ++g_o1bs.seen;
#ifdef O1B_TIMING
        const std::uint64_t t0 = __rdtsc();
#endif
        // Exactly what queue_pre would do first. It must happen before the version is read: a conflicting pending
        // batch runs before this load on the GPU and its writes must be part of the load's class.
        if (batch_conflict(op.range, true)) emit_all();
        const std::uint32_t src = g_clut_slot;
        const std::uint64_t *sp = &g_o1b_prov[static_cast<std::size_t>(src) * kO1bSegs];
        std::uint64_t cls = 0, lo = 0, hi = 0;
        std::uint32_t first = 0, count = 0;
        if (csm != 0) {
            ++g_o1bs.csm2;   // CSM2: original path; destination content treated as unknown (fresh ids below)
        } else {
            cls = o1b_class(op.rec + 2, o1b_sig(op.range));
#ifdef O1B_TIMING
            const std::uint64_t t1 = __rdtsc(); g_o1b_tsc[0] += t1 - t0;
#endif
            // load_clut CSM1: 4-bit writes entries ((csa & 15) * 16 + k) & 255 (segment csa & 15); 8-bit writes 0..255.
            const bool eight = op.rec[6] != 0;
            first = eight ? 0u : (op.rec[5] & 15u);
            count = eight ? 16u : 1u;
            const std::uint64_t mc = o1b_m(cls);
            if (eight) { for (std::uint32_t i = 0; i < 16; ++i) lo ^= o1b_rot(mc, i); }
            else lo = g_o1b_hlo[src] ^ o1b_rot(o1b_m(sp[first]), first) ^ o1b_rot(mc, first);
            hi = g_o1b_hhi[src];
            const std::uint64_t h = lo ^ hi;   // filter only; the decision is the full 32-segment comparison below
#ifdef O1B_TIMING
            const std::uint64_t t2 = __rdtsc(); g_o1b_tsc[1] += t2 - t1;
#endif
            for (std::uint32_t i = 0; i < g_o1b_nways; ++i) {
                O1bWay &wy = g_o1b_way[i];
                if (wy.hash != h) continue;
                const std::uint64_t *cp = &g_o1b_prov[static_cast<std::size_t>(wy.slot) * kO1bSegs];
                bool same = true;
                for (std::uint32_t k = 0; k < kO1bSegs && same; ++k) same = cp[k] == ((k - first) < count ? cls : sp[k]);
                if (!same) continue;
                wy.last = ++g_o1b_tick;
                ++g_o1bs.hits;
                if (wy.slot == src) ++g_o1bs.hits_current;
                std::uint32_t dd = (g_clut_alloc + kClutSlots - wy.slot) % kClutSlots, b = 0;
                while (dd > 1 && b < 11) { dd >>= 1; ++b; }
                ++g_o1bs.dist[b];
                g_clut_slot = wy.slot;   // identical 512 entries already live in this submit: no load is emitted
#ifdef O1B_TIMING
                g_o1b_tsc[2] += __rdtsc() - t2; g_o1b_tsc[5] += __rdtsc() - t0;
#endif
                return;
            }
#ifdef O1B_TIMING
            g_o1b_tsc[2] += __rdtsc() - t2;
#endif
            ++g_o1bs.misses;
#ifdef O1B_AUDIT
            for (std::uint32_t i = 0; i < g_o1b_nways; ++i) {
                const std::uint64_t *p = &g_o1b_prov[static_cast<std::size_t>(g_o1b_way[i].slot) * kO1bSegs];
                bool same = true;
                for (std::uint32_t q = 0; q < count; ++q) same = same && p[first + q] == cls;
                if (same) { ++g_o1bs.miss_inherit; break; }   // same written part, different inherited part
            }
#endif
        }
#ifdef O1B_TIMING
        const std::uint64_t t3 = __rdtsc();
#endif
        queue_pre(op);
        std::uint64_t *dp = &g_o1b_prov[static_cast<std::size_t>(next) * kO1bSegs];   // next != src (ring rule)
        std::memcpy(dp, sp, kO1bSegs * sizeof(std::uint64_t));
        if (csm != 0) { for (std::uint32_t k = 0; k < kO1bSegs; ++k) dp[k] = o1b_fresh(); o1b_rehash(next); }
        else { for (std::uint32_t q = 0; q < count; ++q) dp[first + q] = cls; g_o1b_hlo[next] = lo; g_o1b_hhi[next] = hi; }
        g_clut_slot = next;
        g_clut_alloc = next;
        o1b_ref(next);
        o1b_cache_insert(next);
        ++g_clut_loads;
#ifdef O1B_TIMING
        const std::uint64_t t4 = __rdtsc(); g_o1b_tsc[3] += t4 - t3; g_o1b_tsc[5] += t4 - t0;
#endif
        return;
    }
    queue_pre(op);
    g_clut_slot = next;
    ++g_clut_loads;
}

void texflush() { ++g_texflushes; }

void flush() {
    if (g_mode == Mode::off) return;
    flush_all();
    submit();
}

void wait_idle() {
    if (g_dx) { dx_wait_idle(); return; }
    flush_all();
    submit();
    bool done = false;
    WGPUQueueWorkDoneCallbackInfo cb = WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;
    cb.mode = WGPUCallbackMode_AllowProcessEvents;
    cb.callback = [](WGPUQueueWorkDoneStatus, WGPUStringView, void *flag, void *) { *static_cast<bool *>(flag) = true; };
    cb.userdata1 = &done;
    wgpuQueueOnSubmittedWorkDone(g_queue, cb);
    wait_until(done);
}

struct PendingDownload {
    WGPUBuffer buffer = nullptr;
    std::uint64_t capacity = 0;
    std::uint8_t *memory = nullptr;
    std::uint32_t offset = 0, bytes = 0, serial = 0;
    bool busy = false, ready = false;
} g_pending;

void collect_download() {
    if (!g_pending.busy || !g_pending.ready) return;
    const void *mapped = wgpuBufferGetConstMappedRange(g_pending.buffer, 0, g_pending.bytes);
    if (mapped) std::memcpy(g_pending.memory + g_pending.offset, mapped, g_pending.bytes);
    wgpuBufferUnmap(g_pending.buffer);
    g_pending.busy = g_pending.ready = false;
}

bool download_async(std::uint8_t *memory, std::uint32_t offset, std::uint32_t bytes, std::uint32_t serial) {
    if (g_dx) return dx_download_async(memory, offset, bytes, serial);
    collect_download();
    if (g_pending.busy) return false;
    if (g_pending.capacity < bytes) {
        if (g_pending.buffer) wgpuBufferRelease(g_pending.buffer);
        g_pending.capacity = bytes;
        g_pending.buffer = make_buffer(bytes, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
    }
    flush_all();
    if ((g_sx * g_sy) != 1) dispatch_linear(kResolve, bytes / 4, push_params({offset / 4}));
    submit();
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g_device, nullptr);
    wgpuCommandEncoderCopyBufferToBuffer(enc, (g_sx * g_sy) == 1 ? g_vram : g_scratch, offset, g_pending.buffer, 0, bytes);
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, nullptr);
    wgpuQueueSubmit(g_queue, 1, &cmd);
    wgpuCommandBufferRelease(cmd);
    wgpuCommandEncoderRelease(enc);
    g_pending.memory = memory;
    g_pending.offset = offset;
    g_pending.bytes = bytes;
    g_pending.serial = serial;
    g_pending.busy = true;
    WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    cb.mode = WGPUCallbackMode_AllowProcessEvents;
    cb.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void *, void *) {
        if (status == WGPUMapAsyncStatus_Success) g_pending.ready = true;
        else g_pending.busy = false;
    };
    wgpuBufferMapAsync(g_pending.buffer, WGPUMapMode_Read, 0, bytes, cb);
    return true;
}

bool finish_download(std::uint32_t serial) {
    if (g_dx) return dx_finish_download(serial);
    if (!g_pending.busy || g_pending.serial != serial) return false;
    while (g_pending.busy && !g_pending.ready) pump();
    const bool done = g_pending.ready;
    collect_download();
    return done;
}

void download(std::uint8_t *memory, std::uint32_t offset, std::uint32_t bytes) {
    if (g_dx) { dx_download(memory, offset, bytes); return; }
    flush_all();
    if ((g_sx * g_sy) == 1) {
        submit();
        read_back(g_vram, bytes, memory + offset, offset);
        return;
    }
    dispatch_linear(kResolve, bytes / 4, push_params({offset / 4}));
    submit();
    read_back(g_scratch, bytes, memory + offset, offset);
}

void read_state(std::vector<std::uint32_t> &vram, std::uint32_t &scale, std::vector<std::uint32_t> &clut) {
    if (g_dx) { dx_read_state(vram, scale, clut); return; }
    flush_all();
    submit();
    scale = g_scale;
    vram.resize(static_cast<std::size_t>(kMemorySize / 4) * (g_sx * g_sy));
    read_back(g_vram, vram.size() * 4, vram.data());
    if (g_sx != g_sy) {   // ESC (propuesta B): estado anisotropo guardado en formato v0.1.0 (escala 1 + muestra 0), legible por cualquier motor
        const std::size_t n = g_sx * g_sy, words = kMemorySize / 4;
        for (std::size_t w = 0; w < words; ++w) vram[w] = vram[w * n];
        vram.resize(words); scale = 1;
    }
    clut.resize(kClutEntries);
    read_back(g_clut, kClutEntries * 4, clut.data(), static_cast<std::uint64_t>(g_clut_slot) * kClutEntries * 4);
}

void write_state(const std::vector<std::uint32_t> &vram, std::uint32_t scale, const std::vector<std::uint32_t> &clut) {
    if (g_dx) { dx_write_state(vram, scale, clut); return; }
    wait_idle();
    o1b_invalidate_all();
    const std::size_t words = kMemorySize / 4;
    const std::uint32_t fx = scale & 0xFFFFu, fy = scale >> 16 ? scale >> 16 : fx;  // F4: decodifica N o A|B<<16
    const std::uint32_t from = fx * fy, to = (g_sx * g_sy);
    const bool same = fx == g_sx && fy == g_sy;                                   // ESC: misma DISTRIBUCION de muestras, no solo mismo n
    (void)from;
    std::fill(std::begin(g_rendered), std::end(g_rendered), same && to > 1);
    if (same && vram.size() == words * to) {
        wgpuQueueWriteBuffer(g_queue, g_vram, 0, vram.data(), vram.size() * 4);
    } else {
        const std::size_t stride = vram.size() / words;                          // ESC: paso real del vector guardado (muestra 0 de cada palabra)
        if (stride == 0 || vram.size() != words * stride) { std::fprintf(stderr, "[gpu] GS state with invalid VRAM size; ignored\n"); return; }
        std::vector<std::uint32_t> layers(words * to);
        for (std::size_t w = 0; w < words; ++w)
            for (std::uint32_t k = 0; k < to; ++k) layers[w * to + k] = vram[w * stride];
        wgpuQueueWriteBuffer(g_queue, g_vram, 0, layers.data(), layers.size() * 4);
    }
    if (clut.size() >= kClutEntries) wgpuQueueWriteBuffer(g_queue, g_clut, static_cast<std::uint64_t>(g_clut_slot) * kClutEntries * 4, clut.data(), kClutEntries * 4);
    wait_idle();
}

void stats() {
    if (g_mode == Mode::off) return;
    if (prog_enabled()) std::fprintf(stderr, "[prog] presentaciones=%llu progresivo=%llu retenido=%llu sinranura=%llu invalida=%llu firma=%llu dimension=%llu nocampo=%llu capturas=%llu invalidaciones=%llu adv=%llu\n",
        (unsigned long long)g_prog.presents, (unsigned long long)g_prog.prog, (unsigned long long)g_prog.held, (unsigned long long)g_prog.fb_noslot, (unsigned long long)g_prog.fb_invalid, (unsigned long long)g_prog.fb_sig,
        (unsigned long long)g_prog.fb_dim, (unsigned long long)g_prog.fb_notfield, (unsigned long long)g_prog.captures, (unsigned long long)g_prog.invalidations, (unsigned long long)g_prog.adv);
    if (g_prog.log) std::fflush(g_prog.log);
    std::fprintf(stderr, "[o1a] mode=%s seen=%llu skipped=%llu executed=%llu audit_draws=%llu\n",
        g_o1a ? "on" : "off", (unsigned long long)g_o1a_seen,
        (unsigned long long)g_o1a_skipped, (unsigned long long)(g_o1a_seen-g_o1a_skipped), (unsigned long long)g_o1a_draw);
    {
        const O1bStats &q = g_o1bs;
        std::fprintf(stderr, "[o1b] mode=%s ways=%u seen=%llu hits=%llu hits_current=%llu misses=%llu csm2=%llu skip_current=%llu hazard=%llu class_resets=%llu invalidations=%llu miss_inherit=%llu touches=%llu dist_log2=",
            g_o1b ? "on" : "off", g_o1b_ways, (unsigned long long)q.seen, (unsigned long long)q.hits, (unsigned long long)q.hits_current, (unsigned long long)q.misses,
            (unsigned long long)q.csm2, (unsigned long long)q.skip_current, (unsigned long long)q.hazard, (unsigned long long)q.class_resets,
            (unsigned long long)q.invalidations, (unsigned long long)q.miss_inherit, (unsigned long long)q.touches);
        for (int i = 0; i < 12; ++i) std::fprintf(stderr, "%s%llu", i ? "," : "", (unsigned long long)q.dist[i]);
        std::fprintf(stderr, " clut_loads_executed=%llu\n[dec] jobs=%llu capacity_rejects=%llu\n", (unsigned long long)(g_o1a_seen - g_o1a_skipped - q.hits),
                     (unsigned long long)g_dec_jobs, (unsigned long long)g_dec_cap_rejects);
#ifdef O1B_TIMING
        std::fprintf(stderr, "[o1b-tsc] tsc_per_ns=%.4f version_class=%llu provenance=%llu search=%llu insert_queue=%llu touch=%llu block_total=%llu\n", g_o1b_tsc_per_ns,
                     (unsigned long long)g_o1b_tsc[0], (unsigned long long)g_o1b_tsc[1], (unsigned long long)g_o1b_tsc[2], (unsigned long long)g_o1b_tsc[3],
                     (unsigned long long)g_o1b_tsc[4], (unsigned long long)g_o1b_tsc[5]);
#endif
#ifdef O1B_AUDIT
        if (g_o1b_aud) {
            std::fprintf(stderr, "[o1b-audit] draws=%llu palettes=%zu textures=%zu texture_bytes=%llu decoded_cut=%d\n", (unsigned long long)g_o1b_aud_draws,
                         g_o1b_aud_pal.size(), g_o1b_aud_tex.size(), (unsigned long long)g_o1b_aud_dec_bytes, g_o1b_aud_dec_cut ? 1 : 0);
            std::fclose(g_o1b_aud);
            g_o1b_aud = nullptr;
        }
#endif
    }
    std::fprintf(stderr, "[o1c] mode=%s decodes=%llu batched_jobs=%llu batch_dispatches=%llu dispatches_removed=%llu single_eligible=%llu rejected_words=%llu rejected_format=%llu rejected_overlap=%llu descriptor_bytes=%llu\n",
        g_dbatch ? "on" : "off", (unsigned long long)g_db_decodes, (unsigned long long)g_db_jobs, (unsigned long long)g_db_batches,
        (unsigned long long)(g_db_jobs - g_db_batches), (unsigned long long)g_db_single, (unsigned long long)g_db_rej_words,
        (unsigned long long)g_db_rej_format, (unsigned long long)g_db_rej_overlap, (unsigned long long)(g_db_desc_words * 4));
#ifdef O1C_AUDIT
    if (g_o1c_audit) {
        std::fprintf(stderr, "[o1c-audit] records=%llu bytes=%llu truncated=%d\n", (unsigned long long)g_o1c_records, (unsigned long long)g_o1c_bytes, g_o1c_truncated ? 1 : 0);
        std::fclose(g_o1c_audit);
        g_o1c_audit = nullptr;
    }
#endif
    if (g_o1a_audit) { std::fclose(g_o1a_audit); g_o1a_audit = nullptr; }
    std::fprintf(stderr, "[gpu] %llu submits, dispatches:", static_cast<unsigned long long>(g_submits));
    for (int i = 0; i < kPipelines; ++i) std::fprintf(stderr, " %s %llu", kEntryPoints[i], static_cast<unsigned long long>(g_dispatches[i]));
    std::fprintf(stderr, "\n");
}

void configure_surface() {
    WGPUSurfaceConfiguration config = WGPU_SURFACE_CONFIGURATION_INIT;
    config.device = g_device;
    config.format = g_surface_format;
    config.usage = WGPUTextureUsage_RenderAttachment;
    config.width = std::max(g_surface_width, 1u);
    config.height = std::max(g_surface_height, 1u);
    config.presentMode = g_present_mode;
    config.alphaMode = WGPUCompositeAlphaMode_Auto;
    wgpuSurfaceConfigure(g_surface, &config);
}

bool attach_surface(const SurfaceTarget &target) {
    if (g_dx) return dx_attach_surface(target);
    if (g_mode != Mode::primary || !g_device) return false;
    WGPUSurfaceDescriptor sd = WGPU_SURFACE_DESCRIPTOR_INIT;
#ifdef __EMSCRIPTEN__
    WGPUEmscriptenSurfaceSourceCanvasHTMLSelector canvas = WGPU_EMSCRIPTEN_SURFACE_SOURCE_CANVAS_HTML_SELECTOR_INIT;
    canvas.selector = view(target.selector ? target.selector : "#canvas");
    sd.nextInChain = &canvas.chain;
#else
    WGPUSurfaceSourceXlibWindow xlib = WGPU_SURFACE_SOURCE_XLIB_WINDOW_INIT;
    WGPUSurfaceSourceWaylandSurface wayland = WGPU_SURFACE_SOURCE_WAYLAND_SURFACE_INIT;
    WGPUSurfaceSourceMetalLayer metal = WGPU_SURFACE_SOURCE_METAL_LAYER_INIT;
    WGPUSurfaceSourceWindowsHWND win32 = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
    if (target.kind == SurfaceTarget::Metal) {
        metal.layer = target.surface;
        sd.nextInChain = &metal.chain;
    } else if (target.kind == SurfaceTarget::X11) {
        xlib.display = target.display;
        xlib.window = target.window;
        sd.nextInChain = &xlib.chain;
    } else if (target.kind == SurfaceTarget::Wayland) {
        wayland.display = target.display;
        wayland.surface = target.surface;
        sd.nextInChain = &wayland.chain;
    } else if (target.kind == SurfaceTarget::Win32) {
        win32.hinstance = target.display;
        win32.hwnd = target.surface;
        sd.nextInChain = &win32.chain;
    } else {
        return false;
    }
#endif
    g_surface = wgpuInstanceCreateSurface(g_instance, &sd);
    if (!g_surface) return false;
    WGPUSurfaceCapabilities caps = WGPU_SURFACE_CAPABILITIES_INIT;
    if (wgpuSurfaceGetCapabilities(g_surface, g_adapter, &caps) != WGPUStatus_Success || !caps.formatCount) {
        wgpuSurfaceRelease(g_surface);
        g_surface = nullptr;
        return false;
    }
    g_surface_format = caps.formats[0];
    for (std::size_t i = 0; i < caps.formatCount; ++i)
        if (caps.formats[i] == WGPUTextureFormat_BGRA8Unorm || caps.formats[i] == WGPUTextureFormat_RGBA8Unorm) {
            g_surface_format = caps.formats[i];
            break;
        }
    g_present_mode = WGPUPresentMode_Fifo;
    for (const WGPUPresentMode wanted : {WGPUPresentMode_Immediate, WGPUPresentMode_Mailbox})
        for (std::size_t i = 0; i < caps.presentModeCount; ++i)
            if (caps.presentModes[i] == wanted) g_present_mode = wanted;
    // Silicio F5: optional VSync (PS2_VSYNC=1) presents with Fifo; without it the selection above is unchanged.
    if (const char *vs = std::getenv("PS2_VSYNC"); vs && std::strcmp(vs, "0") != 0) g_present_mode = WGPUPresentMode_Fifo;
    wgpuSurfaceCapabilitiesFreeMembers(caps);
    g_surface_width = target.width;
    g_surface_height = target.height;
    configure_surface();

    WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT;
    source.code = view(kBlitShader);
    WGPUShaderModuleDescriptor md = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    md.nextInChain = &source.chain;
    WGPUShaderModule module = wgpuDeviceCreateShaderModule(g_device, &md);
    WGPUBindGroupLayoutEntry le[2] = {WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT};
    le[0].binding = 0;
    le[0].visibility = WGPUShaderStage_Fragment;
    le[0].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
    le[1].binding = 1;
    le[1].visibility = WGPUShaderStage_Fragment;
    le[1].buffer.type = WGPUBufferBindingType_Uniform;
    WGPUBindGroupLayoutDescriptor ld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    ld.entryCount = 2;
    ld.entries = le;
    WGPUBindGroupLayout layout = wgpuDeviceCreateBindGroupLayout(g_device, &ld);
    WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pld.bindGroupLayoutCount = 1;
    pld.bindGroupLayouts = &layout;
    WGPUPipelineLayout pipeline_layout = wgpuDeviceCreatePipelineLayout(g_device, &pld);
    WGPUColorTargetState color = WGPU_COLOR_TARGET_STATE_INIT;
    color.format = g_surface_format;
    WGPUFragmentState fragment = WGPU_FRAGMENT_STATE_INIT;
    fragment.module = module;
    fragment.entryPoint = view("fs");
    fragment.targetCount = 1;
    fragment.targets = &color;
    WGPURenderPipelineDescriptor rd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rd.layout = pipeline_layout;
    rd.vertex.module = module;
    rd.vertex.entryPoint = view("vs");
    rd.fragment = &fragment;
    g_blit = wgpuDeviceCreateRenderPipeline(g_device, &rd);
    wgpuShaderModuleRelease(module);
    wgpuPipelineLayoutRelease(pipeline_layout);
    fx_create_pipeline();
    g_blit_params = make_buffer(32, WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    WGPUBindGroupEntry be[2] = {WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT};
    be[0].binding = 0;
    be[0].buffer = g_scratch;
    be[0].size = WGPU_WHOLE_SIZE;
    be[1].binding = 1;
    be[1].buffer = g_blit_params;
    be[1].size = 32;
    WGPUBindGroupDescriptor bd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bd.layout = layout;
    bd.entryCount = 2;
    bd.entries = be;
    g_blit_group = wgpuDeviceCreateBindGroup(g_device, &bd);
    wgpuBindGroupLayoutRelease(layout);
    return g_blit != nullptr;
}

void resize_surface(std::uint32_t width, std::uint32_t height) {
    if (g_dx) { dx_resize_surface(width, height); return; }
    if (!g_surface || (width == g_surface_width && height == g_surface_height)) return;
    g_surface_width = width;
    g_surface_height = height;
    configure_surface();
}

bool has_surface() { return g_dx ? dx_has_surface() : g_surface != nullptr; }

void c1_field_parity(std::uint32_t odd) { g_c1_odd = odd & 1u; }  // C1

// ESC F7: filtro de presentacion. PS2_SCALE_FILTER=eje|original; por defecto eje si la escala interna > x1 (x1 conserva el original).
std::uint32_t esc_filter_bit() {
    static const std::uint32_t bit = [] {
        const char *e = std::getenv("PS2_SCALE_FILTER");
        if (e && std::strcmp(e, "original") == 0) return 0u;
        if (e && std::strcmp(e, "eje") == 0) return 0x100u;
        return (g_sx * g_sy) > 1 ? 0x100u : 0u;
    }();
    return bit;
}
bool present(const DisplaySource &src) { cost::Scope scope(11);
#ifdef PS2_HAS_D3D11
    if (g_dx ? !dx_has_surface() : !g_surface) return false;
#else
    if (!g_surface) return false;
#endif
    flush_all();
    const std::uint32_t current = field_base(g_field), previous = field_base(g_field + 1);
    static const bool weave_off = std::getenv("PS2_NO_DEINTERLACE") != nullptr;
    const bool same = g_have_previous && g_last_width == src.width && g_last_height == src.height;
    const std::uint32_t c1 = c1_param(src.halved, same);  // C1
    const bool blend = src.halved && same && !weave_off && c1 < 4u;
    const std::uint32_t param = push_params({src.fbp, src.fbw, src.psm, src.dbx, src.dby, src.width, src.height, c1, current, previous});
    g_commands.push_back({kDisplay, (src.width * g_sx + 7) / 8, (src.height * g_sy + 7) / 8, param});
#ifdef PS2_HAS_D3D11
    const float sw = static_cast<float>(g_dx ? g_dx_surface_width : g_surface_width), sh = static_cast<float>(g_dx ? g_dx_surface_height : g_surface_height);
#else
    const float sw = static_cast<float>(g_surface_width), sh = static_cast<float>(g_surface_height);
#endif
    const float aspect = (g_options.widescreen || ps2::g_horplus) ? 16.0f / 9.0f : 4.0f / 3.0f;
    float vw = std::min(sw, sh * aspect), vh = vw / aspect;
    // PROGRESIVO F2: decision por vblank (ranura del bufer mostrado)
    bool prog_ok = false; int show = -1;
    if (prog_enabled()) {
        Prog &P = g_prog; ++P.presents;
        for (int i = 0; i < 2; ++i) if (P.s[i].dest == src.fbp) show = i;
        const char *why = "prog";
        if (!src.halved) { why = "nocampo"; ++P.fb_notfield; }
        else if (show < 0) { why = "sinranura"; ++P.fb_noslot; }
        else if (!P.s[show].valid) { why = "invalida"; ++P.fb_invalid; }
        else if (P.s[show].cw != src.width || P.s[show].ch != src.height) { why = "dimension"; ++P.fb_dim; }
        else if (P.s[show].tiles < 64u) { why = "firma"; ++P.fb_sig; }  // no es la pasada 2:1 de tiras (FMV de campos apilados)
        else { prog_ok = true; if (P.s[show].period == P.n) ++P.prog; else { ++P.held; why = "retenido"; } }
        ++P.n; P.caps = P.pass_draws = P.inval = 0; P.in_pass = false;
        P.disp_prev = P.disp_fbp; P.disp_fbp = src.fbp; P.disp_w = src.width; P.disp_h = src.height; P.disp_field = src.halved;
    }
#ifdef PS2_HAS_D3D11
    const std::uint32_t filter = g_dx ? dx_filter() : 0u;
    if (filter == 1u) {
        // Integer vertical factor of the displayed frame height (already full height for halved fields); width follows the aspect.
        const float rows = static_cast<float>(prog_ok ? g_prog.s[show].ch : src.height);
        const float k = std::max(1.0f, std::floor(vh / rows));
        vh = std::min(rows * k, sh);
        vw = std::min(vh * aspect, sw);
    }
#else
    const std::uint32_t filter = 0u;
#endif
    std::uint32_t blit[8] = {(prog_ok ? g_prog.s[show].cw : src.width) * g_sx, (prog_ok ? g_prog.s[show].ch : src.height) * g_sy, prog_ok ? slot_base(show) : current, prog_ok ? slot_base(show) : previous, (blend && !prog_ok) ? 1u : 0u, static_cast<std::uint32_t>(vw), static_cast<std::uint32_t>(vh), ps2::video_options() | esc_filter_bit() | (filter << 4)};
    const salida::Plan plan = filter ? salida::Plan{} : salida::planear(blit[0], blit[1], sw, sh, aspect);
    if (plan.n && plan.p[0].modo == salida::original) { blit[5] = plan.p[0].dw; blit[6] = plan.p[0].dh; }
#ifdef PS2_HAS_D3D11
    if (g_dx) {
        ++g_field;
        g_have_previous = true;
        g_last_width = src.width;
        g_last_height = src.height;
        submit();
        if (dx::present(blit, (sw - vw) * 0.5f, (sh - vh) * 0.5f, vw, vh, plan, salida::config().dump && frame_count() >= salida::config().dump)) cost::presents.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
#endif
    wgpuQueueWriteBuffer(g_queue, g_blit_params, 0, blit, sizeof blit);
    g_sal_plan = plan; if (plan.n) sal_preparar(plan);
    sal_medir_leer();
    ++g_field;
    g_have_previous = true;
    g_last_width = src.width;
    g_last_height = src.height;
    WGPUSurfaceTexture st = WGPU_SURFACE_TEXTURE_INIT;
    wgpuSurfaceGetCurrentTexture(g_surface, &st);
    if (st.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal && st.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
        if (st.texture) wgpuTextureRelease(st.texture);
        submit();
        configure_surface();
        return true;
    }
    WGPUTextureView target = wgpuTextureCreateView(st.texture, nullptr);
    submit(target);
#ifndef __EMSCRIPTEN__
    if(wgpuSurfacePresent(g_surface)==WGPUStatus_Success) cost::presents.fetch_add(1,std::memory_order_relaxed);
#endif
    wgpuTextureViewRelease(target);
    wgpuTextureRelease(st.texture);
    return true;
}

double busy_ms() {
    if (!g_measured) return 0.0;
    return static_cast<double>(g_measured_ns) / static_cast<double>(g_measured) * static_cast<double>(g_total_passes) / 1e6;
}

struct Copy {
    WGPUBuffer buffer = nullptr;
    std::uint64_t size = 0, order = 0;
    std::uint32_t width = 0, height = 0;
    bool busy = false, ready = false;
};
Copy g_copies[3];
std::uint64_t g_copy_order = 0;

bool display_async(const DisplaySource &src, std::vector<std::uint32_t> &rgba, std::uint32_t &width, std::uint32_t &height) {
    if (g_dx) return dx_display_async(src, rgba, width, height);
#ifdef __EMSCRIPTEN__
    wgpuInstanceProcessEvents(g_instance);
#else
    wgpuDevicePoll(g_device, false, nullptr);
#endif
    Copy *newest = nullptr;
    for (Copy &c : g_copies)
        if (c.ready && (!newest || c.order > newest->order)) newest = &c;
    if (newest) {
        const std::uint64_t bytes = static_cast<std::uint64_t>(newest->width) * newest->height * 4;
        const void *mapped = wgpuBufferGetConstMappedRange(newest->buffer, 0, bytes);
        if (mapped) {
            rgba.resize(static_cast<std::size_t>(newest->width) * newest->height);
            std::memcpy(rgba.data(), mapped, bytes);
            width = newest->width;
            height = newest->height;
        }
        for (Copy &c : g_copies)
            if (c.ready && c.order <= newest->order) {
                wgpuBufferUnmap(c.buffer);
                c.ready = c.busy = false;
            }
        if (!mapped) newest = nullptr;
    }
    Copy *slot = nullptr;
    for (Copy &c : g_copies)
        if (!c.busy) slot = &c;
    if (slot) {
        const std::uint64_t bytes = static_cast<std::uint64_t>(src.width) * src.height * (g_sx * g_sy) * 4;
        if (slot->size < bytes) {
            if (slot->buffer) wgpuBufferRelease(slot->buffer);
            slot->size = bytes;
            slot->buffer = make_buffer(bytes, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
        }
        flush_all();
        const std::uint32_t param = push_params({src.fbp, src.fbw, src.psm, src.dbx, src.dby, src.width, src.height, c1_param(src.halved, false)});
        g_commands.push_back({kDisplay, (src.width * g_sx + 7) / 8, (src.height * g_sy + 7) / 8, param});
        submit();
        WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g_device, nullptr);
        wgpuCommandEncoderCopyBufferToBuffer(enc, g_scratch, 0, slot->buffer, 0, bytes);
        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, nullptr);
        wgpuQueueSubmit(g_queue, 1, &cmd);
        wgpuCommandBufferRelease(cmd);
        wgpuCommandEncoderRelease(enc);
        slot->busy = true;
        slot->order = ++g_copy_order;
        slot->width = src.width * g_sx;
        slot->height = src.height * g_sy;
        WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
        cb.mode = WGPUCallbackMode_AllowProcessEvents;
        cb.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void *copy, void *) {
            Copy &c = *static_cast<Copy *>(copy);
            if (status == WGPUMapAsyncStatus_Success) c.ready = true;
            else c.busy = false;
        };
        cb.userdata1 = slot;
        wgpuBufferMapAsync(slot->buffer, WGPUMapMode_Read, 0, bytes, cb);
    }
    return newest != nullptr;
}

bool display(const DisplaySource &src, std::vector<std::uint32_t> &rgba, std::uint32_t &width, std::uint32_t &height) {
    if (g_dx) return dx_display(src, rgba, width, height);
    flush_all();
    const std::uint32_t param = push_params({src.fbp, src.fbw, src.psm, src.dbx, src.dby, src.width, src.height, c1_param(src.halved, false)});
    g_commands.push_back({kDisplay, (src.width * g_sx + 7) / 8, (src.height * g_sy + 7) / 8, param});
    submit();
    width = src.width * g_sx;
    height = src.height * g_sy;
    rgba.resize(static_cast<std::size_t>(width) * height);
    read_back(g_scratch, rgba.size() * 4, rgba.data());
    return true;
}

}
