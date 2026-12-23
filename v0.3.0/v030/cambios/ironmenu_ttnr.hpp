// SPDX-License-Identifier: MIT
// IronMenu en Tekken Tag Native Recomp: paginas, textos y ajustes. No toca la ventana ni el motor: pide las cosas por Host.
// El archivo de ajustes (PS2_IRONMENU) lo escribe el launcher antes de jugar y lo vuelve a leer despues; el launcher valida.
#pragma once
#include "ironmenu/ironmenu.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace ttnr_menu {
using ironmenu::Page;
using ironmenu::Row;
constexpr int kTriggerL = 100, kTriggerR = 101;

struct Input {   // mismo texto que PS2_INPUT_P1/P2
    bool kb = false;
    int pad = 0;
    std::array<int, 16> key{}, button{};
    static Input standard(int player) {
        static constexpr std::array<int, 16> k1{42, 0, 0, 40, 82, 79, 81, 80, 30, 31, 20, 26, 22, 27, 29, 4}, k2{37, 0, 0, 38, 12, 15, 14, 13, 34, 35, 21, 24, 28, 11, 10, 23},
            b{4, 7, 8, 6, 11, 14, 12, 13, kTriggerL, kTriggerR, 9, 10, 3, 1, 0, 2};
        return {player == 0, player + 1, player ? k2 : k1, b};
    }
    static Input parse(const std::string &t, int player) {
        Input r = standard(player);
        for (const char *s = t.c_str(); *s;) {
            int bit = 0, v = 0;
            if (std::sscanf(s, "kb=%d", &v) == 1) r.kb = v != 0;
            else if (std::sscanf(s, "pad=%d", &v) == 1) r.pad = v == 1 || v == 2 ? v : 0;
            else if (std::sscanf(s, "k%d=%d", &bit, &v) == 2) { if (bit >= 0 && bit < 16 && (v == 0 || known(v))) r.key[bit] = v; }
            else if (std::sscanf(s, "p%d=%d", &bit, &v) == 2) { if (bit >= 0 && bit < 16 && ((v >= -1 && v <= 20) || v == kTriggerL || v == kTriggerR)) r.button[bit] = v; }
            s += std::strcspn(s, ";");
            if (*s) ++s;
        }
        return r;
    }
    std::string text() const {
        std::string s = std::string("kb=") + (kb ? "1" : "0") + ";pad=" + std::to_string(pad);
        for (int i = 0; i < 16; ++i) s += ";k" + std::to_string(i) + "=" + std::to_string(key[i]) + ";p" + std::to_string(i) + "=" + std::to_string(button[i]);
        return s;
    }
    // Las teclas que admite el launcher. ESC, F9 y F11 tienen otro uso.
    static bool known(int k) { return (k >= 4 && k <= 40) || (k >= 42 && k <= 49) || (k >= 51 && k <= 57) || (k >= 73 && k <= 82) || (k >= 84 && k <= 100) || k == 224 || k == 225 || k == 228 || k == 229; }
    // Cada tecla o boton sirve para una accion del jugador: si ya estaba en uso, se intercambian.
    static void swap(std::array<int, 16> &a, int bit, int v) {
        for (int i = 0; i < 16; ++i) if (a[i] == v && i != bit) { a[i] = a[bit]; break; }
        a[bit] = v;
    }
};

struct Host {
    std::map<std::string, std::string> v, start;
    bool es = true, relaunch = false, gpu_timed = false;
    std::function<void(const std::string &)> apply;                 // un ajuste que actua al momento
    std::function<void()> resume;
    std::function<void(int)> end;                                   // 0 salir, 40 reiniciar, 41 launcher
    std::function<std::string(int)> key_name;
    std::function<std::string(int)> pad_name;                       // mando 0 o 1; vacio: no conectado
    std::function<void(int, int, bool)> capture;                    // jugador, boton de PS2, teclado
    std::string capturing;                                          // fila que espera una pulsacion

