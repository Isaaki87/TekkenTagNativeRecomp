"""ESCALADO EFICIENTE F5 — sobre las copias anisotropas de F4 (aniso.py, ya ejecutado sobre build/gpu_exo.cpp):
1) Corrige write_state en la COPIA DE LABORATORIO: copia directa solo si la DISTRIBUCION coincide ((fx,fy) == (g_sx,g_sy));
   en otro caso replica la muestra 0 con el paso REAL del vector (vram.size()/palabras), robusto ante tamanos inesperados.
   F5_WS_LEGACY=1 reproduce la comparacion defectuosa de F4 (solo n), para demostrar el defecto.
   F5_GUARDADO=s0 (propuesta B): en modos anisotropos read_state devuelve escala 1 y solo la muestra 0 (formato v0.1.0).
2) Genera banco/ex2a_main.cpp desde gs_certificacion/banco/ex2_main.cpp (solo lectura): escala "N" o "AxB" (1..4), hash vram_s0,
   volcado de imagen (EX2_IMG_DIR), campo/paridad de cada kPresent, ganchos de estado (EX2_GUARDAR/EX2_CARGAR en el vblank EX2_PUNTO)
   y modo "campos" (prueba sintetica de paridad con VRAM etiquetada). Cada sustitucion se ancla y se cuenta."""
import hashlib, json, pathlib
LAB = pathlib.Path(__file__).resolve().parent.parent; B = LAB / 'build'; S = LAB / 'banco'
def sub(t, a, b, n=1):
    c = t.count(a); assert c == n, f'{c} != {n}: {a[:90]!r}'; return t.replace(a, b)
g = (B / 'gpu_exo.cpp').read_text(encoding='utf-8')
g = sub(g, '''    const std::uint32_t from = fx * fy, to = (g_sx * g_sy);
    std::fill(std::begin(g_rendered), std::end(g_rendered), from == to && to > 1);
    if (from == to && vram.size() == words * to) {''',
'''    const std::uint32_t from = fx * fy, to = (g_sx * g_sy);
    static const bool legacy = std::getenv("F5_WS_LEGACY") != nullptr;            // F5: solo para reproducir el defecto de F4
    const bool same = legacy ? from == to : (fx == g_sx && fy == g_sy);          // F5: misma DISTRIBUCION, no solo mismo n
    std::fill(std::begin(g_rendered), std::end(g_rendered), same && to > 1);
    if (same && vram.size() == words * to) {''')
g = sub(g, '''            for (std::uint32_t k = 0; k < to; ++k) layers[w * to + k] = vram[w * from];''',
'''            for (std::uint32_t k = 0; k < to; ++k) layers[w * to + k] = vram[w * stride];''')
g = sub(g, '''    } else {
        std::vector<std::uint32_t> layers(words * to);''',
'''    } else {
        const std::size_t stride = legacy ? from : vram.size() / words;           // F5: paso real del vector guardado
        if (!legacy && (stride == 0 || vram.size() != words * stride)) { std::fprintf(stderr, "[gpu] estado GS con VRAM de tamano invalido; se ignora\\n"); return; }
        std::vector<std::uint32_t> layers(words * to);''')
g = sub(g, '''    scale = g_scale;
    vram.resize(static_cast<std::size_t>(kMemorySize / 4) * (g_sx * g_sy));
    read_back(g_vram, vram.size() * 4, vram.data());''',
'''    scale = g_scale;
    vram.resize(static_cast<std::size_t>(kMemorySize / 4) * (g_sx * g_sy));
    read_back(g_vram, vram.size() * 4, vram.data());
    static const bool s0 = std::getenv("F5_GUARDADO") && std::strcmp(std::getenv("F5_GUARDADO"), "s0") == 0;
    if (s0 && g_sx != g_sy) {   // F5 propuesta B: estado anisotropo guardado en formato v0.1.0 (escala 1, muestra 0)
        const std::size_t n = g_sx * g_sy, words = kMemorySize / 4;
        for (std::size_t w = 0; w < words; ++w) vram[w] = vram[w * n];
        vram.resize(words); scale = 1;
    }''')
(B / 'gpu_exo.cpp').write_text(g, encoding='utf-8', newline='\n')

