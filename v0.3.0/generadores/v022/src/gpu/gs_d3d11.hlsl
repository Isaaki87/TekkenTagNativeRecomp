// Direct3D 11 (cs_5_0) port of shaders/gs_wgsl.cpp + decode_batch (gpu.cpp). Line-for-line translation of the WGSL GS:
// same VRAM layout, same command stream, same per-pixel order. WGSL semantics that HLSL does not share are kept with
// explicit helpers: saturating float->int conversion, integer division/modulo by zero, select() argument order.
// SCALE_X / SCALE_Y are compile-time defines (WGSL pipeline-overridable constants; v0.2.1 per-axis scale).
#ifndef SCALE_X
#define SCALE_X 1u
#endif
#ifndef SCALE_Y
#define SCALE_Y 1u
#endif
#define P62B_ALPHA true

RWStructuredBuffer<uint> vram : register(u0);
StructuredBuffer<uint> tables : register(t0);
cbuffer Params : register(b0) { uint4 params_v[16]; };
StructuredBuffer<uint> data : register(t1);
RWStructuredBuffer<uint> clut : register(u1);
RWStructuredBuffer<uint> scratch : register(u2);
StructuredBuffer<uint> cache : register(t2);
RWStructuredBuffer<uint> decoded : register(u3);

static const uint PSMCT32 = 0x00u;
static const uint PSMCT24 = 0x01u;
static const uint PSMCT16 = 0x02u;
static const uint PSMCT16S = 0x0Au;
static const uint PSMT8 = 0x13u;
static const uint PSMT4 = 0x14u;
static const uint PSMT8H = 0x1Bu;
static const uint PSMT4HL = 0x24u;
static const uint PSMT4HH = 0x2Cu;
static const uint PSMZ32 = 0x30u;
static const uint PSMZ24 = 0x31u;
static const uint PSMZ16 = 0x32u;
static const uint PSMZ16S = 0x3Au;

static const uint T_OFF32 = 0u;
static const uint T_OFFZ32 = 2048u;
static const uint T_OFF16 = 4096u;
static const uint T_OFF16S = 8192u;
static const uint T_OFFZ16 = 12288u;
static const uint T_OFFZ16S = 16384u;
static const uint T_OFF8 = 20480u;
static const uint T_OFF4 = 28672u;

static const uint CLUT_ENTRIES = 512u;

// WGSL conversions (same bounds as naga's helpers used by the WebGPU D3D12/Vulkan paths).
int f2i(float v) { return int(clamp(v, -2147483648.0f, 2147483520.0f)); }
uint f2u(float v) { return uint(clamp(v, 0.0f, 4294967040.0f)); }
// WGSL: e1 / 0 == e1, e1 % 0 == 0.
uint udiv(uint a, uint b) { return a / (b == 0u ? 1u : b); }
uint umod(uint a, uint b) { return a % (b == 0u ? 1u : b); }

uint prm(uint i) {
    return params_v[i / 4u][i % 4u];
}

struct Loc {
    uint word;
    uint shift;
    uint mask;
};

Loc make_loc(uint word, uint shift, uint mask) {
    Loc l;
    l.word = word;
    l.shift = shift;
    l.mask = mask;
    return l;
}

uint page_addr(uint bp, uint bw, uint x, uint y, uint pw, uint ph) {
    uint per_row = max(1u, bw * 64u / pw);
    return bp * 256u + ((x / pw) + (y / ph) * per_row) * 8192u;
}

Loc locate(uint psm, uint bp, uint bw, uint x, uint y) {
    uint a = 0u;
    uint shift = 0u;
    uint mask = 0xFFFFFFFFu;
    switch (psm) {
        case 0x30u:
            a = page_addr(bp, bw, x, y, 64u, 32u) + tables[T_OFFZ32 + (y & 31u) * 64u + (x & 63u)];
            break;
        case 0x31u:
            a = page_addr(bp, bw, x, y, 64u, 32u) + tables[T_OFFZ32 + (y & 31u) * 64u + (x & 63u)];
            mask = 0xFFFFFFu;
            break;
        case 0x01u:
            a = page_addr(bp, bw, x, y, 64u, 32u) + tables[T_OFF32 + (y & 31u) * 64u + (x & 63u)];
            mask = 0xFFFFFFu;
            break;
        case 0x02u:
            a = page_addr(bp, bw, x, y, 64u, 64u) + tables[T_OFF16 + (y & 63u) * 64u + (x & 63u)];
            shift = (a & 2u) * 8u;
            mask = 0xFFFFu;
            break;
        case 0x0Au:
            a = page_addr(bp, bw, x, y, 64u, 64u) + tables[T_OFF16S + (y & 63u) * 64u + (x & 63u)];
            shift = (a & 2u) * 8u;
            mask = 0xFFFFu;
            break;
        case 0x32u:
            a = page_addr(bp, bw, x, y, 64u, 64u) + tables[T_OFFZ16 + (y & 63u) * 64u + (x & 63u)];
            shift = (a & 2u) * 8u;
            mask = 0xFFFFu;
            break;
        case 0x3Au:
            a = page_addr(bp, bw, x, y, 64u, 64u) + tables[T_OFFZ16S + (y & 63u) * 64u + (x & 63u)];
            shift = (a & 2u) * 8u;
            mask = 0xFFFFu;
            break;
        case 0x13u:
            a = page_addr(bp, bw, x, y, 128u, 64u) + tables[T_OFF8 + (y & 63u) * 128u + (x & 127u)];
            shift = (a & 3u) * 8u;
            mask = 0xFFu;
            break;
        case 0x14u: {
            uint n = tables[T_OFF4 + (y & 127u) * 128u + (x & 127u)];
            a = page_addr(bp, bw, x, y, 128u, 128u) + n / 2u;
            shift = (a & 3u) * 8u + (n & 1u) * 4u;
            mask = 0xFu;
            break;
        }
        case 0x1Bu:
            a = page_addr(bp, bw, x, y, 64u, 32u) + tables[T_OFF32 + (y & 31u) * 64u + (x & 63u)];
            shift = 24u;
            mask = 0xFFu;
            break;
        case 0x24u:
            a = page_addr(bp, bw, x, y, 64u, 32u) + tables[T_OFF32 + (y & 31u) * 64u + (x & 63u)];
            shift = 24u;
            mask = 0xFu;
            break;
        case 0x2Cu:
            a = page_addr(bp, bw, x, y, 64u, 32u) + tables[T_OFF32 + (y & 31u) * 64u + (x & 63u)];
            shift = 28u;
            mask = 0xFu;
            break;
        default:
            a = page_addr(bp, bw, x, y, 64u, 32u) + tables[T_OFF32 + (y & 31u) * 64u + (x & 63u)];
            break;
    }
    return make_loc((a & 0x3FFFFFu) >> 2u, shift, mask);
}

