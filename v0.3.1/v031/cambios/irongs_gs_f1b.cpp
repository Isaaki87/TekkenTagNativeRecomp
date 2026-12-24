// SPDX-License-Identifier: GPL-3.0-only
// LEGADO DE HIERRO F5: adaptador de Tekken Tag para IronGS Core b57fd34 (solo API publica). SMODE1/SYNCV de SetGsCrt y el
// orden del VBlank siguen host/irongs_observer.cpp de Tekken 5 Native Recomp (Apache-2.0). Los interruptores del Core se
// deciden aqui con medidas de Tekken Tag; no se copian los de Tekken 5.
//   PS2_GS=irongs            activa este motor; PS2_IRONGS_API=vulkan|d3d12|d3d11 (obligatoria: nunca se cambia en silencio)
//   PS2_IRONGS_SCALE=1|1.25|1.5|1.75|2   cualquier otro valor es un error; PS2_SCALE no se convierte
//   PS2_IRONGS_SHADERS=general|materiales|especializados   F5.4: general en Vulkan y D3D12, especializados en D3D11
//   PS2_SCALE_FILTER=fsr|lanczos, PS2_FSR_SHARPNESS, PS2_OUTPUT_RES como en el motor actual; PS2_IRONGS_CACHE=<carpeta>
#include "irongs_gs.hpp"
#include "../../runtime/src/gs/gs.hpp"
#include "ps2/system.hpp"
#include "coregs/coregs.h"
#include "coregs/version.h"
#include "nucleo/present_live.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <intrin.h>

