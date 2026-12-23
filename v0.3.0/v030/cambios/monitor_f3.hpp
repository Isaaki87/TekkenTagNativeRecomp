// SPDX-License-Identifier: MIT
// ACABADO DE HIERRO F1: monitor de rendimiento del jugador. Ventana propia, transparente al raton y sin foco, en su propio hilo;
// el hilo grafico solo le deja un resumen por segundo. Desactivado no crea ni hilo ni ventana.
//   PS2_MONITOR=basico|avanzado   PS2_MONITOR_LANG=es|en
#pragma once
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

namespace monitor_f1 {
struct Datos { double fps = 0, velocidad = 0, cuadro = 0, cuadro_max = 0, gpu_ms = 0, cpu = 0, ee = 0, vu = 0, gs = 0, ram = 0, audio = 0; };
inline std::atomic<int> g_nivel{0};
inline std::atomic<bool> g_tapar{false};   // IronMenu abierto
inline bool g_es = false, g_gpu = true;
inline int nivel() {
    return g_nivel.load(std::memory_order_relaxed);
}
inline int inicial() {
    const int n = [] { const char *e = std::getenv("PS2_MONITOR"); return !e ? 0 : !std::strcmp(e, "basico") ? 1 : !std::strcmp(e, "avanzado") ? 2 : 0; }();
    return n;
}
inline std::mutex g_m;
inline std::wstring g_text;
inline std::atomic<bool> g_dirty{false}, g_stop{false};
inline std::thread g_thread;
inline HWND g_game = nullptr;

inline std::wstring wide(const std::string &s) {
    std::wstring w(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
    return w;
}
inline LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        RECT r;
        GetClientRect(w, &r);
        HBRUSH back = CreateSolidBrush(RGB(16, 16, 20));
        FillRect(dc, &r, back);
        DeleteObject(back);
        RECT line{0, 0, std::max<LONG>(2, r.bottom / 60), r.bottom};
        HBRUSH red = CreateSolidBrush(RGB(191, 32, 51));
        FillRect(dc, &line, red);
        DeleteObject(red);
        std::wstring t;
        { const std::lock_guard<std::mutex> l(g_m); t = g_text; }
        const HGDIOBJ old = SelectObject(dc, reinterpret_cast<HFONT>(GetWindowLongPtrW(w, GWLP_USERDATA)));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(240, 240, 240));
        TEXTMETRICW tm;
        GetTextMetricsW(dc, &tm);
        InflateRect(&r, -tm.tmHeight / 2, -tm.tmHeight / 3);
        DrawTextW(dc, t.c_str(), static_cast<int>(t.size()), &r, DT_LEFT | DT_TOP | DT_NOPREFIX);
        SelectObject(dc, old);
        EndPaint(w, &ps);
        return 0;
    }
    return DefWindowProcW(w, m, a, b);
}
inline void hilo() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    using Fn = DPI_AWARENESS_CONTEXT(WINAPI *)(DPI_AWARENESS_CONTEXT);  // mismas unidades que la ventana del juego
    if (auto f = reinterpret_cast<Fn>(reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext"))))
        if (auto g = reinterpret_cast<DPI_AWARENESS_CONTEXT(WINAPI *)(HWND)>(reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetWindowDpiAwarenessContext")))) f(g(g_game));
    WNDCLASSEXW c{};
    c.cbSize = sizeof c, c.lpfnWndProc = proc, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"TTNRMonitor";
    RegisterClassExW(&c);
    HWND w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TRANSPARENT, c.lpszClassName, L"TTNR monitor", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, c.hInstance, nullptr);
    if (!w) return;
    SetLayeredWindowAttributes(w, 0, 215, LWA_ALPHA);
    HFONT font = nullptr;
    int px = 0;
    bool shown = false;
    RECT last{};
    while (!g_stop.load()) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        RECT r{};
        POINT at{0, 0};
        const bool want = !g_tapar.load() && GetForegroundWindow() == g_game && !IsIconic(g_game) && GetClientRect(g_game, &r) && ClientToScreen(g_game, &at);
        const bool fresh = g_dirty.exchange(false);
        if (want) {
            const int size = std::max(13, static_cast<int>(r.bottom) / 45);
            if (size != px) {
                HFONT f = CreateFontW(-size, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
                SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(f));
                if (font) DeleteObject(font);
                font = f, px = size;
            }
            const RECT now{at.x, at.y, r.right, r.bottom};
            if (fresh || !shown || std::memcmp(&now, &last, sizeof now)) {
                std::wstring t;
                { const std::lock_guard<std::mutex> l(g_m); t = g_text; }
                if (!t.empty()) {
                    HDC dc = GetDC(w);
                    const HGDIOBJ old = SelectObject(dc, font);
                    RECT need{};
                    DrawTextW(dc, t.c_str(), static_cast<int>(t.size()), &need, DT_CALCRECT | DT_NOPREFIX);
                    TEXTMETRICW tm;
                    GetTextMetricsW(dc, &tm);
                    SelectObject(dc, old);
                    ReleaseDC(w, dc);
                    SetWindowPos(w, HWND_TOPMOST, at.x + px, at.y + px, need.right + tm.tmHeight + 2, need.bottom + tm.tmHeight * 2 / 3 + 2, SWP_NOACTIVATE | SWP_SHOWWINDOW);
                    InvalidateRect(w, nullptr, FALSE);
                    UpdateWindow(w);
                    shown = true, last = now;
                }
            }
        } else if (shown) ShowWindow(w, SW_HIDE), shown = false;
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 200, QS_ALLINPUT);
    }
    DestroyWindow(w);
    if (font) DeleteObject(font);
}
inline void empezar(HWND game) {
    if (!nivel() || g_thread.joinable()) return;
    g_game = game;
    g_thread = std::thread(hilo);
    std::fprintf(stderr, "[monitor] %s\n", nivel() == 2 ? "avanzado" : "basico");
}
inline void acabar() { g_stop = true; if (g_thread.joinable()) g_thread.join(); g_stop = false; }
inline void poner(int n, HWND game) {   // desde IronMenu
    if (n == nivel()) return;
    g_nivel = n;
    { const std::lock_guard<std::mutex> l(g_m); g_text.clear(); }
    if (n) empezar(game); else acabar();
}
inline void resumen(const Datos &d) {
    const bool es = g_es;
    static const std::string equipo = [] {
        const char *a = std::getenv("PS2_IRONGS_API"), *s = std::getenv("PS2_IRONGS_SCALE");
        const std::string api = !a ? "" : !std::strcmp(a, "d3d12") ? "DirectX 12" : !std::strcmp(a, "d3d11") ? "DirectX 11" : "Vulkan";
        return api + "  x" + (s ? s : "1") + "  " + (std::strstr(_pgmptr ? _pgmptr : "", "sse41") ? "SSE4.1" : "AVX2");
    }();
    char b[768];
    if (nivel() == 1) std::snprintf(b, sizeof b, "%.0f FPS", d.fps);
    else std::snprintf(b, sizeof b, es ? "%.1f FPS   velocidad %.0f %%\ncuadro  %5.1f ms   m\xC3\xA1x %5.1f ms\nGPU     %5.1f ms\nCPU     %5.0f %%\nEE %3.0f %%  VU1 %3.0f %%  GS %3.0f %%\nmemoria %5.0f MB\naudio   %5.0f ms\n%s"
                                       : "%.1f FPS   speed %.0f %%\nframe   %5.1f ms   max %5.1f ms\nGPU     %5.1f ms\nCPU     %5.0f %%\nEE %3.0f %%  VU1 %3.0f %%  GS %3.0f %%\nmemory  %5.0f MB\naudio   %5.0f ms\n%s",
                       d.fps, d.velocidad, d.cuadro, d.cuadro_max, d.gpu_ms, d.cpu, d.ee, d.vu, d.gs, d.ram, d.audio, equipo.c_str());
    std::string text = b;
    if (nivel() == 2 && !g_gpu)   // la GPU solo se mide si el monitor avanzado ya estaba elegido al arrancar
        if (const std::size_t at = text.find("\nGPU"); at != std::string::npos) text.erase(at, text.find('\n', at + 1) - at);
    { const std::lock_guard<std::mutex> l(g_m); g_text = wide(text); }
    g_dirty = true;
}
}
