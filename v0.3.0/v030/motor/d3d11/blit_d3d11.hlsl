// Direct3D 11 (vs_5_0 / ps_5_0) port of the v0.2.1 blit (blit_esc): sharp-bilinear upscale, per-axis eje filter (options bit 0x100),
// field blend and optional edge AA.
StructuredBuffer<uint> pixels : register(t0);
cbuffer Blit : register(b0) {
    uint blit_width;
    uint blit_height;
    uint blit_current;
    uint blit_previous;
    uint blit_blend;
    uint blit_out_width;
    uint blit_out_height;
    uint blit_options;
};

struct VertexOut {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

VertexOut vs(uint i : SV_VertexID) {
    float2 p = float2(float((i << 1u) & 2u), float(i & 2u));
    VertexOut o;
    o.position = float4(p * 2.0f - 1.0f, 0.0f, 1.0f);
    o.uv = float2(p.x, 1.0f - p.y);
    return o;
}

float4 unpack4x8unorm(uint v) {
    return float4(float(v & 0xFFu), float((v >> 8u) & 0xFFu), float((v >> 16u) & 0xFFu), float(v >> 24u)) / 255.0f;
}

float4 texel(uint base, int x, int y) {
    uint cx = uint(clamp(x, 0, int(blit_width) - 1));
    uint cy = uint(clamp(y, 0, int(blit_height) - 1));
    return unpack4x8unorm(pixels[base + cy * blit_width + cx]);
}

// Silicio F5 output filters, D3D11 only: (blit_options >> 4) & 3 = 0 sharp bilinear (default, same as blit.wgsl),
// 1 nearest (with the integer-height viewport chosen by gpu.cpp), 2 plain bilinear, 3 Lanczos2 (4x4 taps).
float lanczos2(float x) {
    x = abs(x);
    if (x < 1e-5f) return 1.0f;
    if (x >= 2.0f) return 0.0f;
    const float px = 3.14159265f * x;
    return 2.0f * sin(px) * sin(px * 0.5f) / (px * px);
}

float4 sample_filtered(uint base, float2 t, uint filter) {
    if (filter == 1u) return texel(base, int(floor(t.x)), int(floor(t.y)));
    float2 p = t - 0.5f;
    float2 origin = floor(p);
    float2 f = p - origin;
    int x = int(origin.x);
    int y = int(origin.y);
    if (filter == 2u) {
        float4 top = lerp(texel(base, x, y), texel(base, x + 1, y), f.x);
        float4 bottom = lerp(texel(base, x, y + 1), texel(base, x + 1, y + 1), f.x);
        return lerp(top, bottom, f.y);
    }
    float4 acc = float4(0.0f, 0.0f, 0.0f, 0.0f);
    float total = 0.0f;
    [unroll] for (int j = -1; j <= 2; ++j) {
        const float wy = lanczos2(float(j) - f.y);
        [unroll] for (int i = -1; i <= 2; ++i) {
            const float w = lanczos2(float(i) - f.x) * wy;
            acc += texel(base, x + i, y + j) * w;
            total += w;
        }
    }
    return acc / total;
}

// v0.2.1 (ESC F7) per-axis automatic filter: area on the axis that shrinks, sharp-bilinear 1D on the axis that grows.
float2 ax_f0(float size, float outn, float u) {
    float scale = max(floor(outn / size), 1.0f);
    float t = u * size;
    float d = frac(t) - 0.5f;
    float region = 0.5f - 0.5f / scale;
    float p = floor(t) + (d - clamp(d, -region, region)) * scale;
    return float2(floor(p), p - floor(p));
}
int2 ax_rng(float size, float outn, float u) {
    if (size > outn) { float r = size / outn; float c = u * size; return int2(int(floor(c - 0.5f * r)), int(ceil(c + 0.5f * r)) - 1); }
    float2 o = ax_f0(size, outn, u);
    return int2(int(o.x), int(o.x) + 1);
}
float ax_w(float size, float outn, float u, int i) {
    if (size > outn) { float r = size / outn; float c = u * size; return max(0.0f, min(c + 0.5f * r, float(i + 1)) - max(c - 0.5f * r, float(i))); }
    float2 o = ax_f0(size, outn, u);
    if (i == int(o.x)) { return 1.0f - o.y; }
    return o.y;
}
float4 sample_eje(uint base, float2 uv) {
    float w = float(blit_width), h = float(blit_height), ow = float(blit_out_width), oh = float(blit_out_height);
    int2 rx = ax_rng(w, ow, uv.x);
    int2 ry = ax_rng(h, oh, uv.y);
    float4 acc = float4(0.0f, 0.0f, 0.0f, 0.0f);
    float wsum = 0.0f;
    [loop] for (int y = ry.x; y <= ry.y; y++) {
        float wy = ax_w(h, oh, uv.y, y);
        [loop] for (int x = rx.x; x <= rx.y; x++) { float k = wy * ax_w(w, ow, uv.x, x); acc += k * texel(base, x, y); wsum += k; }
    }
    return acc / wsum;
}

float4 sample_scene(uint base, float2 uv) {
    float2 size = float2(float(blit_width), float(blit_height));
    const uint filter = (blit_options >> 4u) & 3u;
    if (filter != 0u) return sample_filtered(base, uv * size, filter);
    if ((blit_options & 0x100u) != 0u) return sample_eje(base, uv);
    float2 scale = max(floor(float2(float(blit_out_width), float(blit_out_height)) / size), float2(1.0f, 1.0f));
    float2 t = uv * size;
    float2 d = frac(t) - 0.5f;
    float2 region = 0.5f - 0.5f / scale;
    float2 p = floor(t) + (d - clamp(d, -region, region)) * scale;
    float2 origin = floor(p);
    float2 f = p - origin;
    int x = int(origin.x);
    int y = int(origin.y);
    float4 top = lerp(texel(base, x, y), texel(base, x + 1, y), f.x);
    float4 bottom = lerp(texel(base, x, y + 1), texel(base, x + 1, y + 1), f.x);
    return lerp(top, bottom, f.y);
}

float3 scene(float2 uv) {
    float3 c = sample_scene(blit_current, uv).rgb;
    if (blit_blend != 0u) { c = (c + sample_scene(blit_previous, uv).rgb) * 0.5f; }
    return c;
}

float luma(float3 c) { return dot(c, float3(0.299f, 0.587f, 0.114f)); }

float3 edge_aa(float2 uv, float3 center) {
    float2 texel_step = 1.0f / float2(float(blit_width), float(blit_height));
    float nw = luma(scene(uv + texel_step * float2(-1.0f, -1.0f)));
    float ne = luma(scene(uv + texel_step * float2(1.0f, -1.0f)));
    float sw = luma(scene(uv + texel_step * float2(-1.0f, 1.0f)));
    float se = luma(scene(uv + texel_step * float2(1.0f, 1.0f)));
    float m = luma(center);
    float low = min(m, min(min(nw, ne), min(sw, se)));
    float high = max(m, max(max(nw, ne), max(sw, se)));
    if (high - low < max(0.0312f, high * 0.125f)) { return center; }
    float2 direction = float2(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se));
    float reduce = max((nw + ne + sw + se) * 0.03125f, 0.0078125f);
    direction = clamp(direction / (min(abs(direction.x), abs(direction.y)) + reduce), float2(-8.0f, -8.0f), float2(8.0f, 8.0f)) * texel_step;
    float3 a = 0.5f * (scene(uv - direction / 6.0f) + scene(uv + direction / 6.0f));
    float3 b = a * 0.5f + 0.25f * (scene(uv - direction * 0.5f) + scene(uv + direction * 0.5f));
    float lb = luma(b);
    return (lb < low || lb > high) ? a : b;
}

float4 ps(VertexOut i) : SV_Target {
    float3 c = scene(i.uv);
    if ((blit_options & 1u) != 0u) { c = edge_aa(i.uv, c); }
    return float4(clamp(c, float3(0.0f, 0.0f, 0.0f), float3(1.0f, 1.0f, 1.0f)), 1.0f);
}
