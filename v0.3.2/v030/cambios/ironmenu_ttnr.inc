// ACABADO F3: IronMenu en la ventana del juego (se incluye dentro de window_f3.cpp, espacio anonimo).
// Hilo principal: menu, entradas y lo que toca a la imagen. Hilo del juego: solo gate(), una vez por cuadro; cerrado es leer un entero.
//   PS2_IRONMENU=<archivo de ajustes>   PS2_IRONMENU_LAUNCHER=<orden para volver a abrir el launcher>
}
namespace ps2::gs::igs { bool present(); bool gpu_timed(); void live_filter(int filter, int sharpness); bool live_vsync(bool on); }
namespace ps2::iop::sio2 { bool card_pending(); void flush_cards(); }
namespace {
int ganancia(int v);
namespace im {
constexpr int kPause = 1, kEnd = 2;
std::atomic<int> g_ask{0};               // lo que se pide al hilo del juego
std::atomic<bool> g_parked{false};       // el hilo del juego esta parado al final de un cuadro
std::mutex g_mutex;
std::condition_variable g_wake;
int g_code = 0;

ttnr_menu::Host g_host;
ttnr_menu::Pages g_pages{g_host};
std::unique_ptr<ironmenu::Overlay> g_overlay;
bool g_menu = false, g_started = false;
int g_redraw = 0;                        // cuadros que hay que volver a mostrar con el juego parado
std::wstring g_file, g_launcher;
std::uint64_t g_opened = 0, g_end_asked = 0;

// ---- hilo del juego ----
void gate() {
    const int ask = g_ask.load(std::memory_order_acquire);
    if (!ask) return;
    if (ask & kPause) {
        const std::uint64_t t = SDL_GetPerformanceCounter();
        if (g_audio) SDL_PauseAudioDevice(g_audio, 1);
        std::unique_lock<std::mutex> l(g_mutex);
        g_parked = true;
        g_wake.wait(l, [] { return !(g_ask.load() & kPause); });
        g_parked = false;
        g_parado.fetch_add(SDL_GetPerformanceCounter() - t);
        g_medir_de_nuevo = true;
        if (g_audio && !(g_ask.load() & kEnd)) SDL_PauseAudioDevice(g_audio, 0);
    }
    if (g_ask.load() & kEnd) {           // una partida recien guardada se termina de escribir (en silencio) antes de cerrar
        static int waited = 0;
        if (g_audio) { SDL_PauseAudioDevice(g_audio, 1); SDL_ClearQueuedAudio(g_audio); }
        if (ps2::iop::sio2::card_pending() && ++waited < 600) return;
        if (waited) std::fprintf(stderr, "[ironmenu] partida escrita antes de cerrar (%d cuadros)\n", waited);
        ps2::halt("window closed");
    }
}
bool ending() { return g_ask.load(std::memory_order_relaxed) & kEnd; }

// ---- hilo principal ----
HWND hwnd() {
    SDL_SysWMinfo i;
    SDL_VERSION(&i.version);
    return SDL_GetWindowWMInfo(g_window, &i) ? i.info.win.window : nullptr;
}
void save() {
    if (g_file.empty()) return;
    const std::wstring tmp = g_file + L".tmp";
    FILE *f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return;
    for (const auto &[k, v] : g_host.v) if (k != "lang" && k != "relaunch") std::fprintf(f, "%s=%s\n", k.c_str(), v.c_str());
    std::fprintf(f, "changed=1\n");
    const bool ok = !std::ferror(f);
    if (std::fclose(f) == 0 && ok) MoveFileExW(tmp.c_str(), g_file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
void read_players() {
    for (int p = 0; p < 2; ++p) {
        const ttnr_menu::Input i = ttnr_menu::Input::parse(g_host.get(p ? "p2" : "p1"), p);
        g_input[p].keyboard = i.kb, g_input[p].slot = i.pad - 1;
        std::copy(i.key.begin(), i.key.end(), g_input[p].key), std::copy(i.button.begin(), i.button.end(), g_input[p].button);
    }
}
void read_combo() {
    const std::string c = g_host.get("menupad");
    g_combo[0] = c == "l3r3" ? SDL_CONTROLLER_BUTTON_LEFTSTICK : c == "selectstart" ? SDL_CONTROLLER_BUTTON_BACK : -1;
    g_combo[1] = c == "l3r3" ? SDL_CONTROLLER_BUTTON_RIGHTSTICK : c == "selectstart" ? SDL_CONTROLLER_BUTTON_START : -1;
}
bool fullscreen() { return SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN; }
void screen_changed() { g_host.v["mode"] = fullscreen() ? "borderless" : "window"; if (g_menu) g_pages.menu.dirty = true; g_redraw = 3; }
bool g_dirty_file = false, g_vsync_ask = false;
void apply(const std::string &k) {
    g_dirty_file = true;
    if (k == "volume") g_ganancia.store(ganancia(g_host.num(k)));
    else if (k == "monitor") monitor_f1::poner(g_host.get(k) == "advanced" ? 2 : g_host.get(k) == "basic" ? 1 : 0, hwnd());
    else if (k == "filter" || k == "sharpness") ps2::gs::igs::live_filter(g_host.get("filter") == "bilinear" ? 0 : g_host.get("filter") == "lanczos" ? 1 : 2, g_host.num("sharpness")), g_redraw = 3;
    else if (k == "vsync") g_vsync_ask = true;     // cuando no quede trabajo grafico pendiente
    else if (k == "mode") {
        const bool full = g_host.get(k) == "borderless";
        if (full != fullscreen()) SDL_SetWindowFullscreen(g_window, full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        SDL_ShowCursor(SDL_ENABLE);
        g_redraw = 3;
    } else if (k == "p1" || k == "p2") read_players();
    else if (k == "stick") g_cruceta = g_host.on(k);
    else if (k == "rumble") g_vibrar = g_host.on(k);
    else if (k == "menupad") read_combo();
}
std::string key_name(int scan) {
    struct N { int k; const char *es, *en; };
    static constexpr N names[] = {{40, "Intro", "Enter"}, {42, "Retroceso", "Backspace"}, {43, "Tab", "Tab"}, {44, "Espacio", "Space"}, {57, "Bloq May\xC3\xBAs", "Caps Lock"}, {73, "Insert", "Insert"}, {74, "Inicio", "Home"}, {75, "Re P\xC3\xA1g", "Page Up"},
                                  {76, "Supr", "Delete"}, {77, "Fin", "End"}, {78, "Av P\xC3\xA1g", "Page Down"}, {79, "\xE2\x86\x92", "\xE2\x86\x92"}, {80, "\xE2\x86\x90", "\xE2\x86\x90"}, {81, "\xE2\x86\x93", "\xE2\x86\x93"}, {82, "\xE2\x86\x91", "\xE2\x86\x91"},
                                  {224, "Ctrl izq.", "Left Ctrl"}, {225, "May\xC3\xBAs izq.", "Left Shift"}, {228, "Ctrl der.", "Right Ctrl"}, {229, "May\xC3\xBAs der.", "Right Shift"}};
    for (const N &n : names) if (n.k == scan) return g_host.es ? n.es : n.en;
    return SDL_GetKeyName(SDL_GetKeyFromScancode(static_cast<SDL_Scancode>(scan)));
}
struct Capture { bool on = false, keys = false, released = false; int player = 0, bit = 0; std::uint64_t since = 0; } g_capture;
std::uint32_t g_before = 0;              // ordenes de mando ya pulsadas
std::uint64_t g_repeat = 0;
void captured(int value) { g_capture.on = false; g_before = ~0u; g_pages.captured(g_capture.player, g_capture.bit, g_capture.keys, value); }

void open() {
    if (g_menu || ending() || !g_started) return;
    g_menu = true;
    g_opened = SDL_GetPerformanceCounter();
    g_ask |= kPause;
    monitor_f1::g_tapar = true;
    SDL_ShowCursor(SDL_ENABLE);
    g_host.v["mode"] = fullscreen() ? "borderless" : "window";
    g_pages.menu = {};
    g_pages.open();
    g_capture.on = false, g_host.capturing.clear();
    g_before = ~0u;                      // los botones que ya estaban pulsados no cuentan hasta soltarlos
    g_overlay = std::make_unique<ironmenu::Overlay>(hwnd());
    std::fprintf(stderr, "[ironmenu] abierto, cuadro %llu\n", static_cast<unsigned long long>(ps2::frame_count()));
}
void close(bool resume) {
    if (!g_menu) return;
    g_menu = false;
    g_overlay.reset();
    g_pages.menu = {};
    if (g_dirty_file) save(), g_dirty_file = false;
    monitor_f1::g_tapar = false;
    SDL_ShowCursor(fullscreen() ? SDL_DISABLE : SDL_ENABLE);
    for (int p = 0; p < 2; ++p) g_retenido[p] = 0xFFFF, g_eje_retenido[p] = true;
    if (resume) poll_port(0), poll_port(1);   // el juego despierta ya con las entradas limpias
    { const std::lock_guard<std::mutex> l(g_mutex); g_ask &= ~kPause; }
    g_wake.notify_all();
    std::fprintf(stderr, "[ironmenu] cerrado, cuadro %llu, %.0f ms\n", static_cast<unsigned long long>(ps2::frame_count()), static_cast<double>(SDL_GetPerformanceCounter() - g_opened) * 1e3 / static_cast<double>(SDL_GetPerformanceFrequency()));
}
void end(int code) {
    if (ending()) { ps2::halt("window closed"); g_ask &= ~kPause; g_wake.notify_all(); return; }   // segunda vez: sin esperar
    g_code = code;
    g_end_asked = SDL_GetPerformanceCounter();
    g_ask |= kEnd;
    std::fprintf(stderr, "[ironmenu] cierre pedido %d\n", code);
    close(false);
}

bool typed(SDL_Scancode k, bool repeat) {   // true: era del menu
    using O = ironmenu::Order;
    if (g_capture.on) {
        if (repeat) return true;
        if (k == SDL_SCANCODE_ESCAPE) captured(-1);
        else if (g_capture.keys && ttnr_menu::Input::known(k)) captured(k);
        return true;
    }
    if (k == SDL_SCANCODE_F11 || k == SDL_SCANCODE_F9) return k == SDL_SCANCODE_F9;
    ironmenu::Menu &m = g_pages.menu;
    if (k == SDL_SCANCODE_UP) m.order(O::up);
    else if (k == SDL_SCANCODE_DOWN) m.order(O::down);
    else if (k == SDL_SCANCODE_LEFT) m.order(O::left);
    else if (k == SDL_SCANCODE_RIGHT) m.order(O::right);
    else if (!repeat && (k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER || k == SDL_SCANCODE_SPACE)) m.order(O::accept);
    else if (!repeat && (k == SDL_SCANCODE_ESCAPE || k == SDL_SCANCODE_BACKSPACE)) m.order(O::back);
    return true;
}
// Al cambiar de tamano, la ventana queda bajo un raton quieto y Windows avisa de un movimiento que no existe: solo cuenta si el puntero se ha movido.
int g_mouse[2] = {};
bool moved() {
    int x = 0, y = 0;
    SDL_GetGlobalMouseState(&x, &y);
    const bool r = x != g_mouse[0] || y != g_mouse[1];
    g_mouse[0] = x, g_mouse[1] = y;
    return r;
}
bool event(const SDL_Event &e) {
    if (!g_started) return false;
    if (!g_menu) {
        if (e.type != SDL_KEYDOWN || e.key.keysym.scancode != SDL_SCANCODE_ESCAPE) return false;
        if (!e.key.repeat) open(), moved();
        return true;
    }
    switch (e.type) {
    case SDL_KEYDOWN: return typed(e.key.keysym.scancode, e.key.repeat != 0);
    case SDL_MOUSEMOTION:
#if defined(F2_VPAD_TEST) && F2_VPAD_TEST
        if (e.motion.which == 77) { g_pages.menu.hover(e.motion.x, e.motion.y); return true; }   // raton del guion
        { const bool real = moved(); std::fprintf(stderr, "[guion] raton %s\n", real ? "real, ignorado en el banco" : "quieto: aviso falso descartado"); return true; }
#endif
        if (moved() && !g_capture.on) g_pages.menu.hover(e.motion.x, e.motion.y); return true;
    case SDL_MOUSEBUTTONDOWN:
        if (g_capture.on) captured(-1);
        else if (e.button.button == SDL_BUTTON_LEFT) g_pages.menu.click(e.button.x, e.button.y);
        else if (e.button.button == SDL_BUTTON_RIGHT) g_pages.menu.back();
        return true;
    case SDL_MOUSEWHEEL: if (!g_capture.on && e.wheel.y) g_pages.menu.wheel(e.wheel.y); return true;
    case SDL_WINDOWEVENT: if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e.window.event == SDL_WINDOWEVENT_EXPOSED || e.window.event == SDL_WINDOWEVENT_RESTORED) g_redraw = 3; return false;
    default: return false;
    }
}
// Cualquiera de los dos mandos mueve el menu. Botones fisicos: cruceta o joystick izquierdo, A acepta, B vuelve.
std::uint32_t pad_orders() {
    std::uint32_t r = 0;
    for (SDL_GameController *p : g_pads) {
        if (!p) continue;
        const int x = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX), y = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY);
        const auto b = [p](SDL_GameControllerButton n) { return SDL_GameControllerGetButton(p, n) != 0; };
        const bool stick = std::max(std::abs(x), std::abs(y)) > 18000, across = std::abs(x) > std::abs(y);
        r |= (b(SDL_CONTROLLER_BUTTON_DPAD_UP) || (stick && !across && y < 0)) << 0 | (b(SDL_CONTROLLER_BUTTON_DPAD_DOWN) || (stick && !across && y > 0)) << 1 | (b(SDL_CONTROLLER_BUTTON_DPAD_LEFT) || (stick && across && x < 0)) << 2 |
             (b(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || (stick && across && x > 0)) << 3 | b(SDL_CONTROLLER_BUTTON_A) << 4 | b(SDL_CONTROLLER_BUTTON_B) << 5;
    }
    return r;
}
int pressed_button(int slot) {
    SDL_GameController *p = slot >= 0 && slot < 2 ? g_pads[slot] : nullptr;
    if (!p) return -1;
    for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b) if (b != SDL_CONTROLLER_BUTTON_GUIDE && SDL_GameControllerGetButton(p, static_cast<SDL_GameControllerButton>(b))) return b;
    if (SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) return kTriggerLeft;
    if (SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) return kTriggerRight;
    return -1;
}
void step() {
#if defined(F2_VPAD_TEST) && F2_VPAD_TEST
    void test_step();
    test_step();
#endif
    if (!g_started) return;
    const std::uint64_t now = SDL_GetPerformanceCounter(), ms = SDL_GetPerformanceFrequency() / 1000;
    if (ending()) { if (now - g_end_asked > 12000 * ms) ps2::halt("window closed"); return; }
    if (!g_menu) {
        static std::uint64_t held = 0;
        if (g_combo[0] < 0 || !(combo(g_pads[0]) || combo(g_pads[1]))) { held = 0; return; }
        if (!held) held = now;
        else if (now - held > 500 * ms) held = 0, open(), moved();
        return;
    }
    if (g_capture.on) {
        const int b = g_capture.keys ? -1 : pressed_button(g_input[g_capture.player].slot);
        if (!g_capture.keys && b < 0) g_capture.released = true;
        if (now - g_capture.since > 8000 * ms) captured(-1);
        else if (b >= 0 && g_capture.released) captured(b);
    } else {
        using O = ironmenu::Order;
        static constexpr O order[] = {O::up, O::down, O::left, O::right, O::accept, O::back};
        const std::uint32_t is = pad_orders(), fresh = is & ~g_before;
        const bool again = (is & g_before & 15u) && g_before != ~0u && now > g_repeat;
        if (fresh || again) {
            g_repeat = now + (fresh ? 400 : 110) * ms;
            for (int i = 0; i < 6 && g_menu; ++i) if (((fresh ? fresh : is & 15u) >> i) & 1u) { g_pages.menu.order(order[i]); break; }
        }
        g_before = g_capture.on || g_before == ~0u ? (is ? ~0u : 0u) : is;
    }
    if (g_menu && g_pages.menu.closed) close(true);
    if (g_menu) g_overlay->update(g_pages.menu);
}
// Con el juego parado y sin trabajo grafico pendiente.
void idle() {
    if (!g_menu || !g_parked.load() || !g_gpu_present) return;
    if (g_vsync_ask) {
        g_vsync_ask = false, g_redraw = 3;
        const bool ok = ps2::gs::igs::live_vsync(g_host.on("vsync"));
        std::fprintf(stderr, "[ironmenu] vsync %d %s\n", g_host.on("vsync") ? 1 : 0, ok ? "aplicado" : "NO aplicado");
        if (!ok) g_host.v["vsync"] = g_host.on("vsync") ? "0" : "1", g_pages.menu.dirty = true;
    }
    if (g_redraw > 0) --g_redraw, ps2::gs::igs::present();
}
std::wstring wide_env(const wchar_t *n) {
    std::wstring s(32768, L'\0');
    s.resize(GetEnvironmentVariableW(n, s.data(), static_cast<DWORD>(s.size())));
    return s;
}
void start() {
    if (!std::getenv("PS2_GS") || std::strcmp(std::getenv("PS2_GS"), "irongs")) return;
    auto &v = g_host.v;
    const auto e = [](const char *n, const char *d) { const char *s = std::getenv(n); return std::string(s && *s ? s : d); };
    const std::string scale = e("PS2_IRONGS_SCALE", "1"), mon = e("PS2_MONITOR", "");
    v = {{"volume", e("PS2_VOLUME", "100")}, {"monitor", mon == "avanzado" ? "advanced" : mon == "basico" ? "basic" : "off"}, {"filter", e("PS2_SCALE_FILTER", "fsr")}, {"sharpness", "0"}, {"vsync", e("PS2_VSYNC", "1")},
         {"quality", scale == "2" ? "alta" : scale == "1" ? "ahorro" : "equilibrada"}, {"backend", e("PS2_IRONGS_API", "d3d12")}, {"p1", e("PS2_INPUT_P1", "")}, {"p2", e("PS2_INPUT_P2", "")}, {"stick", g_cruceta ? "1" : "0"}, {"rumble", g_vibrar ? "1" : "0"},
         {"menupad", "l3r3"}, {"cheats", "0"}, {"life1", "0"}, {"life2", "0"}, {"ko", "0"}, {"damage", "1"}, {"characters", "0"}, {"bowl", "0"}, {"videos", "0"}, {"lang", e("PS2_MONITOR_LANG", "en")}, {"relaunch", "0"}};
    if (const char *s = std::getenv("PS2_FSR_SHARPNESS")) v["sharpness"] = std::to_string(std::clamp(static_cast<int>(std::lround(100.0 - 50.0 * std::atof(s))), 0, 100));
    g_file = wide_env(L"PS2_IRONMENU"), g_launcher = wide_env(L"PS2_IRONMENU_LAUNCHER");
    if (!g_file.empty())
        if (FILE *f = _wfopen(g_file.c_str(), L"rb")) {
            char line[2048];
            while (std::fgets(line, sizeof line, f)) {
                line[std::strcspn(line, "\r\n")] = 0;
                if (char *q = std::strchr(line, '=')) { *q = 0; if (v.count(line)) v[line] = q + 1; }
            }
            std::fclose(f);
        }
    g_host.start = v;
    g_host.es = v["lang"] == "es", g_host.relaunch = v["relaunch"] == "1", g_host.gpu_timed = ps2::gs::igs::gpu_timed();
    monitor_f1::g_es = g_host.es, monitor_f1::g_gpu = g_host.gpu_timed;
    g_host.apply = apply, g_host.resume = [] { close(true); }, g_host.end = end, g_host.key_name = key_name;
    g_host.pad_name = [](int n) { const char *s = n >= 0 && n < 2 && g_pads[n] ? SDL_GameControllerName(g_pads[n]) : nullptr; return std::string(s ? s : n >= 0 && n < 2 && g_pads[n] ? "Gamepad" : ""); };
    g_host.capture = [](int player, int bit, bool keys) { g_capture = {true, keys, false, player, bit, SDL_GetPerformanceCounter()}; g_host.capturing = (keys ? "k" : "b") + std::to_string(bit); };
    read_combo();
    g_started = true;
}
void finish() { g_overlay.reset(); }
void relaunch() {   // lo ultimo antes de terminar: el launcher espera a que este proceso acabe y sigue el
    if ((g_code != 40 && g_code != 41) || g_launcher.empty()) return;
    std::wstring c = g_launcher + (g_code == 40 ? L" --ironmenu-restart " : L" --ironmenu-return ") + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, c.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { std::fprintf(stderr, "[ironmenu] no se pudo abrir el launcher: %lu\n", GetLastError()); return; }
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
}
#if defined(F2_VPAD_TEST) && F2_VPAD_TEST
// Solo banco: PS2_TEST_MENU=<guion>, una orden por linea, en el hilo principal. Teclado y raton entran como mensajes de Windows.
//   frame N | wait ms | key scan 0|1 | pad boton 0|1 | axis n valor | mouse x y | click x y | wheel n | dump archivo.bmp | show archivo.bmp | quit
void bmp(const char *path, const std::uint32_t *px, int w, int h) {
    BITMAPFILEHEADER f{}; BITMAPINFOHEADER i{};
    i.biSize = sizeof i, i.biWidth = w, i.biHeight = -h, i.biPlanes = 1, i.biBitCount = 32;
    f.bfType = 0x4D42, f.bfOffBits = sizeof f + sizeof i, f.bfSize = f.bfOffBits + w * h * 4;
    if (FILE *o = std::fopen(path, "wb")) { std::fwrite(&f, sizeof f, 1, o); std::fwrite(&i, sizeof i, 1, o); std::fwrite(px, 4, static_cast<std::size_t>(w) * h, o); std::fclose(o); }
}
void test_step() {
    static FILE *f = [] { const char *p = std::getenv("PS2_TEST_MENU"); return p ? std::fopen(p, "r") : nullptr; }();
    static std::uint64_t until = 0, frame = 0;
    if (!f) return;
    const std::uint64_t now = SDL_GetPerformanceCounter();
    if (now < until || ps2::frame_count() < frame) return;
    char line[512], a[256] = "";
    if (!std::fgets(line, sizeof line, f)) { std::fclose(f); f = nullptr; return; }
    char op[32] = "";
    int x = 0, y = 0;
    std::sscanf(line, "%31s %255s", op, a);
    std::sscanf(line, "%*s %d %d", &x, &y);
    const std::string o = op;
    const HWND w = hwnd();
    if (o == "frame") frame = static_cast<std::uint64_t>(x);
    else if (o == "wait") until = now + static_cast<std::uint64_t>(x) * SDL_GetPerformanceFrequency() / 1000;
    else if (o == "key") { const bool ext = x >= 73 && x <= 82; static const std::map<int, int> hw{{41, 1}, {40, 28}, {44, 57}, {82, 72}, {81, 80}, {80, 75}, {79, 77}, {20, 16}, {26, 17}, {8, 18}, {22, 31}, {27, 45}, {68, 87}, {42, 14}, {7, 32}, {29, 44}};
        const int s = hw.at(x); const LPARAM l = 1 | (s << 16) | (ext ? 1 << 24 : 0) | (y ? 0 : static_cast<LPARAM>(0xC0000000u)); SendMessageW(w, y ? WM_KEYDOWN : WM_KEYUP, MapVirtualKeyW(s | (ext ? 0xE000 : 0), MAPVK_VSC_TO_VK_EX), l); }
    else if (o == "pad") { if (g_vpad) SDL_JoystickSetVirtualButton(g_vpad, x, static_cast<Uint8>(y)); }
    else if (o == "axis") { if (g_vpad) SDL_JoystickSetVirtualAxis(g_vpad, x, static_cast<Sint16>(y)); }
    else if (o == "mouse" || o == "click") {
        SDL_Event e{}; e.type = SDL_MOUSEMOTION, e.motion.x = x, e.motion.y = y, e.motion.which = 77; SDL_PushEvent(&e);
        if (o == "click") e = {}, e.type = SDL_MOUSEBUTTONDOWN, e.button.button = SDL_BUTTON_LEFT, e.button.x = x, e.button.y = y, SDL_PushEvent(&e);
    } else if (o == "wheel") { SDL_Event e{}; e.type = SDL_MOUSEWHEEL, e.wheel.y = x; SDL_PushEvent(&e); }
    else if (o == "quit") { SDL_Event e{}; e.type = SDL_QUIT; SDL_PushEvent(&e); }
    else if (o == "dump" && g_menu) { ironmenu::Canvas c; int cw, ch; SDL_GetWindowSizeInPixels(g_window, &cw, &ch); if (c.size(cw, ch)) g_pages.menu.draw(c.px, cw, ch, c.dc), bmp(a, c.px, cw, ch), g_pages.menu.dirty = true; }
    else if (o == "show") {
        ironmenu::Canvas c; RECT r; GetClientRect(w, &r);
        if (c.size(r.right, r.bottom)) { PrintWindow(w, c.dc, 3); GdiFlush(); bmp(a, c.px, r.right, r.bottom); }
    }
    std::fprintf(stderr, "[guion] cuadro %llu %s %s | menu %d parado %d pagina %s fila %s | v%s f%s n%s %s s%s\n", static_cast<unsigned long long>(ps2::frame_count()), op, a, g_menu, g_parked.load() ? 1 : 0, g_menu ? g_pages.menu.where().c_str() : "-",
                 g_menu ? g_pages.menu.selected().c_str() : "-", g_host.get("volume").c_str(), g_host.get("filter").c_str(), g_host.get("sharpness").c_str(), g_host.get("mode").c_str(), g_host.get("vsync").c_str());
}
#endif
}