struct Fmt {
    uint base;
    uint per_row;
    uint table;
    uint bits;
    uint mask;
};

Fmt fmt_of(uint psm, uint bp, uint bw) {
    uint pws = 6u;
    uint phs = 5u;
    uint table = T_OFF32;
    uint amask = 0u;
    uint nbit = 0u;
    uint fixed_shift = 0u;
    uint mask = 0xFFFFFFFFu;
    switch (psm) {
        case 0x30u: table = T_OFFZ32; break;
        case 0x31u: table = T_OFFZ32; mask = 0xFFFFFFu; break;
        case 0x01u: mask = 0xFFFFFFu; break;
        case 0x02u: phs = 6u; table = T_OFF16; amask = 2u; mask = 0xFFFFu; break;
        case 0x0Au: phs = 6u; table = T_OFF16S; amask = 2u; mask = 0xFFFFu; break;
        case 0x32u: phs = 6u; table = T_OFFZ16; amask = 2u; mask = 0xFFFFu; break;
        case 0x3Au: phs = 6u; table = T_OFFZ16S; amask = 2u; mask = 0xFFFFu; break;
        case 0x13u: pws = 7u; phs = 6u; table = T_OFF8; amask = 3u; mask = 0xFFu; break;
        case 0x14u: pws = 7u; phs = 7u; table = T_OFF4; amask = 3u; nbit = 1u; mask = 0xFu; break;
        case 0x1Bu: fixed_shift = 24u; mask = 0xFFu; break;
        case 0x24u: fixed_shift = 24u; mask = 0xFu; break;
        case 0x2Cu: fixed_shift = 28u; mask = 0xFu; break;
        default: break;
    }
    Fmt f;
    f.base = bp * 256u;
    f.per_row = max(1u, (bw * 64u) >> pws);
    f.table = table;
    f.bits = pws | (phs << 4u) | (amask << 8u) | (nbit << 10u) | (fixed_shift << 11u);
    f.mask = mask;
    return f;
}

Loc addr(Fmt f, uint x, uint y) {
    uint pws = f.bits & 15u;
    uint phs = (f.bits >> 4u) & 15u;
    uint amask = (f.bits >> 8u) & 3u;
    uint nbit = (f.bits >> 10u) & 1u;
    uint n = tables[f.table + ((y & ((1u << phs) - 1u)) << pws) + (x & ((1u << pws) - 1u))];
    uint a = f.base + ((x >> pws) + (y >> phs) * f.per_row) * 8192u + (n >> nbit);
    return make_loc((a & 0x3FFFFFu) >> 2u, (f.bits >> 11u) + (a & amask) * 8u + (n & nbit) * 4u, f.mask);
}

uint load_at(Loc l, uint k) {
    return (vram[l.word * (SCALE_X * SCALE_Y) + k] >> l.shift) & l.mask;
}

uint read_sample(uint psm, uint bp, uint bw, uint x, uint y, uint k) {
    Loc l = locate(psm, bp, bw, x, y);
    return (vram[l.word * (SCALE_X * SCALE_Y) + k] >> l.shift) & l.mask;
}

uint read_pixel(uint psm, uint bp, uint bw, uint x, uint y) {
    return read_sample(psm, bp, bw, x, y, 0u);
}

void store(Loc l, uint k, uint value) {
    uint w = l.word * (SCALE_X * SCALE_Y) + k;
    uint unused;
    if (l.mask == 0xFFFFFFFFu) {
        InterlockedExchange(vram[w], value, unused);
        return;
    }
    InterlockedAnd(vram[w], ~(l.mask << l.shift));
    InterlockedOr(vram[w], (value & l.mask) << l.shift);
}

void write_sample(uint psm, uint bp, uint bw, uint x, uint y, uint k, uint value) {
    store(locate(psm, bp, bw, x, y), k, value);
}

void write_pixel(uint psm, uint bp, uint bw, uint x, uint y, uint value) {
    Loc l = locate(psm, bp, bw, x, y);
    for (uint k = 0u; k < (SCALE_X * SCALE_Y); k = k + 1u) {
        store(l, k, value);
    }
}

uint bits_at(uint offset, uint bit, uint count) {
    uint w = offset + bit / 32u;
    uint s = bit % 32u;
    uint v = data[w] >> s;
    if (s + count > 32u) {
        v = v | (data[w + 1u] << ((32u - s) & 31u));
    }
    if (count == 32u) {
        return v;
    }
    return v & ((1u << count) - 1u);
}

