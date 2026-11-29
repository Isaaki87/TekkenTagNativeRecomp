#include "ps2/cost.hpp"
#include "window.hpp"

#include "ps2/system.hpp"
namespace ps2 { extern bool g_horplus; }
#include "ps2/state_request.hpp"
#include <string>

#include <SDL.h>
#include "icon_pixels.hpp"
#include <SDL_syswm.h>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <SDL_metal.h>
#include <mach/mach.h>
#endif

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>
#if defined(PS2_DIAG_ASYNC_LOG) && PS2_DIAG_ASYNC_LOG
#include "diag_async_log.hpp"
namespace { ps2diag::AsyncLog g_diag_log; }
#endif

namespace {

enum Button : std::uint16_t {
    kSelect = 1u << 0, kL3 = 1u << 1, kR3 = 1u << 2, kStart = 1u << 3,
    kUp = 1u << 4, kRight = 1u << 5, kDown = 1u << 6, kLeft = 1u << 7,
    kL2 = 1u << 8, kR2 = 1u << 9, kL1 = 1u << 10, kR1 = 1u << 11,
    kTriangle = 1u << 12, kCircle = 1u << 13, kCross = 1u << 14, kSquare = 1u << 15,
};

struct KeyBinding {
    SDL_Scancode key;
    std::uint16_t button;
};

constexpr KeyBinding kKeys[] = {
    {SDL_SCANCODE_UP, kUp},         {SDL_SCANCODE_DOWN, kDown},     {SDL_SCANCODE_LEFT, kLeft},
    {SDL_SCANCODE_RIGHT, kRight},   {SDL_SCANCODE_Z, kCross},       {SDL_SCANCODE_X, kCircle},
    {SDL_SCANCODE_A, kSquare},      {SDL_SCANCODE_S, kTriangle},    {SDL_SCANCODE_Q, kL1},
    {SDL_SCANCODE_W, kR1},          {SDL_SCANCODE_1, kL2},          {SDL_SCANCODE_2, kR2},
    {SDL_SCANCODE_RETURN, kStart},  {SDL_SCANCODE_BACKSPACE, kSelect},
};

struct PadBinding {
    SDL_GameControllerButton button;
    std::uint16_t mask;
};

constexpr PadBinding kPadButtons[] = {
    {SDL_CONTROLLER_BUTTON_A, kCross},          {SDL_CONTROLLER_BUTTON_B, kCircle},
    {SDL_CONTROLLER_BUTTON_X, kSquare},         {SDL_CONTROLLER_BUTTON_Y, kTriangle},
    {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, kL1},  {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, kR1},
    {SDL_CONTROLLER_BUTTON_LEFTSTICK, kL3},     {SDL_CONTROLLER_BUTTON_RIGHTSTICK, kR3},
    {SDL_CONTROLLER_BUTTON_BACK, kSelect},      {SDL_CONTROLLER_BUTTON_START, kStart},
    {SDL_CONTROLLER_BUTTON_DPAD_UP, kUp},       {SDL_CONTROLLER_BUTTON_DPAD_DOWN, kDown},
    {SDL_CONTROLLER_BUTTON_DPAD_LEFT, kLeft},   {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, kRight},
};

SDL_Window *g_window = nullptr;
SDL_Renderer *g_renderer = nullptr;
SDL_Texture *g_texture = nullptr;
SDL_AudioDeviceID g_audio = 0;
#if defined(P57_TRACE) && P57_TRACE
namespace p57 {
struct Frame { std::uint64_t t_hook, t_post, t_in, t_out; std::uint32_t q_in, q_out, delays, cpu_hook, cpu_out, audio_calls, audio_frames; double dsum_us, dmax_us; };
struct Delay { std::uint32_t frame; std::uint64_t t0, t1; std::uint32_t q; };
struct Aq { std::uint64_t t; std::uint32_t q, frames; };
struct Pr { std::uint64_t t; std::uint32_t cpu; };
constexpr std::size_t kF = 1u << 15, kD = 1u << 20, kA = 1u << 21, kP = 1u << 15;
bool on = false; std::string dir;
std::vector<Frame> frames; std::vector<Delay> delays; std::vector<Aq> aq; std::vector<Pr> pr;
std::size_t nf = 0, nd = 0, na = 0, np = 0; bool ovf = false;
std::uint32_t a_calls = 0, a_frames = 0;
inline std::uint64_t now() { return SDL_GetPerformanceCounter(); }
inline std::uint32_t cpu() { return GetCurrentProcessorNumber(); }
inline void init() {
    const char *d = std::getenv("PS2_PACE_TRACE"); if (!d) return;
    dir = d; frames.resize(kF); delays.resize(kD); aq.resize(kA); pr.resize(kP); on = true;
}
inline void dump() {
    if (!on) return;
    auto open = [](const char *n) { return std::fopen((dir + "/" + n).c_str(), "w"); };
    if (FILE *f = open("frames.csv")) { std::fprintf(f, "i,t_hook,t_post,t_in,t_out,q_in,q_out,delays,dsum_us,dmax_us,cpu_hook,cpu_out,audio_calls,audio_frames\n");
        for (std::size_t i = 0; i < nf; ++i) { const auto &x = frames[i]; std::fprintf(f, "%zu,%llu,%llu,%llu,%llu,%u,%u,%u,%.3f,%.3f,%u,%u,%u,%u\n", i, (unsigned long long)x.t_hook, (unsigned long long)x.t_post, (unsigned long long)x.t_in, (unsigned long long)x.t_out, x.q_in, x.q_out, x.delays, x.dsum_us, x.dmax_us, x.cpu_hook, x.cpu_out, x.audio_calls, x.audio_frames); }
        std::fclose(f); }
    if (FILE *f = open("delays.csv")) { std::fprintf(f, "frame,t0,t1,q\n"); for (std::size_t i = 0; i < nd; ++i) std::fprintf(f, "%u,%llu,%llu,%u\n", delays[i].frame, (unsigned long long)delays[i].t0, (unsigned long long)delays[i].t1, delays[i].q); std::fclose(f); }
    if (FILE *f = open("audioq.csv")) { std::fprintf(f, "t,q,frames\n"); for (std::size_t i = 0; i < na; ++i) std::fprintf(f, "%llu,%u,%u\n", (unsigned long long)aq[i].t, aq[i].q, aq[i].frames); std::fclose(f); }
    if (FILE *f = open("presents.csv")) { std::fprintf(f, "t,cpu\n"); for (std::size_t i = 0; i < np; ++i) std::fprintf(f, "%llu,%u\n", (unsigned long long)pr[i].t, pr[i].cpu); std::fclose(f); }
    if (FILE *f = open("meta.txt")) { std::fprintf(f, "qpc_frequency %llu\nframes %zu\ndelays %zu\naudioq %zu\npresents %zu\noverflow %d\n", (unsigned long long)SDL_GetPerformanceFrequency(), nf, nd, na, np, ovf ? 1 : 0); std::fclose(f); }
}
} // namespace p57
#if defined(P59_PACER) && P59_PACER
#if !(defined(P57_TRACE) && P57_TRACE)
#error "P59_PACER requires P57_TRACE (it reuses its trace store)"
#endif
namespace p59 {
bool on = false; double min_ms = 15.0, freq = 1.0, T80 = 80.0 * 192.0;
double target_ms = 80.0; bool ratefix = false, grid = false; std::uint64_t allowed = 0;                 // phase60 options
bool starving = false; double pend = 0, silence = 0; std::uint64_t last_step_t = 0, empty_t = 0;
std::uint64_t n_partial = 0, n_missed = 0, n_snap = 0, n_starve = 0, n_recover = 0;
std::uint64_t enq = 0;                                     // E: bytes successfully queued
bool ready = false; int good = 0; std::uint64_t last_c = 0, last_drop_t = 0, last_release = 0;
double B = 4096.0, ta = 0, pa = 0, r = 0, r0 = 0, chat_out = 0; int bn = 0;
std::uint64_t n_drops = 0, n_resets = 0, n_corr = 0, n_fb_notready = 0, n_fb_timeout = 0, n_fb_high = 0, n_spacing = 0, n_interp = 0;
struct Drop { std::uint64_t t, c; double b, pred, err; int action; };   // action 0 init, 1 corr, 2 reset
struct Rel { std::uint64_t t_in, t_target, t_rel, e; double chat; std::uint32_t q_in, mode, reason, sleeps, spacing; double spin_us; };
std::vector<Drop> drops; std::vector<Rel> rels; std::size_t ndr = 0, nrl = 0;
inline void initialize() {
    const char *m = std::getenv("PS2_PACER_MODE"); if (!m || std::strcmp(m, "interpolated")) return;
    on = true; freq = static_cast<double>(SDL_GetPerformanceFrequency()); r0 = r = 192.0 * 1000.0 / freq;   // bytes per tick
    if (const char *v = std::getenv("PS2_PACER_MIN_MS")) min_ms = std::atof(v);
    if (const char *v = std::getenv("PS2_PACER_TARGET_MS")) { const double x = std::atof(v); if (x >= 20.0 && x <= 160.0) target_ms = x; }
    T80 = target_ms * 192.0;
    if (const char *v = std::getenv("PS2_PACER_RATEFIX")) ratefix = std::atoi(v) != 0;
    if (const char *v = std::getenv("PS2_PACER_GRID")) grid = std::atoi(v) != 0;
    std::fprintf(stderr, "[pacer] phase60 target_ms %.1f ratefix %d grid %d\n", target_ms, ratefix ? 1 : 0, grid ? 1 : 0);
    drops.resize(1u << 18); rels.resize(1u << 16);
    std::fprintf(stderr, "[pacer] mode interpolated min_ms %.2f kp 0.10 rate=LS(64 anchors, +-0.5%%) r0 %.6f bytes/tick B %.0f bytes (device)\n", min_ms, r0, B);
}
inline double pos(double t) { return pa + r * (t - ta); }
constexpr int kW = 64; double wt[kW], wp[kW]; int wn = 0, wi = 0;   // regression window of anchors (t, Pm)
inline void slope_update(double t, double p) {
    wt[wi] = t; wp[wi] = p; wi = (wi + 1) % kW; if (wn < kW) ++wn; if (wn < 16) return;
    double mt = 0, mp = 0; for (int k = 0; k < wn; ++k) { mt += wt[k]; mp += wp[k]; } mt /= wn; mp /= wn;
    double sxy = 0, sxx = 0; for (int k = 0; k < wn; ++k) { const double dx = wt[k] - mt; sxy += dx * (wp[k] - mp); sxx += dx * dx; }
    if (sxx > 0) r = std::min(r0 * 1.005, std::max(r0 * 0.995, sxy / sxx));
}
inline void observe(std::uint64_t t, std::uint64_t c);
inline void observe_fix(std::uint64_t t, std::uint64_t c) {       // phase60 ratefix path
    if (c <= last_c) { if (c < last_c) last_c = c; if (enq == c) empty_t = t; return; }   // empty and C unchanged at t
    const double d = static_cast<double>(c - last_c); last_c = c; const double rem = std::fmod(d, B);
    double missed = 0;
    if (last_step_t && empty_t > last_step_t && r > 0) {            // certain silent callbacks before the last empty observation
        const double per = B / r, m = std::floor((static_cast<double>(empty_t - last_step_t) - 1.5e-3 * freq) / per);
        if (m > 0) missed = m;
    }
    empty_t = 0; last_step_t = t;
    const double tt = static_cast<double>(t);
    if (rem > 0.5 || missed > 0) {                                  // underrun: silence was played, not an anchor
        const double sil = (rem > 0.5 ? B - rem : 0.0) + missed * B; silence += sil; pend += sil;
        if (rem > 0.5) ++n_partial; n_missed += static_cast<std::uint64_t>(missed);
        if (!starving) { starving = true; ++n_starve; }
        if (ndr < drops.size()) drops[ndr++] = {t, c, B, pos(tt), -sil, 3};
        return;
    }
    ++bn; ++n_drops; last_drop_t = t;
    if (starving) {                                                 // recovery: the data clock moved back by the silence played
        starving = false; ++n_recover;
        if (good > 0) { pa -= pend; for (int k = 0; k < wn; ++k) wp[k] -= pend;
          const double e0 = (static_cast<double>(c) - B) - pos(tt), kb = std::floor(-e0 / B + 0.5);   // under-counted whole blocks
          if (kb >= 1 && kb <= 64 && std::fabs(e0 + kb * B) < 0.35 * B) { pa -= kb * B; for (int k = 0; k < wn; ++k) wp[k] -= kb * B; pend += kb * B; silence += kb * B; n_missed += static_cast<std::uint64_t>(kb); ++n_snap; } }
        if (ndr < drops.size()) drops[ndr++] = {t, c, B, pos(tt), -pend, 4};
        pend = 0;
    }
    const double pm = static_cast<double>(c) - B; const double pred = pos(tt), e = pm - pred; int action;
    if (!ready && good == 0) { pa = pm; ta = tt; r = r0; wn = 0; wi = 0; slope_update(tt, pm); action = 0; good = 1; }
    else if (std::fabs(e) > 3.0 * B) { pa = pm; ta = tt; r = r0; wn = 0; wi = 0; slope_update(tt, pm); good = 1; ready = false; ++n_resets; action = 2; }
    else { pa = pred + 0.1 * e; ta = tt; slope_update(tt, pm); ++n_corr; action = 1; if (++good >= 4) ready = true; }
    if (ndr < drops.size()) drops[ndr++] = {t, c, B, pred, e, action};
}
inline void observe(std::uint64_t t, std::uint64_t c) {           // c = E - Q at QPC t
    if (ratefix) { observe_fix(t, c); return; }
    if (c <= last_c) { if (c < last_c) last_c = c; return; }
    const double d = static_cast<double>(c - last_c); last_c = c;
    if (d * 2.0 < B) return;                                        // partial take (queue nearly empty): not a phase anchor
    ++bn;                                                           // B = negotiated device buffer (have.size), fixed
    ++n_drops; last_drop_t = t;
    const double pm = static_cast<double>(c) - B, tt = static_cast<double>(t); const double pred = pos(tt), e = pm - pred; int action;
    if (!ready && good == 0) { pa = pm; ta = tt; r = r0; wn = 0; wi = 0; slope_update(tt, pm); action = 0; good = 1; }
    else if (std::fabs(e) > 3.0 * B) { pa = pm; ta = tt; r = r0; wn = 0; wi = 0; slope_update(tt, pm); good = 1; ready = false; ++n_resets; action = 2; }
    else {
        pa = pred + 0.1 * e; ta = tt; slope_update(tt, pm);
        ++n_corr; action = 1; if (++good >= 4) ready = true;
    }
    if (ndr < drops.size()) drops[ndr++] = {t, c, B, pred, e, action};
}
inline double chat(double t) {
    double v = pos(t) + B; const double lo = static_cast<double>(last_c), hi = lo + B;
    v = std::min(hi, std::max(lo, v)); if (v < chat_out) v = chat_out; chat_out = v; return v;
}
inline void dump() {
    if (on) std::fprintf(stderr, "[pacer] phase60 target_ms %.1f ratefix %d grid %d partial %llu missed %llu snap %llu silence_ms %.1f starving %llu recover %llu r/r0 %.6f\n", target_ms, ratefix ? 1 : 0, grid ? 1 : 0,
        (unsigned long long)n_partial, (unsigned long long)n_missed, (unsigned long long)n_snap, silence / 192.0, (unsigned long long)n_starve, (unsigned long long)n_recover, r / r0);
    if (!p57::on) { if (on) std::fprintf(stderr, "[pacer] drops %llu corr %llu resets %llu interp %llu fallback notready %llu timeout %llu high %llu spacing-bound %llu B %.1f r/r0 %.6f\n",
        (unsigned long long)n_drops, (unsigned long long)n_corr, (unsigned long long)n_resets, (unsigned long long)n_interp, (unsigned long long)n_fb_notready, (unsigned long long)n_fb_timeout, (unsigned long long)n_fb_high, (unsigned long long)n_spacing, B, r / r0); return; }
    if (!on) return;
    auto open = [](const char *n) { return std::fopen((p57::dir + "/" + n).c_str(), "w"); };
    if (FILE *f = open("p59_drops.csv")) { std::fprintf(f, "t,c,b,pred,err,action\n"); for (std::size_t i = 0; i < ndr; ++i) std::fprintf(f, "%llu,%llu,%.1f,%.1f,%.1f,%d\n", (unsigned long long)drops[i].t, (unsigned long long)drops[i].c, drops[i].b, drops[i].pred, drops[i].err, drops[i].action); std::fclose(f); }
    if (FILE *f = open("p59_rel.csv")) { std::fprintf(f, "t_in,t_target,t_rel,e,chat,q_in,mode,reason,sleeps,spacing,spin_us\n");
        for (std::size_t i = 0; i < nrl; ++i) { const auto &x = rels[i]; std::fprintf(f, "%llu,%llu,%llu,%llu,%.1f,%u,%u,%u,%u,%u,%.2f\n", (unsigned long long)x.t_in, (unsigned long long)x.t_target, (unsigned long long)x.t_rel, (unsigned long long)x.e, x.chat, x.q_in, x.mode, x.reason, x.sleeps, x.spacing, x.spin_us); } std::fclose(f); }
    if (FILE *f = open("p59_stats.txt")) { std::fprintf(f, "drops %llu\ncorr %llu\nresets %llu\ninterp %llu\nfallback_notready %llu\nfallback_timeout %llu\nfallback_high %llu\nspacing_bound %llu\nB %.2f\nr_over_r0 %.6f\nmin_ms %.2f\n",
        (unsigned long long)n_drops, (unsigned long long)n_corr, (unsigned long long)n_resets, (unsigned long long)n_interp, (unsigned long long)n_fb_notready, (unsigned long long)n_fb_timeout, (unsigned long long)n_fb_high, (unsigned long long)n_spacing, B, r / r0, min_ms);
        std::fprintf(f, "target_ms %.2f\nratefix %d\ngrid %d\npartial %llu\nmissed %llu\nsnap %llu\nsilence_ms %.2f\nstarving %llu\nrecover %llu\n", target_ms, ratefix ? 1 : 0, grid ? 1 : 0,
            (unsigned long long)n_partial, (unsigned long long)n_missed, (unsigned long long)n_snap, silence / 192.0, (unsigned long long)n_starve, (unsigned long long)n_recover); std::fclose(f); }
}
} // namespace p59
#endif
#endif
// the keyboard drives the first controller port along with the first game controller, a second one is player 2
SDL_GameController *g_pads[2] = {};
std::uint32_t g_tex_w = 0, g_tex_h = 0;
std::uint64_t g_last = 0;
std::vector<std::uint32_t> g_pixels;
bool g_gpu_present = false;

bool create_renderer() {
    g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_ACCELERATED);
    if (!g_renderer) g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_SOFTWARE);
    if (!g_renderer) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return false;
    }
    return true;
}

