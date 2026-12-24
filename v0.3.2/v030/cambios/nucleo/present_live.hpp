// SPDX-License-Identifier: GPL-3.0-only
// ACABADO F3: ajustes de presentacion que IronMenu puede cambiar con la partida en marcha. Solo el ultimo paso (escalar y mostrar):
// nada de aqui interviene en el dibujo del juego. Sin tocar el menu todo vale "como al arrancar" y la imagen es la de siempre.
// Se escriben y se leen en el hilo grafico, con el juego en pausa.
#pragma once
#include <cstdint>
namespace irongs::live {
inline int filter = -1;            // -1 como al arrancar, 0 bilineal, 1 lanczos, 2 fsr
inline float sharpness = -1.0f;    // <0 como al arrancar; si no, la fuerza de RCAS (0: sin el)
inline int present_mode = -1;      // -1 como al arrancar, 0 mailbox, 1 immediate; se aplica en attach_window
inline std::uint32_t serial = 0;   // sube con cada cambio: el cuadro ya compuesto se vuelve a escalar
}
