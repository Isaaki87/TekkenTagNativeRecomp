// SPDX-License-Identifier: Apache-2.0
// IronCheats, adaptador de Tekken Tag Tournament (SLUS-20001). Nada de aqui procede de Tekken 5: ni direcciones, ni
// estructuras, ni reglas. Solo se usa el nucleo neutro (valores, archivo y SaveGuard).
//
// Tabla de luchadores: 0x00440940 + 0x60*jugador + 0x30*companero. +0x0C vida, +0x10 vida recuperable, +0x14 maximo (16.16).
// Luchador en pie: 0x00879640 + 0xB8A0*indice. +0x00 companero activo, +0x1E jugador, +0x3F4 vida, +0x3F8 recuperable, +0x3FC maximo.
// La rutina de dano (0x00372140) recorre a los dos luchadores en pie. El relevo (0x003D32D0) copia vida y recuperable desde
// la tabla, y el juego devuelve ahi los valores del que esta en pie. Por eso basta con no dejar pasar el dano: el relevo, la
// recuperacion del que descansa y el limite "vida <= recuperable" siguen siendo los del juego.
//
// Dano de J1 (KO de un golpe y multiplicador). La rutina resta en sitios distintos lo que quita un agarre (hasta 0x00372220),
// lo que uno se quita a si mismo, el dano por bloqueo (su propio camino) y un golpe que entra (hasta 0x003726D0). Solo se
// actua en el primero y en el ultimo, con J2 de victima y si el juego ha restado algo: bloqueos, golpes fallados y dano
// propio quedan como estan. El KO lo decide despues el codigo original, con su secuencia. El contador de dano que elige
// reacciones y efectos (+0x146) no se toca: la animacion es la del golpe real.
//
// Progreso: 0x00439C60. +0x10 finales vistos (un bit por final), +0x18 contador, +0x22 Tekken Bowl (nivel 1 a 3), +0x23 Gallery (fotos propias guardadas en la
// tarjeta: no se toca), +0x37
// extra de Theater. El juego recorre con el contador la tabla 0x00440818 (umbral, tipo, dato): tipo 1 = se puede elegir,
// 0 = puede aparecer, 5 = Bowl, 4 = Gallery, 6 = extra de Theater. Aqui se activan esos mismos campos, sin tocar el contador ni pedir un guardado.
#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"
#include "ironcheats/core/cheats.hpp"
#include "ironcheats/core/saveguard.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace ps2 {

bool g_ic_on = false;  // lo unico que consulta el codigo del juego: apagado, los puntos no hacen nada

