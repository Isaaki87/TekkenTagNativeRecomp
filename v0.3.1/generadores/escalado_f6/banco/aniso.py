"""ESCALADO EFICIENTE F4 — genera las COPIAS DE LABORATORIO anisotropas (Sx, Sy) del GS.
Entradas (solo lectura, SHA verificado): shaders/gs_wgsl.cpp del motor publicado y build/gpu_exo.cpp (generado por preparar_gpu.py
desde gpu.cpp v0.1.0 + FX5, como en GS EXORCISTA). Salidas: build/gs_wgsl_aniso.cpp y build/gpu_exo.cpp (sobrescribe la copia generada).
PS2_SCALE acepta "N" (convencional, N=1..4) o "AxB" (anisotropo, A,B = 1..4). g_scale guarda la codificacion: N si A==B, si no A | B<<16
(campo u32 del estado guardado; compatible con estados N antiguos). Cada sustitucion se ancla y se cuenta."""
import hashlib, json, pathlib, re
LAB = pathlib.Path(__file__).resolve().parent.parent; OUT = LAB.parent
SH = OUT / 'publicacion/operacion_github/repositorio_preparado/TekkenTagNativeRecomp/engine/fuentes/motor/shaders/gs_wgsl.cpp'
B = LAB / 'build'
def sub(t, a, b, n=1):
    c = t.count(a); assert c == n, f'{c} != {n}: {a[:80]!r}'; return t.replace(a, b)
# ---------------- WGSL ----------------
s0 = SH.read_bytes(); s = s0.decode('utf-8')
s = sub(s, 'override SCALE: u32 = 1u;', 'override SCALE_X: u32 = 1u;\noverride SCALE_Y: u32 = 1u;')
s = sub(s, 'SCALE * SCALE', '(SCALE_X * SCALE_Y)', 11)
s = sub(s, 'let w = prm(5u) * SCALE;', 'let w = prm(5u) * SCALE_X;')
s = sub(s, 'let h = prm(6u) * SCALE;', 'let h = prm(6u) * SCALE_Y;')
s = sub(s, '((gid.y / SCALE) & 1u) != fp', '((gid.y / SCALE_Y) & 1u) != fp')          # paridad de campo: eje vertical
s = sub(s, 'let off = fp * SCALE;', 'let off = fp * SCALE_Y;')
s = sub(s, 'prm(3u) + gid.x / SCALE, prm(4u) + sy / SCALE, (sy % SCALE) * SCALE + gid.x % SCALE)',
        'prm(3u) + gid.x / SCALE_X, prm(4u) + sy / SCALE_Y, (sy % SCALE_Y) * SCALE_X + gid.x % SCALE_X)')
s = sub(s, 'if (SCALE > 1u && (cx <', 'if ((SCALE_X * SCALE_Y) > 1u && (cx <')
s = sub(s, 'let x = i32(sx / SCALE);', 'let x = i32(sx / SCALE_X);')
s = sub(s, 'let y = i32(sy / SCALE);', 'let y = i32(sy / SCALE_Y);')
s = sub(s, 'let k = (sy % SCALE) * SCALE + sx % SCALE;', 'let k = (sy % SCALE_Y) * SCALE_X + sx % SCALE_X;')
s = sub(s, 'let px = f32(x) + f32(sx % SCALE) / f32(SCALE);', 'let px = f32(x) + f32(sx % SCALE_X) / f32(SCALE_X);')
s = sub(s, 'let py = f32(y) + f32(sy % SCALE) / f32(SCALE);', 'let py = f32(y) + f32(sy % SCALE_Y) / f32(SCALE_Y);')
assert not re.search(r'\bSCALE\b', s), 'quedan usos de SCALE en WGSL'
(B / 'gs_wgsl_aniso.cpp').write_text(s, encoding='utf-8', newline='\n')
# ---------------- C++ (copia gpu_exo.cpp) ----------------
g = (B / 'gpu_exo.cpp').read_text(encoding='utf-8')
g0 = g
g = sub(g, 'std::uint32_t g_scale = 1, g_copy_words', 'std::uint32_t g_sx = 1, g_sy = 1;  // F4: muestras por pixel GS en X e Y\nstd::uint32_t g_scale = 1, g_copy_words')
g = sub(g, 'g_scale * g_scale', '(g_sx * g_sy)', 10)
g = sub(g, '    const int sc = static_cast<int>(g_scale);\n    const int tx0 = static_cast<int>(lo & 0xFFFFu) * sc / 16, ty0 = static_cast<int>(lo >> 16) * sc / 16;\n    const int tx1 = (static_cast<int>(hi & 0xFFFFu) * sc + sc - 1) / 16, ty1 = (static_cast<int>(hi >> 16) * sc + sc - 1) / 16;',
        '    const int scx = static_cast<int>(g_sx), scy = static_cast<int>(g_sy);\n    const int tx0 = static_cast<int>(lo & 0xFFFFu) * scx / 16, ty0 = static_cast<int>(lo >> 16) * scy / 16;\n    const int tx1 = (static_cast<int>(hi & 0xFFFFu) * scx + scx - 1) / 16, ty1 = (static_cast<int>(hi >> 16) * scy + scy - 1) / 16;')
g = sub(g, '    const double span = 16.0 / static_cast<double>(sc);\n    for (int ty = ty0; ty <= ty1; ++ty) {\n        const double y0 = ty * span - 1.0, y1 = (ty + 1) * span + 1.0;',
        '    const double span = 16.0 / static_cast<double>(scx), span_y = 16.0 / static_cast<double>(scy);  // F4: tesela en pixeles por eje\n    for (int ty = ty0; ty <= ty1; ++ty) {\n        const double y0 = ty * span_y - 1.0, y1 = (ty + 1) * span_y + 1.0;')
