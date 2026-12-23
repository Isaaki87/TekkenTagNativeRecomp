"""ESCALADO EFICIENTE F7 — construye y enlaza el candidato privado v0.2.0-cand5-ESC (autorizado).
1) Fuentes GS: escalado_f6/build/cand5/gpu_esc.cpp (parche F6 sobre cand4) + seleccion de filtro de presentacion (PS2_SCALE_FILTER) ->
   build/gpu_esc7.cpp; gs_wgsl_esc.cpp de F6 sin cambios.
2) blit: COPIA independiente de work/build-phase4/blit_wgsl.cpp (solo lectura) con el filtro AUTOMATICO POR EJE de F6 (fs5 de filtros6) activado
   por el bit de opciones 0x100; sin el bit, sample() es el original literal. Por defecto: eje si la escala > x1; x1 usa el original.
3) Compila con los comandos literales de cand4 y enlaza con la receta de cand4 (vif_hierro_f1/build/X/link.cmd) sustituyendo SOLO
   gpu.obj, gs_wgsl_c1.obj y anadiendo blit_esc.obj delante de ps2runtime.lib. Nada de cand4 ni de las fuentes se modifica."""
import hashlib, json, pathlib, subprocess
L = pathlib.Path(__file__).resolve().parent; O = L.parent; P = O.parent; B = L / 'build'; B.mkdir(exist_ok=True)
F6 = O / 'escalado_f6/build/cand5'
sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
def sub(t, a, b, n=1):
    c = t.count(a); assert c == n, f'{c} != {n}: {a[:90]!r}'; return t.replace(a, b)
assert sha(F6 / 'gpu_esc.cpp').startswith('2b2acb83') and sha(F6 / 'gs_wgsl_esc.cpp').startswith('74108a2a')
assert sha(O / 'vif_hierro_f1/build/X/TekkenTag.exe').startswith('4073292d')
# 1) gpu
g = (F6 / 'gpu_esc.cpp').read_text(encoding='utf-8')
g = sub(g, 'blend ? 1u : 0u, static_cast<std::uint32_t>(vw), static_cast<std::uint32_t>(vh), ps2::video_options()};',
        'blend ? 1u : 0u, static_cast<std::uint32_t>(vw), static_cast<std::uint32_t>(vh), ps2::video_options() | esc_filter_bit()};')
g = sub(g, 'bool present(const DisplaySource &src) {', '''// ESC F7: filtro de presentacion. PS2_SCALE_FILTER=eje|original; por defecto eje si la escala interna > x1 (x1 conserva el original).
std::uint32_t esc_filter_bit() {
    static const std::uint32_t bit = [] {
        const char *e = std::getenv("PS2_SCALE_FILTER");
        if (e && std::strcmp(e, "original") == 0) return 0u;
        if (e && std::strcmp(e, "eje") == 0) return 0x100u;
        return (g_sx * g_sy) > 1 ? 0x100u : 0u;
    }();
    return bit;
}
bool present(const DisplaySource &src) {''')
(B / 'gpu_esc7.cpp').write_text(g, encoding='utf-8', newline='\n')
# 2) blit
bsrc = P / 'work/build-phase4/blit_wgsl.cpp'; b0 = bsrc.read_text(encoding='utf-8')
b = sub(b0, '''fn sample(base: u32, uv: vec2<f32>) -> vec4<f32> {
    let size''', '''// ESC F7: automatico por eje (F6, fs5 de filtros6): area en el eje que se reduce, F0 nitido-bilineal 1D en el que se amplia.
fn ax_f0(size: f32, outn: f32, u: f32) -> vec2<f32> {
    let scale = max(floor(outn / size), 1.0);
    let t = u * size; let d = fract(t) - 0.5; let region = 0.5 - 0.5 / scale;
    let p = floor(t) + (d - clamp(d, -region, region)) * scale;
    return vec2<f32>(floor(p), p - floor(p));
}
fn ax_rng(size: f32, outn: f32, u: f32) -> vec2<i32> {
    if (size > outn) { let r = size / outn; let c = u * size; return vec2<i32>(i32(floor(c - 0.5 * r)), i32(ceil(c + 0.5 * r)) - 1); }
    let o = ax_f0(size, outn, u); return vec2<i32>(i32(o.x), i32(o.x) + 1);
}
fn ax_w(size: f32, outn: f32, u: f32, i: i32) -> f32 {
    if (size > outn) { let r = size / outn; let c = u * size; return max(0.0, min(c + 0.5 * r, f32(i + 1)) - max(c - 0.5 * r, f32(i))); }
    let o = ax_f0(size, outn, u); if (i == i32(o.x)) { return 1.0 - o.y; } return o.y;
}
fn sample_eje(base: u32, uv: vec2<f32>) -> vec4<f32> {
    let w = f32(blit.width); let h = f32(blit.height); let ow = f32(blit.out_width); let oh = f32(blit.out_height);
    let rx = ax_rng(w, ow, uv.x); let ry = ax_rng(h, oh, uv.y);
    var acc = vec4<f32>(0.0); var wsum = 0.0;
    for (var y = ry.x; y <= ry.y; y++) {
        let wy = ax_w(h, oh, uv.y, y);
        for (var x = rx.x; x <= rx.y; x++) { let k = wy * ax_w(w, ow, uv.x, x); acc += k * texel(base, x, y); wsum += k; }
    }
    return acc / wsum;
}

fn sample(base: u32, uv: vec2<f32>) -> vec4<f32> {
    if ((blit.options & 0x100u) != 0u) { return sample_eje(base, uv); }
    let size''')