namespace ic {
namespace {

using namespace ironcheats;
enum { kLifeP1, kLifeP2, kKo, kDamage, kCharacters, kBowl, kVideos };

Values &values() {
    static Values v({
        {"p1.infinite_health", "Vida infinita, jugador 1", "", Kind::toggle, Scope::player1, 0, 1, 0, {}, false},
        {"p2.infinite_health", "Vida infinita, jugador 2", "", Kind::toggle, Scope::player2, 0, 1, 0, {}, false},
        {"p1.one_hit_ko", "KO de un golpe, jugador 1", "", Kind::toggle, Scope::player1, 0, 1, 0, {}, false},
        {"p1.damage", "Multiplicador de dano, jugador 1", "", Kind::multiplier, Scope::player1, 1000, 10000, 1000, {1000, 2000, 3000, 5000, 10000}, false},
        {"game.unlock_characters", "Todos los personajes", "", Kind::toggle, Scope::game, 0, 1, 0, {}, false},
        {"game.unlock_bowl", "Tekken Bowl", "", Kind::toggle, Scope::game, 0, 1, 0, {}, false},
        {"game.unlock_videos", "Todos los videos", "", Kind::toggle, Scope::game, 0, 1, 0, {}, false},
    });
    return v;
}
SaveGuard &guard() { static SaveGuard g; return g; }

// Cada punto comprueba el codigo original que lo rodea. Si no es el de SLUS-20001, no actua.
struct Point { std::uint32_t pc; std::uint32_t at[3], word[3]; int state; };
Point g_points[] = {
    {0x00372158u, {0x00372158u, 0x00372164u, 0x00372168u}, {0x8E0303F4u, 0x1454002Eu, 0xAFA3000Cu}, 0},
    {0x0037288Cu, {0x0037287Cu, 0x00372888u, 0x0037288Cu}, {0x8F838E04u, 0xAE0403F4u, 0x3C050044u}, 0},
    {0x00372220u, {0x00372208u, 0x0037221Cu, 0x00372220u}, {0xAE0203F4u, 0xE60003F8u, 0x9208013Du}, 0},
    {0x003726D0u, {0x00372674u, 0x003726CCu, 0x003726D0u}, {0xAE0503F4u, 0xE60003F8u, 0x0235102Au}, 0},
    {0x003BFE64u, {0x003BFE5Cu, 0x003BFE60u, 0x003BFE64u}, {0x3C040004u, 0xDC629C70u, 0x00441024u}, 0},
    {0x003BFBB0u, {0x003BFCD4u, 0x003BFBE8u, 0x003BFBF0u}, {0x8E020018u, 0x3C040044u, 0x94820818u}, 0},  // la funcion que aplica la tabla
    {0x00354CECu, {0x00354CE0u, 0x00354CE4u, 0x00354CECu}, {0x26A4B968u, 0x0C0EB682u, 0x50400002u}, 0},
    {0x003554E4u, {0x003554DCu, 0x003554E0u, 0x003554E4u}, {0x0C0EB682u, 0x2484B968u, 0x104000FEu}, 0},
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
std::uint64_t g_hits[2]{}, g_boosted = 0;
std::FILE *g_events = nullptr;
bool g_told = false;

void trace() {  // laboratorio: PS2_IC_TRACE=<archivo>, una linea por fotograma
    std::FILE *f = g_events;
    if (!f) return;
    std::fprintf(f, "%llu %d %d %d", static_cast<unsigned long long>(frame_count()), static_cast<int>(ld32(0x005F5C30u)), static_cast<int>(ld8(0x0043B7F8u)), static_cast<int>(ld8(0x0043B803u)));
    for (std::uint32_t p = 0; p < 2; ++p) std::fprintf(f, " %d", static_cast<int>(ld16(0x00879640u + 0xB8A0u * p)));
    for (std::uint32_t s = 0; s < 4; ++s) for (std::uint32_t o : {0x0Cu, 0x10u, 0x14u}) std::fprintf(f, " %d", static_cast<int>(ld32(0x00440940u + 0x30u * s + o)));
    for (std::uint32_t p = 0; p < 2; ++p) for (std::uint32_t o : {0x3F4u, 0x3F8u}) std::fprintf(f, " %d", static_cast<int>(ld32(0x00879640u + 0xB8A0u * p + o)));
    std::fputc('\n', f);
}

// Lo que el juego acaba de restar a J2 por un ataque de J1, aumentado. loss: esa resta (16.16). share: la parte que el juego
// descuenta de la vida recuperable (0.6; 1.4 si el golpe la castiga, y entonces no baja de la vida).
void strengthen(std::uint32_t who, std::int32_t loss, bool punished) {
    const std::int32_t life = static_cast<std::int32_t>(ld32(who + 0x3F4u));
    if (loss <= 0 || life <= 0 || life + loss <= 0) return;  // sin dano, o ya es un KO del juego
    std::int64_t extra = values().get(kKo) ? life : static_cast<std::int64_t>(loss) * (values().get(kDamage) - 1000) / 1000;
    if (extra <= 0) return;
    if (extra > life) extra = life;
    const std::int32_t left = life - static_cast<std::int32_t>(extra);
    std::int32_t recover = static_cast<std::int32_t>(ld32(who + 0x3F8u)) - static_cast<std::int32_t>(extra * (punished ? 14 : 6) / 10);
    if (recover < left) recover = left;
    st32(who + 0x3F4u, static_cast<std::uint32_t>(left));
    st32(who + 0x3F8u, static_cast<std::uint32_t>(recover));
    ++g_boosted;
}

// Los campos que activa el propio juego al llegar al final de su tabla. Se repasan en cada fotograma porque cargar la
// tarjeta los vuelve a escribir. Solo en memoria: SaveGuard no deja que lleguen al disco.
void unlock() {
    const bool characters = values().get(kCharacters), bowl = values().get(kBowl), videos = values().get(kVideos);
    if (!(characters || bowl || videos) || ld16(0x00440818u + 0x100u) != 0xFFFFu || !original(g_points[5])) return;
    if (characters)
        for (std::uint32_t e = 0x00440818u; ld16(e) != 0xFFFFu; e += 8u) {
            const std::uint32_t kind = ld16(e + 2u), id = ld32(e + 4u);
            if (kind > 1 || id >= 34) continue;
            const std::uint32_t set = (kind ? 0x0043B968u : 0x0043B990u) + id;
            if (!ld8(set)) st8(set, 1);
        }
    if (bowl && !ld8(0x00439C82u)) st8(0x00439C82u, 1);  // como 0x003BFB80: solo si estaba cerrado
    if (videos) {
        static std::uint64_t endings = 0;  // solo los finales que existen: tabla personaje x companero
        if (!endings) for (std::uint32_t i = 0; i < 34 * 8; ++i) if (const std::uint32_t b = ld8(0x0051B678u + i); b < 64) endings |= 1ull << b;
        if (const std::uint64_t now = ld64(0x00439C70u); (now & endings) != endings) st64(0x00439C70u, now | endings);
        if (!ld8(0x00439C97u)) st8(0x00439C97u, 1);
    }
}

// Combinaciones: la vida infinita de J2 anula el dano de J1, y el KO de un golpe manda sobre el multiplicador.
void settle() {
    const auto off = [](int i, const char *why) {
        if (values().get(i) == values().cheats()[static_cast<std::size_t>(i)].standard) return;
        values().set(i, values().cheats()[static_cast<std::size_t>(i)].standard);
        std::fprintf(stderr, "[ironcheats] %s sin efecto: %s\n", values().cheats()[static_cast<std::size_t>(i)].id, why);
    };
    const std::vector<std::int64_t> &steps = values().cheats()[kDamage].presets;
    if (std::find(steps.begin(), steps.end(), values().get(kDamage)) == steps.end()) off(kDamage, "valor no admitido");
    if (values().get(kLifeP2)) { off(kKo, "vida infinita de J2"); off(kDamage, "vida infinita de J2"); }
    if (values().get(kKo)) off(kDamage, "KO de un golpe");
}

}  // namespace

void install() {
    if (const char *file = std::getenv("PS2_IRONCHEATS"); file && *file) {
        const LoadReport r = load(file, values());
        if (!r.existed) std::fprintf(stderr, "[ironcheats] no se puede leer la configuracion; trucos desactivados\n");
        for (const std::string &p : r.problems) std::fprintf(stderr, "[ironcheats] %s\n", p.c_str());
        settle();
        g_ic_on = r.existed && values().any_active();
        if (g_ic_on) {
            guard().hold("trucos activos");
            for (int i : values().active()) std::fprintf(stderr, "[ironcheats] activo: %s\n", values().cheats()[static_cast<std::size_t>(i)].id);
            std::fprintf(stderr, "[ironcheats] SaveGuard: la tarjeta no se escribe en esta sesion\n");
            std::atexit([] {
                std::fprintf(stderr, "[ironcheats] resumen: dano anulado P1 %llu P2 %llu, ataques reforzados %llu, guardados retenidos %llu\n", static_cast<unsigned long long>(g_hits[0]),
                             static_cast<unsigned long long>(g_hits[1]), static_cast<unsigned long long>(g_boosted), static_cast<unsigned long long>(guard().held()));
            });
            const auto prev = g_options.on_vblank;
            g_options.on_vblank = [prev] { if (prev) prev(); unlock(); };
        }
    }
    if (const char *t = std::getenv("PS2_IC_TRACE"); t && (g_events = std::fopen(t, "w"))) {
        g_ic_on = true;  // solo anotar: sin trucos activos los puntos no cambian nada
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
    if (pc == 0x00354CECu || pc == 0x003554E4u) {  // Theater pregunta si el personaje de la casilla esta abierto: al pintarla y al listar sus videos
        const bool draw = pc == 0x00354CECu;
        if (values().get(kVideos) && (draw ? who : c.r[19].w[0]) < 34u && original(g_points[draw ? 6 : 7])) c.r[2].d[0] = 1u;
        return;
    }
    if (pc == 0x003BFE64u) {  // "visto el final del personaje 26" abre su traje extra: cuenta como personaje oculto
        if (values().get(kCharacters) && original(g_points[4])) c.r[2].d[0] |= 0x40000u;
        return;
    }
    if (pc == 0x00372220u || pc == 0x003726D0u) {
        const bool grab = pc == 0x00372220u;
        const std::uint32_t by = c.r[18].w[0];
        const std::int32_t loss = grab ? static_cast<std::int32_t>(ld32(c.r[29].w[0] + 12u) - ld32(who + 0x3F4u)) : static_cast<std::int32_t>(c.r[17].w[0] << 12);
        const std::int32_t before = static_cast<std::int32_t>(ld32(who + 0x3F4u)), recover = static_cast<std::int32_t>(ld32(who + 0x3F8u));
        if ((values().get(kKo) || values().get(kDamage) != 1000) && ld16(who + 0x1Eu) == 1u && ld16(by + 0x1Eu) == 0u && original(g_points[grab ? 2 : 3])) strengthen(who, loss, !grab && ld8(who + 0x12Au) == 1u);
        if (g_events && loss) std::fprintf(g_events, "%c %llu %u %d %d %d %d %d %u\n", grab ? 'A' : 'G', static_cast<unsigned long long>(frame_count()), ld16(who + 0x1Eu), loss, before, recover, static_cast<std::int32_t>(ld32(who + 0x3F4u)), static_cast<std::int32_t>(ld32(who + 0x3F8u)), ld8(who + 0x12Au));
        return;
    }
    if (pc == 0x00372158u) {  // entrada de la rutina: el juego apila la vida; aqui se recuerda la recuperable
        if (original(g_points[0])) g_entry = {who, static_cast<std::int32_t>(ld32(who + 0x3F8u))};
        return;
    }
    const std::uint32_t player = ld16(who + 0x1Eu);  // 0x0037288C: el dano ya se ha restado y aun no se ha mirado si hay KO
    if (g_events && ld8(who + 0x130u)) std::fprintf(g_events, "B %llu %u %d %d\n", static_cast<unsigned long long>(frame_count()), player, static_cast<std::int32_t>(ld32(c.r[29].w[0] + 12u)), static_cast<std::int32_t>(ld32(who + 0x3F4u)));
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