bool attach_gpu() {
    if (std::getenv("PS2_SDL_RENDERER")) return false;
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(g_window, &info)) return false;
    ps2::WindowTarget target;
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(g_window, &w, &h);
    std::fprintf(stderr,"[window] surface %d x %d pixels; logical size reported by SDL; scale default 1\n",w,h);
    target.width = static_cast<std::uint32_t>(w);
    target.height = static_cast<std::uint32_t>(h);
#ifdef __APPLE__
    if (info.subsystem == SDL_SYSWM_COCOA) {
        SDL_MetalView view = SDL_Metal_CreateView(g_window);
        if (!view) return false;
        target.kind = ps2::WindowTarget::Metal;
        target.surface = SDL_Metal_GetLayer(view);
        SDL_Metal_GetDrawableSize(g_window, &w, &h);
        std::fprintf(stderr,"[window] surface %d x %d pixels; logical size reported by SDL; scale default 1\n",w,h);
    target.width = static_cast<std::uint32_t>(w);
        target.height = static_cast<std::uint32_t>(h);
        return target.surface && ps2::attach_window(target);
    }
#endif
    switch (info.subsystem) {
#if defined(SDL_VIDEO_DRIVER_WINDOWS)
    case SDL_SYSWM_WINDOWS:
        target.kind = ps2::WindowTarget::Win32;
        target.display = info.info.win.hinstance;
        target.surface = info.info.win.window;
        break;
#endif
#if defined(SDL_VIDEO_DRIVER_X11)
    case SDL_SYSWM_X11:
        target.kind = ps2::WindowTarget::X11;
        target.display = info.info.x11.display;
        target.window = static_cast<std::uint64_t>(info.info.x11.window);
        break;
#endif
#if defined(SDL_VIDEO_DRIVER_WAYLAND)
    case SDL_SYSWM_WAYLAND:
        target.kind = ps2::WindowTarget::Wayland;
        target.display = info.info.wl.display;
        target.surface = info.info.wl.surface;
        break;
#endif
    default: return false;
    }
    return ps2::attach_window(target);
}