uint cache_bits_at(uint offset, uint bit, uint count) {
    uint w = offset + bit / 32u;
    uint s = bit % 32u;
    uint v = cache[w] >> s;
    if (s + count > 32u) {
        v = v | (cache[w + 1u] << ((32u - s) & 31u));
    }
    if (count == 32u) {
        return v;
    }
    return v & ((1u << count) - 1u);
}

[numthreads(64, 1, 1)]
void upload(uint3 gid : SV_DispatchThreadID) {
    uint i = gid.x + gid.y * 64u * 1024u;
    if (i >= prm(2u)) {
        return;
    }
    uint records = prm(0u);
    uint lo = 0u;
    uint hi = prm(1u);
    [loop] while (hi - lo > 1u) {
        uint mid = (lo + hi) / 2u;
        if (data[records + mid * 12u + 11u] <= i) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    uint r = records + lo * 12u;
    uint k = i - data[r + 11u];
    uint rrw = data[r + 5u];
    uint p = data[r + 6u] + k;
    uint x = (data[r + 3u] + umod(p, rrw)) & 0x7FFu;
    uint y = (data[r + 4u] + udiv(p, rrw)) & 0x7FFu;
    uint bpp = data[r + 10u] & 0xFFu;
    uint v = 0u;
    if ((data[r + 10u] & 0x80000000u) != 0u) {
        v = cache_bits_at(data[r + 8u], data[r + 9u] + k * bpp, bpp);
    } else {
        v = bits_at(data[r + 8u], data[r + 9u] + k * bpp, bpp);
    }
    write_pixel(data[r + 2u], data[r], data[r + 1u], x, y, v);
}

[numthreads(64, 1, 1)]
void copy_read(uint3 gid : SV_DispatchThreadID) {
    uint i = gid.x + gid.y * 64u * 1024u;
    uint w = prm(5u);
    uint n = (SCALE_X * SCALE_Y);
    if (i >= w * prm(6u) * n) {
        return;
    }
    uint pixel = i / n;
    uint x = (prm(3u) + umod(pixel, w)) & 0x7FFu;
    uint y = (prm(4u) + udiv(pixel, w)) & 0x7FFu;
    scratch[i] = read_sample(prm(2u), prm(0u), prm(1u), x, y, i % n);
}

[numthreads(64, 1, 1)]
void copy_write(uint3 gid : SV_DispatchThreadID) {
    uint i = gid.x + gid.y * 64u * 1024u;
    uint w = prm(5u);
    uint h = prm(6u);
    uint n = (SCALE_X * SCALE_Y);
    if (i >= w * h * n) {
        return;
    }
    uint dir = prm(7u);
    uint k = i % n;
    uint x = umod(i / n, w);
    uint y = udiv(i / n, w);
    uint sx = x;
    uint sy = y;
    if ((dir & 1u) != 0u) {
        sx = w - 1u - x;
    }
    if ((dir & 2u) != 0u) {
        sy = h - 1u - y;
    }
    write_sample(prm(2u), prm(0u), prm(1u), (prm(3u) + x) & 0x7FFu, (prm(4u) + y) & 0x7FFu, k, scratch[(sy * w + sx) * n + k]);
}

[numthreads(256, 1, 1)]
void load_clut(uint k : SV_GroupIndex) {
    uint count = prm(1u);
    [loop] for (uint n = 0u; n < count; n = n + 1u) {
        uint r = prm(0u) + n * 12u;
        uint src = data[r] * CLUT_ENTRIES;
        uint dst = data[r + 1u] * CLUT_ENTRIES;
        clut[dst + k] = clut[src + k];
        clut[dst + k + 256u] = clut[src + k + 256u];
        DeviceMemoryBarrierWithGroupSync();
        uint cbp = data[r + 2u];
        uint cpsm = data[r + 3u];
        uint csm = data[r + 4u];
        uint csa = data[r + 5u];
        bool eight = data[r + 6u] != 0u;
        uint entries = 16u;
        if (eight) {
            entries = 256u;
        }
        if (k < entries) {
            if (csm != 0u) {
                clut[dst + ((csa * 16u + k) & 511u)] = read_pixel(cpsm, cbp, data[r + 7u], data[r + 8u] * 16u + k, data[r + 9u]);
            } else {
                uint x = k & 7u;
                uint y = k >> 3u;
                uint slot = ((csa & 15u) * 16u + k) & 255u;
                if (eight) {
                    uint j = (k & ~0x18u) | ((k & 0x08u) << 1u) | ((k & 0x10u) >> 1u);
                    x = j & 15u;
                    y = j >> 4u;
                    slot = k;
                }
                clut[dst + slot] = read_pixel(cpsm, cbp, 1u, x, y);
            }
        }
        DeviceMemoryBarrierWithGroupSync();
    }
}

[numthreads(8, 8, 1)]
void display(uint3 gid : SV_DispatchThreadID) {
    uint w = prm(5u) * SCALE_X;
    uint h = prm(6u) * SCALE_Y;
    if (gid.x >= w || gid.y >= h) {
        return;
    }
    uint psm = prm(2u);
    uint sy = gid.y;
    uint fmode = prm(7u);
    if (fmode == 1u) {
        sy = gid.y / 2u;
    } else if (fmode >= 2u) {
        uint fp = fmode & 1u;
        if (fmode >= 4u && ((gid.y / SCALE_Y) & 1u) != fp) {
            scratch[prm(8u) + gid.y * w + gid.x] = scratch[prm(9u) + gid.y * w + gid.x];
            return;
        }
        uint off = fp * SCALE_Y;
        sy = gid.y >= off ? (gid.y - off) / 2u : 0u;
    }
    uint c = read_sample(psm, prm(0u), prm(1u), prm(3u) + gid.x / SCALE_X, prm(4u) + sy / SCALE_Y, (sy % SCALE_Y) * SCALE_X + gid.x % SCALE_X);
    if (psm == PSMCT16 || psm == PSMCT16S) {
        c = ((c & 0x1Fu) << 3u) | ((c & 0x3E0u) << 6u) | ((c & 0x7C00u) << 9u);
    }
    scratch[prm(8u) + gid.y * w + gid.x] = c | 0xFF000000u;
}

struct Setup {
    uint flags;
    uint fbp;
    uint fbw;
    uint fpsm;
    uint fbmsk;
    uint zbp;
    uint zpsm;
    uint modes;
    uint aref;
    uint fix;
    int scax0;
    int scax1;
    int scay0;
    int scay1;
    uint tbp;
    uint tbw;
    uint tpsm;
    uint tw;
    uint th;
    uint cpsm;
    uint csa;
    uint minu;
    uint maxu;
    uint minv;
    uint maxv;
    uint ta0;
    uint ta1;
    uint fogcol;
    uint clut;
    uint zmax;
    uint dec;
    Fmt tf;
    Fmt ff;
    Fmt zf;
};

static const uint F_IIP = 1u;
static const uint F_TME = 2u;
static const uint F_FGE = 4u;
static const uint F_ABE = 8u;
static const uint F_FST = 16u;
static const uint F_ZMSK = 32u;
static const uint F_ATE = 64u;
static const uint F_DATE = 128u;
static const uint F_DATM = 256u;
static const uint F_ZTE = 512u;
static const uint F_PABE = 1024u;
static const uint F_COLCLAMP = 2048u;
static const uint F_FBA = 4096u;
static const uint F_TCC = 8192u;
static const uint F_BILINEAR = 16384u;
static const uint F_AEM = 32768u;

Setup load_setup(uint at) {
    Setup s;
    s.flags = data[at];
    s.fbp = data[at + 1u];
    s.fbw = data[at + 2u];
    s.fpsm = data[at + 3u];
    s.fbmsk = data[at + 4u];
    s.zbp = data[at + 5u];
    s.zpsm = data[at + 6u];
    s.modes = data[at + 7u];
    s.aref = data[at + 8u];
    s.fix = data[at + 9u];
    s.scax0 = int(data[at + 10u] & 0xFFFFu);
    s.scax1 = int(data[at + 10u] >> 16u);
    s.scay0 = int(data[at + 11u] & 0xFFFFu);
    s.scay1 = int(data[at + 11u] >> 16u);
    s.tbp = data[at + 12u];
    s.tbw = data[at + 13u];
    s.tpsm = data[at + 14u];
    s.tw = data[at + 15u] & 0xFFu;
    s.th = data[at + 15u] >> 8u;
    s.cpsm = data[at + 16u];
    s.csa = data[at + 17u];
    s.minu = data[at + 18u] & 0xFFFFu;
    s.maxu = data[at + 18u] >> 16u;
    s.minv = data[at + 19u] & 0xFFFFu;
    s.maxv = data[at + 19u] >> 16u;
    s.ta0 = data[at + 20u] & 0xFFu;
    s.ta1 = (data[at + 20u] >> 8u) & 0xFFu;
    s.fogcol = data[at + 21u];
    s.clut = data[at + 22u];
    s.zmax = data[at + 23u];
    s.dec = data[at + 24u];
    s.tf = fmt_of(s.tpsm, s.tbp, s.tbw);
    s.ff = fmt_of(s.fpsm, s.fbp, s.fbw);
    s.zf = fmt_of(s.zpsm, s.zbp, s.fbw);
    return s;
}

bool has(Setup s, uint f) {
    return (s.flags & f) != 0u;
}

uint mode(Setup s, uint shift, uint bits) {
    return (s.modes >> shift) & ((1u << bits) - 1u);
}

int clamp255(int v) {
    return clamp(v, 0, 255);
}

uint expand16(uint c, Setup s) {
    uint r = (c & 0x1Fu) << 3u;
    uint g = ((c >> 5u) & 0x1Fu) << 3u;
    uint b = ((c >> 10u) & 0x1Fu) << 3u;
    uint a = s.ta0;
    if ((c & 0x8000u) != 0u) {
        a = s.ta1;
    } else if (has(s, F_AEM) && (c & 0x7FFFu) == 0u) {
        a = 0u;
    }
    return r | (g << 8u) | (b << 16u) | (a << 24u);
}

int wrap_coord(int v, int size, uint m, uint mn, uint mx) {
    switch (m) {
        case 0u: return v & (size - 1);
        case 1u: return clamp(v, 0, size - 1);
        case 2u: return clamp(v, int(mn), int(mx));
        default: return int((uint(v) & mn) | mx);
    }
}

uint texel_x(Setup s, int xi) {
    return uint(wrap_coord(xi, 1 << s.tw, mode(s, 24u, 2u), s.minu, s.maxu));
}

uint texel_y(Setup s, int yi) {
    return uint(wrap_coord(yi, 1 << s.th, mode(s, 26u, 2u), s.minv, s.maxv));
}

static uint snapshot_lo = 0u;
static uint snapshot_hi = 0u;
static uint snapshot_stride = 1u;
static uint snapshot_run = 1u;

uint load_texel(Loc l, uint k) {
    if (l.word >= snapshot_lo && l.word < snapshot_hi && (l.word - snapshot_lo) % snapshot_stride < snapshot_run) {
        return (scratch[(l.word - snapshot_lo) * (SCALE_X * SCALE_Y) + k] >> l.shift) & l.mask;
    }
    return load_at(l, k);
}

uint convert(Setup s, uint raw) {
    switch (s.tpsm) {
        case 0x00u:
        case 0x30u:
            return raw;
        case 0x01u:
        case 0x31u: {
            uint a = s.ta0;
            if (has(s, F_AEM) && (raw & 0xFFFFFFu) == 0u) {
                a = 0u;
            }
            return (raw & 0xFFFFFFu) | (a << 24u);
        }
        case 0x02u:
        case 0x0Au:
        case 0x32u:
        case 0x3Au:
            return expand16(raw, s);
        case 0x13u:
        case 0x1Bu: {
            uint e = clut[s.clut * CLUT_ENTRIES + (raw & 255u)];
            if (s.cpsm == PSMCT32 || s.cpsm == PSMCT24) {
                return e;
            }
            return expand16(e, s);
        }
        case 0x14u:
        case 0x24u:
        case 0x2Cu: {
            uint e = clut[s.clut * CLUT_ENTRIES + (((s.csa & 15u) * 16u + (raw & 15u)) & 511u)];
            if (s.cpsm == PSMCT32 || s.cpsm == PSMCT24) {
                return e;
            }
            return expand16(e, s);
        }
        default:
            return raw;
    }
}

uint fetch(Setup s, int xi, int yi, uint k) {
    uint x = texel_x(s, xi);
    uint y = texel_y(s, yi);
    if (s.dec != 0xFFFFFFFFu) {
        return decoded[s.dec + (y << s.tw) + x];
    }
    return convert(s, load_texel(addr(s.tf, x, y), k));
}

uint blend4(uint c00, uint c10, uint c01, uint c11, float fx, float fy) {
    uint o = 0u;
    [unroll] for (uint ch = 0u; ch < 32u; ch = ch + 8u) {
        float a = float((c00 >> ch) & 0xFFu);
        float b = float((c10 >> ch) & 0xFFu);
        float c = float((c01 >> ch) & 0xFFu);
        float d = float((c11 >> ch) & 0xFFu);
        float top = a + (b - a) * fx;
        float bottom = c + (d - c) * fx;
        o = o | (f2u(clamp(top + (bottom - top) * fy + 0.5f, 0.0f, 255.0f)) << ch);
    }
    return o;
}

uint sample_tex(Setup s, float uin, float vin, uint k) {
    if (!has(s, F_BILINEAR)) {
        return fetch(s, f2i(floor(uin)), f2i(floor(vin)), k);
    }
    float u = uin - 0.5f;
    float v = vin - 0.5f;
    int x0 = f2i(floor(u));
    int y0 = f2i(floor(v));
    return blend4(fetch(s, x0, y0, k), fetch(s, x0 + 1, y0, k), fetch(s, x0, y0 + 1, k), fetch(s, x0 + 1, y0 + 1, k), u - float(x0), v - float(y0));
}

uint read_frame(Setup s, Loc l, uint k) {
    uint raw = load_at(l, k);
    switch (s.fpsm) {
        case 0x01u:
            return raw | 0x80000000u;
        case 0x02u:
        case 0x0Au: {
            uint a = 0u;
            if ((raw & 0x8000u) != 0u) {
                a = 0x80000000u;
            }
            return ((raw & 0x1Fu) << 3u) | (((raw >> 5u) & 0x1Fu) << 11u) | (((raw >> 10u) & 0x1Fu) << 19u) | a;
        }
        default:
            return raw;
    }
}

uint pack16(uint v) {
    uint a = 0u;
    if ((v & 0x80000000u) != 0u) {
        a = 0x8000u;
    }
    return ((v >> 3u) & 0x1Fu) | (((v >> 11u) & 0x1Fu) << 5u) | (((v >> 19u) & 0x1Fu) << 10u) | a;
}

void write_frame(Setup s, Loc l, uint k, uint c, uint mask) {
    switch (s.fpsm) {
        case 0x02u:
        case 0x0Au: {
            uint old = load_at(l, k);
            uint m16 = pack16(mask);
            if ((mask & 0x80000000u) != 0u) {
                m16 = m16 | 0x8000u;
            }
            store(l, k, (pack16(c) & ~m16) | (old & m16));
            break;
        }
        case 0x01u: {
            Loc l32 = make_loc(l.word, 0u, 0xFFFFFFFFu);
            uint old = load_at(l32, k);
            uint m = mask | 0xFF000000u;
            store(l32, k, (c & ~m) | (old & m));
            break;
        }
        default: {
            uint v = c;
            if (mask != 0u) {
                uint old = load_at(l, k);
                v = (c & ~mask) | (old & mask);
            }
            store(l, k, v);
            break;
        }
    }
}

struct Attr {
    float r;
    float g;
    float b;
    float a;
    float s;
    float t;
    float q;
    float f;
    uint z;
};

Attr make_attr(float r, float g, float b, float a, float s, float t, float q, float f, uint z) {
    Attr at;
    at.r = r; at.g = g; at.b = b; at.a = a; at.s = s; at.t = t; at.q = q; at.f = f; at.z = z;
    return at;
}

void plot(Setup s, int x, int y, uint k, Attr at) {
    if (x < s.scax0 || x > s.scax1 || y < s.scay0 || y > s.scay1) {
        return;
    }
    uint scanmsk = mode(s, 28u, 2u);
    if (scanmsk == 2u && (y & 1) == 0) {
        return;
    }
    if (scanmsk == 3u && (y & 1) != 0) {
        return;
    }
    uint ux = uint(x);
    uint uy = uint(y);
    uint z = min(at.z, s.zmax);
    Loc fl = addr(s.ff, ux, uy);
    Loc zl = make_loc(0u, 0u, 0u);

    uint dst = 0u;
    bool have_dst = false;
    if (has(s, F_DATE)) {
        dst = read_frame(s, fl, k);
        have_dst = true;
        if (((dst & 0x80000000u) != 0u) != has(s, F_DATM)) {
            return;
        }
    }

    bool zte = has(s, F_ZTE);
    if (zte) {
        uint ztst = mode(s, 8u, 2u);
        if (ztst == 0u) {
            return;
        }
        zl = addr(s.zf, ux, uy);
        if (ztst != 1u) {
            uint old = load_at(zl, k) & s.zmax;
            if ((ztst == 2u && z < old) || (ztst == 3u && z <= old)) {
                return;
            }
        }
    }

    int r = f2i(at.r);
    int g = f2i(at.g);
    int b = f2i(at.b);
    int a = f2i(at.a);
    if (has(s, F_TME)) {
        float u = 0.0f;
        float v = 0.0f;
        if (has(s, F_FST)) {
            u = at.s / 16.0f;
            v = at.t / 16.0f;
        } else {
            float q = at.q;
            if (q == 0.0f) {
                q = 1.0f;
            }
            u = at.s / q * float(1u << s.tw);
            v = at.t / q * float(1u << s.th);
        }
        uint t = sample_tex(s, u, v, k);
        int tr = int(t & 0xFFu);
        int tg = int((t >> 8u) & 0xFFu);
        int tb = int((t >> 16u) & 0xFFu);
        int ta = int(t >> 24u);
        bool tcc = has(s, F_TCC);
        switch (mode(s, 20u, 2u)) {
            case 0u:
                r = clamp255((tr * r) >> 7);
                g = clamp255((tg * g) >> 7);
                b = clamp255((tb * b) >> 7);
                if (tcc) {
                    a = clamp255((ta * a) >> 7);
                }
                break;
            case 1u:
                r = tr;
                g = tg;
                b = tb;
                if (tcc) {
                    a = ta;
                }
                break;
            case 2u:
                r = clamp255(((tr * r) >> 7) + a);
                g = clamp255(((tg * g) >> 7) + a);
                b = clamp255(((tb * b) >> 7) + a);
                if (tcc) {
                    a = clamp255(ta + a);
                }
                break;
            default:
                r = clamp255(((tr * r) >> 7) + a);
                g = clamp255(((tg * g) >> 7) + a);
                b = clamp255(((tb * b) >> 7) + a);
                if (tcc) {
                    a = ta;
                }
                break;
        }
    }
    if (has(s, F_FGE)) {
        int f = f2i(at.f);
        int fr = int(s.fogcol & 0xFFu);
        int fg = int((s.fogcol >> 8u) & 0xFFu);
        int fb = int((s.fogcol >> 16u) & 0xFFu);
        r = (f * r + (255 - f) * fr) >> 8;
        g = (f * g + (255 - f) * fg) >> 8;
        b = (f * b + (255 - f) * fb) >> 8;
    }

    bool write_fb = true;
    bool write_z = !has(s, F_ZMSK);
    bool write_alpha = true;
    if (has(s, F_ATE)) {
        uint av = uint(a);
        bool ok = false;
        switch (mode(s, 0u, 3u)) {
            case 0u: ok = false; break;
            case 1u: ok = true; break;
            case 2u: ok = av < s.aref; break;
            case 3u: ok = av <= s.aref; break;
            case 4u: ok = av == s.aref; break;
            case 5u: ok = av >= s.aref; break;
            case 6u: ok = av > s.aref; break;
            default: ok = av != s.aref; break;
        }
        if (!ok) {
            switch (mode(s, 4u, 2u)) {
                case 0u:
                    return;
                case 1u:
                    write_z = false;
                    break;
                case 2u:
                    write_fb = false;
                    break;
                default:
                    write_z = false;
                    write_alpha = false;
                    break;
            }
        }
    }

    if (write_fb) {
        bool colclamp = has(s, F_COLCLAMP);
        if (has(s, F_ABE) && (!has(s, F_PABE) || (a & 0x80) != 0)) {
            if (!have_dst) {
                dst = read_frame(s, fl, k);
            }
            int3 cd = int3(int(dst & 0xFFu), int((dst >> 8u) & 0xFFu), int((dst >> 16u) & 0xFFu));
            int3 cs = int3(r, g, b);
            int ad = int(dst >> 24u);
            uint ba = mode(s, 12u, 2u);
            uint bb = mode(s, 14u, 2u);
            uint bc = mode(s, 16u, 2u);
            uint bd = mode(s, 18u, 2u);
            int cc = int(s.fix);
            if (bc == 0u) {
                cc = a;
            } else if (bc == 1u) {
                cc = ad;
            }
            int3 av = int3(0, 0, 0);
            int3 bv = int3(0, 0, 0);
            int3 dv = int3(0, 0, 0);
            if (ba == 0u) {
                av = cs;
            } else if (ba == 1u) {
                av = cd;
            }
            if (bb == 0u) {
                bv = cs;
            } else if (bb == 1u) {
                bv = cd;
            }
            if (bd == 0u) {
                dv = cs;
            } else if (bd == 1u) {
                dv = cd;
            }
            int3 o = (((av - bv) * cc) >> 7) + dv;
            if (colclamp) {
                o = clamp(o, int3(0, 0, 0), int3(255, 255, 255));
            } else {
                o = o & int3(0xFF, 0xFF, 0xFF);
            }
            r = o.x;
            g = o.y;
            b = o.z;
        } else if (!colclamp) {
            r = r & 0xFF;
            g = g & 0xFF;
            b = b & 0xFF;
        }
        uint out_a = uint(a & 0xFF);
        if (has(s, F_FBA)) {
            out_a = out_a | 0x80u;
        }
        uint mask = s.fbmsk;
        if (!write_alpha) {
            mask = mask | 0xFF000000u;
        }
        write_frame(s, fl, k, uint(r) | (uint(g) << 8u) | (uint(b) << 16u) | (out_a << 24u), mask);
    }
    if (write_z && zte) {
        store(zl, k, z);
    }
}

static const uint PRIM_WORDS = 28u;
static const uint SETUP_WORDS = 25u;

float fat(uint i) {
    return asfloat(data[i]);
}

float4 vertex_attr(uint p, uint n) {
    uint c = data[p + 12u + n];
    return float4(float(c & 0xFFu), float((c >> 8u) & 0xFFu), float((c >> 16u) & 0xFFu), float(c >> 24u));
}

float4 vertex_tex(uint p, uint n) {
    return float4(fat(p + 15u + n * 3u), fat(p + 16u + n * 3u), fat(p + 17u + n * 3u), float((data[p + 11u] >> (n * 8u)) & 0xFFu));
}

uint z_at(uint p, float d) {
    uint z0 = data[p + 24u];
    float step_ = floor(d);
    if (step_ >= 0.0f) {
        return z0 + f2u(min(step_, float(0xFFFFFFFFu - z0)));
    }
    return z0 - f2u(min(-step_, float(z0)));
}

bool edge_in(float w, uint inclusive) {
    return w > 0.0f || (w == 0.0f && inclusive != 0u);
}

void shade_at(uint p, Setup s, int x, int y, uint k, float px, float py) {
    uint kind = data[p + 1u];
    Attr at = (Attr)0;
    if (kind == 0u) {
        float x0 = fat(p + 4u);
        float y0 = fat(p + 5u);
        float x1 = fat(p + 6u);
        float y1 = fat(p + 7u);
        float x2 = fat(p + 8u);
        float y2 = fat(p + 9u);
        float inv = fat(p + 10u);
        float w0 = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) * inv;
        float w1 = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) * inv;
        float c2 = ((x0 - px) * (y1 - py) - (x1 - px) * (y0 - py)) * inv;
        uint inclusive = data[p + 27u];
        if (!edge_in(w0, inclusive & 1u) || !edge_in(w1, inclusive & 2u) || !edge_in(c2, inclusive & 4u)) {
            return;
        }
        float w2 = 1.0f - w0 - w1;
        float4 c = vertex_attr(p, 0u) * w0 + vertex_attr(p, 1u) * w1 + vertex_attr(p, 2u) * w2;
        float4 t = vertex_tex(p, 0u) * w0 + vertex_tex(p, 1u) * w1 + vertex_tex(p, 2u) * w2;
        float a0 = vertex_attr(p, 0u).w;
        float a1 = vertex_attr(p, 1u).w;
        float a2 = vertex_attr(p, 2u).w;
        float alpha = (P62B_ALPHA && a0 == a1 && a1 == a2) ? a0 : c.w;
        at = make_attr(c.x, c.y, c.z, alpha, t.x, t.y, t.z, t.w, z_at(p, fat(p + 25u) * w1 + fat(p + 26u) * w2));
    } else if (kind == 1u) {
        float x0 = fat(p + 4u);
        float y0 = fat(p + 5u);
        float dx = fat(p + 6u);
        float dy = fat(p + 7u);
        float4 a = vertex_tex(p, 0u);
        float4 b = vertex_tex(p, 1u);
        float du = b.x - a.x;
        float dv = b.y - a.y;
        if (has(s, F_FST)) {
            du = du / 16.0f;
            dv = dv / 16.0f;
        } else {
            float q = b.z;
            if (q == 0.0f) {
                q = 1.0f;
            }
            du = du / q * float(1u << s.tw);
            dv = dv / q * float(1u << s.th);
        }
        float ux = px;
        float uy = py;
        bool direct = s.tpsm == 0x00u || s.tpsm == 0x01u || s.tpsm == 0x02u || s.tpsm == 0x0Au || s.tpsm >= 0x30u;
        bool point_ = has(s, F_TME) && (!has(s, F_BILINEAR) || direct);
        if (point_ && abs(du) >= abs(dx) * 0.999f) {
            ux = float(x);
        }
        if (point_ && abs(dv) >= abs(dy) * 0.999f) {
            uy = float(y);
        }
        float cx = float(x);
        float cy = float(y);
        if ((SCALE_X * SCALE_Y) > 1u && (cx < min(x0, x0 + dx) || cx >= max(x0, x0 + dx) || cy < min(y0, y0 + dy) || cy >= max(y0, y0 + dy))) {
            return;
        }
        float tx = 0.0f;
        float ty = 0.0f;
        if (dx != 0.0f) {
            tx = (ux - x0) / dx;
        }
        if (dy != 0.0f) {
            ty = (uy - y0) / dy;
        }
        float4 c = vertex_attr(p, 1u);
        at = make_attr(c.x, c.y, c.z, c.w, a.x + (b.x - a.x) * tx, a.y + (b.y - a.y) * ty, b.z, b.w, data[p + 24u]);
    } else if (kind == 2u) {
        float x0 = fat(p + 4u);
        float y0 = fat(p + 5u);
        float x1 = fat(p + 6u);
        float y1 = fat(p + 7u);
        int steps = int(data[p + 8u]);
        int count = max(steps, 1);
        int guess = 0;
        if (abs(x1 - x0) >= abs(y1 - y0)) {
            if (x1 != x0) {
                guess = f2i(round((px - x0) / (x1 - x0) * float(steps)));
            }
        } else {
            guess = f2i(round((py - y0) / (y1 - y0) * float(steps)));
        }
        int hit = -1;
        [loop] for (int kk = guess - 1; kk <= guess + 1; kk = kk + 1) {
            if (kk < 0 || kk >= count || hit >= 0) {
                continue;
            }
            float t = 0.0f;
            if (steps != 0) {
                t = float(kk) / float(steps);
            }
            if (f2i(round(x0 + (x1 - x0) * t)) == x && f2i(round(y0 + (y1 - y0) * t)) == y) {
                hit = kk;
            }
        }
        if (hit < 0) {
            return;
        }
        float t = 0.0f;
        if (steps != 0) {
            t = float(hit) / float(steps);
        }
        float4 c = vertex_attr(p, 0u) * (1.0f - t) + vertex_attr(p, 1u) * t;
        float4 tex = vertex_tex(p, 0u) * (1.0f - t) + vertex_tex(p, 1u) * t;
        // Same rule as triangles and as the software line (lerp3): constant alpha has a zero gradient.
        float la0 = vertex_attr(p, 0u).w;
        float lalpha = (P62B_ALPHA && la0 == vertex_attr(p, 1u).w) ? la0 : c.w;
        at = make_attr(c.x, c.y, c.z, lalpha, tex.x, tex.y, tex.z, tex.w, z_at(p, fat(p + 25u) * t));
    } else {
        if (x != int(data[p + 4u]) || y != int(data[p + 5u])) {
            return;
        }
        float4 c = vertex_attr(p, 0u);
        float4 t = vertex_tex(p, 0u);
        at = make_attr(c.x, c.y, c.z, c.w, t.x, t.y, t.z, t.w, data[p + 24u]);
    }
    plot(s, x, y, k, at);
}