    std::string T(const char *a, const char *b) const { return es ? a : b; }
    std::string get(const std::string &k) const { const auto i = v.find(k); return i == v.end() ? std::string() : i->second; }
    std::string get_start(const std::string &k) const { const auto i = start.find(k); return i == start.end() ? std::string() : i->second; }
    int num(const std::string &k) const { return std::atoi(get(k).c_str()); }
    bool on(const std::string &k) const { return get(k) == "1"; }
};

class Pages {
public:
    explicit Pages(Host &h) : h_(h) {}
    ironmenu::Menu menu;
    int player = 0;

    // Lo que solo cambia al arrancar.
    static const std::vector<std::string> &cold() { static const std::vector<std::string> k{"backend", "quality", "cheats", "life1", "life2", "ko", "damage", "characters", "bowl", "videos"}; return k; }
    bool pending() const { for (const std::string &k : cold()) if (h_.get(k) != h_.get_start(k)) return true; return false; }

    void open() {
        menu.page = [this](const std::string &id) { return page(id); };
        menu.brand = "IRONMENU";
        menu.hints = h_.T("Cruceta o flechas: mover y cambiar  \xC2\xB7  A o Intro: aceptar  \xC2\xB7  B o Esc: volver", "D-pad or arrows: move and change  \xC2\xB7  A or Enter: accept  \xC2\xB7  B or Esc: back");
        menu.open("main");
    }
private:
    Host &h_;

    void set(const std::string &k, const std::string &v) {
        if (h_.get(k) == v) return;
        h_.v[k] = v;
        h_.apply(k);
    }
    static Row title(const std::string &t) { Row r; r.label = t, r.heading = true; return r; }
    Row go(const std::string &id, const std::string &label, const std::string &to, ironmenu::Text help = {}) {
        Row r;
        r.id = id, r.label = label, r.help = std::move(help), r.run = [this, to] { menu.open(to); };
        r.value = [] { return std::string("\xE2\x80\xBA"); };
        return r;
    }
    Row choice(const std::string &k, const std::string &label, std::vector<std::string> all, std::function<std::string(const std::string &)> name, ironmenu::Text help = {}, std::function<bool()> enabled = {}) {
        Row r;
        r.id = k, r.label = label, r.help = std::move(help), r.enabled = std::move(enabled);
        r.value = [this, k, name] { return name(h_.get(k)); };
        r.change = [this, k, all](int by) {
            const int n = static_cast<int>(all.size());
            int i = static_cast<int>(std::find(all.begin(), all.end(), h_.get(k)) - all.begin());
            if (i == n) i = 0;
            set(k, all[(i + by + n) % n]);
        };
        return r;
    }
    Row toggle(const std::string &k, const std::string &label, ironmenu::Text help = {}, std::function<bool()> enabled = {}) {
        return choice(k, label, {"0", "1"}, [this](const std::string &v) { return v == "1" ? h_.T("Activado", "On") : h_.T("Desactivado", "Off"); }, std::move(help), std::move(enabled));
    }
    Row slider(const std::string &k, const std::string &label, int step, const std::string &zero, ironmenu::Text help = {}, std::function<bool()> enabled = {}) {
        Row r;
        r.id = k, r.label = label, r.help = std::move(help);
        r.value = [this, k, zero, enabled] { const int n = h_.num(k); return n == 0 || (enabled && !enabled()) ? zero : std::to_string(n) + " %"; };
        r.enabled = std::move(enabled);
        r.change = [this, k, step](int by) { set(k, std::to_string(std::clamp(h_.num(k) + by * step, 0, 100))); };
        return r;
    }
    ironmenu::Text say(const char *a, const char *b) { return [this, a, b] { return h_.T(a, b); }; }

