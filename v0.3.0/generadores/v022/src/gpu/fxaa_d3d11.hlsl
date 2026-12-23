// Direct3D 11 (vs_5_0 / ps_5_0) port of the v0.2.1 FXAA pass (kFxaaWgsl in gpu.cpp, PS2_FXAA): same thresholds and taps.
Texture2D<float4> src : register(t0);
SamplerState smp : register(s0);
static const float TA = 0.125f;
static const float TR = 0.25f;

struct VO {
    float4 p : SV_Position;
    float2 uv : TEXCOORD0;
};

VO vs(uint i : SV_VertexID) {
    float x = float((i << 1u) & 2u);
    float y = float(i & 2u);
    VO o;
    o.p = float4(x * 2.0f - 1.0f, 1.0f - y * 2.0f, 0.0f, 1.0f);
    o.uv = float2(x, y);
    return o;
}

float3 sc(float2 uv) { return src.SampleLevel(smp, uv, 0.0f).rgb; }
float luma(float3 c) { return dot(c, float3(0.299f, 0.587f, 0.114f)); }

float4 ps(VO i) : SV_Target {
    uint w, h;
    src.GetDimensions(w, h);
    float2 ts = 1.0f / float2(float(w), float(h));
    float3 center = sc(i.uv);
    float nw = luma(sc(i.uv + ts * float2(-1.0f, -1.0f)));
    float ne = luma(sc(i.uv + ts * float2(1.0f, -1.0f)));
    float sw = luma(sc(i.uv + ts * float2(-1.0f, 1.0f)));
    float se = luma(sc(i.uv + ts * float2(1.0f, 1.0f)));
    float m = luma(center);
    float low = min(m, min(min(nw, ne), min(sw, se)));
    float high = max(m, max(max(nw, ne), max(sw, se)));
    if (high - low < max(TA, high * TR)) { return float4(center, 1.0f); }
    float2 d = float2(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se));
    float reduce = max((nw + ne + sw + se) * 0.03125f, 0.0078125f);
    d = clamp(d / (min(abs(d.x), abs(d.y)) + reduce), float2(-8.0f, -8.0f), float2(8.0f, 8.0f)) * ts;
    float3 a = 0.5f * (sc(i.uv - d / 6.0f) + sc(i.uv + d / 6.0f));
    float3 b = a * 0.5f + 0.25f * (sc(i.uv - d * 0.5f) + sc(i.uv + d * 0.5f));
    float lb = luma(b);
    return float4(clamp((lb < low || lb > high) ? a : b, float3(0.0f, 0.0f, 0.0f), float3(1.0f, 1.0f, 1.0f)), 1.0f);
}