std::uint8_t axis(SDL_GameController *pad, SDL_GameControllerAxis a) {
    const int v = SDL_GameControllerGetAxis(pad, a);
    return static_cast<std::uint8_t>(std::clamp((v + 32768) >> 8, 0, 255));
}

void rumble(int port) {
    static double last_strong[2] = {};
    static bool last_weak[2] = {};
    static Uint32 sent[2] = {};
    SDL_GameController *pad = g_pads[port];
    if (!pad) return;
    const std::uint16_t motors = ps2::pad_rumble(port);
    const double strong = (motors >> 8) < 16 ? 0.0 : std::sqrt((motors >> 8) / 255.0);
    const bool weak = motors & 1u;
    const Uint32 now = SDL_GetTicks();
    if (std::fabs(strong - last_strong[port]) <= 0.08 && weak == last_weak[port] && (!(strong > 0.0 || weak) || now - sent[port] < 100)) return;
    last_strong[port] = strong;
    last_weak[port] = weak;
    sent[port] = now;
    SDL_GameControllerRumble(pad, static_cast<Uint16>(strong * 65535.0), weak ? 0xFFFF : 0, strong > 0.0 || weak ? 200 : 0);
}

// a new controller takes the first free port, the second one plugs in player 2
void open_pad(int device) {
    const SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(device);
    for (SDL_GameController *pad : g_pads)
        if (pad && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad)) == id) return;
    for (int port = 0; port < 2; ++port)
        if (!g_pads[port]) {
            g_pads[port] = SDL_GameControllerOpen(device);
            return;
        }
}