    Page page(const std::string &id) {
        Page p;
        p.id = id;
        if (id == "main") return main_page(p);
        if (id == "video") return video(p);
        if (id == "controls") return controls(p);
        if (id == "keys" || id == "buttons") return bindings(p, id == "keys");
        if (id == "cheats") return cheats(p);
        return confirm(p, id);
    }
    Page &main_page(Page &p) {
        p.title = h_.T("Pausa", "Paused");
        p.build = [this](std::vector<Row> &r) {
            Row c;
            c.id = "resume", c.label = h_.T("Continuar partida", "Resume game"), c.run = [this] { h_.resume(); };
            r.push_back(c);
            r.push_back(slider("volume", h_.T("Volumen", "Volume"), 5, h_.T("Sin sonido", "Muted")));
            r.push_back(choice("monitor", h_.T("Monitor de rendimiento", "Performance monitor"), {"off", "basic", "advanced"},
                               [this](const std::string &v) { return v == "basic" ? h_.T("B\xC3\xA1sico", "Basic") : v == "advanced" ? h_.T("Avanzado", "Advanced") : h_.T("Desactivado", "Off"); },
                               [this] { return h_.get("monitor") == "basic" ? h_.T("Solo los FPS, en una esquina", "Just the FPS, in a corner")
                                             : h_.get("monitor") != "advanced" ? std::string()
                                             : h_.gpu_timed ? h_.T("FPS, tiempos, uso de CPU y GPU, memoria y sonido", "FPS, times, CPU and GPU use, memory and sound")
                                                             : h_.T("El tiempo de GPU se a\xC3\xB1" "ade al reiniciar el juego", "GPU time is added when the game restarts"); }));
            r.push_back(go("video", h_.T("Imagen y pantalla", "Picture & display"), "video", say("Filtro, nitidez, pantalla completa, sincronizaci\xC3\xB3n, calidad y API", "Filter, sharpness, full screen, sync, quality and API")));
            r.push_back(go("controls", h_.T("Controles", "Controls"), "controls", say("Mandos y teclado de cada jugador", "Gamepads and keyboard for each player")));
            r.push_back(go("cheats", "IronCheats", "cheats", say("Los cambios se aplican al reiniciar el juego", "Changes apply when the game restarts")));
            if (h_.relaunch) {
                Row a = go("restart", h_.T("Reiniciar juego", "Restart game"), "ask:restart");
                if (pending()) a.value = say("Aplicar cambios \xE2\x80\xBA", "Apply changes \xE2\x80\xBA");
                r.push_back(a);
                r.push_back(go("launcher", h_.T("Volver al launcher", "Back to launcher"), "ask:launcher"));
            }
            r.push_back(go("exit", h_.T("Salir del juego", "Exit game"), "ask:exit"));
        };
        return p;
    }
    Page &video(Page &p) {
        p.title = h_.T("Imagen y pantalla", "Picture & display");
        p.build = [this](std::vector<Row> &r) {
            const auto fsr = [this] { return h_.get("filter") == "fsr"; };
            r.push_back(choice("filter", h_.T("Filtro de escalado", "Scaling filter"), {"bilinear", "lanczos", "fsr"}, [this](const std::string &v) { return v == "fsr" ? "FSR 1.0" : v == "lanczos" ? "Lanczos" : h_.T("Bilineal", "Bilinear"); },
                               [this] { const std::string v = h_.get("filter"); return v == "fsr" ? h_.T("Bordes m\xC3\xA1s definidos", "Better defined edges") : v == "lanczos" ? h_.T("N\xC3\xADtido y natural", "Crisp and natural") : h_.T("El m\xC3\xA1s suave", "The softest"); }));
            r.push_back(slider("sharpness", h_.T("Nitidez", "Sharpness"), 10, h_.T("Desactivada", "Off"), say("Solo con FSR 1.0", "FSR 1.0 only"), fsr));
            r.push_back(choice("mode", h_.T("Modo de pantalla", "Screen mode"), {"borderless", "window"}, [this](const std::string &v) { return v == "window" ? h_.T("Ventana", "Window") : h_.T("Pantalla completa", "Full screen"); }, say("F11 tambi\xC3\xA9n lo cambia durante el juego", "F11 also switches it during play")));
            r.push_back(toggle("vsync", h_.T("Sincronizaci\xC3\xB3n vertical", "Vertical sync"), [this] { return h_.on("vsync") ? h_.T("Imagen sin cortes", "No tearing") : h_.T("Menor retardo; pueden verse cortes", "Lower latency; tearing may appear"); }));
            r.push_back(title(h_.T("SE APLICA AL REINICIAR EL JUEGO", "APPLIES WHEN THE GAME RESTARTS")));
            r.push_back(choice("quality", h_.T("Calidad", "Quality"), {"ahorro", "equilibrada", "alta"}, [this](const std::string &v) { return v == "ahorro" ? h_.T("Ahorro x1", "Saver x1") : v == "alta" ? h_.T("Alta x2", "High x2") : h_.T("Equilibrada x1,5", "Balanced x1.5"); }, cold_help("quality")));
            r.push_back(choice("backend", h_.T("API gr\xC3\xA1" "fica", "Graphics API"), {"d3d11", "d3d12", "vulkan"}, [](const std::string &v) { return v == "d3d11" ? "DirectX 11" : v == "vulkan" ? "Vulkan" : "DirectX 12"; }, cold_help("backend")));
        };
        return p;
    }
    ironmenu::Text cold_help(const std::string &k) {
        return [this, k] { return h_.get(k) == h_.get_start(k) ? h_.T("En uso ahora", "In use now") : h_.T("Cambiar\xC3\xA1 cuando reinicies el juego", "It will change when you restart the game"); };
    }
    Input input() const { return Input::parse(h_.get(player ? "p2" : "p1"), player); }
    void input(const Input &i) { set(player ? "p2" : "p1", i.text()); }
    Page &controls(Page &p) {
        p.title = h_.T("Controles", "Controls");
        p.build = [this](std::vector<Row> &r) {
            Row who;
            who.id = "player", who.label = h_.T("Jugador", "Player"), who.value = [this] { return std::to_string(player + 1); }, who.change = [this](int) { player = 1 - player; };
            r.push_back(who);
            Row pad;
            pad.id = "gamepad", pad.label = h_.T("Mando", "Gamepad");
            pad.value = [this] { const int n = input().pad; return n ? h_.T("Mando ", "Gamepad ") + std::to_string(n) : h_.T("Ninguno", "None"); };
            pad.help = [this] { const int n = input().pad; const std::string s = n ? h_.pad_name(n - 1) : ""; return !n ? "" : s.empty() ? h_.T("No est\xC3\xA1 conectado", "Not connected") : s; };
            pad.change = [this](int by) {
                Input me = input();
                const int old = me.pad;
                me.pad = (me.pad + by + 3) % 3;
                const std::string k = player ? "p1" : "p2";
                Input other = Input::parse(h_.get(k), 1 - player);
                if (me.pad && other.pad == me.pad) other.pad = old, set(k, other.text());
                input(me);
            };
            r.push_back(pad);
            Row kb;
            kb.id = "keyboard", kb.label = h_.T("Teclado", "Keyboard"), kb.value = [this] { return input().kb ? h_.T("Activado", "On") : h_.T("Desactivado", "Off"); };
            kb.change = [this](int) { Input me = input(); me.kb = !me.kb; input(me); };
            r.push_back(kb);
            Row b = go("buttons", h_.T("Botones del mando", "Gamepad buttons"), "buttons");
            b.enabled = [this] { return input().pad != 0; };
            r.push_back(b);
            Row k = go("keys", h_.T("Teclas", "Keys"), "keys");
            k.enabled = [this] { return input().kb; };
            r.push_back(k);
            Row d;
            d.id = "standard", d.label = h_.T("Restablecer botones y teclas", "Reset buttons and keys"), d.run = [this] { const Input s = Input::standard(player); Input me = input(); me.key = s.key, me.button = s.button; input(me); };
            d.help = [this] { const Input s = Input::standard(player), me = input(); return me.key == s.key && me.button == s.button ? h_.T("Ya son los de siempre", "Already the defaults") : std::string(); };
            r.push_back(d);
            r.push_back(title(h_.T("LOS DOS JUGADORES", "BOTH PLAYERS")));
            r.push_back(toggle("stick", h_.T("Joystick como cruceta", "Stick as D-pad"), say("El joystick izquierdo mueve al luchador", "The left stick moves the fighter")));
            r.push_back(toggle("rumble", h_.T("Vibraci\xC3\xB3n", "Vibration")));
            r.push_back(choice("menupad", h_.T("Abrir este men\xC3\xBA", "Open this menu"), {"l3r3", "selectstart", "off"}, [this](const std::string &v) { return v == "off" ? h_.T("Solo ESC", "ESC only") : v == "selectstart" ? "Select + Start" : "L3 + R3"; },
                               say("Mantener los dos botones medio segundo. La tecla ESC siempre lo abre", "Hold both buttons for half a second. The ESC key always opens it")));
        };
        return p;
    }
    static const char *symbol(int bit) { static const char *s[16] = {"SELECT", "L3", "R3", "START", "\xE2\x96\xB2", "\xE2\x96\xB6", "\xE2\x96\xBC", "\xE2\x97\x80", "L2", "R2", "L1", "R1", "\xE2\x96\xB3", "\xE2\x97\x8B", "\xE2\x9C\x95", "\xE2\x96\xA1"}; return s[bit]; }
    static std::string button_name(int b) {
        static const char *s[] = {"A", "B", "X", "Y", "View", "Guide", "Menu", "LS", "RS", "LB", "RB", "\xE2\x86\x91", "\xE2\x86\x93", "\xE2\x86\x90", "\xE2\x86\x92"};
        return b == kTriggerL ? "LT" : b == kTriggerR ? "RT" : b < 0 ? "\xE2\x80\x94" : b < 15 ? s[b] : std::to_string(b);
    }
    Page &bindings(Page &p, bool keys) {
        p.title = (keys ? h_.T("Teclas del jugador ", "Keys for player ") : h_.T("Botones del jugador ", "Buttons for player ")) + std::to_string(player + 1);
        p.build = [this, keys](std::vector<Row> &r) {
            for (const int bit : {4, 6, 7, 5, 15, 12, 14, 13, 10, 11, 8, 9, 3, 0}) {
                Row b;
                b.id = (keys ? "k" : "b") + std::to_string(bit), b.label = symbol(bit);
                b.value = [this, bit, keys, id = b.id] {
                    if (h_.capturing == id) return keys ? h_.T("Pulsa una tecla\xE2\x80\xA6", "Press a key\xE2\x80\xA6") : h_.T("Pulsa un bot\xC3\xB3n\xE2\x80\xA6", "Press a button\xE2\x80\xA6");
                    const Input me = input();
                    return keys ? (me.key[bit] ? h_.key_name(me.key[bit]) : std::string("\xE2\x80\x94")) : button_name(me.button[bit]);
                };
                b.run = [this, bit, keys] { h_.capture(player, bit, keys); };
                b.enabled = [this, keys] { return keys || !h_.pad_name(input().pad - 1).empty(); };
                b.help = [this, keys] { return keys ? h_.T("Intro para cambiarla. Esc o esperar: dejarla igual", "Enter to change it. Esc or wait: keep it")
                                             : h_.pad_name(input().pad - 1).empty() ? h_.T("Conecta el mando para cambiarlos", "Connect the gamepad to change them") : h_.T("A para cambiarlo. Esc o esperar: dejarlo igual", "A to change it. Esc or wait: keep it"); };
                r.push_back(b);
            }
        };
        return p;
    }
public:
    void captured(int who, int bit, bool keys, int value) {   // value < 0: cancelado
        h_.capturing.clear();
        if (value >= 0) {
            const std::string mine = who ? "p2" : "p1", theirs = who ? "p1" : "p2";
            Input me = Input::parse(h_.get(mine), who);
            Input::swap(keys ? me.key : me.button, bit, value);
            set(mine, me.text());
            Input other = Input::parse(h_.get(theirs), 1 - who);
            if (keys && other.kb)
                for (int &k : other.key) if (k == value) { k = 0, set(theirs, other.text()); break; }
        }
        menu.dirty = true;
    }
private:
    Page &cheats(Page &p) {
        p.title = "IronCheats";
        p.build = [this](std::vector<Row> &r) {
            const auto on = [this] { return h_.on("cheats"); };
            const auto guard = say("Con trucos activos la partida no se guarda en la tarjeta", "With cheats on, progress is not saved to the card");
            r.push_back(title(h_.T("SE APLICA AL REINICIAR EL JUEGO", "APPLIES WHEN THE GAME RESTARTS")));
            r.push_back(toggle("cheats", h_.T("Usar trucos", "Use cheats"), guard));
            r.push_back(toggle("life1", h_.T("Vida infinita jugador 1", "Infinite health player 1"), {}, on));
            r.push_back(toggle("life2", h_.T("Vida infinita jugador 2", "Infinite health player 2"), {}, on));
            const auto hits = [this] { return h_.on("cheats") && !h_.on("life2"); };
            r.push_back(toggle("ko", h_.T("KO de un golpe", "One-hit KO"), say("Golpes del jugador 1. No act\xC3\xBA" "a con vida infinita en el jugador 2", "Player 1's hits. Not with infinite health on player 2"), hits));
            r.push_back(choice("damage", h_.T("Da\xC3\xB1o del jugador 1", "Player 1 damage"), {"1", "2", "3", "5", "10"}, [](const std::string &v) { return "x" + v; }, {}, [this, hits] { return hits() && !h_.on("ko"); }));
            r.push_back(toggle("characters", h_.T("Todos los personajes", "All characters"), {}, on));
            r.push_back(toggle("bowl", "Tekken Bowl", {}, on));
            r.push_back(toggle("videos", h_.T("Todos los v\xC3\xAD" "deos", "All videos"), {}, on));
        };
        return p;
    }
    Page &confirm(Page &p, const std::string &id) {
        const int code = id == "ask:restart" ? 40 : id == "ask:launcher" ? 41 : 0;
        p.dialog = true;
        p.title = code == 40 ? h_.T("\xC2\xBFReiniciar el juego?", "Restart the game?") : code == 41 ? h_.T("\xC2\xBFVolver al launcher?", "Back to the launcher?") : h_.T("\xC2\xBFSalir del juego?", "Exit the game?");
        p.note = h_.T("El combate en curso se pierde. Tu partida guardada se conserva.", "The current fight is lost. Your saved game is kept.");
        if (code == 40 && pending()) p.note = h_.T("Se aplicar\xC3\xA1n los cambios. El combate en curso se pierde; tu partida guardada se conserva.", "Your changes will apply. The current fight is lost; your saved game is kept.");
        p.build = [this, code](std::vector<Row> &r) {
            Row no, yes;
            no.id = "no", no.label = h_.T("Seguir jugando", "Keep playing"), no.run = [this] { menu.back(); };
            yes.id = "yes", yes.label = code == 40 ? h_.T("Reiniciar", "Restart") : code == 41 ? h_.T("Volver al launcher", "Back to launcher") : h_.T("Salir", "Exit"), yes.danger = true, yes.run = [this, code] { h_.end(code); };
            r.push_back(no), r.push_back(yes);
        };
        return p;
    }
};
}
