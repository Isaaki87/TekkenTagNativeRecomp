// SPDX-License-Identifier: Apache-2.0
// IronCheats, adaptador de Tekken Tag Tournament (SLUS-20001). Nada de aqui procede de Tekken 5: ni direcciones, ni
// estructuras, ni reglas. Solo se usa el nucleo neutro (valores, archivo y SaveGuard).
//
// Tabla de luchadores: 0x00440940 + 0x60*jugador + 0x30*companero. +0x0C vida, +0x10 vida recuperable, +0x14 maximo (16.16).
// Luchador en pie: 0x00879640 + 0xB8A0*indice. +0x00 companero activo, +0x1E jugador, +0x3F4 vida, +0x3F8 recuperable, +0x3FC maximo.
// La rutina de dano (0x00372140) recorre a los dos luchadores en pie. El relevo (0x003D32D0) copia vida y recuperable desde
// la tabla, y el juego devuelve ahi los valores del que esta en pie. Por eso basta con no dejar pasar el dano: el relevo, la
// recuperacion del que descansa y el limite "vida <= recuperable" siguen siendo los del juego.
#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"
#include "ironcheats/core/cheats.hpp"
#include "ironcheats/core/saveguard.hpp"

#include <cstdio>
#include <cstdlib>

namespace ps2 {

bool g_ic_on = false;  // lo unico que consulta el codigo del juego: apagado, los puntos no hacen nada

namespace ic {
namespace {

using namespace ironcheats;
enum { kLifeP1, kLifeP2, kTime };

Values &values() {
    static Values v({
        {"p1.infinite_health", "Vida infinita, jugador 1", "", Kind::toggle, Scope::player1, 0, 1, 0, {}, false},
        {"p2.infinite_health", "Vida infinita, jugador 2", "", Kind::toggle, Scope::player2, 0, 1, 0, {}, false},
        {"game.infinite_time", "Tiempo infinito", "", Kind::toggle, Scope::game, 0, 1, 0, {}, false},
    });
    return v;
}
SaveGuard &guard() { static SaveGuard g; return g; }

// Cada punto comprueba el codigo original que lo rodea. Si no es el de SLUS-20001, no actua.
struct Point { std::uint32_t pc; std::uint32_t at[3], word[3]; int state; };
Point g_points[] = {
    {0x00372158u, {0x00372158u, 0x00372164u, 0x00372168u}, {0x8E0303F4u, 0x1454002Eu, 0xAFA3000Cu}, 0},
    {0x0037288Cu, {0x0037287Cu, 0x00372888u, 0x0037288Cu}, {0x8F838E04u, 0xAE0403F4u, 0x3C050044u}, 0},
    {0x0036E280u, {0x0036E27Cu, 0x0036E280u, 0x0036E28Cu}, {0x90A3000Bu, 0x10640003u, 0xAF828B40u}, 0},
};
bool original(Point &p) {
    if (!p.state) {
        p.state = 1;
        for (int i = 0; i < 3; ++i) if (ld32(p.at[i]) != p.word[i]) p.state = -1;
        std::fprintf(stderr, "[ironcheats] punto %08X: %s\n", p.pc, p.state > 0 ? "codigo original reconocido" : "codigo distinto, sin efecto");
    }
    return p.state > 0;
}

struct Entry { std::uint32_t who = 0; std::int32_t recover = 0; } g_entry;
std::uint64_t g_hits[2]{}, g_ticks = 0;
bool g_told = false;

void trace() {  // laboratorio: PS2_IC_TRACE=<archivo>, una linea por fotograma
    static std::FILE *f = std::fopen(std::getenv("PS2_IC_TRACE"), "w");
    if (!f) return;
    std::fprintf(f, "%llu %d %d %d", static_cast<unsigned long long>(frame_count()), static_cast<int>(ld32(0x005F5C30u)), static_cast<int>(ld8(0x0043B7F8u)), static_cast<int>(ld8(0x0043B803u)));
    for (std::uint32_t p = 0; p < 2; ++p) std::fprintf(f, " %d", static_cast<int>(ld16(0x00879640u + 0xB8A0u * p)));
    for (std::uint32_t s = 0; s < 4; ++s) for (std::uint32_t o : {0x0Cu, 0x10u, 0x14u}) std::fprintf(f, " %d", static_cast<int>(ld32(0x00440940u + 0x30u * s + o)));
    for (std::uint32_t p = 0; p < 2; ++p) for (std::uint32_t o : {0x3F4u, 0x3F8u}) std::fprintf(f, " %d", static_cast<int>(ld32(0x00879640u + 0xB8A0u * p + o)));
    std::fputc('\n', f);
}

}  // namespace

void install() {
    if (const char *file = std::getenv("PS2_IRONCHEATS"); file && *file) {
        const LoadReport r = load(file, values());
        if (!r.existed) std::fprintf(stderr, "[ironcheats] no se puede leer la configuracion; trucos desactivados\n");
        for (const std::string &p : r.problems) std::fprintf(stderr, "[ironcheats] %s\n", p.c_str());
        g_ic_on = r.existed && values().any_active();
        if (g_ic_on) {
            guard().hold("trucos activos");
            for (int i : values().active()) std::fprintf(stderr, "[ironcheats] activo: %s\n", values().cheats()[static_cast<std::size_t>(i)].id);
            std::fprintf(stderr, "[ironcheats] SaveGuard: la tarjeta no se escribe en esta sesion\n");
            std::atexit([] {
                std::fprintf(stderr, "[ironcheats] resumen: dano anulado P1 %llu P2 %llu, fotogramas de reloj detenidos %llu, guardados retenidos %llu\n", static_cast<unsigned long long>(g_hits[0]),
                             static_cast<unsigned long long>(g_hits[1]), static_cast<unsigned long long>(g_ticks), static_cast<unsigned long long>(guard().held()));
            });
        }
    }
    if (std::getenv("PS2_IC_TRACE")) {
        const auto prev = g_options.on_vblank;
        g_options.on_vblank = [prev] { if (prev) prev(); trace(); };
    }
}

// La tarjeta: false = la imagen se descarta y el juego sigue como si se hubiera guardado.
bool may_store() {
    if (guard().may_store()) return true;
    if (!g_told) { g_told = true; std::fprintf(stderr, "[ironcheats] guardado retenido (%s): la tarjeta del disco queda intacta\n", guard().why().c_str()); }
    return false;
}

// Un estado guardado con trucos lleva su progreso dentro: se marca con un archivo al lado y, al cargarlo, la sesion tambien retiene.
void state_saved(const std::string &path) {
    std::error_code ec;
    const std::string mark = path + ".trucos";
    if (!guard().holding()) { std::filesystem::remove(mark, ec); return; }
    if (std::FILE *f = std::fopen(mark.c_str(), "wb")) { std::fputs("IronCheats\n", f); std::fclose(f); }
}
void state_loaded(const std::string &path) {
    g_entry = {};
    std::error_code ec;
    if (std::filesystem::exists(path + ".trucos", ec) && !guard().holding()) {
        guard().hold("estado guardado con trucos");
        std::fprintf(stderr, "[ironcheats] estado guardado con trucos: la tarjeta no se escribe en esta sesion\n");
    }
}

void point(Cpu &c, std::uint32_t pc) {
    const std::uint32_t who = c.r[16].w[0];
    if (pc == 0x0036E280u) {  // beq v1, a0: v1 = reloj de la partida; 5 es el "sin limite" del propio juego
        if (values().get(kTime) && original(g_points[2]) && c.r[3].d[0] != 5u) { c.r[3].d[0] = 5u; ++g_ticks; }
        return;
    }
    if (pc == 0x00372158u) {  // entrada de la rutina: el juego apila la vida; aqui se recuerda la recuperable
        if (original(g_points[0])) g_entry = {who, static_cast<std::int32_t>(ld32(who + 0x3F8u))};
        return;
    }
    const std::uint32_t player = ld16(who + 0x1Eu);  // 0x0037288C: el dano ya se ha restado y aun no se ha mirado si hay KO
    if (player > 1 || !values().get(player ? kLifeP2 : kLifeP1) || !original(g_points[1])) return;
    const std::int32_t life = static_cast<std::int32_t>(ld32(c.r[29].w[0] + 12u)), now = static_cast<std::int32_t>(ld32(who + 0x3F4u));
    if (life <= 0) return;  // ya estaba fuera de combate: no se resucita a nadie
    const bool hurt = now < life;
    if (hurt) st32(who + 0x3F4u, static_cast<std::uint32_t>(life));
    if (g_entry.who == who && static_cast<std::int32_t>(ld32(who + 0x3F8u)) < g_entry.recover) st32(who + 0x3F8u, static_cast<std::uint32_t>(g_entry.recover));
    if (hurt) ++g_hits[player];
}

}  // namespace ic
}  // namespace ps2