void poll_port(int port) {
    static bool plugged[2] = {};
    SDL_GameController *pad = g_pads[port];
    if (port > 0 && plugged[port] != (pad != nullptr)) {
        plugged[port] = pad != nullptr;
        ps2::set_pad_connected(port, plugged[port]);
    }
    std::uint16_t pressed = 0;
    std::uint8_t l2 = 0xFF, r2 = 0xFF;
    std::uint8_t lx = 0x80, ly = 0x80, rx = 0x80, ry = 0x80;
    if (port == 0) {
        const Uint8 *keys = SDL_GetKeyboardState(nullptr);
        for (const KeyBinding &b : kKeys)
            if (keys[b.key]) pressed |= b.button;
        if (keys[SDL_SCANCODE_LEFT]) lx = 0x00;
        if (keys[SDL_SCANCODE_RIGHT]) lx = 0xFF;
        if (keys[SDL_SCANCODE_UP]) ly = 0x00;
        if (keys[SDL_SCANCODE_DOWN]) ly = 0xFF;
    }
    if (pad) {
        for (const PadBinding &b : kPadButtons)
            if (SDL_GameControllerGetButton(pad, b.button)) pressed |= b.mask;
        const auto trigger = [&](SDL_GameControllerAxis a, std::uint16_t bit, std::uint8_t &pressure) {
            const int v = SDL_GameControllerGetAxis(pad, a);
            if (v <= 2000 || (pressed & bit)) return;
            pressed |= bit;
            pressure = static_cast<std::uint8_t>(std::max(1, v * 255 / 32767));
        };
        trigger(SDL_CONTROLLER_AXIS_TRIGGERLEFT, kL2, l2);
        trigger(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, kR2, r2);
        if (lx == 0x80) lx = axis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        if (ly == 0x80) ly = axis(pad, SDL_CONTROLLER_AXIS_LEFTY);
        rx = axis(pad, SDL_CONTROLLER_AXIS_RIGHTX);
        ry = axis(pad, SDL_CONTROLLER_AXIS_RIGHTY);
    }
    rumble(port);
    static std::uint64_t last[2] = {~0ull, ~0ull};
    const std::uint64_t state = pressed | (static_cast<std::uint64_t>(rx) << 16) | (static_cast<std::uint64_t>(ry) << 24) | (static_cast<std::uint64_t>(lx) << 32) |
                                (static_cast<std::uint64_t>(ly) << 40) | (static_cast<std::uint64_t>(l2) << 48) | (static_cast<std::uint64_t>(r2) << 56);
    if (state == last[port]) return;
    last[port] = state;
    ps2::set_pad_pressure(8, l2, port);
    ps2::set_pad_pressure(9, r2, port);
    ps2::set_pad_buttons(pressed, port);
    ps2::set_pad_axis(0, rx, port);
    ps2::set_pad_axis(1, ry, port);
    ps2::set_pad_axis(2, lx, port);
    ps2::set_pad_axis(3, ly, port);
}