b = '// ESCALADO EFICIENTE F7 — copia de work/build-phase4/blit_wgsl.cpp (sha ' + sha(bsrc)[:16] + ') + filtro automatico por eje (bit 0x100).\n' + b
(B / 'blit_esc.cpp').write_text(b, encoding='utf-8', newline='\n')
# 3) compilar
res = {'gpu_esc_base': sha(F6 / 'gpu_esc.cpp'), 'blit_origen': sha(bsrc)}
ov = json.loads((O / 'gs_integracion/build/fx5f5/gpu-overlay.json').read_text()); ov['roots'][0]['external-contents'] = str(B / 'gpu_esc7.cpp')
(B / 'gpu-overlay-esc7.json').write_text(json.dumps(ov))
wcmd = (O / 'doble_filo/c1/build/compile_wgsl.cmd').read_text()
jobs = {'gpu_esc7': ((O / 'gs_integracion/build/fx5f5/gpu.cmd').read_text(), [(str(O / 'gs_integracion/build/fx5f5/gpu-overlay.json'), str(B / 'gpu-overlay-esc7.json')),
                                                                              ((O / 'gs_integracion/build/fx5f5/gpu.obj').as_posix(), (B / 'gpu_esc7.obj').as_posix())]),
        'gs_wgsl_esc': (wcmd, [((O / 'doble_filo/c1/src/gs_wgsl_c1.cpp').as_posix(), (F6 / 'gs_wgsl_esc.cpp').as_posix()), ((O / 'doble_filo/c1/build/gs_wgsl_c1.obj').as_posix(), (B / 'gs_wgsl_esc.obj').as_posix())]),
        'blit_esc': (wcmd, [((O / 'doble_filo/c1/src/gs_wgsl_c1.cpp').as_posix(), (B / 'blit_esc.cpp').as_posix()), ((O / 'doble_filo/c1/build/gs_wgsl_c1.obj').as_posix(), (B / 'blit_esc.obj').as_posix())])}
for k, (t, reps) in jobs.items():
    for a, c in reps: t = sub(t, a, c)
    cf = B / f'{k}.cmd'; cf.write_text(t); r = subprocess.run(['cmd', '/c', str(cf)], capture_output=True, text=True)
    assert r.returncode == 0 and (B / f'{k}.obj').exists(), (k, r.stderr[-800:])
    res[k] = sha(B / f'{k}.obj'); print(k, 'ok', flush=True)
# 4) enlazar
lk = (O / 'vif_hierro_f1/build/X/link.cmd').read_text()
XO = O / 'vif_hierro_f1/build/X'
lk = sub(lk, str(O / 'gs_integracion/build/fx5f5/gpu.obj'), str(B / 'gpu_esc7.obj'))
lk = sub(lk, str(O / 'doble_filo/c1/build/gs_wgsl_c1.obj'), str(B / 'gs_wgsl_esc.obj'))
lk = sub(lk, '"' + str(O / 'phase74/F74/ps2runtime.lib') + '"', '"' + str(B / 'blit_esc.obj') + '" "' + str(O / 'phase74/F74/ps2runtime.lib') + '"')
n = lk.count(str(XO)); assert n >= 1, 'rutas de salida de cand4 no encontradas'
lk = lk.replace(str(XO), str(B / 'E'))
(B / 'E').mkdir(exist_ok=True); (B / 'E' / 'link.cmd').write_text(lk)
r = subprocess.run(['cmd', '/c', str(B / 'E' / 'link.cmd')], capture_output=True, text=True)
(B / 'E' / 'link.log').write_text(r.stdout + r.stderr)
assert r.returncode == 0 and (B / 'E/TekkenTag.exe').exists(), r.stdout[-800:] + r.stderr[-800:]
res['TekkenTag_cand5'] = sha(B / 'E/TekkenTag.exe'); res['rutas_salida_sustituidas'] = n
(L / 'evidencia').mkdir(exist_ok=True); (L / 'evidencia/construccion.json').write_text(json.dumps(res, indent=1)); print(json.dumps(res, indent=1))
