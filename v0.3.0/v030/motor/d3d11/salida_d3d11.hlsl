// Presentation resampling: Lanczos-2, FSR 1 EASU and RCAS. HLSL port of core2_present_scale.comp (IronGS Core, Apache-2.0,
// Copyright (c) 2026 GT4Recomp contributors), the output filter of Tekken 5 Native Recomp. EASU and RCAS follow the published
// design of AMD FidelityFX Super Resolution 1.0 (MIT License, Copyright (c) 2021 Advanced Micro Devices, Inc. All rights
// reserved). Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
// documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to
// use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom
// the Software is furnished to do so, subject to the following conditions: The above copyright notice and this permission notice
// shall be included in all copies or substantial portions of the Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF
// ANY KIND, EXPRESS OR IMPLIED. Changed: fragment passes instead of a compute kernel.
#ifdef COMPONER
StructuredBuffer<uint> pixels : register(t0);
cbuffer Blit : register(b0) { uint b_width, b_height, b_current, b_previous, b_blend, b_ow, b_oh, b_options; };
float3 px(uint base, uint2 p) { uint v = pixels[base + p.y * b_width + p.x]; return float3(float(v & 0xFFu), float((v >> 8u) & 0xFFu), float((v >> 16u) & 0xFFu)) / 255.0f; }
cbuffer Origen : register(b1) { uint4 o_dims; int2 o_org; float o_n; uint o_r; };
float4 ps_componer(float4 pos : SV_Position) : SV_Target {
    int2 q = clamp(int2(floor(pos.xy)) - o_org, int2(0, 0), int2(int(b_width) - 1, int(b_height) - 1));
    float3 c = px(b_current, uint2(q));
    if (b_blend != 0u) c = (c + px(b_previous, uint2(q))) * 0.5f;
    return float4(c, 1.0f);
}
#else
Texture2D<float4> src : register(t0);
cbuffer P : register(b0) { uint2 ss; uint2 ds; int2 org; float sharp; uint res; };
float3 at(int2 p) { return src.Load(int3(clamp(p, int2(0, 0), int2(ss) - 1), 0)).rgb; }
float lanczos2(float v) {
    float x = abs(v);
    if (x < 1e-5f) return 1.0f;
    if (x >= 2.0f) return 0.0f;
    float px = 3.14159265358979f * x;
    return 2.0f * sin(px) * sin(px * 0.5f) / (px * px);
}
float4 eje(int2 q, int a) {
    float ratio = float(a == 0 ? ss.x : ss.y) / float(a == 0 ? ds.x : ds.y);
    float widen = max(ratio, 1.0f);
    float c = (float(a == 0 ? q.x : q.y) + 0.5f) * ratio - 0.5f;
    int first = int(floor(c - 2.0f * widen)) + 1, last = int(floor(c + 2.0f * widen));
    float3 sum = 0.0f, lo = 1.0f, hi = 0.0f; float weights = 0.0f;
    [loop] for (int i = first; i <= last; ++i) {
        float w = lanczos2((float(i) - c) / widen);
        float3 t = at(a == 0 ? int2(i, q.y) : int2(q.x, i));
        sum += t * w; weights += w;
        if (abs(float(i) - c) <= widen) { lo = min(lo, t); hi = max(hi, t); }
    }
    return float4(clamp(sum / max(weights, 1e-6f), lo, hi), 1.0f);
}
int2 pixel(float4 pos) { return int2(floor(pos.xy)) - org; }
float4 ps_lx(float4 pos : SV_Position) : SV_Target { return eje(pixel(pos), 0); }
float4 ps_ly(float4 pos : SV_Position) : SV_Target { return eje(pixel(pos), 1); }
float lum(float3 c) { return c.b * 0.5f + (c.r * 0.5f + c.g); }
void set(inout float2 dir, inout float len, float w, float a, float b, float c, float d, float e) {
    float lx = max(abs(d - c), abs(c - b)); lx = lx > 0.0f ? 1.0f / lx : 0.0f;
    float dx = d - b; dir.x += dx * w; lx = saturate(abs(dx) * lx); len += lx * lx * w;
    float ly = max(abs(e - c), abs(c - a)); ly = ly > 0.0f ? 1.0f / ly : 0.0f;
    float dy = e - a; dir.y += dy * w; ly = saturate(abs(dy) * ly); len += ly * ly * w;
}
void tap(inout float3 col, inout float wt, float2 o, float2 dir, float2 l2, float lob, float clp, float3 c) {
    float2 v = float2(o.x * dir.x + o.y * dir.y, o.x * -dir.y + o.y * dir.x) * l2;
    float d2 = min(v.x * v.x + v.y * v.y, clp);
    float b = 2.0f / 5.0f * d2 - 1.0f, n = lob * d2 - 1.0f;
    b *= b; n *= n; b = 25.0f / 16.0f * b - (25.0f / 16.0f - 1.0f);
    col += c * (b * n); wt += b * n;
}
float4 ps_easu(float4 pos : SV_Position) : SV_Target {
    float2 pp = (float2(pixel(pos)) + 0.5f) * (float2(ss) / float2(ds)) - 0.5f;
    float2 fp = floor(pp); pp -= fp; int2 o = int2(fp);
    float3 b = at(o + int2(0, -1)), c = at(o + int2(1, -1)), e = at(o + int2(-1, 0)), f = at(o), g = at(o + int2(1, 0)), h = at(o + int2(2, 0));
    float3 i = at(o + int2(-1, 1)), j = at(o + int2(0, 1)), k = at(o + int2(1, 1)), l = at(o + int2(2, 1)), n = at(o + int2(0, 2)), oo = at(o + int2(1, 2));
    float bL = lum(b), cL = lum(c), eL = lum(e), fL = lum(f), gL = lum(g), hL = lum(h), iL = lum(i), jL = lum(j), kL = lum(k), lL = lum(l), nL = lum(n), oL = lum(oo);
    float2 dir = 0.0f; float len = 0.0f;
    set(dir, len, (1.0f - pp.x) * (1.0f - pp.y), bL, eL, fL, gL, jL);
    set(dir, len, pp.x * (1.0f - pp.y), cL, fL, gL, hL, kL);
    set(dir, len, (1.0f - pp.x) * pp.y, fL, iL, jL, kL, nL);
    set(dir, len, pp.x * pp.y, gL, jL, kL, lL, oL);
    float r = dir.x * dir.x + dir.y * dir.y; bool zero = r < 1.0f / 32768.0f;
    r = zero ? 1.0f : rsqrt(r); dir.x = zero ? 1.0f : dir.x; dir *= r;
    len *= 0.5f; len *= len;
    float st = (dir.x * dir.x + dir.y * dir.y) / max(abs(dir.x), abs(dir.y));
    float2 l2 = float2(1.0f + (st - 1.0f) * len, 1.0f - 0.5f * len);
    float lob = 0.5f + ((1.0f / 4.0f - 0.04f) - 0.5f) * len, clp = 1.0f / lob;
    float3 col = 0.0f; float wt = 0.0f;
    tap(col, wt, float2(0, -1) - pp, dir, l2, lob, clp, b); tap(col, wt, float2(1, -1) - pp, dir, l2, lob, clp, c);
    tap(col, wt, float2(-1, 1) - pp, dir, l2, lob, clp, i); tap(col, wt, float2(0, 1) - pp, dir, l2, lob, clp, j);
    tap(col, wt, float2(0, 0) - pp, dir, l2, lob, clp, f); tap(col, wt, float2(-1, 0) - pp, dir, l2, lob, clp, e);
    tap(col, wt, float2(1, 1) - pp, dir, l2, lob, clp, k); tap(col, wt, float2(2, 1) - pp, dir, l2, lob, clp, l);
    tap(col, wt, float2(2, 0) - pp, dir, l2, lob, clp, h); tap(col, wt, float2(1, 0) - pp, dir, l2, lob, clp, g);
    tap(col, wt, float2(1, 2) - pp, dir, l2, lob, clp, oo); tap(col, wt, float2(0, 2) - pp, dir, l2, lob, clp, n);
    return float4(clamp(col / max(wt, 1e-6f), min(min(f, g), min(j, k)), max(max(f, g), max(j, k))), 1.0f);
}
float4 ps_rcas(float4 pos : SV_Position) : SV_Target {
    int2 p = pixel(pos);
    float3 b = at(p + int2(0, -1)), d = at(p + int2(-1, 0)), e = at(p), f = at(p + int2(1, 0)), h = at(p + int2(0, 1));
    float3 mn = min(min(b, d), min(f, h)), mx = max(max(b, d), max(f, h));
    float3 hmin = min(mn, e) / max(4.0f * mx, 1e-6f), hmax = (1.0f - max(mx, e)) / min(4.0f * mn - 4.0f, -1e-6f);
    float3 L = max(-hmin, hmax);
    float lobe = max(-(0.25f - 1.0f / 16.0f), min(max(L.r, max(L.g, L.b)), 0.0f)) * sharp;
    return float4(saturate((lobe * (b + d + f + h) + e) * (1.0f / (4.0f * lobe + 1.0f))), 1.0f);
}
#endif