// phase61: F9 = save state on demand (only with PS2_STATE_DIR set)
std::string g_capture_path, g_capture_inflight;
void capture_done(bool, bool ok) { std::fprintf(stderr, "[capture] %s %s at frame %llu\n", ok ? "saved" : "FAILED", g_capture_inflight.c_str(), static_cast<unsigned long long>(ps2::frame_count())); }
void capture_state() {
    static const char *dir = std::getenv("PS2_STATE_DIR"); static int n = 0;
    if (!dir) return;
    char name[96]; std::snprintf(name, sizeof name, "/estado-f%llu-%02d.state", static_cast<unsigned long long>(ps2::frame_count()), ++n);
    g_capture_path = std::string(dir) + name;
    if (!ps2::request_state_operation(false, g_capture_path.c_str(), capture_done)) { std::fprintf(stderr, "[capture] busy, request ignored\n"); --n; return; }
    g_capture_inflight = g_capture_path;
    std::fprintf(stderr, "[capture] requested %s at frame %llu\n", g_capture_path.c_str(), static_cast<unsigned long long>(ps2::frame_count()));
}

void poll() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_KEYDOWN && !e.key.repeat)
            for (const KeyBinding &binding : kKeys)
                if (binding.key == e.key.keysym.scancode) ps2::queue_pad_press(binding.button);
        if (std::getenv("PS2_TRACE_PAD") && (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP))
            std::fprintf(stderr, "[sdl-key] f %llu scan %d down %d repeat %d\n", static_cast<unsigned long long>(ps2::frame_count()), e.key.keysym.scancode, e.type == SDL_KEYDOWN, e.key.repeat);
        if (e.type == SDL_QUIT) ps2::halt("window closed");
        if (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_F9 && !e.key.repeat) capture_state();
        if (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_F11 && !e.key.repeat) {
            const bool full = SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN;
            SDL_SetWindowFullscreen(g_window, full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
            SDL_ShowCursor(full ? SDL_ENABLE : SDL_DISABLE);
        }
        if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED && g_gpu_present) {
            int w = 0, h = 0;
#ifdef __APPLE__
            SDL_Metal_GetDrawableSize(g_window, &w, &h);
#else
            SDL_GetWindowSizeInPixels(g_window, &w, &h);
#endif
            ps2::resize_window(static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h));
        }
        if (e.type == SDL_CONTROLLERDEVICEADDED) open_pad(e.cdevice.which);
        if (e.type == SDL_CONTROLLERDEVICEREMOVED)
            for (SDL_GameController *&pad : g_pads)
                if (pad && e.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))) {
                    SDL_GameControllerClose(pad);
                    pad = nullptr;
                }
    }
    poll_port(0);
    poll_port(1);
}

void show_pixels(const std::uint32_t *rgba, std::uint32_t w, std::uint32_t h) {
    if (w != g_tex_w || h != g_tex_h) {
        if (g_texture) SDL_DestroyTexture(g_texture);
        g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, static_cast<int>(w), static_cast<int>(h));
        SDL_RenderSetLogicalSize(g_renderer, static_cast<int>(w), static_cast<int>(w) * ((ps2::g_options.widescreen || ps2::g_horplus) ? 9 : 3) / ((ps2::g_options.widescreen || ps2::g_horplus) ? 16 : 4));
        g_tex_w = w;
        g_tex_h = h;
    }
    SDL_UpdateTexture(g_texture, nullptr, rgba, static_cast<int>(w * 4));
    SDL_RenderClear(g_renderer);
    SDL_RenderCopy(g_renderer, g_texture, nullptr, nullptr);
    SDL_RenderPresent(g_renderer);
    ps2::cost::presents.fetch_add(1,std::memory_order_relaxed);
}

void present() { ps2::cost::Scope scope(14);
    if (g_gpu_present) {
        ps2::present_frame();
        return;
    }
    std::uint32_t w = 0, h = 0;
    if (ps2::display_frame(g_pixels, w, h)) show_pixels(g_pixels.data(), w, h);
}

constexpr Uint32 kAudioBytesPerMs = 48 * 4;

std::atomic<double> g_paced_ms{0.0};

struct PaceTimer {
    std::uint64_t start = SDL_GetPerformanceCounter();
    ~PaceTimer() {
        const double ms = static_cast<double>(SDL_GetPerformanceCounter() - start) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
        g_paced_ms.store(g_paced_ms.load() + ms);
    }
};

