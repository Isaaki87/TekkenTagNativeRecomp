// SPDX-License-Identifier: MIT
// IronMenu: menu dentro del juego, reutilizable. No conoce el juego, SDL ni la API grafica: quien lo usa declara paginas y filas,
// le pasa ordenes (arriba, aceptar, raton...) y el dibuja con GDI en una ventana propia por encima. Cerrado no existe nada:
// ni ventana, ni hilo, ni memoria de imagen.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ironmenu {
enum class Order { up, down, left, right, accept, back };
using Text = std::function<std::string()>;  // UTF-8

struct Row {
    std::string id;
    std::string label;
    Text value;                        // vacio: sin valor
    Text help;                         // linea de ayuda de la fila elegida
    std::function<void(int)> change;   // izquierda -1, derecha +1
    std::function<void()> run;         // aceptar
    std::function<bool()> enabled;     // sin el: siempre
    bool heading = false;              // titulo de grupo: no se elige
    bool danger = false;
};
struct Page {
    std::string id, title, note;       // note: texto bajo el titulo (confirmaciones)
    std::function<void(std::vector<Row> &)> build;
    bool dialog = false;
};

class Menu {
public:
    std::function<Page(const std::string &)> page;   // la da el juego
    std::string hints, brand = "IRONMENU";
    bool closed = false, dirty = true;

    void open(const std::string &id) { stack_.push_back({id, 0, 0}); load(true); }
    void back() { if (stack_.size() <= 1) { closed = true; return; } stack_.pop_back(); load(false); }
    void home() { while (stack_.size() > 1) stack_.pop_back(); load(false); }
    void reload() { load(false); }
    const std::string &where() const { return stack_.back().id; }
    const std::string &selected() const { static const std::string none; return at() < 0 ? none : rows_[at()].id; }
    const Page &current() const { return page_; }
    const std::vector<Row> &rows() const { return rows_; }
    static bool can(const Row &r) { return !r.heading && (!r.enabled || r.enabled()); }

    void order(Order o) {
        dirty = true;
        if (o == Order::back) return back();
        if (at() < 0) return;
        if (o == Order::up || o == Order::down) return move(o == Order::up ? -1 : 1);
        const Row r = rows_[at()];       // copia: la accion puede cambiar de pagina
        if (!can(r)) return;
        if (o == Order::accept) { if (r.run) r.run(); else if (r.change) r.change(1); }
        else if (r.change) r.change(o == Order::left ? -1 : 1);
    }
    void select(const std::string &id) { for (int i = 0; i < static_cast<int>(rows_.size()); ++i) if (rows_[i].id == id) stack_.back().at = i, dirty = true; }
    // raton, en pixeles del area dibujada
    void hover(int x, int y) { const int i = hit(x, y); if (i >= 0 && i != at() && !rows_[i].heading) stack_.back().at = i, dirty = true; }
    void click(int x, int y) {
        const int i = hit(x, y);
        if (i < 0 || rows_[i].heading) return;
        stack_.back().at = i, dirty = true;
        for (const Hit &h : hits_) if (h.row == i && h.side && inside(h.r, x, y)) return order(h.side < 0 ? Order::left : Order::right);
        order(Order::accept);
    }
    void wheel(int by) { dirty = true; move(by > 0 ? -1 : 1); }

