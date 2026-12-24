// Presentation resampling: Lanczos-2, FSR 1 EASU and RCAS. WGSL port of core2_present_scale.comp (IronGS Core, Apache-2.0,
// Copyright (c) 2026 GT4Recomp contributors), the output filter of Tekken 5 Native Recomp. EASU and RCAS follow the published
// design of AMD FidelityFX Super Resolution 1.0 (MIT License, Copyright (c) 2021 Advanced Micro Devices, Inc. All rights
// reserved). Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
// documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to
// use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom
// the Software is furnished to do so, subject to the following conditions: The above copyright notice and this permission notice
// shall be included in all copies or substantial portions of the Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF
// ANY KIND, EXPRESS OR IMPLIED. Changed: fragment passes instead of a compute kernel.
#pragma once
static const char kSalidaComponer[] = R"WGSL(struct Blit { width: u32, height: u32, current: u32, previous: u32, blend: u32, ow: u32, oh: u32, options: u32 }
struct P { ss: vec2<u32>, ds: vec2<u32>, org: vec2<i32>, sharp: f32, res: u32 }
@group(0) @binding(0) var<storage, read> pixels: array<u32>;
@group(0) @binding(1) var<uniform> blit: Blit;
@group(1) @binding(0) var<uniform> u: P;
@vertex fn vs(@builtin(vertex_index) i: u32) -> @builtin(position) vec4<f32> { let p = vec2<f32>(f32((i << 1u) & 2u), f32(i & 2u)); return vec4<f32>(p * 2.0 - 1.0, 0.0, 1.0); }
fn px(base: u32, p: vec2<u32>) -> vec3<f32> { return unpack4x8unorm(pixels[base + p.y * blit.width + p.x]).rgb; }
@fragment fn fs(@builtin(position) pos: vec4<f32>) -> @location(0) vec4<f32> {
    let q = vec2<u32>(clamp(vec2<i32>(floor(pos.xy)) - u.org, vec2<i32>(0), vec2<i32>(i32(blit.width) - 1, i32(blit.height) - 1)));
    var c = px(blit.current, q);
    if (blit.blend != 0u) { c = (c + px(blit.previous, q)) * 0.5; }
    return vec4<f32>(c, 1.0);
}
)WGSL";
static const char kSalidaFiltros[] = R"WGSL(struct P { ss: vec2<u32>, ds: vec2<u32>, org: vec2<i32>, sharp: f32, res: u32 }
@group(0) @binding(0) var<uniform> u: P;
@group(0) @binding(1) var src: texture_2d<f32>;
@vertex fn vs(@builtin(vertex_index) i: u32) -> @builtin(position) vec4<f32> { let p = vec2<f32>(f32((i << 1u) & 2u), f32(i & 2u)); return vec4<f32>(p * 2.0 - 1.0, 0.0, 1.0); }
fn at(p: vec2<i32>) -> vec3<f32> { return textureLoad(src, clamp(p, vec2<i32>(0), vec2<i32>(u.ss) - 1), 0).rgb; }
fn lanczos2(v: f32) -> f32 {
    let x = abs(v);
    if (x < 1e-5) { return 1.0; }
    if (x >= 2.0) { return 0.0; }
    let px = 3.14159265358979 * x;
    return 2.0 * sin(px) * sin(px * 0.5) / (px * px);
}
fn eje(q: vec2<i32>, a: i32) -> vec4<f32> {
    let ratio = f32(u.ss[a]) / f32(u.ds[a]); let widen = max(ratio, 1.0);
    let c = (f32(q[a]) + 0.5) * ratio - 0.5;
    let first = i32(floor(c - 2.0 * widen)) + 1; let last = i32(floor(c + 2.0 * widen));
    var sum = vec3<f32>(0.0); var lo = vec3<f32>(1.0); var hi = vec3<f32>(0.0); var weights = 0.0;
    for (var i = first; i <= last; i++) {
        let w = lanczos2((f32(i) - c) / widen);
        var p = vec2<i32>(i, q.y); if (a == 1) { p = vec2<i32>(q.x, i); }
        let t = at(p); sum += t * w; weights += w;
        if (abs(f32(i) - c) <= widen) { lo = min(lo, t); hi = max(hi, t); }
    }
    return vec4<f32>(clamp(sum / max(weights, 1e-6), lo, hi), 1.0);
}
fn pixel(pos: vec4<f32>) -> vec2<i32> { return vec2<i32>(floor(pos.xy)) - u.org; }
@fragment fn lx(@builtin(position) pos: vec4<f32>) -> @location(0) vec4<f32> { return eje(pixel(pos), 0); }
@fragment fn ly(@builtin(position) pos: vec4<f32>) -> @location(0) vec4<f32> { return eje(pixel(pos), 1); }
fn lum(c: vec3<f32>) -> f32 { return c.b * 0.5 + (c.r * 0.5 + c.g); }
struct E { dir: vec2<f32>, len: f32 }
fn inv(x: f32) -> f32 { if (x > 0.0) { return 1.0 / x; } return 0.0; }
fn acumular(s: E, w: f32, a: f32, b: f32, c: f32, d: f32, e: f32) -> E {
    var r = s;
    let dx = d - b; let lx = clamp(abs(dx) * inv(max(abs(d - c), abs(c - b))), 0.0, 1.0);
    let dy = e - a; let ly = clamp(abs(dy) * inv(max(abs(e - c), abs(c - a))), 0.0, 1.0);
    r.dir += vec2<f32>(dx, dy) * w; r.len += lx * lx * w; r.len += ly * ly * w;
    return r;
}
fn tap(s: vec4<f32>, o: vec2<f32>, dir: vec2<f32>, l2: vec2<f32>, lob: f32, clp: f32, c: vec3<f32>) -> vec4<f32> {
    let v = vec2<f32>(o.x * dir.x + o.y * dir.y, o.x * -dir.y + o.y * dir.x) * l2;
    let d2 = min(v.x * v.x + v.y * v.y, clp);
    var b = 2.0 / 5.0 * d2 - 1.0; var n = lob * d2 - 1.0;
    b *= b; n *= n; b = 25.0 / 16.0 * b - (25.0 / 16.0 - 1.0);
    return s + vec4<f32>(c, 1.0) * (b * n);
}
@fragment fn easu(@builtin(position) pos: vec4<f32>) -> @location(0) vec4<f32> {
    var pp = (vec2<f32>(pixel(pos)) + 0.5) * (vec2<f32>(u.ss) / vec2<f32>(u.ds)) - 0.5;
    let fp = floor(pp); pp -= fp; let o = vec2<i32>(fp);
    let b = at(o + vec2<i32>(0, -1)); let c = at(o + vec2<i32>(1, -1)); let e = at(o + vec2<i32>(-1, 0)); let f = at(o); let g = at(o + vec2<i32>(1, 0)); let h = at(o + vec2<i32>(2, 0));
    let i = at(o + vec2<i32>(-1, 1)); let j = at(o + vec2<i32>(0, 1)); let k = at(o + vec2<i32>(1, 1)); let l = at(o + vec2<i32>(2, 1)); let n = at(o + vec2<i32>(0, 2)); let oo = at(o + vec2<i32>(1, 2));
    let fL = lum(f); let gL = lum(g); let jL = lum(j); let kL = lum(k);
    var s = E(vec2<f32>(0.0), 0.0);
    s = acumular(s, (1.0 - pp.x) * (1.0 - pp.y), lum(b), lum(e), fL, gL, jL);
    s = acumular(s, pp.x * (1.0 - pp.y), lum(c), fL, gL, lum(h), kL);
    s = acumular(s, (1.0 - pp.x) * pp.y, fL, lum(i), jL, kL, lum(n));
    s = acumular(s, pp.x * pp.y, gL, jL, kL, lum(l), lum(oo));
    var dir = s.dir; var r = dir.x * dir.x + dir.y * dir.y;
    if (r < 1.0 / 32768.0) { r = 1.0; dir.x = 1.0; } else { r = inverseSqrt(r); }
    dir *= r;
    var len = s.len * 0.5; len *= len;
    let st = (dir.x * dir.x + dir.y * dir.y) / max(abs(dir.x), abs(dir.y));
    let l2 = vec2<f32>(1.0 + (st - 1.0) * len, 1.0 - 0.5 * len);
    let lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len; let clp = 1.0 / lob;
    var t = vec4<f32>(0.0);
    t = tap(t, vec2<f32>(0.0, -1.0) - pp, dir, l2, lob, clp, b); t = tap(t, vec2<f32>(1.0, -1.0) - pp, dir, l2, lob, clp, c);
    t = tap(t, vec2<f32>(-1.0, 1.0) - pp, dir, l2, lob, clp, i); t = tap(t, vec2<f32>(0.0, 1.0) - pp, dir, l2, lob, clp, j);
    t = tap(t, vec2<f32>(0.0, 0.0) - pp, dir, l2, lob, clp, f); t = tap(t, vec2<f32>(-1.0, 0.0) - pp, dir, l2, lob, clp, e);
    t = tap(t, vec2<f32>(1.0, 1.0) - pp, dir, l2, lob, clp, k); t = tap(t, vec2<f32>(2.0, 1.0) - pp, dir, l2, lob, clp, l);
    t = tap(t, vec2<f32>(2.0, 0.0) - pp, dir, l2, lob, clp, h); t = tap(t, vec2<f32>(1.0, 0.0) - pp, dir, l2, lob, clp, g);
    t = tap(t, vec2<f32>(1.0, 2.0) - pp, dir, l2, lob, clp, oo); t = tap(t, vec2<f32>(0.0, 2.0) - pp, dir, l2, lob, clp, n);
    return vec4<f32>(clamp(t.rgb / max(t.a, 1e-6), min(min(f, g), min(j, k)), max(max(f, g), max(j, k))), 1.0);
}
@fragment fn rcas(@builtin(position) pos: vec4<f32>) -> @location(0) vec4<f32> {
    let p = pixel(pos);
    let b = at(p + vec2<i32>(0, -1)); let d = at(p + vec2<i32>(-1, 0)); let e = at(p); let f = at(p + vec2<i32>(1, 0)); let h = at(p + vec2<i32>(0, 1));
    let mn = min(min(b, d), min(f, h)); let mx = max(max(b, d), max(f, h));
    let hmin = min(mn, e) / max(4.0 * mx, vec3<f32>(1e-6)); let hmax = (1.0 - max(mx, e)) / min(4.0 * mn - 4.0, vec3<f32>(-1e-6));
    let L = max(-hmin, hmax);
    let lobe = max(-(0.25 - 1.0 / 16.0), min(max(L.r, max(L.g, L.b)), 0.0)) * u.sharp;
    return vec4<f32>(clamp((lobe * (b + d + f + h) + e) * (1.0 / (4.0 * lobe + 1.0)), vec3<f32>(0.0), vec3<f32>(1.0)), 1.0);
}
)WGSL";