void pace() { ps2::cost::Scope scope(15);
    const PaceTimer timer;
    if (g_audio) {
#if defined(P59_PACER) && P59_PACER
        if (p59::on) {
            const std::uint64_t f1ms = SDL_GetPerformanceFrequency() / 1000;
            p57::Frame dummy{}; p57::Frame &fr = (p57::on && p57::nf < p57::kF) ? p57::frames[p57::nf] : dummy;
            const std::uint64_t t_in = p57::now(); fr.t_in = t_in; fr.delays = 0; fr.dsum_us = 0; fr.dmax_us = 0;
            Uint32 q = SDL_GetQueuedAudioSize(g_audio); fr.q_in = q; p59::observe(t_in, p59::enq - q);
            p59::Rel rl{}; rl.t_in = t_in; rl.q_in = q; rl.e = p59::enq;
            std::uint32_t mode = 1, reason = 0, sleeps = 0, spacing = 0; double spin_us = 0; std::uint64_t target = 0;
            if (q > 160 * kAudioBytesPerMs) { mode = 0; reason = 3; ++p59::n_fb_high; }
            else if (!p59::ready) { mode = 0; reason = 1; ++p59::n_fb_notready; }
            if (mode == 1) {
                std::uint64_t floor_t = p59::last_release ? p59::last_release + static_cast<std::uint64_t>(p59::min_ms * static_cast<double>(f1ms)) : 0;
                if (p59::grid) {                                                         // phase60: 60 Hz grid, no drift, no catch-up > 1 ms
                    const double t60 = std::max(16.6667 * static_cast<double>(f1ms), p59::r > 0 ? 3200.0 / p59::r : 0.0);
                    floor_t = p59::last_release ? static_cast<std::uint64_t>(std::max(static_cast<double>(p59::allowed) + t60, static_cast<double>(p59::last_release) + t60 - static_cast<double>(f1ms))) : 0;
                }
                p59::allowed = floor_t;
                for (;;) {
                    const std::uint64_t t = p57::now();
                    const double need = static_cast<double>(p59::enq) - p59::T80;            // release when Chat >= E - T80
                    const double tstar = p59::ta + (need - p59::B - p59::pa) / p59::r;       // when P(t) + B reaches it (unclamped)
                    target = static_cast<std::uint64_t>(std::max(tstar, 0.0)); if (floor_t > target) { target = floor_t; }
                    const bool audio_ok = p59::chat(static_cast<double>(t)) >= need;
                    if (audio_ok && t >= floor_t) { if (floor_t > static_cast<std::uint64_t>(std::max(tstar, 0.0)) && t <= floor_t + f1ms) spacing = 1; break; }
                    if (t - t_in > 100 * f1ms) { mode = 0; reason = 2; ++p59::n_fb_timeout; p59::ready = false; p59::good = 0; break; }
                    const std::uint64_t goal = audio_ok ? floor_t : std::max<std::uint64_t>(target, floor_t);
                    if (goal > t + 2 * f1ms || (!audio_ok && goal <= t)) {           // far, or the estimate needs a new observation: sleep 1 ms
                        const std::uint64_t t0 = p57::now(); SDL_Delay(1); const std::uint64_t t1 = p57::now(); ++sleeps;
                        const double d = static_cast<double>(t1 - t0) * 1e6 / static_cast<double>(SDL_GetPerformanceFrequency()); ++fr.delays; fr.dsum_us += d; if (d > fr.dmax_us) fr.dmax_us = d;
                        q = SDL_GetQueuedAudioSize(g_audio); p59::observe(t1, p59::enq - q);
                        if (p57::on && p57::nd < p57::kD) p57::delays[p57::nd++] = {static_cast<std::uint32_t>(p57::nf), t0, t1, q};
                    } else if (spin_us < 2500.0) {                                        // short bounded busy wait to the goal
                        const std::uint64_t s0 = p57::now(); const std::uint64_t until = std::min(goal, s0 + static_cast<std::uint64_t>((2500.0 - spin_us) * static_cast<double>(f1ms) / 1000.0));
                        while (p57::now() < until) YieldProcessor();
                        spin_us += static_cast<double>(p57::now() - s0) * 1e6 / static_cast<double>(SDL_GetPerformanceFrequency());
                    } else {
                        const std::uint64_t t0 = p57::now(); SDL_Delay(1); const std::uint64_t t1 = p57::now(); ++sleeps;
                        q = SDL_GetQueuedAudioSize(g_audio); p59::observe(t1, p59::enq - q);
                    }
                }
            }
            if (mode == 0) {   // original rule for this frame
                for (;;) {
                    q = SDL_GetQueuedAudioSize(g_audio); p59::observe(p57::now(), p59::enq - q);
                    if (!(q > 80 * kAudioBytesPerMs)) break;
                    const std::uint64_t t0 = p57::now(); SDL_Delay(1); const std::uint64_t t1 = p57::now(); ++sleeps;
                    const double d = static_cast<double>(t1 - t0) * 1e6 / static_cast<double>(SDL_GetPerformanceFrequency()); ++fr.delays; fr.dsum_us += d; if (d > fr.dmax_us) fr.dmax_us = d;
                    if (p57::on && p57::nd < p57::kD) p57::delays[p57::nd++] = {static_cast<std::uint32_t>(p57::nf), t0, t1, q};
                }
            } else ++p59::n_interp;
            const std::uint64_t t_rel = p57::now(); p59::last_release = t_rel; if (spacing) ++p59::n_spacing;
            if (mode == 0 || p59::allowed == 0) p59::allowed = t_rel;                    // fallback frames re-anchor the grid
            q = SDL_GetQueuedAudioSize(g_audio); fr.q_out = q;
            rl.t_target = target; rl.t_rel = t_rel; rl.chat = p59::chat_out; rl.mode = mode; rl.reason = reason; rl.sleeps = sleeps; rl.spacing = spacing; rl.spin_us = spin_us;
            if (p59::nrl < p59::rels.size()) p59::rels[p59::nrl++] = rl;
            if (p57::on && p57::nf < p57::kF) { fr.t_out = t_rel; fr.cpu_out = p57::cpu(); fr.audio_calls = p57::a_calls; fr.audio_frames = p57::a_frames; p57::a_calls = 0; p57::a_frames = 0; ++p57::nf; }
            return;
        }
#endif
        // The audio device clock paces emulation: wait while more than ~80 ms of sound is queued.
#if defined(P57_TRACE) && P57_TRACE
        if (p57::on && p57::nf < p57::kF) {
            auto &fr = p57::frames[p57::nf]; fr.t_in = p57::now(); fr.delays = 0; fr.dsum_us = 0; fr.dmax_us = 0;
            const double us = 1e6 / static_cast<double>(SDL_GetPerformanceFrequency()); bool first = true;
            for (;;) {
                const Uint32 q = SDL_GetQueuedAudioSize(g_audio); if (first) { fr.q_in = q; first = false; }
                if (!(q > 80 * kAudioBytesPerMs)) { fr.q_out = q; break; }
                const std::uint64_t t0 = p57::now(); SDL_Delay(1); const std::uint64_t t1 = p57::now();
                ++fr.delays; const double d = static_cast<double>(t1 - t0) * us; fr.dsum_us += d; if (d > fr.dmax_us) fr.dmax_us = d;
                if (p57::nd < p57::kD) p57::delays[p57::nd++] = {static_cast<std::uint32_t>(p57::nf), t0, t1, q}; else p57::ovf = true;
            }
            fr.t_out = p57::now(); fr.cpu_out = p57::cpu(); fr.audio_calls = p57::a_calls; fr.audio_frames = p57::a_frames; p57::a_calls = 0; p57::a_frames = 0; ++p57::nf;
            return;
        }
#endif
        while (SDL_GetQueuedAudioSize(g_audio) > 80 * kAudioBytesPerMs) SDL_Delay(1);
        return;
    }
    const std::uint64_t frequency = SDL_GetPerformanceFrequency();
    const std::uint64_t period = frequency / (ps2::g_options.pal ? 50 : 60);
    const std::uint64_t now = SDL_GetPerformanceCounter();
    if (g_last && now - g_last < period) {
        SDL_Delay(static_cast<Uint32>((period - (now - g_last)) * 1000 / frequency));
        g_last += period;
    } else {
        g_last = now;
    }
}