    // Dibuja en una imagen BGRA de arriba abajo, con alfa premultiplicado.
    void draw(std::uint32_t *px, int w, int h, HDC dc) {
        dirty = false;
        hits_.clear();
        const int u = std::clamp(h / 27, 14, 64);                     // cuerpo del texto: legible a 7 pulgadas
        const int row = u * 9 / 5, pad = u;
        const int pw = std::min(w - u, page_.dialog ? u * 29 : u * 31);
        const int head = u * 5 / 2 + (page_.note.empty() ? 0 : u * 7 / 2), foot = u * 17 / 5;
        const int room = std::max(1, (h - u - head - foot) / row);
        const int n = static_cast<int>(rows_.size()), shown = std::min(n, room);
        Level &l = stack_.back();
        l.top = std::clamp(l.top, std::max(0, l.at - shown + 1), std::max(0, std::min(l.at, n - shown)));
        if (l.top > 0 && l.top == l.at && rows_[l.top - 1].heading) --l.top;
        const int ph = head + shown * row + foot;
        const RECT p{(w - pw) / 2, (h - ph) / 2, (w - pw) / 2 + pw, (h - ph) / 2 + ph};
        std::fill(px, px + static_cast<std::size_t>(w) * h, 0xA0000000u);
        fill(dc, p, RGB(18, 19, 25));
        Font big(u * 6 / 5, FW_BOLD), text(u, FW_NORMAL), bold(u, FW_SEMIBOLD), minor(u * 3 / 4, FW_NORMAL), tiny(u * 2 / 3, FW_SEMIBOLD);
        SetBkMode(dc, TRANSPARENT);
        RECT t{p.left + pad, p.top + u * 3 / 5, p.right - pad, p.top + u * 5 / 2};
        put(dc, big, page_.title, t, RGB(255, 255, 255), DT_LEFT);
        put(dc, tiny, brand, t, RGB(232, 74, 95), DT_RIGHT);
        if (!page_.note.empty()) { RECT q{t.left, p.top + u * 5 / 2, t.right, p.top + head}; put(dc, text, page_.note, q, RGB(214, 214, 222), DT_LEFT | DT_WORDBREAK, false); }
        for (int k = 0; k < shown; ++k) {
            const int i = l.top + k;
            const Row &r = rows_[i];
            RECT b{p.left + pad / 2, p.top + head + k * row, p.right - pad / 2, p.top + head + (k + 1) * row - std::max(2, u / 8)};
            if (r.heading) { RECT q = b; q.left += pad / 2; put(dc, tiny, r.label, q, RGB(232, 74, 95), DT_LEFT); continue; }
            const bool me = i == l.at, on = can(r);
            fill(dc, b, me ? RGB(191, 32, 51) : RGB(28, 29, 37));
            hits_.push_back({b, i, 0});
            const COLORREF ink = on ? RGB(255, 255, 255) : me ? RGB(226, 160, 168) : RGB(112, 113, 124);
            RECT q{b.left + pad / 2, b.top, b.right - pad / 2, b.bottom};
            const int split = b.left + (b.right - b.left) * 11 / 20;
            if (r.value) {
                RECT v{split, b.top, b.right - pad / 2, b.bottom};
                if (r.change) {
                    RECT a{split, b.top, split + u * 3 / 2, b.bottom}, z{b.right - u * 3 / 2 - pad / 4, b.top, b.right - pad / 4, b.bottom};
                    put(dc, minor, "\xE2\x97\x80", a, ink, DT_CENTER), put(dc, minor, "\xE2\x96\xB6", z, ink, DT_CENTER);
                    hits_.push_back({a, i, -1}), hits_.push_back({z, i, 1});
                    v.left = a.right, v.right = z.left;
                }
                put(dc, bold, r.value(), v, ink, r.change ? DT_CENTER : DT_RIGHT);
                q.right = split;
            }
            put(dc, me ? bold : text, r.label, q, ink, DT_LEFT);
        }
        if (n > shown) {   // barra de posicion
            const int y0 = p.top + head, len = shown * row, size = std::max(u, len * shown / n);
            fill(dc, {p.right - u / 4, y0 + (len - size) * l.top / std::max(1, n - shown), p.right - u / 10, y0 + (len - size) * l.top / std::max(1, n - shown) + size}, RGB(90, 91, 102));
        }
        RECT q{p.left + pad, p.bottom - foot + u / 3, p.right - pad, p.bottom - u * 5 / 4};
        if (at() >= 0 && rows_[at()].help) put(dc, minor, rows_[at()].help(), q, RGB(185, 186, 195), DT_LEFT | DT_WORDBREAK, false);
        q = {p.left + pad, p.bottom - u * 5 / 4, p.right - pad, p.bottom - u / 4};
        put(dc, tiny, hints, q, RGB(133, 134, 143), DT_LEFT);
        GdiFlush();
        for (int y = p.top; y < p.bottom; ++y) for (int x = p.left; x < p.right; ++x) px[static_cast<std::size_t>(y) * w + x] |= 0xFF000000u;
    }
    bool overflow = false;   // pruebas: algun texto no cabia en su sitio
private:
    struct Level { std::string id; int at, top; };
    struct Hit { RECT r; int row, side; };
    struct Font {
        HFONT f;
        Font(int px, int weight) : f(CreateFontW(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI")) {}
        ~Font() { DeleteObject(f); }
        Font(const Font &) = delete;
    };
    std::vector<Level> stack_;
    std::vector<Row> rows_;
    std::vector<Hit> hits_;
    Page page_;

    int at() const { return stack_.empty() || rows_.empty() ? -1 : stack_.back().at; }
    static bool inside(const RECT &r, int x, int y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
    int hit(int x, int y) const { for (const Hit &h : hits_) if (!h.side && inside(h.r, x, y)) return h.row; return -1; }
    void load(bool first) {
        dirty = true;
        page_ = page(stack_.back().id);
        rows_.clear();
        page_.build(rows_);
        Level &l = stack_.back();
        l.at = std::clamp(l.at, 0, std::max(0, static_cast<int>(rows_.size()) - 1));
        if (!rows_.empty() && (first || rows_[l.at].heading)) while (rows_[l.at].heading && l.at + 1 < static_cast<int>(rows_.size())) ++l.at;
    }
    void move(int by) {
        const int n = static_cast<int>(rows_.size());
        int i = at();
        if (i < 0) return;
        do i = (i + by + n) % n; while (rows_[i].heading);
        stack_.back().at = i;
    }
    static void fill(HDC dc, const RECT &r, COLORREF c) { SetDCBrushColor(dc, c); FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH))); }
    void put(HDC dc, const Font &f, const std::string &s, RECT r, COLORREF c, UINT how, bool one = true) {
        std::wstring w(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0)), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
        const HGDIOBJ old = SelectObject(dc, f.f);
        SetTextColor(dc, c);
        RECT need{0, 0, r.right - r.left, 0};
        DrawTextW(dc, w.c_str(), static_cast<int>(w.size()), &need, (how & ~UINT(DT_CENTER | DT_RIGHT)) | DT_NOPREFIX | DT_CALCRECT | (one ? DT_SINGLELINE : 0));
        if (need.right > r.right - r.left || (!one && need.bottom > r.bottom - r.top)) overflow = true;
        DrawTextW(dc, w.c_str(), static_cast<int>(w.size()), &r, how | DT_NOPREFIX | DT_END_ELLIPSIS | (one ? DT_SINGLELINE | DT_VCENTER : 0));
        SelectObject(dc, old);
    }
};

