"""ESCALADO EFICIENTE F6 — ganchos de LABORATORIO sobre la copia F5 (build/gpu_exo.cpp y banco/ex2a_main.cpp ya generados por f5_parche.py):
1) F6_TEJIDO=1: gpu::display (lectura) reproduce EXACTAMENTE la parte de computo de present(): c1_param(halved, same) con campo actual y
   anterior (field_base), lectura desde el campo actual y avance de g_field -> alcanza el tejido C1 "paridad" (fmode 4/5) sin superficie.
2) ex2 tejido: tres presentaciones de campo (p=0 etiquetas A, p=1 etiquetas B (bit 23), p=0 etiquetas A) con C1=paridad; vuelca las salidas.
3) ex2 persistencia: escribe un estado etiquetado con la distribucion de origen F6_ORIGEN ("AxB"), lo relee con read_state y lo vuelca
   (contenido supermuestreado persistente tras cargar; la lectura de texturas usa la submuestra k: fetch(s, x, y, k))."""
import pathlib
LAB = pathlib.Path(__file__).resolve().parent.parent; B = LAB / 'build'; S = LAB / 'banco'
def sub(t, a, b, n=1):
    c = t.count(a); assert c == n, f'{c} != {n}: {a[:90]!r}'; return t.replace(a, b)
g = (B / 'gpu_exo.cpp').read_text(encoding='utf-8')
g = sub(g, '''bool display(const DisplaySource &src, std::vector<std::uint32_t> &rgba, std::uint32_t &width, std::uint32_t &height) {
    flush_all();
    const std::uint32_t param''', '''bool display(const DisplaySource &src, std::vector<std::uint32_t> &rgba, std::uint32_t &width, std::uint32_t &height) {
    flush_all();
    static const bool tejido = std::getenv("F6_TEJIDO") != nullptr;
    if (tejido) {   // F6 laboratorio: computo identico a present() (sin superficie ni blit), lectura del campo actual
        const std::uint32_t current = field_base(g_field), previous = field_base(g_field + 1);
        const bool same = g_have_previous && g_last_width == src.width && g_last_height == src.height;
        const std::uint32_t c1 = c1_param(src.halved, same);
        const std::uint32_t prm6 = push_params({src.fbp, src.fbw, src.psm, src.dbx, src.dby, src.width, src.height, c1, current, previous});
        g_commands.push_back({kDisplay, (src.width * g_sx + 7) / 8, (src.height * g_sy + 7) / 8, prm6});
        submit();
        width = src.width * g_sx; height = src.height * g_sy;
        rgba.resize(static_cast<std::size_t>(width) * height);
        read_back(g_scratch, rgba.size() * 4, rgba.data(), static_cast<std::uint64_t>(current) * 4);
        ++g_field; g_have_previous = true; g_last_width = src.width; g_last_height = src.height;
        std::fprintf(stderr, "[f6] tejido c1=%u same=%d\\n", c1, same ? 1 : 0);
        return true;
    }
    const std::uint32_t param''')
(B / 'gpu_exo.cpp').write_text(g, encoding='utf-8', newline='\n')
e = (S / 'ex2a_main.cpp').read_text(encoding='utf-8')
e = sub(e, '''    if (mode == "campos") {''', '''    if (mode == "tejido" || mode == "persistencia") {   // F6
        const char *dir = std::getenv("EX2_IMG_DIR"); const std::string D = dir ? dir : ".";
        std::vector<std::uint32_t> clut(512, 0);
        if (mode == "persistencia") {
            unsigned fx = 1, fy = 0; if (std::sscanf(std::getenv("F6_ORIGEN"), "%ux%u", &fx, &fy) < 2) fy = fx;
            const std::uint32_t n0 = fx * fy, enc = fx == fy ? fx : (fx | (fy << 16));
            std::vector<std::uint32_t> tag(static_cast<std::size_t>(1u << 20) * n0);
            for (std::size_t w = 0; w < (1u << 20); ++w) for (std::uint32_t k = 0; k < n0; ++k) tag[w * n0 + k] = ((static_cast<std::uint32_t>(w) << 4) | k) & 0xFFFFFFu;
            g::write_state(tag, enc, clut);
            std::vector<std::uint32_t> v, c; std::uint32_t s = 0; g::read_state(v, s, c);
            const std::string fn = D + "/pers_" + std::getenv("F6_ORIGEN") + "_" + argv[4] + ".bin";
            if (std::FILE *f = std::fopen(fn.c_str(), "wb")) { std::fwrite(v.data(), 4, std::min<std::size_t>(v.size(), static_cast<std::size_t>(1u << 18) * g_n), f); std::fclose(f); }
            std::fprintf(stderr, "[f6] persistencia %s -> %s escala_guardada %08X\\n", std::getenv("F6_ORIGEN"), argv[4], s);
            return 0;
        }
        std::vector<std::uint32_t> tag(static_cast<std::size_t>(1u << 20) * g_n);
        for (int i = 0; i < 3; ++i) {
            const std::uint32_t bit = i == 1 ? 0x800000u : 0u, par = static_cast<std::uint32_t>(i & 1);
            for (std::size_t w = 0; w < (1u << 20); ++w) for (std::uint32_t k = 0; k < g_n; ++k) tag[w * g_n + k] = ((((static_cast<std::uint32_t>(w) << 4) | k) & 0x7FFFFFu) | bit);
            g::write_state(tag, static_cast<std::uint32_t>(scale), clut);
            g::c1_field_parity(par);
            const g::DisplaySource src{0, 10, 0, 0, 0, 640, 448, true};
            std::vector<std::uint32_t> rgba; std::uint32_t w = 0, h = 0; g::display(src, rgba, w, h);
            const std::string fn = D + "/tej_" + argv[4] + "_" + std::to_string(i) + "_" + std::to_string(w) + "x" + std::to_string(h) + ".rgba";
            if (std::FILE *f = std::fopen(fn.c_str(), "wb")) { std::fwrite(rgba.data(), 4, rgba.size(), f); std::fclose(f); }
        }
        return 0;
    }
    if (mode == "campos") {''')
(S / 'ex2a_main.cpp').write_text(e, encoding='utf-8', newline='\n'); print('ok')