double process_cpu_seconds() {
#ifdef _WIN32
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) return 0.0;
    const auto seconds = [](FILETIME t) {
        return static_cast<double>((static_cast<std::uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime) / 1e7;
    };
    return seconds(kernel) + seconds(user);
#else
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
    return static_cast<double>(usage.ru_utime.tv_sec + usage.ru_stime.tv_sec) + static_cast<double>(usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1e6;
#endif
}

double resident_mb() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS memory{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof memory)) return 0.0;
    return static_cast<double>(memory.WorkingSetSize) / (1024.0 * 1024.0);
#elif defined(__APPLE__)
    mach_task_basic_info_data_t task{};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&task), &count) != KERN_SUCCESS) return 0.0;
    return static_cast<double>(task.resident_size) / (1024.0 * 1024.0);
#else
    long pages = 0, resident = 0;
    if (std::FILE *f = std::fopen("/proc/self/statm", "r")) {
        if (std::fscanf(f, "%ld %ld", &pages, &resident) != 2) resident = 0;
        std::fclose(f);
    }
    return static_cast<double>(resident) * static_cast<double>(sysconf(_SC_PAGESIZE)) / (1024.0 * 1024.0);
#endif
}

void show_speed() {
    static std::uint64_t start = 0, frames = 0;
    static double cpu_start = 0.0, gpu_start = 0.0, emu_start = 0.0, vu_start = 0.0, gs_start = 0.0;
    static std::uint64_t interpreted_start = 0;
    const auto emu_idle = [] { return ps2::thread_waited_ms(0) + g_paced_ms.load(); };
    const std::uint64_t now = SDL_GetPerformanceCounter();
    if (!start) {
        start = now;
        cpu_start = process_cpu_seconds();
        gpu_start = ps2::gpu_busy_ms();
        emu_start = emu_idle();
        vu_start = ps2::vu_thread_idle_ms();
        gs_start = ps2::thread_waited_ms(2);
        interpreted_start = ps2::vu1_interpreted_calls();
    }
    ++frames;
    const double seconds = static_cast<double>(now - start) / static_cast<double>(SDL_GetPerformanceFrequency());
    if (seconds < 1.0) return;
    const double cpu = process_cpu_seconds(), gpu = ps2::gpu_busy_ms(), emu = emu_idle(), vu = ps2::vu_thread_idle_ms(), gs = ps2::thread_waited_ms(2);
    const std::uint64_t interpreted = ps2::vu1_interpreted_calls();
    char title[256];
    const double queued = g_audio ? SDL_GetQueuedAudioSize(g_audio) / static_cast<double>(kAudioBytesPerMs) : 0.0;
    std::snprintf(title, sizeof title, "Tekken Tag Tournament \xE2\x80\x94 Native Recomp  %.1f fps  CPU %.0f%%  GPU %.0f%%  idle emu %.0f%% vu %.0f%% gs %.0f%%  RAM %.0f MB  audio %.0f ms",
                  static_cast<double>(frames) / seconds, (cpu - cpu_start) / seconds * 100.0, (gpu - gpu_start) / (seconds * 10.0),
                  (emu - emu_start) / (seconds * 10.0), (vu - vu_start) / (seconds * 10.0), (gs - gs_start) / (seconds * 10.0), resident_mb(), queued);
    if (interpreted > interpreted_start) {
        const std::size_t used = std::strlen(title);
        std::snprintf(title + used, sizeof title - used, "  vu1 interpreted %.0f/s", static_cast<double>(interpreted - interpreted_start) / seconds);
    }
    SDL_SetWindowTitle(g_window, title);
#if defined(PS2_DIAG_ASYNC_LOG) && PS2_DIAG_ASYNC_LOG
    if(std::getenv("PS2_BENCH")) {
        if (g_diag_log.running()) g_diag_log.post("[present-callback] f %llu %s\n",(unsigned long long)ps2::frame_count(),title);
        else std::fprintf(stderr,"[present-callback] f %llu %s\n",(unsigned long long)ps2::frame_count(),title);
    }
#else
    if(std::getenv("PS2_BENCH")) std::fprintf(stderr,"[present-callback] f %llu %s\n",(unsigned long long)ps2::frame_count(),title);
#endif
    start = now;
    frames = 0;
    emu_start = emu;
    vu_start = vu;
    gs_start = gs;
    interpreted_start = interpreted;
    cpu_start = cpu;
    gpu_start = gpu;
}

void on_vblank() {
    show_speed();
    poll();
    present();
    pace();
}

void queue_audio(const std::int16_t *samples, std::size_t frames) {
#if defined(P57_TRACE) && P57_TRACE
    if (p57::on) {
        const Uint32 q = SDL_GetQueuedAudioSize(g_audio); const bool drop = q > 500 * kAudioBytesPerMs;
        if (p57::na < p57::kA) p57::aq[p57::na++] = {p57::now(), q, drop ? 0u : static_cast<std::uint32_t>(frames)}; else p57::ovf = true;
        ++p57::a_calls; if (!drop) p57::a_frames += static_cast<std::uint32_t>(frames);
        if (drop) return;
#if defined(P59_PACER) && P59_PACER
        if (p59::on) { p59::observe(p57::now(), p59::enq - q); p59::enq += static_cast<std::uint64_t>(frames) * 4u; }
#endif
        SDL_QueueAudio(g_audio, samples, static_cast<Uint32>(frames * 4));
        return;
    }
#endif
#if defined(P59_PACER) && P59_PACER
    if (p59::on) { const Uint32 q = SDL_GetQueuedAudioSize(g_audio); if (q > 500 * kAudioBytesPerMs) return; p59::observe(p57::now(), p59::enq - q); p59::enq += static_cast<std::uint64_t>(frames) * 4u;
        SDL_QueueAudio(g_audio, samples, static_cast<Uint32>(frames * 4)); return; }
#endif
    if (SDL_GetQueuedAudioSize(g_audio) > 500 * kAudioBytesPerMs) return;
    SDL_QueueAudio(g_audio, samples, static_cast<Uint32>(frames * 4));
}

}

