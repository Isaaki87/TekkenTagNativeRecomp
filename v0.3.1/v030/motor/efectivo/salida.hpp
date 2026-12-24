// SPDX-License-Identifier: MIT
// LEGADO F3: filtros de salida FSR 1 / Lanczos y resolucion de salida independiente. Plan de pasadas comun a WebGPU y Direct3D 11.
// Reutiliza la politica y los nucleos de presentacion de Tekken 5 Native Recomp (IronGS Core core2_present_scale.comp, Apache-2.0;
// EASU/RCAS segun AMD FidelityFX FSR 1.0, MIT). Sin variables nuevas el plan esta vacio y se usa el camino original de la v0.2.2.
//   PS2_SCALE_FILTER=lanczos|fsr   fsr: EASU si ambos ejes crecen; Lanczos-2 si alguno se reduce (como Tekken 5)
//   PS2_FSR_SHARPNESS=<pasos>      RCAS tras FSR (0 = maxima, 2 = suave); ausente = sin nitidez
//   PS2_OUTPUT_RES=<alto>          resolucion de salida independiente de la ventana (448-4320); ausente = la de la ventana
//   PS2_SALIDA_GPU=1 / PS2_SALIDA_DUMP=<imagen>:<prefijo>   medicion de laboratorio
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
namespace ps2::gs::gpu::salida {
enum Modo : std::uint32_t { original, componer, lanczos_x, lanczos_y, easu, rcas, modos };
struct Paso { Modo modo; std::uint32_t sw, sh, dw, dh; };
struct Plan { Paso p[8]; std::uint32_t n = 0; std::int32_t ox = 0, oy = 0; std::uint32_t vw = 0, vh = 0; void add(Modo m, std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d) { p[n++] = {m, a, b, c, d}; } };
struct Param { std::uint32_t sw, sh, dw, dh; std::int32_t ox, oy; float nitidez; std::uint32_t reservado; };  // 32 bytes, igual en WGSL y HLSL
struct Config { int filtro = 0; std::uint32_t alto = 0; float nitidez = 0.0f; bool gpu = false; std::uint64_t dump = 0; std::string prefijo; bool activa() const { return filtro || alto; } };
inline const Config &config() {
    static const Config c = [] {
        Config k;
        if (const char *e = std::getenv("PS2_SCALE_FILTER")) k.filtro = !std::strcmp(e, "lanczos") ? 1 : !std::strcmp(e, "fsr") ? 2 : 0;
        if (const char *e = std::getenv("PS2_OUTPUT_RES")) { const int h = std::atoi(e); if (h >= 448 && h <= 4320) k.alto = static_cast<std::uint32_t>(h); else std::fprintf(stderr, "[salida] PS2_OUTPUT_RES no valido: %s\n", e); }
        if (const char *e = std::getenv("PS2_FSR_SHARPNESS"); e && *e && k.filtro == 2) k.nitidez = std::exp2(-std::clamp(static_cast<float>(std::atof(e)), 0.0f, 8.0f));
        if (const char *e = std::getenv("PS2_SALIDA_GPU")) k.gpu = std::strcmp(e, "0") != 0;
        if (const char *e = std::getenv("PS2_SALIDA_DUMP")) { char *fin = nullptr; k.dump = std::strtoull(e, &fin, 10); if (fin && *fin == ':') k.prefijo = fin + 1; else k.dump = 0; }
        return k;
    }();
    return c;
}
// sw x sh: imagen interna; pw x ph: superficie; aspecto del juego. Vacio = camino original.
inline Plan planear(std::uint32_t sw, std::uint32_t sh, float pw, float ph, float aspecto) {
    Plan P; const Config &c = config();
    if (!c.activa() || !sw || !sh) return P;
    const float fw = std::min(pw, ph * aspecto);
    P.vw = std::max(1u, static_cast<std::uint32_t>(fw + 0.5f)); P.vh = std::max(1u, static_cast<std::uint32_t>(fw / aspecto + 0.5f));
    P.vw = std::min(P.vw, std::max(1u, static_cast<std::uint32_t>(pw))); P.vh = std::min(P.vh, std::max(1u, static_cast<std::uint32_t>(ph)));
    P.ox = (static_cast<std::int32_t>(pw) - static_cast<std::int32_t>(P.vw)) / 2; P.oy = (static_cast<std::int32_t>(ph) - static_cast<std::int32_t>(P.vh)) / 2;
    std::uint32_t tw = P.vw, th = P.vh;
    if (c.alto) { tw = static_cast<std::uint32_t>(static_cast<float>(c.alto) * aspecto + 0.5f); th = c.alto; }
    const auto cerca = [](std::uint32_t a, std::uint32_t b) { return a > b ? a - b <= 1 : b - a <= 1; };
    if (cerca(tw, P.vw) && cerca(th, P.vh)) { tw = P.vw; th = P.vh; }  // misma resolucion: sin segundo escalado
    if (!c.filtro) {
        if (tw == P.vw && th == P.vh) return Plan{};
        P.add(original, sw, sh, tw, th);
    } else {
        P.add(componer, sw, sh, sw, sh);
        if (c.filtro == 2 && tw >= sw && th >= sh && (tw != sw || th != sh)) P.add(easu, sw, sh, tw, th);
        else { if (tw != sw) P.add(lanczos_x, sw, sh, tw, sh); if (th != sh) P.add(lanczos_y, tw, sh, tw, th); }
        if (c.nitidez > 0.0f) P.add(rcas, tw, th, tw, th);
    }
    if (tw != P.vw) P.add(lanczos_x, tw, th, P.vw, th);
    if (th != P.vh) P.add(lanczos_y, P.vw, th, P.vw, P.vh);
    static std::uint32_t visto[5] = {}; const std::uint32_t ahora[5] = {sw, sh, tw, th, P.vw * 65536u + P.vh};
    if (std::memcmp(visto, ahora, sizeof visto)) { std::memcpy(visto, ahora, sizeof visto); static const char *f[] = {"original", "lanczos", "fsr1"}, *m[] = {"original", "componer", "lanczos_x", "lanczos_y", "easu", "rcas"};
        std::fprintf(stderr, "[salida] filtro=%s interna=%ux%u salida=%ux%u pantalla=%ux%u pasadas:", f[c.filtro], sw, sh, tw, th, P.vw, P.vh); for (std::uint32_t i = 0; i < P.n; ++i) std::fprintf(stderr, " %s", m[P.p[i].modo]); std::fputc('\n', stderr); }
    return P;
}
inline Param param(const Plan &P, std::uint32_t i) { const Paso &s = P.p[i]; const bool u = i + 1 == P.n; return {s.sw, s.sh, s.dw, s.dh, u ? P.ox : 0, u ? P.oy : 0, config().nitidez, 0}; }
inline void medir(std::uint64_t ns) {  // media por bloques de 120 muestras
    static double suma = 0, maximo = 0; static int n = 0; const double ms = static_cast<double>(ns) / 1e6; suma += ms; maximo = std::max(maximo, ms);
    if (++n == 120) { std::fprintf(stderr, "[salida-gpu] media_ms %.4f max_ms %.4f n %d\n", suma / n, maximo, n); suma = maximo = 0; n = 0; }
}
inline void guardar(const std::string &nombre, std::uint32_t w, std::uint32_t h, const std::uint8_t *d, std::size_t paso) {
    const std::string f = config().prefijo + "_" + nombre + "_" + std::to_string(w) + "x" + std::to_string(h) + ".raw";
    if (std::FILE *o = std::fopen(f.c_str(), "wb")) { for (std::uint32_t y = 0; y < h; ++y) std::fwrite(d + y * paso, 1, w * 4u, o); std::fclose(o); std::fprintf(stderr, "[salida-dump] %s\n", f.c_str()); }
}
}  // namespace ps2::gs::gpu::salida
