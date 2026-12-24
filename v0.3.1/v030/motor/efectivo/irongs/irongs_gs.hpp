// SPDX-License-Identifier: GPL-3.0-only
// LEGADO DE HIERRO F5: IronGS Core como motor grafico opcional de Tekken Tag (PS2_GS=irongs). Sin esa variable no se crea nada.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace ps2::gs { struct State; }
namespace ps2::gs::igs {
extern bool g_on;                        // elegido por PS2_GS=irongs; fijo desde el arranque
inline bool on() { return g_on; }
void choose();                           // lee PS2_GS; llamar antes de crear nada
void start();                            // crea el Core con la API y la escala pedidas, o termina con un error claro
void gif(int path, const std::uint8_t *data, std::size_t bytes);
void reset_gif();
void reset();
void privileged(std::uint32_t address, std::uint64_t value);
void set_crt(std::uint32_t interlace, std::uint32_t mode, std::uint32_t field);
void vblank(bool odd_field);
void read_image(std::uint8_t *data, std::size_t bytes);
bool memory(std::uint8_t *out);          // 4 MiB a escala 1
bool attach(void *hwnd, std::uint32_t width, std::uint32_t height);
void resize(std::uint32_t width, std::uint32_t height);
bool present();
bool scanout(std::vector<std::uint32_t> &rgba, std::uint32_t &width, std::uint32_t &height);
bool states_allowed(const char *operation);  // false (con explicacion) si la sesion usa IronGS
void seed(const State &s, const std::uint8_t *memory, const std::uint64_t (&display)[15], const std::uint32_t (&crt)[3]);  // laboratorio
void shutdown();
}