#if defined(P61_VU1_EXTRA) && P61_VU1_EXTRA
void register_generated_vu_p61();   // host/p61_vu1_brasil.cpp (phase61B)
#endif
bool open_window(bool fullscreen) {
#if defined(P61_VU1_EXTRA) && P61_VU1_EXTRA
    register_generated_vu_p61(); std::fprintf(stderr, "[p61] native VU1 program 11C4016D7C80A620 registered\n");
#endif
#ifdef _WIN32
    SDL_SetMainReady();
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return false;
    }
#ifdef __APPLE__
    const Uint32 metal = std::getenv("PS2_SDL_RENDERER") ? 0u : SDL_WINDOW_METAL;
#else
    const Uint32 metal = 0u;
#endif
    const Uint32 flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | metal | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0u);
    g_window = SDL_CreateWindow("Tekken Tag Tournament \xE2\x80\x94 Native Recomp", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, std::getenv("PS2_NATIVE_OUTPUT") ? 640 : ((ps2::g_options.widescreen || ps2::g_horplus) ? 1280 : 960), std::getenv("PS2_NATIVE_OUTPUT") ? 448 : 720, flags);
    if (!g_window) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return false;
    }
    // Window icon only; no emulation or pacer changes.
    if (auto *icon = SDL_CreateRGBSurfaceFrom(tp2_icon,64,64,32,64*4,0xFF,0xFF00,0xFF0000,0xFF000000)) {
        SDL_SetWindowIcon(g_window,icon); SDL_FreeSurface(icon);
    }
    if (const char *size = std::getenv("PS2_OUTPUT_SIZE")) {
        int width=0,height=0; char tail=0;
        if (std::sscanf(size,"%dx%d%c",&width,&height,&tail)==2 && width>=640 && width<=7680 && height>=448 && height<=4320)
            SDL_SetWindowSize(g_window,width,height);
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    SDL_AudioSpec want{}, have{};
    want.freq = 48000;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    g_audio = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (g_audio) {
#if defined(P59_PACER) && P59_PACER
        if (have.size) p59::B = static_cast<double>(have.size);
#endif
        SDL_PauseAudioDevice(g_audio, 0);
        ps2::set_audio_sink(queue_audio);
    }
    std::fprintf(stderr,"[input] SDL joysticks=%d\n",SDL_NumJoysticks());
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        if (SDL_IsGameController(i)) open_pad(i);
    if (fullscreen) SDL_ShowCursor(SDL_DISABLE);
    return true;
}

int run_window(const std::function<int()> &emulate) {
    ps2::init_graphics();
    g_gpu_present = attach_gpu();
    std::fprintf(stderr, "[window] %s\n", g_gpu_present ? "presenting through WebGPU" : "presenting through SDL");
    if (!g_gpu_present && !create_renderer()) return 1;
    const bool threads = !std::getenv("PS2_ONE_THREAD") && !std::getenv("PS2_TIME") && ps2::g_options.frames_dir.empty();
    if (!threads) {
        ps2::g_options.on_vblank = on_vblank;
        return emulate();
    }
    ps2::g_options.on_vblank = [] {
#if defined(P57_TRACE) && P57_TRACE
        if (p57::on && p57::nf < p57::kF) { auto &fr = p57::frames[p57::nf]; fr.t_hook = p57::now(); fr.cpu_hook = p57::cpu(); ps2::post_present(); fr.t_post = p57::now(); pace(); return; }
#endif
        ps2::post_present();
        pace();
    };
#if defined(PS2_DIAG_ASYNC_LOG) && PS2_DIAG_ASYNC_LOG
    if (std::getenv("PS2_BENCH")) g_diag_log.start();
#endif
#if defined(P57_TRACE) && P57_TRACE
    p57::init();
#if defined(P59_PACER) && P59_PACER
    p59::initialize();
#endif
#endif
    ps2::start_render_thread();
    if (!std::getenv("PS2_NO_VU_THREAD")) {
        ps2::start_vu_thread();
        std::thread(ps2::run_vu_thread).detach();
    }
    std::atomic<bool> done{false};
    int result = 0;
    std::thread emulation([&] {
        result = emulate();
        done.store(true);
        ps2::wake_render_thread();
    });
    const std::function<void(const std::uint32_t *, std::uint32_t, std::uint32_t)> copy = show_pixels, none;
    while (!done.load()) {
        poll();
#if defined(P57_TRACE) && P57_TRACE
        { const ps2::Rendered rd = ps2::render_pending(g_gpu_present, g_gpu_present ? none : copy, show_speed, 8.0);
          if (p57::on && rd == ps2::Rendered::presented) { if (p57::np < p57::kP) p57::pr[p57::np++] = {p57::now(), p57::cpu()}; else p57::ovf = true; }
          if (rd == ps2::Rendered::idle) ps2::wait_render_work(4); }
#else
        if (ps2::render_pending(g_gpu_present, g_gpu_present ? none : copy, show_speed, 8.0) == ps2::Rendered::idle) ps2::wait_render_work(4);
#endif
    }
    emulation.join();
#if defined(P57_TRACE) && P57_TRACE
    p57::dump();
#if defined(P59_PACER) && P59_PACER
    p59::dump();
#endif
#endif
#if defined(PS2_DIAG_ASYNC_LOG) && PS2_DIAG_ASYNC_LOG
    if (g_diag_log.running()) {
        g_diag_log.stop();
        const ps2diag::AsyncLog::Stats d = g_diag_log.stats();
        std::fprintf(stderr, "[diag-log] produced %llu accepted %llu written %llu dropped %llu truncated %llu max_pending %u max_enqueue_us %.3f max_write_ms %.3f\n",
                     (unsigned long long)d.produced, (unsigned long long)d.accepted, (unsigned long long)d.written, (unsigned long long)d.dropped,
                     (unsigned long long)d.truncated, d.max_pending, d.max_enqueue_ns / 1000.0, d.max_write_ns / 1e6);
    }
#endif
    SDL_Quit();
#if defined(TTNR_PGO_FLUSH) && TTNR_PGO_FLUSH
    // Training-only host exit: run_window uses _Exit, so LLVM atexit cannot publish counters.
    extern int ttnr_write_training_profile();
    std::fprintf(stderr, "[ensamblaje-pgo] flush %d\n", ttnr_write_training_profile());
#endif
    std::fflush(nullptr);
    std::_Exit(result);
}