g = sub(g, 'if (g_scale > 1 && rendered(', 'if ((g_sx * g_sy) > 1 && rendered(')
g = sub(g, '    if (const char *scale = std::getenv("PS2_SCALE")) g_scale = std::clamp<std::uint32_t>(static_cast<std::uint32_t>(std::atoi(scale)), 1u, 3u);',
        '''    if (const char *scale = std::getenv("PS2_SCALE")) {
        unsigned a = 1, b = 0;
        if (std::sscanf(scale, "%ux%u", &a, &b) < 2) b = a;   // "N" convencional o "AxB" anisotropo
        g_sx = std::clamp<std::uint32_t>(a, 1u, 4u); g_sy = std::clamp<std::uint32_t>(b, 1u, 4u);
    }
    g_scale = g_sx == g_sy ? g_sx : (g_sx | (g_sy << 16));''')
g = sub(g, 'g_tiles_per_row = (2048 * static_cast<int>(g_scale) + 15) / 16;', 'g_tiles_per_row = (2048 * static_cast<int>(std::max(g_sx, g_sy)) + 15) / 16;')
for nm in ('constant', 'bconstant'):
    g = sub(g, f'''        {nm}.key = view("SCALE");
        {nm}.value = static_cast<double>(g_scale);
        {'b' if nm == 'bconstant' else ''}cd.compute.constantCount = 1;
        {'b' if nm == 'bconstant' else ''}cd.compute.constants = &{nm};'''.replace('        ', '            ' if nm == 'bconstant' else '        '),
        f'''        WGPUConstantEntry {nm}s[2] = {{WGPU_CONSTANT_ENTRY_INIT, WGPU_CONSTANT_ENTRY_INIT}};
        {nm}s[0].key = view("SCALE_X"); {nm}s[0].value = static_cast<double>(g_sx);
        {nm}s[1].key = view("SCALE_Y"); {nm}s[1].value = static_cast<double>(g_sy);
        {'b' if nm == 'bconstant' else ''}cd.compute.constantCount = 2;
        {'b' if nm == 'bconstant' else ''}cd.compute.constants = {nm}s;'''.replace('        ', '            ' if nm == 'bconstant' else '        '))
g = sub(g, '    const float samples = static_cast<float>(g_scale);\n    const auto first = [&](float lo) { return static_cast<int>(std::floor(std::ceil(lo * samples) / samples)); };',
        '    const float samples_x = static_cast<float>(g_sx), samples_y = static_cast<float>(g_sy);\n    const auto first = [&](float lo) { return static_cast<int>(std::floor(std::ceil(lo * samples_x) / samples_x)); };\n    const auto first_y = [&](float lo) { return static_cast<int>(std::floor(std::ceil(lo * samples_y) / samples_y)); };')
g = sub(g, 'miny = std::max(scay0, first(std::min(y0, std::min(y1, y2))));', 'miny = std::max(scay0, first_y(std::min(y0, std::min(y1, y2))));')
g = sub(g, 'if (g_scale != 1) dispatch_linear(kResolve', 'if ((g_sx * g_sy) != 1) dispatch_linear(kResolve')
g = sub(g, 'g_scale == 1 ? g_vram : g_scratch', '(g_sx * g_sy) == 1 ? g_vram : g_scratch')
g = sub(g, '    if (g_scale == 1) {\n        submit();\n        read_back(g_vram', '    if ((g_sx * g_sy) == 1) {\n        submit();\n        read_back(g_vram')
g = sub(g, '    const std::uint32_t from = scale * scale, to = (g_sx * g_sy);',
        '    const std::uint32_t fx = scale & 0xFFFFu, fy = scale >> 16 ? scale >> 16 : fx;  // F4: decodifica N o A|B<<16\n    const std::uint32_t from = fx * fy, to = (g_sx * g_sy);')
g = sub(g, '(src.width * g_scale + 7) / 8, (src.height * g_scale + 7) / 8', '(src.width * g_sx + 7) / 8, (src.height * g_sy + 7) / 8', 3)
g = sub(g, '{src.width * g_scale, src.height * g_scale, current', '{src.width * g_sx, src.height * g_sy, current')
g = sub(g, 'slot->width = src.width * g_scale;\n        slot->height = src.height * g_scale;', 'slot->width = src.width * g_sx;\n        slot->height = src.height * g_sy;')
g = sub(g, '    width = src.width * g_scale;\n    height = src.height * g_scale;', '    width = src.width * g_sx;\n    height = src.height * g_sy;')
rest = [l for l in g.splitlines() if re.search(r'\bg_scale\b', l)]
print('usos restantes de g_scale (deben ser declaracion/codificacion/estado):'); print('\n'.join(rest))
(B / 'gpu_exo.cpp').write_text(g, encoding='utf-8', newline='\n')
meta = {'gs_wgsl_origen_sha256': hashlib.sha256(s0).hexdigest(), 'gs_wgsl_aniso_sha256': hashlib.sha256(s.encode()).hexdigest(),
        'gpu_exo_base_sha256': hashlib.sha256(g0.encode()).hexdigest(), 'gpu_exo_aniso_sha256': hashlib.sha256(g.encode()).hexdigest()}
(LAB / 'evidencia/aniso_copias.json').write_text(json.dumps(meta, indent=1)); print(json.dumps(meta, indent=1))
