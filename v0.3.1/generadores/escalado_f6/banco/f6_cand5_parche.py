"""ESCALADO EFICIENTE F6 — genera el PARCHE ACUMULATIVO cand5-ESC sobre las fuentes GS EXACTAS de cand4 (verificadas por recompilacion):
  gs_wgsl  = doble_filo/c1/src/gs_wgsl_c1.cpp (== shaders/gs_wgsl.cpp v0.1.0, 633571d5)
  gpu      = gs_integracion/src/gpu_fx5.cpp (v0.1.0 + FX5, 163acd56)
Reutiliza LITERALMENTE las sustituciones de escalado_f4/banco/aniso.py (solo cambian rutas de entrada/salida) y anade las de F5:
write_state por distribucion + paso real + rechazo de tamanos invalidos; propuesta B de guardado (aceptada) SIEMPRE activa en modos
anisotropos (sin variables de laboratorio). Las fuentes de entrada solo se leen. Salidas: escalado_f6/build/cand5/*.cpp y *.diff."""
import difflib, hashlib, json, pathlib
F6 = pathlib.Path(__file__).resolve().parent.parent; O = F6.parent; C = F6 / 'build/cand5'; C.mkdir(parents=True, exist_ok=True)
WG = O / 'doble_filo/c1/src/gs_wgsl_c1.cpp'; GP = O / 'gs_integracion/src/gpu_fx5.cpp'
SHA = {WG: '633571d53e1fb4d0', GP: '163acd565415f343'}
for p, s in SHA.items(): assert hashlib.sha256(p.read_bytes()).hexdigest().startswith(s), p
gpu_in = GP.read_text(encoding='utf-8').replace('\r\n', '\n'); (C / 'gpu_exo.cpp').write_text(gpu_in, encoding='utf-8', newline='\n')
src = (O / 'escalado_f4/banco/aniso.py').read_text(encoding='utf-8')
src = src.replace("SH = OUT / 'publicacion/operacion_github/repositorio_preparado/TekkenTagNativeRecomp/engine/fuentes/motor/shaders/gs_wgsl.cpp'", f"SH = pathlib.Path(r'{WG}')")
src = src.replace("B = LAB / 'build'", f"B = pathlib.Path(r'{C}')").replace("(LAB / 'evidencia/aniso_copias.json')", f"(pathlib.Path(r'{F6}') / 'evidencia/cand5_aniso.json')")
assert "pathlib.Path(r'" in src
exec(compile(src, 'aniso.py(F6)', 'exec'), {'__file__': str(O / 'escalado_f4/banco/aniso.py')})
def sub(t, a, b, n=1):
    c = t.count(a); assert c == n, f'{c} != {n}: {a[:90]!r}'; return t.replace(a, b)
g = (C / 'gpu_exo.cpp').read_text(encoding='utf-8')
g = sub(g, '''    const std::uint32_t from = fx * fy, to = (g_sx * g_sy);
    std::fill(std::begin(g_rendered), std::end(g_rendered), from == to && to > 1);
    if (from == to && vram.size() == words * to) {''',
'''    const std::uint32_t from = fx * fy, to = (g_sx * g_sy);
    const bool same = fx == g_sx && fy == g_sy;                                   // ESC: misma DISTRIBUCION de muestras, no solo mismo n
    (void)from;
    std::fill(std::begin(g_rendered), std::end(g_rendered), same && to > 1);
    if (same && vram.size() == words * to) {''')
g = sub(g, '''    } else {
        std::vector<std::uint32_t> layers(words * to);''',
'''    } else {
        const std::size_t stride = vram.size() / words;                          // ESC: paso real del vector guardado (muestra 0 de cada palabra)
        if (stride == 0 || vram.size() != words * stride) { std::fprintf(stderr, "[gpu] GS state with invalid VRAM size; ignored\\n"); return; }
        std::vector<std::uint32_t> layers(words * to);''')
g = sub(g, 'for (std::uint32_t k = 0; k < to; ++k) layers[w * to + k] = vram[w * from];', 'for (std::uint32_t k = 0; k < to; ++k) layers[w * to + k] = vram[w * stride];')
g = sub(g, '''    scale = g_scale;
    vram.resize(static_cast<std::size_t>(kMemorySize / 4) * (g_sx * g_sy));
    read_back(g_vram, vram.size() * 4, vram.data());''',
'''    scale = g_scale;
    vram.resize(static_cast<std::size_t>(kMemorySize / 4) * (g_sx * g_sy));
    read_back(g_vram, vram.size() * 4, vram.data());
    if (g_sx != g_sy) {   // ESC (propuesta B): estado anisotropo guardado en formato v0.1.0 (escala 1 + muestra 0), legible por cualquier motor
        const std::size_t n = g_sx * g_sy, words = kMemorySize / 4;
        for (std::size_t w = 0; w < words; ++w) vram[w] = vram[w * n];
        vram.resize(words); scale = 1;
    }''')
(C / 'gpu_esc.cpp').write_text(g, encoding='utf-8', newline='\n'); (C / 'gpu_exo.cpp').unlink()
(C / 'gs_wgsl_esc.cpp').write_bytes((C / 'gs_wgsl_aniso.cpp').read_bytes()); (C / 'gs_wgsl_aniso.cpp').unlink()
w0 = WG.read_text(encoding='utf-8').replace('\r\n', '\n'); w1 = (C / 'gs_wgsl_esc.cpp').read_text(encoding='utf-8')
d1 = ''.join(difflib.unified_diff(gpu_in.splitlines(True), g.splitlines(True), 'cand4/gs_integracion/src/gpu_fx5.cpp', 'cand5-ESC/gpu_esc.cpp'))
d2 = ''.join(difflib.unified_diff(w0.splitlines(True), w1.splitlines(True), 'cand4/doble_filo/c1/src/gs_wgsl_c1.cpp', 'cand5-ESC/gs_wgsl_esc.cpp'))
(C / 'cand5_esc_gpu.diff').write_text(d1, encoding='utf-8'); (C / 'cand5_esc_gs_wgsl.diff').write_text(d2, encoding='utf-8')
meta = {'gpu_esc_sha256': hashlib.sha256(g.encode()).hexdigest(), 'gs_wgsl_esc_sha256': hashlib.sha256(w1.encode()).hexdigest(),
        'diff_gpu_lineas': sum(1 for l in d1.splitlines() if l[:1] in '+-' and l[:3] not in ('+++', '---')),
        'diff_wgsl_lineas': sum(1 for l in d2.splitlines() if l[:1] in '+-' and l[:3] not in ('+++', '---'))}
(F6 / 'evidencia/cand5_parche.json').write_text(json.dumps(meta, indent=1)); print(json.dumps(meta, indent=1))