namespace ps2 { extern bool g_horplus; }
namespace ps2::gs::igs {
bool g_on = false;
namespace {
std::unique_ptr<coregs::Renderer> g_r;
std::string g_api, g_scale;
std::uint64_t g_smode2 = 0, g_vblanks = 0, g_gif_bytes = 0, g_reads = 0, g_read_bytes = 0;
bool g_timed = false;
bool g_shown_odd = false, g_window = false;
double g_host_ms = 0, g_present_ms = 0;
// F5.1: contador de ciclos (nanosegundos por lectura) en lugar de steady_clock, que costaba ~1 % del hilo grafico.
std::uint64_t g_tsc0 = 0;
std::chrono::steady_clock::time_point g_qpc0;
struct Timed { double &t; std::uint64_t a = __rdtsc(); ~Timed() { t += static_cast<double>(__rdtsc() - a); } };
const char *env(const char *n) { const char *v = std::getenv(n); return v && *v ? v : nullptr; }
bool lab() { static const bool v = env("PS2_IRONGS_LAB") != nullptr; return v; }
void put(const char *n, const std::string &v) { _putenv_s(n, v.c_str()); }
[[noreturn]] void fail(const std::string &why) {
    std::fprintf(stderr, "[irongs] ERROR: %s\n[irongs] No se cambia de motor en silencio: elija el motor grafico actual en el launcher.\n", why.c_str());
    std::fflush(nullptr);
    std::_Exit(21);
}
coregs::PresentPhase phase() { return !(g_smode2 & 1u) ? coregs::PresentPhase::progressive : g_shown_odd ? coregs::PresentPhase::field_odd : coregs::PresentPhase::field_even; }
bool wide() { return g_options.widescreen || g_horplus; }
}

void choose() {
    const char *g = env("PS2_GS");
    g_on = g && !std::strcmp(g, "irongs");
}

void start() {
    if (g_r) return;
    g_tsc0 = __rdtsc(), g_qpc0 = std::chrono::steady_clock::now();
    const char *api = env("PS2_IRONGS_API"), *scale = env("PS2_IRONGS_SCALE"), *other = env("PS2_SCALE");
    if (!api || (std::strcmp(api, "vulkan") && std::strcmp(api, "d3d12") && std::strcmp(api, "d3d11"))) fail(std::string("PS2_IRONGS_API debe ser vulkan, d3d12 o d3d11; recibido: ") + (api ? api : "(nada)"));
    if (!scale) {
        if (other && std::strcmp(other, "1")) fail(std::string("la escala ") + other + " es del motor actual y no se convierte; indique PS2_IRONGS_SCALE");
        scale = "1";
    }
    static constexpr const char *kScales[] = {"1", "1.25", "1.5", "1.75", "2"};
    if (std::none_of(std::begin(kScales), std::end(kScales), [&](const char *s) { return !std::strcmp(s, scale); })) fail(std::string("escala no admitida por IronGS en Tekken Tag: ") + scale + " (1, 1.25, 1.5, 1.75 o 2)");
    for (const char *n : {"PS2_PROG", "PS2_FXAA", "PS2_C1_FIELDS"})
        if (env(n)) fail(std::string(n) + " pertenece al motor actual y no existe con IronGS");
    const char *filter = env("PS2_SCALE_FILTER");
    if (filter && std::strcmp(filter, "fsr") && std::strcmp(filter, "lanczos") && std::strcmp(filter, "bilinear")) fail(std::string("filtro no admitido con IronGS: ") + filter + " (fsr, lanczos o bilinear)");
    // El Core lee sus interruptores del entorno: fuera de laboratorio se descartan los heredados de otros programas.
    if (!lab()) {
        std::vector<std::string> names;
        for (char **e = _environ; e && *e; ++e)
            if (!std::strncmp(*e, "COREGS_", 7)) names.emplace_back(*e, std::strcspn(*e, "="));
        for (const std::string &n : names) put(n.c_str(), "");
        for (const char *n : {"F52_MATERIAL", "F52_UAV", "F53_HUECOS", "F53_MEMO", "F53_CENSO"}) put(n, "");
    }
    // F5.4: un solo sombreador general por defecto en Vulkan y D3D12 (misma imagen, menos trabajo en el hilo grafico). Los
    // materiales por primitiva son experimentales. En D3D11 el general cuesta mas GPU: sigue con los especializados.
    const bool dx11 = !std::strcmp(api, "d3d11"), lab_material = env("F52_MATERIAL") && std::strcmp(env("F52_MATERIAL"), "0");
    const char *shaders = env("PS2_IRONGS_SHADERS");
    if (!shaders) shaders = dx11 ? "especializados" : lab_material ? "materiales" : "general";
    if (std::strcmp(shaders, "general") && std::strcmp(shaders, "materiales") && std::strcmp(shaders, "especializados")) fail(std::string("PS2_IRONGS_SHADERS debe ser general, materiales o especializados; recibido: ") + shaders);
    if (dx11 && !std::strcmp(shaders, "materiales")) fail("los materiales por primitiva no existen en DirectX 11");
    put("F52_MATERIAL", std::strcmp(shaders, "materiales") ? "" : "1");
    if (!env("COREGS_CORE2_SPECIALIZE")) put("COREGS_CORE2_SPECIALIZE", std::strcmp(shaders, "general") ? "" : "0");
    const std::string shader_mode = shaders;
    g_api = api, g_scale = scale;
    put("COREGS_HW_API", api);
    put("COREGS_HW_SCALE", scale);
    if (!env("COREGS_PRESENT_MODE")) put("COREGS_PRESENT_MODE", env("PS2_VSYNC") && !std::strcmp(env("PS2_VSYNC"), "0") ? "immediate" : "mailbox");  // ACABADO F1: sin sincronizacion solo si se pide;  // el mismo modo que elige el motor actual
    const bool fsr = !filter || !std::strcmp(filter, "fsr");
    if (!fsr) put("COREGS_CORE2_PRESENT_FILTER", filter);  // bilinear: escala el presentador del Core, directo a la ventana
    if (const char *s = env("PS2_FSR_SHARPNESS"); s && fsr) put("COREGS_CORE2_FSR_SHARPNESS", s);
    if (const char *h = env("PS2_OUTPUT_RES")) {
        const int rows = std::atoi(h);
        if (rows < 448 || rows > 4320) fail(std::string("PS2_OUTPUT_RES no valido: ") + h);
        const int cols = static_cast<int>(std::lround(rows * (wide() ? 16.0 / 9.0 : 4.0 / 3.0)));
        put("COREGS_CORE2_PRESENT_SIZE", std::to_string(cols) + "x" + std::to_string(rows));
    }
    if (const char *c = env("PS2_IRONGS_CACHE")) put("COREGS_HW_SHADER_CACHE", c);
    // Reevaluados en Tekken Tag (informe F5). PS2_IRONGS_AB=z16,pair,persist,memos,envios,clear0,patch0 es solo de laboratorio.
    const std::string ab = lab() && std::getenv("PS2_IRONGS_AB") ? std::getenv("PS2_IRONGS_AB") : IRONGS_TTT_SWITCHES;
    const auto has = [&](const char *t) { return ("," + ab + ",").find("," + std::string(t) + ",") != std::string::npos; };
    if (has("z16")) put("COREGS_CORE2_GPU_Z16", "1");
    if (has("pair")) put("COREGS_CORE2_PAIR_MERGE", "1");
    if (has("persist")) put("COREGS_CORE2_OVER_PERSIST", "1");
    // F5.1, medidos en Ogre y Templo: memoria de paletas y un envio a la GPU cada 512 lotes (el Core envia cada 64).
    if (has("memos")) put("COREGS_CLUT_DECODE_MEMO", "1"), put("COREGS_CORE2_PALETTE_KEY_MEMO", "1");
    if (has("envios")) put("COREGS_CORE2_SUBMIT_EVERY", "512");
    if (has("clear0")) put("COREGS_CORE2_CLEAR_WHOLE", "0");
    if (has("patch0")) put("COREGS_CORE2_PATCH_BITS", "0");
    coregs::Options o;
    try { o = coregs::parse_options([](const char *n) { return std::getenv(n); }); } catch (const coregs::OptionError &e) { fail(e.what()); }
    if (lab() && env("PS2_IRONGS_GPU")) o.gpu_timing = true;
    if (env("PS2_MONITOR") && !std::strcmp(env("PS2_MONITOR"), "avanzado")) o.gpu_timing = true;
    g_timed = true;   // ACABADO F5: el Core mide siempre donde hay marcas de tiempo; el monitor avanzado puede activarse con la partida en marcha
    g_r = std::make_unique<coregs::Renderer>();
    std::string error;
    if (!g_r->init(o, error)) fail(error);
    if (g_r->device_report().api != g_api) fail("el Core ha abierto " + g_r->device_report().api + " en lugar de " + g_api);
    g_r->set_display_aspect(true, wide() ? 1777778u : 1333333u);
    std::fprintf(stderr, "[irongs] IronGS Core en %s, %s, escala interna x%s, ajustes [%s], sombreadores %s, motor %s\n", g_api.c_str(), g_r->device_report().device_name.c_str(), g_scale.c_str(), ab.c_str(), shader_mode.c_str(), std::strstr(_pgmptr ? _pgmptr : "", "sse41") ? "SSE4.1" : "AVX2");
}

void gif(int path, const std::uint8_t *data, std::size_t bytes) { Timed t{g_host_ms}; g_gif_bytes += bytes; g_r->gif_transfer(path, data, bytes); }
void reset_gif() { if (g_r) g_r->reset_gif_paths(); }
void reset() { g_r->reset_gif_paths(); g_r->reset_context(); g_r->clear_vram(); g_smode2 = 0; }
void privileged(std::uint32_t address, std::uint64_t value) {
    if ((address & ~7u) == 0x12000020u) g_smode2 = value;
    g_r->write_privileged(address & ~7u, value);
}
void set_crt(std::uint32_t interlace, std::uint32_t mode, std::uint32_t field) {
    std::uint64_t smode1 = 0, syncv = 0;
    const bool laced = interlace & 1u;
    switch (mode) {
    case 0x02: smode1 = 0x740834504ull, syncv = laced ? 0x00C7800601A01801ull : 0x00C7800601A01802ull; break;
    case 0x03: smode1 = 0x740836504ull, syncv = laced ? 0x00A9000502101401ull : 0x00A9000502101404ull; break;
    case 0x50: smode1 = 0x1742890504ull, syncv = 0x00C78C0001E00006ull; break;
    default: std::fprintf(stderr, "[irongs] SetGsCrt modo 0x%X desconocido; pantalla sin cambios\n", mode); return;
    }
    g_smode2 = mode == 0x50 ? 0 : (interlace & 1u) | ((field & 1u) << 1);
    g_r->write_privileged(0x12000010u, smode1);
    g_r->write_privileged(0x12000020u, g_smode2);
    g_r->write_privileged(0x12000060u, syncv);
}
void vblank(bool odd_field) {
    Timed t{g_host_ms};
    g_r->flush();
    g_shown_odd = !odd_field;  // lo que se compone ahora es el campo que acaba de terminar
    g_r->set_display_field(g_shown_odd);
    g_r->next_frame();
    ++g_vblanks;
}
void read_image(std::uint8_t *data, std::size_t bytes) { Timed t{g_host_ms}; ++g_reads, g_read_bytes += bytes; g_r->read_transfer_fifo(data, bytes); }
bool memory(std::uint8_t *out) {
    if (!g_r) return false;
    g_r->flush();
    const std::uint8_t *v = g_r->map_vram(0, kMemorySize);
    if (v) std::memcpy(out, v, kMemorySize);
    return v != nullptr;
}
void *g_hwnd = nullptr;
std::uint32_t g_w = 0, g_h = 0;
bool attach(void *hwnd, std::uint32_t width, std::uint32_t height) {
    std::string error;
    g_hwnd = hwnd, g_w = width, g_h = height;
    if (!g_r) start();
    if (!g_r->attach_window(hwnd, width, height, error)) fail("ventana: " + error);
    return g_window = true;
}
void resize(std::uint32_t width, std::uint32_t height) { g_w = width, g_h = height, ++irongs::live::serial; if (g_window) g_r->resize_window(width, height); }
bool present() {
    if (!g_window) return false;
    Timed t{g_present_ms};
    g_r->present(phase());
    return true;
}
bool scanout(std::vector<std::uint32_t> &rgba, std::uint32_t &width, std::uint32_t &height) {
    coregs::ScanoutRequest q;
    q.phase = phase();
    if (!g_r || !g_r->scanout(q) || !q.width || !q.height) return false;
    rgba = std::move(q.pixels), width = q.width, height = q.height;
    return true;
}
bool states_allowed(const char *operation) {
    if (!g_on || lab()) return true;
    std::fprintf(stderr, "[state] %s rechazado: los estados guardados no son compatibles con IronGS (el Core no expone la paleta ni la escala). La partida no se ha modificado.\n", operation);
    return false;
}
void seed(const State &st, const std::uint8_t *mem, const std::uint64_t (&display)[15], const std::uint32_t (&crt)[3]) {
    std::vector<std::uint8_t> p;
    const auto q = [&p](std::uint64_t lo, std::uint64_t hi) { const std::uint64_t v[2] = {lo, hi}; p.insert(p.end(), reinterpret_cast<const std::uint8_t *>(v), reinterpret_cast<const std::uint8_t *>(v) + 16); };
    const auto tag = [&](std::uint64_t nloop, std::uint64_t flg, bool eop) { q(nloop | (std::uint64_t(eop) << 15) | (flg << 58) | (1ull << 60), flg == 0 ? 0xE : 0); };
    const auto image = [&](const auto &pixel) {
        tag(4, 0, false); q(16ull << 48, 0x50); q(0, 0x51); q(1024ull | (1024ull << 32), 0x52); q(0, 0x53);
        for (std::uint32_t a = 0; a < 1u << 18; a += 16384u) {
            tag(16384u, 2, a + 16384u >= 1u << 18);
            for (std::uint32_t i = a * 4u; i < (a + 16384u) * 4u; i += 4) { std::uint32_t v[4]; for (int k = 0; k < 4; ++k) v[k] = pixel(i + k); p.insert(p.end(), reinterpret_cast<std::uint8_t *>(v), reinterpret_cast<std::uint8_t *>(v) + 16); }
        }
    };
    image([&](std::uint32_t i) { std::uint32_t v; std::memcpy(&v, mem + address32(0, 16, i & 1023u, i >> 10), 4); return v; });
    std::vector<std::pair<std::uint64_t, std::uint64_t>> all = {{0x1A, st.prmodecont}, {0x1B, st.prmode}, {0x00, st.prim}, {0x01, st.rgbaq}, {0x02, st.st}, {0x03, st.uv}, {0x0A, st.fog}, {0x1C, st.texclut}, {0x22, st.scanmsk}, {0x3B, st.texa},
        {0x3D, st.fogcol}, {0x44, st.dimx}, {0x45, st.dthe}, {0x46, st.colclamp}, {0x49, st.pabe}, {0x50, st.bitbltbuf}, {0x51, st.trxpos}, {0x52, st.trxreg}};
    for (int c = 0; c < 2; ++c) {
        const Context &x = st.ctx[c];
        all.insert(all.end(), {{0x06u + c, x.tex0 & ~(7ull << 61)}, {0x08u + c, x.clamp}, {0x14u + c, x.tex1}, {0x18u + c, x.xyoffset}, {0x34u + c, x.miptbp1}, {0x36u + c, x.miptbp2}, {0x40u + c, x.scissor}, {0x42u + c, x.alpha},
                               {0x47u + c, x.test}, {0x4Au + c, x.fba}, {0x4Cu + c, x.frame}, {0x4Eu + c, x.zbuf}});
    }
    tag(all.size(), 0, true);
    for (const auto &[r, v] : all) q(v, r);
    const bool sent = g_r->gif_transfer(3, p.data(), p.size());
    for (std::uint32_t k = 0; k < 15; ++k) privileged(0x12000000u + 0x10u * k, display[k]);
    if (crt[1]) set_crt(crt[0], crt[1], crt[2]);
    std::vector<std::uint8_t> back(kMemorySize);
    std::size_t diff = 0;
    if (memory(back.data())) for (std::size_t i = 0; i < back.size(); ++i) diff += back[i] != mem[i]; else diff = kMemorySize;
    std::fprintf(stderr, "[irongs] LABORATORIO: estado sembrado por GIF %d, bytes de VRAM distintos %zu, modo 0x%X\n", sent, diff, crt[1]);
}
// ACABADO F3, IronMenu: hilo grafico y juego en pausa.
bool gpu_timed() { return g_timed; }
void live_filter(int filter, int sharpness) {  // 0 bilineal, 1 lanczos, 2 fsr; nitidez 0..100, solo con fsr (misma curva que el launcher)
    irongs::live::filter = filter;
    irongs::live::sharpness = filter == 2 && sharpness > 0 ? std::exp2(-2.0f * static_cast<float>(100 - sharpness) / 100.0f) : 0.0f;
    ++irongs::live::serial;
}
bool live_vsync(bool on) {  // la cadena de imagenes se crea de nuevo con el otro modo; el Core y la memoria del juego no se tocan
    if (!g_window) return false;   // sin wait_idle(): en DirectX confirma un VBlank de mas; detach_window ya espera a la GPU
    g_r->detach_window();
    irongs::live::present_mode = on ? 0 : 1;
    std::string error;
    if (!g_r->attach_window(g_hwnd, g_w, g_h, error)) {
        std::fprintf(stderr, "[ironmenu] vsync: %s\n", error.c_str());
        irongs::live::present_mode = on ? 1 : 0;
        if (!g_r->attach_window(g_hwnd, g_w, g_h, error)) fail("ventana: " + error);
        return false;
    }
    return true;
}
// ACABADO F1B: lo que de verdad esta en uso, para el registro de la sesion. Hilo grafico, una vez por segundo. Sin rutas personales.
double gpu_wait_ms() { return g_r ? static_cast<double>(g_r->render_counters().gpu_fence_wait_ns) / 1e6 : 0.0; }
const char *device() { return g_r ? g_r->device_report().device_name.c_str() : ""; }
bool sse41() { return std::strstr(_pgmptr ? _pgmptr : "", "sse41") != nullptr; }
std::string session_fixed() {
    const char *shaders = env("PS2_IRONGS_SHADERS");
    return "api " + g_api + " | gpu " + device() + " | simd " + (sse41() ? "SSE4.1" : "AVX2") + " | escala interna x" + g_scale + " | sombreadores " + (shaders ? shaders : g_api == "d3d11" ? "especializados" : "general");
}
std::string session_live() {
    const coregs::Stats s = g_r->stats();
    const char *f = env("PS2_SCALE_FILTER"), *size = env("COREGS_CORE2_PRESENT_SIZE");
    const std::string filter = irongs::live::filter < 0 ? (f ? f : "fsr") : irongs::live::filter == 0 ? "bilinear" : irongs::live::filter == 1 ? "lanczos" : "fsr";
    const std::string method = s.present_method ? s.present_method : "no disponible", path = s.present_path ? s.present_path : "no disponible";
    return "filtro " + filter + " | salida " + (size && *size && filter != "bilinear" ? size : "la de la ventana") + " | ventana " + std::to_string(g_w) + "x" + std::to_string(g_h) + " | vsync " + (method == "immediate" ? "no" : "si") + " (" + method + ") | camino " + path;
}
std::string session_optimizations() {  // medido en esta sesion, no lo configurado
    const coregs::RenderCounters c = g_r->render_counters();
    char t[200];
std::snprintf(t, sizeof t, "lotes por cuadro %.0f | lotes por envio a la GPU %.0f", g_vblanks ? static_cast<double>(c.batches) / static_cast<double>(g_vblanks) : 0.0, c.gpu_submissions ? static_cast<double>(c.batches) / static_cast<double>(c.gpu_submissions) : 0.0);
    return std::string("ajustes ") + IRONGS_TTT_SWITCHES + " | " + t;
}
double gpu_ms() { return g_r ? static_cast<double>(g_r->render_counters().gpu_busy_ns) / 1e6 : 0.0; }  // monitor avanzado, hilo grafico
void shutdown() {
    if (!g_r) return;
    g_r->wait_idle();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g_qpc0).count() / static_cast<double>(__rdtsc() - g_tsc0);
    g_host_ms *= ms, g_present_ms *= ms;
    const coregs::Stats s = g_r->stats();
    const coregs::RenderCounters c = g_r->render_counters();
    const auto u = [](std::uint64_t v) { return static_cast<unsigned long long>(v); };
    std::fprintf(stderr, "[irongs] vblanks %llu gif_MB %.1f lecturas %llu (%llu bytes) host_ms %.0f present_ms %.0f | presentados %llu mostrados %llu no mostrados %llu fallidos %llu negros %llu retenidos %llu camino %s/%s\n", u(g_vblanks), g_gif_bytes / 1048576.0, u(g_reads), u(g_read_bytes),
                 g_host_ms, g_present_ms, u(s.presents), u(s.presents_shown), u(s.presents_not_shown), u(s.presents_failed), u(s.black_presents), u(s.held_presents), s.present_path, s.present_method);
    std::fprintf(stderr, "[irongs-gpu] gpu_ms %.1f pases_ms %.1f espera_ms %.1f lotes %llu dibujos %llu barreras %llu envios %llu lectura_MB %.1f fallos %llu desbordes %llu\n", c.gpu_busy_ns / 1e6, c.gpu_draw_pass_ns / 1e6, c.gpu_fence_wait_ns / 1e6, u(c.batches), u(c.gpu_draws),
                 u(c.gpu_barriers), u(c.gpu_submissions), c.gpu_readback_bytes / 1048576.0, u(s.faults), u(c.fifo_overruns));
    std::fprintf(stderr, "[irongs-cpu] ms: flujo %.0f traducir %.0f ejecutar %.0f decodificar %.0f escritura %.0f carga %.0f subidas %.0f | primitivas %llu texturas %llu texeles_M %.1f\n", c.gif_us / 1e3, c.translate_us / 1e3, c.execute_us / 1e3, c.decode_us / 1e3,
                 c.cache_writeback_us / 1e3, c.cache_load_us / 1e3, c.upload_us / 1e3, u(c.primitives), u(c.textures), c.texels / 1e6);
    if (g_window) g_r->detach_window();
    g_r.reset();
}
}