[numthreads(64, 1, 1)]
void decode(uint3 gid : SV_DispatchThreadID) {
    uint i = gid.x + gid.y * 64u * 1024u;
    if (i >= prm(2u)) {
        return;
    }
    Setup s = load_setup(prm(0u));
    uint x = i & ((1u << s.tw) - 1u);
    uint y = i >> s.tw;
    decoded[prm(1u) + i] = convert(s, load_at(addr(s.tf, x, y), 0u));
}

// G3-O1C decode_batch (gpu.cpp kDecodeBatchWgsl): prm(0) = arena offset of n descriptors, prm(1) = n; z = job.
[numthreads(64, 1, 1)]
void decode_batch(uint3 gid : SV_DispatchThreadID) {
    if (gid.z >= prm(1u)) {
        return;
    }
    uint j = prm(0u) + gid.z * 4u;
    uint i = gid.x + gid.y * 64u * 1024u;
    if (i >= data[j + 2u]) {
        return;
    }
    Setup s = load_setup(data[j]);
    uint x = i & ((1u << s.tw) - 1u);
    uint y = i >> s.tw;
    decoded[data[j + 1u] + i] = convert(s, load_at(addr(s.tf, x, y), 0u));
}

[numthreads(64, 1, 1)]
void snapshot(uint3 gid : SV_DispatchThreadID) {
    uint i = gid.x + gid.y * 64u * 1024u;
    if (i >= prm(1u)) {
        return;
    }
    uint run = prm(3u) * (SCALE_X * SCALE_Y);
    uint at = udiv(i, run) * prm(2u) * (SCALE_X * SCALE_Y) + umod(i, run);
    scratch[at] = vram[prm(0u) * (SCALE_X * SCALE_Y) + at];
}

