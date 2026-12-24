"""FILO SUAVE F4 — motor distribuible cand7-AA. Entrada: motor cand6 exacto (progresivo_f3/build/gpu_prog6.cpp, motor 75d7bc0b).
Cambio unico: FXAA en textura intermedia + muestreador por hardware (pipeline de F2/F3, umbrales fijos 0,125/0,25 certificados en F3),
activado SOLO con PS2_FXAA=1 (opcion del launcher, desactivada por defecto). Sin la variable no se crea pipeline, textura ni bind group:
el camino de presentacion es el de cand6. NO incluye ganchos de laboratorio (PS2_EDGE_AA, PS2_FILO_*, PS2_FXAA_TEX, PS2_FXAA_CAP, contador AA1).
Modos (1,2) y (2,4): sin cambios de motor (PS2_SCALE ya acepta AxB, certificado F2). Compila con la receta literal de cand6 sustituyendo overlay
y objeto; enlaza con la receta de cand6 sustituyendo SOLO gpu_prog6.obj. Uso: python f4_construir.py"""
import difflib, hashlib, json, pathlib, subprocess
LAB = pathlib.Path(__file__).resolve().parent; O = LAB.parent; B = LAB / 'build'; P6 = O / 'progresivo_f3/build'
sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
SRC = P6 / 'gpu_prog6.cpp'; C6 = '75d7bc0b480737536c900b203ee4bfbde660f4bf541eb5e1a7bf020b70231929'
assert sha(P6 / 'C6/TekkenTag.exe') == C6 and sha(SRC) == json.loads((O / 'progresivo_f3/evidencia/construccion.json').read_text())['gpu_prog6_cpp']
t0 = SRC.read_text(encoding='utf-8'); t = t0
def sub(a, b, n=1):
    global t
    c = t.count(a); assert c == n, f'{c} != {n}: {a[:90]!r}'; t = t.replace(a, b)
FX = r'''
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
'''
sub('// Browsers copy writes above about 1 MiB through a slower path, so large uploads go in pieces.\nvoid submit(',
    FX + '// Browsers copy writes above about 1 MiB through a slower path, so large uploads go in pieces.\nvoid submit(')
sub('        rd.colorAttachments = &color;\n        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rd);',
    '        rd.colorAttachments = &color;\n        if (g_fx_pipe) { fx_ensure_texture(); color.view = g_fx_view; }\n        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rd);')
sub('''        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
    }
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, nullptr);''', '''        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);
        if (g_fx_pipe) {
            WGPURenderPassColorAttachment c2 = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT; c2.view = present_view; c2.loadOp = WGPULoadOp_Clear; c2.storeOp = WGPUStoreOp_Store; c2.clearValue = WGPUColor{0.0, 0.0, 0.0, 1.0};
            WGPURenderPassDescriptor r2 = WGPU_RENDER_PASS_DESCRIPTOR_INIT; r2.colorAttachmentCount = 1; r2.colorAttachments = &c2;
            WGPURenderPassEncoder p2 = wgpuCommandEncoderBeginRenderPass(enc, &r2); wgpuRenderPassEncoderSetPipeline(p2, g_fx_pipe); wgpuRenderPassEncoderSetBindGroup(p2, 0, g_fx_group, 0, nullptr);
            wgpuRenderPassEncoderDraw(p2, 3, 1, 0, 0); wgpuRenderPassEncoderEnd(p2); wgpuRenderPassEncoderRelease(p2);
        }
    }
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, nullptr);''')
sub('    g_blit_params = make_buffer(32, WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);', '    fx_create_pipeline();\n    g_blit_params = make_buffer(32, WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);')
LABK = ('PS2_EDGE_AA', 'PS2_FILO_BLITT', 'PS2_FILO_GST', 'PS2_FILO_AA1VIS', 'PS2_FXAA_TEX', 'PS2_FXAA_CAP', 'g_filo', '[filo')
for k in LABK: assert k not in t, k
B.mkdir(parents=True, exist_ok=True); (B / 'gpu_aa7.cpp').write_text(t, encoding='utf-8', newline='\n')
(LAB / 'evidencia').mkdir(exist_ok=True)
(LAB / 'evidencia/gpu_prog6_a_gpu_aa7.diff').write_text(''.join(difflib.unified_diff(t0.splitlines(True), t.splitlines(True), 'gpu_prog6.cpp (cand6)', 'gpu_aa7.cpp (cand7)')), encoding='utf-8', newline='\n')
ov = json.loads((P6 / 'gpu-overlay-prog6.json').read_text()); ov['roots'][0]['external-contents'] = str(B / 'gpu_aa7.cpp'); (B / 'gpu-overlay-aa7.json').write_text(json.dumps(ov))
c = (P6 / 'gpu_prog6.cmd').read_text(); assert c.count(str(P6 / 'gpu-overlay-prog6.json')) == 1 and c.count((P6 / 'gpu_prog6.obj').as_posix()) == 1
c = c.replace(str(P6 / 'gpu-overlay-prog6.json'), str(B / 'gpu-overlay-aa7.json')).replace((P6 / 'gpu_prog6.obj').as_posix(), (B / 'gpu_aa7.obj').as_posix())
(B / 'gpu_aa7.cmd').write_text(c); r = subprocess.run(['cmd', '/c', str(B / 'gpu_aa7.cmd')], capture_output=True, text=True, errors='replace')
(B / 'gpu_aa7.log').write_text(r.stdout + r.stderr); assert r.returncode == 0 and (B / 'gpu_aa7.obj').exists(), (r.stdout + r.stderr)[-3000:]
lk0 = (P6 / 'C6/link.cmd').read_text(); assert lk0.count(str(P6 / 'gpu_prog6.obj')) == 1
lk = lk0.replace(str(P6 / 'gpu_prog6.obj'), str(B / 'gpu_aa7.obj')).replace(str(P6 / 'C6'), str(B / 'C7'))
(B / 'C7').mkdir(exist_ok=True); (B / 'C7/link.cmd').write_text(lk)
r = subprocess.run(['cmd', '/c', str(B / 'C7/link.cmd')], capture_output=True, text=True, errors='replace'); (B / 'C7/link.log').write_text(r.stdout + r.stderr)
exe = B / 'C7/TekkenTag.exe'; assert r.returncode == 0 and exe.exists(), (r.stdout + r.stderr)[-3000:]
raw = exe.read_bytes()
res = {'gpu_prog6_cpp_cand6': sha(SRC), 'gpu_aa7_cpp': sha(B / 'gpu_aa7.cpp'), 'gpu_aa7_obj': sha(B / 'gpu_aa7.obj'), 'TekkenTag_cand7': sha(exe), 'bytes': len(raw),
       'enlace_tokens_distintos_frente_a_cand6': [(a, b) for a, b in zip(lk0.split(), lk.split()) if a != b],
       'cadenas_laboratorio_en_exe': {k: (k.encode() in raw) for k in LABK + ('PS2_PROG_ADV', 'PS2_PROG_GPUT', 'PS2_PROG_LOG', 'PS2_PROG_DUMP')},
       'PS2_FXAA_en_exe': b'PS2_FXAA' in raw}
(LAB / 'evidencia/construccion.json').write_text(json.dumps(res, indent=1)); print(json.dumps(res, indent=1))