// Imagen de trabajo; tambien sirve para dibujar sin ventana en las pruebas.
class Canvas {
public:
    ~Canvas() { free(); }
    bool size(int w, int h) {
        if (w == w_ && h == h_ && px) return true;
        free();
        BITMAPINFO i{};
        i.bmiHeader.biSize = sizeof i.bmiHeader, i.bmiHeader.biWidth = w, i.bmiHeader.biHeight = -h, i.bmiHeader.biPlanes = 1, i.bmiHeader.biBitCount = 32;
        dc = CreateCompatibleDC(nullptr);
        bmp_ = CreateDIBSection(dc, &i, DIB_RGB_COLORS, reinterpret_cast<void **>(&px), nullptr, 0);
        if (!bmp_) { free(); return false; }
        old_ = SelectObject(dc, bmp_);
        w_ = w, h_ = h;
        return true;
    }
    HDC dc = nullptr;
    std::uint32_t *px = nullptr;
private:
    void free() { if (dc) { if (old_) SelectObject(dc, old_); if (bmp_) DeleteObject(bmp_); DeleteDC(dc); } dc = nullptr, px = nullptr, bmp_ = nullptr, old_ = nullptr, w_ = h_ = 0; }
    HBITMAP bmp_ = nullptr;
    HGDIOBJ old_ = nullptr;
    int w_ = 0, h_ = 0;
};

// Ventana por encima del juego: no coge el foco y deja pasar el raton, asi que toda la entrada sigue llegando a la del juego.
class Overlay {
public:
    explicit Overlay(HWND game) : game_(game) {
        WNDCLASSEXW c{};
        c.cbSize = sizeof c, c.lpfnWndProc = DefWindowProcW, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"IronMenu";
        RegisterClassExW(&c);
        w_ = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TRANSPARENT, c.lpszClassName, L"IronMenu", WS_POPUP, 0, 0, 1, 1, game, nullptr, c.hInstance, nullptr);
    }
    ~Overlay() { if (w_) DestroyWindow(w_); }
    Overlay(const Overlay &) = delete;
    void update(Menu &m) {
        RECT r{};
        POINT at{0, 0};
        const bool can = w_ && !IsIconic(game_) && GetClientRect(game_, &r) && r.right > 0 && r.bottom > 0 && ClientToScreen(game_, &at);
        if (!can) { if (shown_) ShowWindow(w_, SW_HIDE), shown_ = false; return; }
        if (!m.dirty && shown_ && at.x == at_.x && at.y == at_.y && r.right == size_.cx && r.bottom == size_.cy) return;
        if (!canvas_.size(r.right, r.bottom)) return;
        m.draw(canvas_.px, r.right, r.bottom, canvas_.dc);
        POINT from{0, 0};
        SIZE s{r.right, r.bottom};
        BLENDFUNCTION mix{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(w_, nullptr, &at, &s, canvas_.dc, &from, 0, &mix, ULW_ALPHA);
        if (!shown_) ShowWindow(w_, SW_SHOWNOACTIVATE);
        shown_ = true, at_ = at, size_ = s;
    }
private:
    HWND game_, w_ = nullptr;
    Canvas canvas_;
    bool shown_ = false;
    POINT at_{};
    SIZE size_{};
};
}