e = (LAB.parent / 'gs_certificacion/banco/ex2_main.cpp').read_text(encoding='utf-8')
e0 = e
e = sub(e, '// GS VIII — reproductor D1CAP002', '// ESCALADO EFICIENTE F5 — derivado de GS VIII (Sx,Sy; vram_s0; imagenes; estados; campos). GS VIII — reproductor D1CAP002')
e = sub(e, 'std::size_t g_rec_idx = 0;', 'std::size_t g_rec_idx = 0; std::uint32_t g_n = 1;')
e = sub(e, 'const std::uint64_t total = vram.size() / (static_cast<std::uint64_t>(s) * s);', 'const std::uint64_t total = vram.size() / s;')
e = sub(e, 'return hwords(vram.data() + lo * s * s, static_cast<std::size_t>(n * s * s));', 'return hwords(vram.data() + lo * s, static_cast<std::size_t>(n * s));')
e = sub(e, '''    const int scale = std::atoi(argv[4]);
    if (pol < 0 || scale < 1 || scale > 3 || !load(argv[2])) {''',
'''    unsigned ax = 0, ay = 0;
    if (std::sscanf(argv[4], "%ux%u", &ax, &ay) < 2) ay = ax;
    const int scale = static_cast<int>(ax == ay ? ax : (ax | (ay << 16))); g_n = ax * ay;
    if (pol < 0 || ax < 1 || ax > 4 || ay < 1 || ay > 4 || !load(argv[2])) {''')
e = sub(e, '''    const std::string sc = std::to_string(scale);
    _putenv_s("PS2_SCALE", sc.c_str());''', '''    _putenv_s("PS2_SCALE", argv[4]);''')
e = sub(e, '''    if (mode == "validar") {''', '''    if (mode == "campos") {   // F5: paridad de campos sintetica. VRAM etiquetada: muestra k de la palabra w = (w<<4)|k (24 bits)
        std::vector<std::uint32_t> tag(static_cast<std::size_t>(1u << 20) * g_n), clut(512, 0);
        for (std::size_t w = 0; w < (1u << 20); ++w) for (std::uint32_t k = 0; k < g_n; ++k) tag[w * g_n + k] = ((static_cast<std::uint32_t>(w) << 4) | k) & 0xFFFFFFu;
        g::write_state(tag, static_cast<std::uint32_t>(scale), clut);
        std::FILE *o = std::fopen(argv[5], "w"); if (!o) return 5;
        std::fprintf(o, "{\\"escala\\": \\"%s\\", \\"casos\\": [", argv[4]); int nc = 0;
        const char *dir = std::getenv("EX2_IMG_DIR");
        for (int halved = 0; halved < 2; ++halved) for (std::uint32_t par = 0; par < 2; ++par) {
            if (!halved && par) continue;
            const g::DisplaySource src{0, 10, 0, 0, 0, 640, halved ? 448u : 448u, halved != 0};
            g::c1_field_parity(par);
            std::vector<std::uint32_t> rgba; std::uint32_t w = 0, h = 0;
            const bool ok = g::display(src, rgba, w, h);
            const std::string fn = std::string(dir ? dir : ".") + "/campos_" + argv[4] + "_h" + std::to_string(halved) + "_p" + std::to_string(par) + "_" + std::to_string(w) + "x" + std::to_string(h) + ".rgba";
            if (ok) if (std::FILE *f = std::fopen(fn.c_str(), "wb")) { std::fwrite(rgba.data(), 4, rgba.size(), f); std::fclose(f); }
            std::fprintf(o, "%s{\\"campo\\": %d, \\"paridad\\": %u, \\"ok\\": %s, \\"wh\\": [%u, %u], \\"archivo\\": \\"%s\\"}", nc++ ? ", " : "", halved, par, ok ? "true" : "false", w, h, fn.c_str());
        }
        std::fprintf(o, "]}\\n"); std::fclose(o); return 0;
    }
    if (mode == "validar") {''')
# instantanea: muestra 0 + n directo
e = sub(e, '''            const std::string sv = sha_words(vram);''', '''            const std::string sv = sha_words(vram);
            std::vector<std::uint32_t> s0(vram.size() / g_n); for (std::size_t q = 0; q < s0.size(); ++q) s0[q] = vram[q * g_n];
            const std::string s0h = sha_words(s0);''')
e = sub(e, 'hsurface(vram, s, ', 'hsurface(vram, g_n, ', 2)
e = sub(e, '''"\\"fb\\": [\\"%016llX\\", \\"%016llX\\"], \\"z\\": [\\"%016llX\\", \\"%016llX\\"]}\\n",
                         nv ? "," : "", nv, kind, static_cast<unsigned long long>(r ? r->vb : 0), idx, sv.c_str(), juego.c_str(), cmp ? (sv == juego ? "true" : "false") : "null",''',
'''"\\"fb\\": [\\"%016llX\\", \\"%016llX\\"], \\"z\\": [\\"%016llX\\", \\"%016llX\\"], \\"vram_s0\\": \\"%s\\", \\"igual_juego_s0\\": %s}\\n",
                         nv ? "," : "", nv, kind, static_cast<unsigned long long>(r ? r->vb : 0), idx, sv.c_str(), juego.c_str(), cmp ? (sv == juego ? "true" : "false") : "null",''')