[numthreads(64, 1, 1)]
void resolve(uint3 gid : SV_DispatchThreadID) {
    uint i = prm(0u) + gid.x + gid.y * 64u * 1024u;
    if (i >= 1048576u) {
        return;
    }
    scratch[i] = vram[i * (SCALE_X * SCALE_Y)];
}

[numthreads(16, 16, 1)]
void raster(uint3 wid : SV_GroupID, uint3 lid : SV_GroupThreadID) {
    uint index = wid.x + wid.y * 1024u;
    if (index >= prm(3u)) {
        return;
    }
    uint tile = prm(0u) + index * 2u;
    uint origin = data[tile];
    uint sx = (origin & 0xFFFFu) * 16u + lid.x;
    uint sy = (origin >> 16u) * 16u + lid.y;
    int x = int(sx / SCALE_X);
    int y = int(sy / SCALE_Y);
    uint k = (sy % SCALE_Y) * SCALE_X + sx % SCALE_X;
    float px = float(x) + float(sx % SCALE_X) / float(SCALE_X);
    float py = float(y) + float(sy % SCALE_Y) / float(SCALE_Y);
    uint first = data[tile + 1u];
    uint count = data[tile + 3u] - first;
    uint lists = prm(4u);
    uint prims = prm(1u);
    uint setups = prm(2u);
    snapshot_lo = prm(5u);
    snapshot_hi = prm(6u);
    snapshot_stride = max(prm(7u), 1u);
    snapshot_run = prm(8u);
    uint last_setup = 0xFFFFFFFFu;
    Setup s = (Setup)0;
    [loop] for (uint i = 0u; i < count; i = i + 1u) {
        uint h = first + i;
        uint p = prims + ((data[lists + (h >> 1u)] >> ((h & 1u) * 16u)) & 0xFFFFu) * PRIM_WORDS;
        uint si = data[p];
        if (si != last_setup) {
            s = load_setup(setups + si * SETUP_WORDS);
            last_setup = si;
        }
        uint lo = data[p + 2u];
        uint hi = data[p + 3u];
        if (x < int(lo & 0xFFFFu) || y < int(lo >> 16u) || x > int(hi & 0xFFFFu) || y > int(hi >> 16u)) {
            continue;
        }
        shade_at(p, s, x, y, k, px, py);
    }
}