e = sub(e, '''                         static_cast<unsigned long long>(zh[0]), static_cast<unsigned long long>(zh[1]));
            ++nv;''', '''                         static_cast<unsigned long long>(zh[0]), static_cast<unsigned long long>(zh[1]), s0h.c_str(), juego.empty() ? "null" : (s0h == juego ? "true" : "false"));
            ++nv;''')
# ganchos de estado tras la instantanea del vblank EX2_PUNTO
e = sub(e, '''            case 5: g::flush(); snap(o, "vblank", i, &r); break;''',
'''            case 5: g::flush(); snap(o, "vblank", i, &r);
                if (punto >= 0 && nvb++ == punto) {
                    if (const char *gp = std::getenv("EX2_GUARDAR")) {
                        std::vector<std::uint32_t> v, c; std::uint32_t s = 0; g::read_state(v, s, c);
                        if (std::FILE *f = std::fopen(gp, "wb")) { const std::uint32_t nv2 = static_cast<std::uint32_t>(v.size()), nc2 = static_cast<std::uint32_t>(c.size());
                            std::fwrite(&s, 4, 1, f); std::fwrite(&nv2, 4, 1, f); std::fwrite(&nc2, 4, 1, f); std::fwrite(v.data(), 4, v.size(), f); std::fwrite(c.data(), 4, c.size(), f); std::fclose(f); }
                        std::fprintf(stderr, "[ex2] estado guardado escala %08X palabras %zu\\n", s, v.size());
                    }
                    if (const char *cp = std::getenv("EX2_CARGAR")) {
                        std::FILE *f = std::fopen(cp, "rb"); if (!f) return 7;
                        std::uint32_t s = 0, nv2 = 0, nc2 = 0; std::fread(&s, 4, 1, f); std::fread(&nv2, 4, 1, f); std::fread(&nc2, 4, 1, f);
                        std::vector<std::uint32_t> v(nv2), c(nc2); std::fread(v.data(), 4, nv2, f); std::fread(c.data(), 4, nc2, f); std::fclose(f);
                        g::write_state(v, s, c);
                        std::fprintf(stderr, "[ex2] estado cargado escala %08X palabras %u\\n", s, nv2);
                        snap(o, "tras_carga", i, nullptr);
                    }
                }
                break;''')
e = sub(e, '''        const unsigned densa = std::getenv("EX2_DENSA")''', '''        const int punto = std::getenv("EX2_PUNTO") ? std::atoi(std::getenv("EX2_PUNTO")) : -1; int nvb = 0;
        const unsigned densa = std::getenv("EX2_DENSA")''')
# imagenes: volcado + campo/paridad
e = sub(e, '''                if (ps2::gs::display(regs, rgba, w, h)) img = hwords(rgba.data(), rgba.size());
                char b[160]; std::snprintf(b, sizeof b, "%s{\\"n\\": %d, \\"registro\\": %zu, \\"imagen\\": \\"%016llX\\", \\"wh\\": [%u, %u]}", ni ? "," : "", ni, i, static_cast<unsigned long long>(img), w, h);''',
'''                if (ps2::gs::display(regs, rgba, w, h)) {
                    img = hwords(rgba.data(), rgba.size());
                    if (const char *dir = std::getenv("EX2_IMG_DIR")) {
                        const std::string fn = std::string(dir) + "/img_x" + argv[4] + "_" + std::to_string(ni) + "_" + std::to_string(w) + "x" + std::to_string(h) + ".rgba";
                        if (std::FILE *f = std::fopen(fn.c_str(), "wb")) { std::fwrite(rgba.data(), 4, rgba.size(), f); std::fclose(f); }
                    }
                }
                char b[220]; std::snprintf(b, sizeof b, "%s{\\"n\\": %d, \\"registro\\": %zu, \\"imagen\\": \\"%016llX\\", \\"wh\\": [%u, %u], \\"campo\\": %d, \\"paridad\\": %u}", ni ? "," : "", ni, i,
                                         static_cast<unsigned long long>(img), w, h, (regs.smode2 & 3u) == 3u ? 1 : 0, static_cast<unsigned>(regs.smode2 >> 63));''')
e = sub(e, 'std::uint32_t exo_scale();', 'std::uint32_t exo_scale();\nvoid c1_field_parity(std::uint32_t odd);')
(S / 'ex2a_main.cpp').write_text(e, encoding='utf-8', newline='\n')
meta = {'gpu_exo_f5_sha256': hashlib.sha256(g.encode()).hexdigest(), 'ex2_origen_sha256': hashlib.sha256(e0.encode()).hexdigest(), 'ex2a_sha256': hashlib.sha256(e.encode()).hexdigest()}
(LAB / 'evidencia/f5_copias.json').write_text(json.dumps(meta, indent=1)); print(json.dumps(meta, indent=1))
