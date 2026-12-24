#include "ps2/cost.hpp"
#include "window.hpp"

#include "ps2/system.hpp"
#include <string>
namespace ps2 { extern bool g_horplus; }
namespace ps2::gs::igs { double gpu_ms(); double gpu_wait_ms(); const char *device(); std::string session_fixed(), session_live(), session_optimizations(); extern bool g_on; }
namespace ps2::gs { std::uint64_t skipped_presents(); }
#include "ps2/state_request.hpp"

#include <SDL.h>
#include "%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/outputs/technical_preview_2_rc2/source/icon_pixels.hpp"
#include <SDL_syswm.h>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include "monitor_f3.hpp"
#include "ironmenu_ttnr.hpp"
#include "sesion_f1b.hpp"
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
#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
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

// ACABADO F1: ajustes del jugador que da el launcher. Sin estas variables todo queda como en EUROPA F4.
//   PS2_INPUT_P1 / PS2_INPUT_P2 = kb=0|1;pad=0|1|2;k<bit>=<tecla SDL>;p<bit>=<boton SDL, 100 = gatillo izq., 101 = gatillo der.>
//   PS2_VOLUME = 0..100   PS2_RUMBLE = 0   PS2_DISPLAY = nombre de la pantalla en Windows
struct PlayerInput {
    bool keyboard = false;
    int slot = -1;           // mando: orden de conexion
    int key[16] = {};        // tecla por boton de PS2 (0: ninguna)
    int button[16];          // boton del mando por boton de PS2 (-1: ninguno)
};
PlayerInput g_input[2];
std::uint16_t g_retenido[2] = {};   // ACABADO F3: lo que seguia pulsado al cerrar IronMenu no llega al juego hasta soltarlo
bool g_eje_retenido[2] = {};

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

constexpr int kTriggerLeft = 100, kTriggerRight = 101;
int bit_index(std::uint16_t mask) { int i = 0; while (!((mask >> i) & 1u)) ++i; return i; }
void read_input_settings() {
    for (int port = 0; port < 2; ++port) {
        PlayerInput &p = g_input[port];
        p.keyboard = port == 0, p.slot = port;
        std::fill(std::begin(p.button), std::end(p.button), -1);
        if (port == 0) for (const KeyBinding &b : kKeys) p.key[bit_index(b.button)] = b.key;
        for (const PadBinding &b : kPadButtons) p.button[bit_index(b.mask)] = b.button;
        p.button[bit_index(kL2)] = kTriggerLeft, p.button[bit_index(kR2)] = kTriggerRight;
        const char *e = std::getenv(port ? "PS2_INPUT_P2" : "PS2_INPUT_P1");
        if (!e) continue;
        for (const char *s = e; *s;) {
            int bit = 0, value = 0;
            if (std::sscanf(s, "kb=%d", &value) == 1) p.keyboard = value != 0;
            else if (std::sscanf(s, "pad=%d", &value) == 1) p.slot = value >= 1 && value <= 2 ? value - 1 : -1;
            else if (std::sscanf(s, "k%d=%d", &bit, &value) == 2) { if (bit >= 0 && bit < 16 && value >= 0 && value < SDL_NUM_SCANCODES) p.key[bit] = value; }
            else if (std::sscanf(s, "p%d=%d", &bit, &value) == 2) { if (bit >= 0 && bit < 16 && value >= -1 && (value < SDL_CONTROLLER_BUTTON_MAX || value == kTriggerLeft || value == kTriggerRight)) p.button[bit] = value; }
            s += std::strcspn(s, ";");
            if (*s) ++s;
        }
        std::fprintf(stderr, "[input] player %d: keyboard %d, controller %d\n", port + 1, p.keyboard, p.slot + 1);
    }
}

SDL_Window *g_window = nullptr;
SDL_Renderer *g_renderer = nullptr;
SDL_Texture *g_texture = nullptr;
SDL_AudioDeviceID g_audio = 0;

#if defined(F2_P2_STICK) && F2_P2_STICK
// ESTABILIDAD F2-P2: optional left stick -> d-pad, host only (PS2_STICK_DPAD=1; off by default).
// Per-axis threshold 0.5 with release at 0.4 (hysteresis); both axes past the threshold give a diagonal (8 directions).
// The analog axes are still sent unchanged; the guest pad mode is not touched.
bool g_cruceta = [] { const char *e = std::getenv("PS2_STICK_DPAD"); return e && std::strcmp(e, "1") == 0; }();
bool stick_dpad_enabled() {
    return g_cruceta;
}
std::uint16_t stick_dpad(SDL_GameController *pad, int port) {
    constexpr int kPress = 16384, kRelease = 13107;  // 0.5 and 0.4 of full scale
    static bool held[2][4] = {};                     // left, right, up, down
    const int x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX), y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
    const int v[4] = {-x, x, -y, y};
    static constexpr std::uint16_t kDir[4] = {kLeft, kRight, kUp, kDown};
    std::uint16_t bits = 0;
    for (int i = 0; i < 4; ++i) {
        bool &h = held[port][i];
        h = h ? v[i] > kRelease : v[i] > kPress;
        if (h) bits |= kDir[i];
    }
    return bits;
}
#endif

#if defined(F2_VPAD_TEST) && F2_VPAD_TEST
// ESTABILIDAD F2 test harness only (never in a candidate binary): PS2_TEST_VPAD=<file> attaches an SDL virtual controller and drives it
// from a script of lines "frame what value" (what = up|down|left|right button 0/1, or lx|ly axis -32768..32767), applied at vblank.
struct VpadEvent { std::uint64_t frame; int kind; int value; };  // kind 0..3 = d-pad button, 4 = lx, 5 = ly
std::vector<VpadEvent> g_vpad_script; std::size_t g_vpad_next = 0; SDL_Joystick *g_vpad = nullptr;
void vpad_attach() {
    const char *path = std::getenv("PS2_TEST_VPAD"); if (!path) return;
    if (FILE *f = std::fopen(path, "r")) {
        unsigned long long fr; char what[16]; int val;
        while (std::fscanf(f, "%llu %15s %d", &fr, what, &val) == 3) {
            int k = !std::strcmp(what, "up") ? 0 : !std::strcmp(what, "down") ? 1 : !std::strcmp(what, "left") ? 2 : !std::strcmp(what, "right") ? 3 : !std::strcmp(what, "lx") ? 4 : !std::strcmp(what, "ly") ? 5 : !std::strcmp(what, "lt") ? 8 : !std::strcmp(what, "rt") ? 9 : what[0] == 'b' ? 100 + std::atoi(what + 1) : -1;
            if (k >= 0) g_vpad_script.push_back({fr, k, val});
        }
        std::fclose(f);
    }
    SDL_VirtualJoystickDesc desc{};
    desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION, desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER, desc.naxes = 6, desc.nbuttons = SDL_CONTROLLER_BUTTON_MAX, desc.name = "F1 virtual pad";
    desc.Rumble = [](void *, Uint16 lo, Uint16 hi) -> int { if (lo || hi) std::fprintf(stderr, "[f1-rumble] f %llu %u %u\n", static_cast<unsigned long long>(ps2::frame_count()), lo, hi); return 0; };
    const int index = SDL_JoystickAttachVirtualEx(&desc);
    char guid[64]; SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(index), guid, sizeof guid);
    std::string map = std::string(guid) + ",F2 virtual pad,a:b0,b:b1,x:b2,y:b3,back:b4,guide:b5,start:b6,leftstick:b7,rightstick:b8,leftshoulder:b9,"
                      "rightshoulder:b10,dpup:b11,dpdown:b12,dpleft:b13,dpright:b14,leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:a4,righttrigger:a5,";
    const int added = SDL_GameControllerAddMapping(map.c_str());
    g_vpad = SDL_JoystickOpen(index);
    std::fprintf(stderr, "[f2-vpad] attached index %d mapping %d events %zu\n", index, added, g_vpad_script.size());
}
void vpad_step() {
    if (!g_vpad) return;
    const std::uint64_t f = ps2::frame_count();
    static constexpr int kBtn[4] = {SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT};
    while (g_vpad_next < g_vpad_script.size() && g_vpad_script[g_vpad_next].frame <= f) {
        const VpadEvent &e = g_vpad_script[g_vpad_next++];
        if (e.kind >= 100) SDL_JoystickSetVirtualButton(g_vpad, e.kind - 100, static_cast<Uint8>(e.value));
        else if (e.kind < 4) SDL_JoystickSetVirtualButton(g_vpad, kBtn[e.kind], static_cast<Uint8>(e.value));
        else SDL_JoystickSetVirtualAxis(g_vpad, e.kind - 4, static_cast<Sint16>(e.value));
    }
    SDL_JoystickUpdate();
}
#endif

#if defined(F2_P3_THREADS) && F2_P3_THREADS
// ESTABILIDAD F2-P3: optional placement/priority of the EE, VU1 and GS (main/presentation) threads. Off by default.
//  PS2_THREAD_PLACEMENT = ideal  -> SetThreadIdealProcessor on the first allowed logical CPU of three distinct physical cores (soft)
//                       = fisico -> SetThreadAffinityMask restricted to one distinct physical core each (both SMT siblings allowed)
//  PS2_THREAD_PRIORITY  = alta   -> THREAD_PRIORITY_ABOVE_NORMAL on the three threads
// Only the process affinity mask chosen by the user/launcher is used; no system-wide setting is changed.
#ifdef _WIN32
void place_threads(HANDLE ee, HANDLE vu, HANDLE gs) {
    const char *pl = std::getenv("PS2_THREAD_PLACEMENT"), *pr = std::getenv("PS2_THREAD_PRIORITY");
    const bool ideal = pl && !std::strcmp(pl, "ideal"), hard = pl && !std::strcmp(pl, "fisico"), high = pr && !std::strcmp(pr, "alta");
    if (!ideal && !hard && !high) return;
    DWORD_PTR proc = 0, sys = 0; GetProcessAffinityMask(GetCurrentProcess(), &proc, &sys);
    std::vector<DWORD_PTR> cores;
    DWORD len = 0; GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &len);
    std::vector<std::uint8_t> buf(len);
    if (len && GetLogicalProcessorInformationEx(RelationProcessorCore, reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()), &len))
        for (DWORD off = 0; off < len;) {
            auto *e = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data() + off);
            if (e->Processor.GroupMask[0].Group == 0) { const DWORD_PTR m = e->Processor.GroupMask[0].Mask & proc; if (m) cores.push_back(m); }
            off += e->Size;
        }
    HANDLE th[3] = {ee, vu, gs}; const char *names[3] = {"EE", "VU1", "GS"};
    const std::size_t first = cores.size() >= 4 ? 1 : 0;  // keep core 0 (interrupts/DPC) out when there is room
    const bool place = (ideal || hard) && cores.size() >= 3;
    if ((ideal || hard) && !place) std::fprintf(stderr, "[f2-hilos] placement skipped: %zu usable physical cores\n", cores.size());
    for (int i = 0; i < 3; ++i) {
        if (!th[i]) continue;
        DWORD_PTR mask = 0; int ok_place = -1, ok_prio = -1; unsigned lp = 0;
        if (place) {
            mask = cores[first + i];
            while (!((mask >> lp) & 1)) ++lp;
            ok_place = hard ? SetThreadAffinityMask(th[i], mask) != 0 : SetThreadIdealProcessor(th[i], lp) != static_cast<DWORD>(-1);
        }
        if (high) ok_prio = SetThreadPriority(th[i], THREAD_PRIORITY_ABOVE_NORMAL) != 0;
        std::fprintf(stderr, "[f2-hilos] %s placement=%s core_mask=0x%llx lp=%u ok=%d priority=%s ok=%d now=%d\n", names[i], place ? pl : "none",
                     static_cast<unsigned long long>(mask), lp, ok_place, high ? "alta" : "normal", ok_prio, GetThreadPriority(th[i]));
    }
    std::fprintf(stderr, "[f2-hilos] process_mask=0x%llx physical_cores=%zu\n", static_cast<unsigned long long>(proc), cores.size());
}
#endif
#endif
#if defined(P57_TRACE) && P57_TRACE
std::atomic<std::uint64_t> g_parado{0};   // ACABADO F3: tiempo total en pausa, en unidades de QPC
std::atomic<bool> g_medir_de_nuevo{false};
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
inline std::uint64_t now() { return SDL_GetPerformanceCounter() - g_parado.load(std::memory_order_relaxed); }  // ACABADO F3: el tiempo en pausa no existe para el ritmo ni el audio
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
#if defined(F3_P4_AUDIO) && F3_P4_AUDIO && defined(P59_PACER) && P59_PACER
// ESTABILIDAD F3-P4: adaptive audio, off by default. PS2_AUDIO_ADAPT = cola | estirar | ambos.
//  cola:    after an underrun (past the first 2 s) the pacer target rises +15 ms (max 130 ms); after 10 s without underruns it
//           returns to the configured target at 5 ms/s. Absorbs bursts; cannot fix a sustained deficit.
//  estirar: when the emulation cannot keep the queue above 75% of the target (it runs below 60 Hz), the generated audio is
//           resampled up to +6% longer (PI controller on the queue level, linear interpolation) so the device does not run dry:
//           continuous sound with a small pitch drop instead of gaps. At full speed the ratio stays at 1.
#if defined(F1_RELOJ) && F1_RELOJ
double g_rh_drift = 1.0; bool g_rh_drift_on = false, g_rh_clock = false;   // RELOJ F1: deriva del audio (solo B1/C1); g_rh_clock: b1/b2/c1
double g_rh_def_sum = 0.0, g_rh_def_max = 0.0; std::uint64_t g_rh_def_n = 0, g_rh_def_active = 0;   // parte de deficit (P4) por separado
double g_rh_est_ms = 0.0;   // F2: consigna del estiramiento P4 en modos de reloj (0 = 0,75 T80 como P4)
#endif
namespace f3a {
bool cola = false, estirar = false;
double base_ms = 70.0, cur_ms = 70.0, peak_ms = 70.0;
constexpr double kMaxMs = 130.0, kStepMs = 15.0, kDecayMs = 5.0, kHoldS = 10.0, kWarmS = 2.0;
std::uint64_t t0 = 0, last_starve_t = 0, last_decay_t = 0, seen_starve = 0, raises = 0, decays = 0;
constexpr double kMaxStretch = 0.06, kKp = 0.01, kKi = 0.1;
double integ = 0.0, rho = 1.0, phase = -1.0; std::int16_t prev[2] = {0, 0};
std::vector<std::int16_t> out;
std::uint64_t last_t = 0, n_calls = 0, n_active = 0, in_frames = 0, out_frames = 0; double rho_max = 1.0, rho_sum = 0.0;
void init() {
    const char *v = std::getenv("PS2_AUDIO_ADAPT");
    if (v) { cola = !std::strcmp(v, "cola") || !std::strcmp(v, "ambos"); estirar = !std::strcmp(v, "estirar") || !std::strcmp(v, "ambos"); }
    base_ms = cur_ms = peak_ms = p59::target_ms;
    if (cola || estirar) std::fprintf(stderr, "[f3-audio] mode cola=%d estirar=%d base_ms %.1f\n", cola ? 1 : 0, estirar ? 1 : 0, base_ms);
}
void adapt_target(std::uint64_t t) {
    if (!cola) return;
    const double f = p59::freq;
    if (!t0) { t0 = t; last_decay_t = t; seen_starve = p59::n_starve; }
    if (p59::n_starve != seen_starve) {
        seen_starve = p59::n_starve;
        if (static_cast<double>(t - t0) > kWarmS * f) { cur_ms = std::min(kMaxMs, cur_ms + kStepMs); ++raises; }
        last_starve_t = t; last_decay_t = t;
    } else if (cur_ms > base_ms && static_cast<double>(t - last_starve_t) > kHoldS * f && static_cast<double>(t - last_decay_t) > 1.0 * f) {
        cur_ms = std::max(base_ms, cur_ms - kDecayMs); last_decay_t = t; ++decays;
    }
    peak_ms = std::max(peak_ms, cur_ms);
    p59::T80 = cur_ms * 192.0;
}
// queues the block (resampled when estirar is on); returns the bytes queued
std::uint64_t submit(SDL_AudioDeviceID dev, const std::int16_t *s, std::size_t frames, Uint32 q) {
#if defined(F1_RELOJ) && F1_RELOJ
    if (!estirar && !g_rh_drift_on) { SDL_QueueAudio(dev, s, static_cast<Uint32>(frames * 4)); return static_cast<std::uint64_t>(frames) * 4u; }
#else
    if (!estirar) { SDL_QueueAudio(dev, s, static_cast<Uint32>(frames * 4)); return static_cast<std::uint64_t>(frames) * 4u; }
#endif
    const std::uint64_t t = p57::now();
    double dt = last_t ? static_cast<double>(t - last_t) / p59::freq : 0.0; last_t = t; dt = std::min(dt, 0.1);
#if defined(F1_RELOJ) && F1_RELOJ
    const double set = (g_rh_clock && g_rh_est_ms > 0.0) ? g_rh_est_ms : 0.75 * (p59::T80 / 192.0), q_ms = q / 192.0, e = std::max(-1.0, std::min(1.0, (set - q_ms) / set));
#else
    const double set = 0.75 * (p59::T80 / 192.0), q_ms = q / 192.0, e = std::max(-1.0, std::min(1.0, (set - q_ms) / set));
#endif
    integ = estirar ? std::max(0.0, std::min(kMaxStretch, integ + kKi * e * dt)) : 0.0;
    rho = 1.0 + (estirar ? std::max(0.0, std::min(kMaxStretch, integ + kKp * e)) : 0.0);
#if defined(F1_RELOJ) && F1_RELOJ
    if (g_rh_clock && q_ms >= set) { integ = 0.0; rho = 1.0; }   // sin pacer que vacie la cola: el estiramiento de deficit no se acumula
    g_rh_def_sum += rho - 1.0; ++g_rh_def_n; if (rho > 1.0005) ++g_rh_def_active; g_rh_def_max = std::max(g_rh_def_max, rho - 1.0);
    rho *= g_rh_drift;
#endif
    ++n_calls; if (rho > 1.0005) ++n_active; rho_sum += rho; rho_max = std::max(rho_max, rho);
    const double step = 1.0 / rho; out.clear(); out.reserve(static_cast<std::size_t>(frames * rho) * 2 + 8);
    const auto at = [&](long i, int c) -> double { return i < 0 ? prev[c] : s[static_cast<std::size_t>(i) * 2 + c]; };
    double pos = phase; const double last = static_cast<double>(frames) - 1.0;
    while (pos <= last) {
        const long i = static_cast<long>(std::floor(pos)); const double fr = pos - static_cast<double>(i);
        for (int c = 0; c < 2; ++c) {
            const double a = at(i, c), b = (fr > 0.0 && i + 1 <= static_cast<long>(last)) ? at(i + 1, c) : a;
            out.push_back(static_cast<std::int16_t>(std::lround(a + (b - a) * fr)));
        }
        pos += step;
    }
    phase = pos - static_cast<double>(frames);
    if (frames) { prev[0] = s[(frames - 1) * 2]; prev[1] = s[(frames - 1) * 2 + 1]; }
    in_frames += frames; out_frames += out.size() / 2;
    if (!out.empty()) SDL_QueueAudio(dev, out.data(), static_cast<Uint32>(out.size() * 2));
    return static_cast<std::uint64_t>(out.size()) * 2u;
}
void dump() {
    if (!cola && !estirar) return;
    std::fprintf(stderr, "[f3-audio] cola=%d estirar=%d target_ms base %.1f final %.1f peak %.1f raises %llu decays %llu | stretch calls %llu active %llu mean %.5f max %.5f in %llu out %llu\n",
                 cola ? 1 : 0, estirar ? 1 : 0, base_ms, cur_ms, peak_ms, (unsigned long long)raises, (unsigned long long)decays, (unsigned long long)n_calls,
                 (unsigned long long)n_active, n_calls ? rho_sum / static_cast<double>(n_calls) : 1.0, rho_max, (unsigned long long)in_frames, (unsigned long long)out_frames);
}
} // namespace f3a
#endif
// the keyboard drives the first controller port along with the first game controller, a second one is player 2
SDL_GameController *g_pads[2] = {};
std::uint32_t g_tex_w = 0, g_tex_h = 0;
std::uint64_t g_last = 0;
std::vector<std::uint32_t> g_pixels;
bool g_gpu_present = false;
std::atomic<int> g_ganancia{65536};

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

bool g_vibrar = [] { const char *e = std::getenv("PS2_RUMBLE"); return !e || std::strcmp(e, "0") != 0; }();
void rumble(int port) {
    static double last_strong[2] = {};
    static bool last_weak[2] = {};
    static Uint32 sent[2] = {};
    SDL_GameController *pad = g_vibrar && g_input[port].slot >= 0 ? g_pads[g_input[port].slot] : nullptr;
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

int g_combo[2] = {-1, -1};   // botones fisicos que abren IronMenu
bool combo(SDL_GameController *pad) { return pad && g_combo[0] >= 0 && SDL_GameControllerGetButton(pad, static_cast<SDL_GameControllerButton>(g_combo[0])) && SDL_GameControllerGetButton(pad, static_cast<SDL_GameControllerButton>(g_combo[1])); }

// ACABADO F5: la combinacion del menu no debe llegar al juego. El primer boton se retiene un instante (150 ms) por si llega el segundo; si llega,
// ninguno de los dos existe para el juego hasta soltarlos. Un toque suelto mas corto se entrega al soltarlo. Solo se retienen Select, L3, R3 y
// Start: si el jugador ha puesto un golpe en ese boton, no se le anade retardo.
struct Retenido { std::uint64_t desde = 0, pulso = 0; bool dado = false, tragado = false; };
bool combo_button(int port, int k, int target, bool down, bool both) {
    static Retenido g[2][2];
    Retenido &r = g[port][k];
    const std::uint64_t now = SDL_GetTicks64();
    if (both) r.tragado = true, r.pulso = 0;
    if (!down) {
        if (r.desde && !r.dado && !r.tragado) r.pulso = now + 50;
        r.desde = 0, r.dado = r.tragado = false;
        return now < r.pulso;
    }
    if (r.tragado) return false;
    if (!r.desde) r.desde = now;
    if (target > 3 || now - r.desde >= 150) r.dado = true;
    return r.dado;
}

void poll_port(int port) {
    static bool plugged[2] = {};
    const PlayerInput &in = g_input[port];
    SDL_GameController *pad = in.slot >= 0 ? g_pads[in.slot] : nullptr;
    if (port > 0 && plugged[port] != (pad != nullptr || in.keyboard)) {
        plugged[port] = pad != nullptr || in.keyboard;
        ps2::set_pad_connected(port, plugged[port]);
    }
    std::uint16_t pressed = 0;
    std::uint8_t l2 = 0xFF, r2 = 0xFF;
    std::uint8_t lx = 0x80, ly = 0x80, rx = 0x80, ry = 0x80;
    if (in.keyboard) {
        const Uint8 *keys = SDL_GetKeyboardState(nullptr);
        for (int i = 0; i < 16; ++i)
            if (in.key[i] && keys[in.key[i]]) pressed |= static_cast<std::uint16_t>(1u << i);
        if (pressed & kLeft) lx = 0x00;
        if (pressed & kRight) lx = 0xFF;
        if (pressed & kUp) ly = 0x00;
        if (pressed & kDown) ly = 0xFF;
    }
    if (pad) {
        const bool abriendo = combo(pad);
        for (int i = 0; i < 16; ++i) {
            if (in.button[i] < 0 || in.button[i] >= SDL_CONTROLLER_BUTTON_MAX) continue;
            bool down = SDL_GameControllerGetButton(pad, static_cast<SDL_GameControllerButton>(in.button[i]));
            for (int k = 0; k < 2; ++k)
                if (in.button[i] == g_combo[k]) down = combo_button(port, k, i, down, abriendo);
            if (down) pressed |= static_cast<std::uint16_t>(1u << i);
        }
        for (int i = 0; i < 16; ++i) {
            if (in.button[i] != kTriggerLeft && in.button[i] != kTriggerRight) continue;
            const std::uint16_t bit = static_cast<std::uint16_t>(1u << i);
            const int v = SDL_GameControllerGetAxis(pad, in.button[i] == kTriggerLeft ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
            if (v <= 2000 || (pressed & bit)) continue;
            pressed |= bit;
            const std::uint8_t pressure = static_cast<std::uint8_t>(std::max(1, v * 255 / 32767));
            if (bit == kL2) l2 = pressure;
            if (bit == kR2) r2 = pressure;
        }
#if defined(F2_P2_STICK) && F2_P2_STICK
        // With the option on, the left stick is delivered only as d-pad and its axes stay centred, so the guest sees exactly a physical
        // d-pad (F2: the stick alone does change guest state, so mixing both is not guaranteed to equal a d-pad in every context).
        const bool stick_as_dpad = stick_dpad_enabled();
        if (stick_as_dpad) pressed |= stick_dpad(pad, port);
        if (lx == 0x80 && !stick_as_dpad) lx = axis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        if (ly == 0x80 && !stick_as_dpad) ly = axis(pad, SDL_CONTROLLER_AXIS_LEFTY);
#else
        if (lx == 0x80) lx = axis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        if (ly == 0x80) ly = axis(pad, SDL_CONTROLLER_AXIS_LEFTY);
#endif
        rx = axis(pad, SDL_CONTROLLER_AXIS_RIGHTX);
        ry = axis(pad, SDL_CONTROLLER_AXIS_RIGHTY);
    }
    rumble(port);
    if (g_retenido[port] || g_eje_retenido[port]) {
        const auto lejos = [](std::uint8_t v) { return v < 0x50 || v > 0xB0; };
        g_eje_retenido[port] = g_eje_retenido[port] && (lejos(lx) || lejos(ly) || lejos(rx) || lejos(ry));
        g_retenido[port] &= pressed;
        pressed &= static_cast<std::uint16_t>(~g_retenido[port]);
        if (g_eje_retenido[port] || (g_retenido[port] & (kLeft | kRight | kUp | kDown))) lx = ly = rx = ry = 0x80;
        if (g_retenido[port] & kL2) l2 = 0xFF;
        if (g_retenido[port] & kR2) r2 = 0xFF;
    }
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

#include "ironmenu_ttnr.inc"

void poll() {
#if defined(F2_VPAD_TEST) && F2_VPAD_TEST
    vpad_step();
#endif
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (im::event(e)) continue;
        if (e.type == SDL_KEYDOWN && !e.key.repeat)
            for (int port = 0; port < 2; ++port)
                for (int i = 0; i < 16; ++i)
                    if (g_input[port].keyboard && g_input[port].key[i] && g_input[port].key[i] == e.key.keysym.scancode) ps2::queue_pad_press(static_cast<std::uint16_t>(1u << i), port);
        if (std::getenv("PS2_TRACE_PAD") && (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP))
            std::fprintf(stderr, "[sdl-key] f %llu scan %d down %d repeat %d\n", static_cast<unsigned long long>(ps2::frame_count()), e.key.keysym.scancode, e.type == SDL_KEYDOWN, e.key.repeat);
        if (e.type == SDL_WINDOWEVENT) sesion::evento(e.window.event, e.window.data1, e.window.data2);
        if (e.type == SDL_QUIT) im::end(0);
        if (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_F9 && !e.key.repeat) capture_state();
        if (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_F11 && !e.key.repeat) {
            const bool full = SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN;
            SDL_SetWindowFullscreen(g_window, full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
            SDL_ShowCursor(full || im::g_menu ? SDL_ENABLE : SDL_DISABLE);
            im::screen_changed();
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
    im::step();
    if (im::g_menu) return;   // con el menu abierto nada llega al juego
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

#if defined(F1_RELOJ) && F1_RELOJ
#if !(defined(F3_P4_AUDIO) && F3_P4_AUDIO && defined(P59_PACER) && P59_PACER)
#error "F1_RELOJ requires F3_P4_AUDIO and P59_PACER"
#endif
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#include <dwmapi.h>
#include <tlhelp32.h>
// RELOJ DE HIERRO F1 (laboratorio). PS2_RELOJ:
//  a0 P59 sin cambios (SDL_Delay(1) + espera activa <= 2 ms)        a1 P59 con temporizador de alta resolucion, sin espera activa
//  a2 P59 con temporizador HR hasta -0,2 ms + espera activa <= 0,4 ms/cuadro
//  b1 reloj QPC a 60,00 Hz; deriva del audio corregida por remuestreo (+-0,5 %)       b2 reloj QPC con PLL lento hacia la cola (periodo +0..+0,1 %)
//  c1 reloj de la pantalla (periodo real de DWM, acotado a [T60, 1,005 T60]: nunca por encima de 60) con Fifo; deriva por remuestreo
//  b1/b2/c1: precarga unica de silencio hasta la consigna y sin acumulacion del estiramiento de deficit por encima de su consigna
// PS2_RELOJ_DEFICIT (b1/b2/c1): reset = sin rafagas (regla de rejilla F60: max(rejilla+T, liberacion+T-1 ms))
//                               acotada = rejilla mantenida, suelo de 15 ms entre liberaciones, deuda > 4 periodos se descarta
// El temporizador HR de Windows despierta ~0,5 ms tarde (R1): se programa con ese adelanto (PS2_RELOJ_LEAD_US, 500).
namespace rh {
enum Mode { A0 = 0, A1, A2, B1, B2, C1, B1B, C1H, B1C };
int mode = A0; bool acotada = false; double lead_us = 500.0, spin_cap_us = 400.0, set_ms = 78.0;
// F2: b1b = rejilla QPC 60,00 Hz con recuperacion rapida (deuda <= PS2_RELOJ_DEUDA periodos, suelo PS2_RELOJ_SUELO_MS) + tope 60/s + deriva +-0,1 %
//         + estiramiento P4 con consigna propia (PS2_RELOJ_EST_MS, 65 ms)
//     c1h = c1 (periodo DWM + Fifo, sin rafagas) mientras el equipo va sobrado; con deficit (>= 5 tardios en 60 cuadros y cola < 55 ms, o cola < 20 ms)
//         pasa al camino A1 (estimador P59 + temporizador HR, recuperacion acotada) y vuelve tras 180 cuadros con holgura y cola >= 60 ms
//     tope (PS2_RELOJ_TOPE60, por defecto en b1b/c1h): la liberacion n nunca antes de la n-60 + 1 s; si actua, re-ancla la rejilla (sin eco)
bool tope = false, c1h_def = false; double deuda = 8.0, suelo_ms = 4.0, deriva_max = 0.005; std::uint64_t ring[60] = {}; int ri = 0, nring = 0;
std::uint64_t n_tope = 0, n_def_frames = 0, n_enter = 0, n_exit = 0, late_mask = 0; int ok_run = 0;
HANDLE timer = nullptr; double freq = 1.0, T60 = 0.0;
// F3 b1c: adelanto calibrado (cuantil del retraso de despertar) y plazo unico
// F4 b1d: remuestreo por alimentacion directa (tasa medida de liberaciones) y cuadro pesado sintetico del banco
int ff_on = 0; double ff_max = 0.005, ff_ratio = 1.0, ff_sum = 0.0, ff_peak = 1.0, ffd[600] = {}, ff_acc = 0.0; std::uint64_t ff_n = 0, ff_last = 0; int ffi = 0, ffn = 0;
double inj_ms = 0.0; int inj_n = 0; std::uint64_t inj_c = 0, n_inj = 0;
double lq_us = 200.0, lq_q = 0.25, lat_sum = 0.0, spin_t = 0.0, lq_min = 1e9, lq_max = 0.0; std::uint64_t n_lat = 0, n_spin = 0, n_lim = 0;
double grid = 0.0, last_rel = 0.0, q_ema = -1.0, drift_i = 0.0, pll_i = 0.0, pll = 0.0; std::uint64_t last_t = 0;
std::atomic<double> disp{0.0}; std::uint64_t last_present = 0; double disp_ema = 0.0;     // c1: hilo principal escribe, EE lee
std::uint64_t n_frames = 0, n_late = 0, n_regrid = 0, n_early = 0, n_hr = 0;
double drift_sum = 0, drift_min = 2, drift_max = 0, pll_sum = 0, per_sum = 0; std::uint64_t n_ctl = 0;
struct Fr { std::uint64_t t_in, t_dead, t_rel, cyc, pcyc; float q_ms, drift, per_ms; std::uint8_t late, regrid; };
std::vector<Fr> frs; std::size_t nfr = 0; ULONG64 cyc0 = 0; std::uint64_t cur_dead = 0; std::uint8_t cur_late = 0, cur_regrid = 0;
inline std::uint64_t ticks(double us) { return static_cast<std::uint64_t>(us * freq / 1e6); }
double dwm_ticks = 0.0; std::uint64_t dwm_reads = 0;
void dwm_refresh() {                                   // c1: periodo real de la pantalla (DWM, QPC) sin enlazar dwmapi.lib
    using Fn = HRESULT(WINAPI *)(HWND, DWM_TIMING_INFO *);
    static Fn fn = reinterpret_cast<Fn>(reinterpret_cast<void *>(GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmGetCompositionTimingInfo")));
    if (!fn) return; DWM_TIMING_INFO ti{}; ti.cbSize = sizeof(ti);
    if (fn(nullptr, &ti) == S_OK && ti.qpcRefreshPeriod > 0) { dwm_ticks = static_cast<double>(ti.qpcRefreshPeriod); ++dwm_reads; }
}
void init() {
    freq = static_cast<double>(SDL_GetPerformanceFrequency()); T60 = freq / 60.0;
    if (const char *v = std::getenv("PS2_RELOJ")) { const char *k[] = {"a0", "a1", "a2", "b1", "b2", "c1", "b1b", "c1h", "b1c"}; for (int i = 0; i < 9; ++i) if (!std::strcmp(v, k[i])) mode = i; }
    acotada = mode == B2;
    if (const char *v = std::getenv("PS2_RELOJ_DEFICIT")) acotada = !std::strcmp(v, "acotada");
    if (const char *v = std::getenv("PS2_RELOJ_LEAD_US")) lead_us = std::atof(v);
    if (const char *v = std::getenv("PS2_RELOJ_SET_MS")) set_ms = std::atof(v);
    tope = mode == B1B || mode == C1H || mode == B1C; if (const char *v = std::getenv("PS2_RELOJ_TOPE60")) tope = std::atoi(v) != 0;
    if (mode == B1B || mode == B1C) deriva_max = 0.001;                // c1h conserva la deriva de C1 (+-0,5 %): en sano es C1
    if (const char *v = std::getenv("PS2_RELOJ_DEUDA")) deuda = std::atof(v);
    if (const char *v = std::getenv("PS2_RELOJ_SUELO_MS")) suelo_ms = std::atof(v);
    if (const char *v = std::getenv("PS2_RELOJ_DERIVA_MAX")) deriva_max = std::atof(v);
    if (const char *v = std::getenv("PS2_RELOJ_LEAD_Q")) lq_q = std::atof(v);
    if (const char *v = std::getenv("PS2_RELOJ_FF")) ff_on = std::atoi(v);
    if (const char *v = std::getenv("PS2_RELOJ_FF_MAX")) ff_max = std::atof(v);
    if (const char *v = std::getenv("PS2_RELOJ_INYECTAR")) std::sscanf(v, "%d,%lf", &inj_n, &inj_ms);
    g_rh_est_ms = (mode == B1B || mode == B1C) ? 65.0 : 0.0; if (const char *v = std::getenv("PS2_RELOJ_EST_MS")) g_rh_est_ms = std::atof(v);
#if defined(RH_PAQ_F5) && RH_PAQ_F5
    if (mode != A0 && mode != A1 && mode != B1C) mode = A0;     // paquete F5: original, A1 o B1c (+B1dF)
    inj_n = 0;                                                  // sin cuadro pesado sintetico fuera del banco
    if (mode == B1C) { tope = true; acotada = false; lead_us = 500.0; set_ms = 78.0; deuda = 8.0; suelo_ms = 4.0; deriva_max = 0.001; lq_q = 0.25; g_rh_est_ms = 65.0; ff_max = 0.005; }
    else { tope = false; g_rh_est_ms = 0.0; ff_on = 0; }
#endif
#if defined(RH_SOLO_A1) && RH_SOLO_A1
    if (mode != A0 && mode != A1) mode = A0;           // paquete R4: solo A1 (o el pacer P59 original) es seleccionable
    tope = false; g_rh_est_ms = 0.0;
#endif
    if (mode != A0) timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    g_rh_drift_on = mode == B1 || mode == C1 || mode == B1B || mode == C1H || mode == B1C; g_rh_clock = mode >= B1;
    if (mode == C1 || mode == C1H) dwm_refresh();
    if (p57::on) frs.resize(1u << 15);                 // almacen por cuadro solo con traza (acotado a 32768 cuadros)
    std::fprintf(stderr, "[rh] mode %d deficit %s lead_us %.0f set_ms %.1f hr_timer %s drift_resampler %d\n", mode, acotada ? "acotada" : "reset", lead_us, set_ms,
                 timer ? "ok" : (mode == A0 ? "no" : "FALLO"), g_rh_drift_on ? 1 : 0);
    std::fprintf(stderr, "[rh2] tope %d deuda %.1f suelo_ms %.1f deriva_max %.4f est_ms %.1f\n", tope ? 1 : 0, deuda, suelo_ms, deriva_max, g_rh_est_ms);
}
void hr_until(std::uint64_t t) {                       // espera pasiva hasta t (QPC); sin temporizador cae a SDL_Delay(1)
    const std::uint64_t now = p57::now(); if (t <= now) return; ++n_hr;
    if (!timer) { SDL_Delay(1); return; }
    LARGE_INTEGER due; due.QuadPart = -static_cast<LONGLONG>(std::max(1.0, static_cast<double>(t - now) * 1e7 / freq));
    SetWaitableTimerEx(timer, &due, 0, nullptr, nullptr, nullptr, 0); WaitForSingleObject(timer, INFINITE);
}
void on_present(std::uint64_t t) {                     // hilo principal: periodo de presentacion (Fifo => periodo de la pantalla)
    if (last_present) { const double d = static_cast<double>(t - last_present);
        if (d > 0.9 * T60 && d < 1.1 * T60) { disp_ema = disp_ema > 0 ? disp_ema + (d - disp_ema) / 64.0 : d; disp.store(disp_ema, std::memory_order_relaxed); } }
    last_present = t;
}
void inyectar() {                                     // banco F4: cuadro pesado sintetico (giro en el hilo EE)
    if (!inj_n || (++inj_c % static_cast<std::uint64_t>(inj_n)) != 0) return;
    const std::uint64_t t = p57::now() + ticks(inj_ms * 1000.0); ++n_inj; while (p57::now() < t) YieldProcessor();
}
void frame_begin() { QueryThreadCycleTime(GetCurrentThread(), &cyc0); cur_dead = 0; cur_late = 0; cur_regrid = 0; }
void tope_push(std::uint64_t t) { ring[ri] = t; ri = (ri + 1) % 60; if (nring < 60) ++nring; }
bool tope_wait() {                                     // nunca mas de 60 liberaciones en cualquier segundo deslizante; true si ha esperado
    if (!tope || nring < 60 || c1h_def) return false;   // c1h en deficit = camino A1 sin tope (un tope ingenuo sobre P59 produce eco: humo F2)
    const std::uint64_t lim = ring[ri] + static_cast<std::uint64_t>(freq); const std::uint64_t now = p57::now(); if (now >= lim) return false;
    ++n_tope; const bool grande = lim - now > ticks(2000.0); const std::uint64_t lead = ticks(lead_us); if (lim > now + lead) hr_until(lim - lead);
    while (p57::now() < lim) YieldProcessor();         // solo cuando el tope actua: <= lead_us
    return grande;                                     // solo una espera > 2 ms re-ancla la rejilla
}
void frame_end(std::uint64_t t_in, std::uint64_t t_rel, Uint32 q, double per) {
    tope_push(t_rel);
    ULONG64 c1; QueryThreadCycleTime(GetCurrentThread(), &c1); ++n_frames;
    if (nfr < frs.size()) frs[nfr++] = {t_in, cur_dead, t_rel, c1, c1 - cyc0, static_cast<float>(q / 192.0), static_cast<float>(g_rh_drift), static_cast<float>(per * 1000.0 / freq), cur_late, cur_regrid};
}
void controllers(std::uint64_t t, Uint32 q) {          // una vez por cuadro, en la liberacion
    const double qm = q / 192.0; q_ema = q_ema < 0 ? qm : q_ema + (qm - q_ema) / 30.0;
    const double dt = last_t ? std::min(0.1, static_cast<double>(t - last_t) / freq) : 0.0; last_t = t;
    const double e = (set_ms - q_ema) / set_ms;        // >0: cola baja
    if (g_rh_drift_on) {                               // correccion de DERIVA: remuestreo lento y simetrico +-0,5 % (integral solo cerca de la consigna)
        if (std::fabs(e) < 0.1) drift_i = std::max(-deriva_max, std::min(deriva_max, drift_i + 0.002 * e * dt));
        if (ff_on) {                                   // f4: base de remuestreo = 60 / tasa real de liberaciones (no realimenta al reloj)
            if (ff_last && n_frames > 120) {           // intervalos acotados a 2 T: mide la perdida cronica (cuadros algo largos), no una parada aislada
                const double d = std::min(2.0 * T60, static_cast<double>(t - ff_last)); ff_acc += d - ffd[ffi]; ffd[ffi] = d; ffi = (ffi + 1) % 600; if (ffn < 600) ++ffn;
                if (ffn >= 120) { const double tgt = std::max(1.0, std::min(1.0 + ff_max, ff_acc / (T60 * ffn))); ff_ratio += (tgt - ff_ratio) / 60.0; } }
            ff_last = t;
            ff_sum += ff_ratio; ++ff_n; ff_peak = std::max(ff_peak, ff_ratio);
        }
        g_rh_drift = ff_ratio * (1.0 + std::max(-deriva_max, std::min(deriva_max, drift_i + 0.015 * e)));
        drift_sum += g_rh_drift; drift_min = std::min(drift_min, g_rh_drift); drift_max = std::max(drift_max, g_rh_drift); ++n_ctl;
    }
    if (mode == B2) {                                  // deriva por velocidad de emulacion: periodo +-0,1 % (sigue al reloj de audio a largo plazo, como A0)
        if (std::fabs(e) < 0.1) pll_i = std::max(-0.001, std::min(0.001, pll_i - 0.0005 * e * dt));
        pll = std::max(-0.001, std::min(0.001, pll_i - 0.003 * e)); pll_sum += pll; ++n_ctl;
    }
}
void dump() {
    std::fprintf(stderr, "[rh] mode %d deficit %s frames %llu late %llu regrid %llu early %llu hr_waits %llu drift mean %.6f min %.6f max %.6f pll mean %.6f period_ms mean %.5f present_ms %.5f dwm_ms %.5f | deficit_stretch mean %.5f max %.5f active %llu/%llu\n",
        mode, acotada ? "acotada" : "reset", (unsigned long long)n_frames, (unsigned long long)n_late, (unsigned long long)n_regrid, (unsigned long long)n_early, (unsigned long long)n_hr,
        n_ctl && g_rh_drift_on ? drift_sum / n_ctl : 1.0, g_rh_drift_on ? drift_min : 1.0, g_rh_drift_on ? drift_max : 1.0, mode == B2 && n_ctl ? pll_sum / n_ctl : 0.0,
        n_frames ? per_sum / n_frames * 1000.0 / freq : 0.0, disp.load() * 1000.0 / freq, dwm_ticks * 1000.0 / freq, g_rh_def_n ? g_rh_def_sum / g_rh_def_n : 0.0, g_rh_def_max,
        (unsigned long long)g_rh_def_active, (unsigned long long)g_rh_def_n);
    std::fprintf(stderr, "[rh2] tope_waits %llu c1h def_frames %llu enter %llu exit %llu\n", (unsigned long long)n_tope, (unsigned long long)n_def_frames,
                 (unsigned long long)n_enter, (unsigned long long)n_exit);
    std::fprintf(stderr, "[rh4] ff %d ff_max %.4f ff_mean %.6f ff_final %.6f ff_peak %.6f | inyectar %d,%.1f n %llu | set_ms %.1f deriva_max %.4f\n", ff_on, ff_max,
        ff_n ? ff_sum / ff_n : 1.0, ff_ratio, ff_peak, inj_n, inj_ms, (unsigned long long)n_inj, set_ms, deriva_max);
    if (mode == B1C) std::fprintf(stderr, "[rh3] b1c lead_q %.2f lead_us final %.1f min %.1f max %.1f wake_late_us mean %.1f n %llu | spins %llu spin_us total %.0f | lim_binding %llu\n",
        lq_q, lq_us, n_lat ? lq_min : 0.0, lq_max, n_lat ? lat_sum / n_lat : 0.0, (unsigned long long)n_lat, (unsigned long long)n_spin, spin_t * 1e6 / freq, (unsigned long long)n_lim);
    if (!p57::on) return;
    if (FILE *f = std::fopen((p57::dir + "/rh_frames.csv").c_str(), "w")) {
        std::fprintf(f, "t_in,t_dead,t_rel,ee_cycles_abs,pace_cycles,q_ms,drift,period_ms,late,regrid\n");
        for (std::size_t i = 0; i < nfr; ++i) { const auto &x = frs[i]; std::fprintf(f, "%llu,%llu,%llu,%llu,%llu,%.2f,%.6f,%.5f,%u,%u\n", (unsigned long long)x.t_in, (unsigned long long)x.t_dead,
            (unsigned long long)x.t_rel, (unsigned long long)x.cyc, (unsigned long long)x.pcyc, x.q_ms, x.drift, x.per_ms, x.late, x.regrid); }
        std::fclose(f); }
}
// b1/b2/c1: liberacion por reloj del host (o de la pantalla). Devuelve el periodo usado.
double clock_release(std::uint64_t t_in, std::uint64_t &t_rel_out, std::uint32_t &sleeps) {
    double per = T60;
    if (mode == B2) per = T60 * (1.0 + pll);
    if (mode == C1 || mode == C1H) { if (n_frames % 300 == 0) dwm_refresh(); if (dwm_ticks > 0) per = std::min(T60 * 1.005, std::max(T60, dwm_ticks)); }
    per_sum += per;
    const double t = static_cast<double>(t_in);
    if (grid == 0.0) {                                  // primer cuadro: sin rafagas de llenado, precarga unica de silencio hasta la consigna
        grid = t; const Uint32 q = SDL_GetQueuedAudioSize(g_audio); const double need = set_ms * 192.0 - q;
        if (need > 0) { std::vector<std::int16_t> z(static_cast<std::size_t>(need / 4.0) * 2, 0); SDL_QueueAudio(g_audio, z.data(), static_cast<Uint32>(z.size() * 2)); p59::enq += z.size() * 2; }
    }
    else if (mode == B1B || mode == B1C) {              // b1b/b1c: rejilla mantenida; recupera retrasos tan rapido como permitan el suelo y el tope 60/s
        grid += per;
        if (t > grid + deuda * per) { grid = t; ++n_regrid; cur_regrid = 1; }
        grid = std::max(grid, last_rel + suelo_ms * freq / 1000.0);
    }
    else if (!acotada) {                                // sin rafagas: nunca antes de la liberacion anterior + T - 1 ms
        grid = std::max(grid + per, last_rel + per - freq / 1000.0);
    } else {                                            // recuperacion acotada
        grid += per;
        if (t > grid + 4.0 * per) { grid = t; ++n_regrid; cur_regrid = 1; }
        grid = std::max(grid, last_rel + 0.015 * freq);
    }
    const std::uint64_t dead = static_cast<std::uint64_t>(grid); cur_dead = dead;
    if (mode == B1C) {                                  // f3: plazo unico max(rejilla, tope 60/s) con adelanto calibrado
        const std::uint64_t lim = (tope && nring == 60) ? ring[ri] + static_cast<std::uint64_t>(freq) : 0;
        const std::uint64_t D = std::max(dead, lim);
        if (t_in > dead) { ++n_late; cur_late = 1; }
        const std::uint64_t L = ticks(lq_us);
        if (D > p57::now() + L) {
            const std::uint64_t tgt = D - L; hr_until(tgt); ++sleeps;
            const double err = static_cast<double>(static_cast<std::int64_t>(p57::now() - tgt)) * 1e6 / freq;   // retraso real de despertar (us)
            lat_sum += err; ++n_lat; lq_us += 8.0 * (lq_q - (err <= lq_us ? 1.0 : 0.0)); lq_us = std::max(0.0, std::min(1500.0, lq_us));
            lq_min = std::min(lq_min, lq_us); lq_max = std::max(lq_max, lq_us);
        }
        if (lim && p57::now() < lim) { ++n_spin; const std::uint64_t s0 = p57::now(); while (p57::now() < lim) YieldProcessor(); spin_t += static_cast<double>(p57::now() - s0); }   // estricto
        if (lim > dead) { ++n_tope; ++n_lim; } else if (p57::now() < dead) ++n_early;
        const std::uint64_t r = p57::now(); last_rel = static_cast<double>(r); t_rel_out = r;
        if (lim > dead + ticks(2000.0)) { grid = static_cast<double>(r); ++n_regrid; cur_regrid = 1; }   // el tope perdona la deuda (sin eco)
        return per;
    }
    if (t_in > dead) { ++n_late; cur_late = 1; }
    else {
        const std::uint64_t lead = ticks(lead_us);
        if (dead > t_in + lead) { hr_until(dead - lead); ++sleeps; }
        if (p57::now() < dead) ++n_early;               // dentro del cuanto del temporizador: se libera ya (<= lead antes)
    }
    if (mode == C1H) {                                  // c1h: deteccion de deficit -> camino A1
        late_mask = (late_mask << 1) | cur_late;
        const Uint32 qn = SDL_GetQueuedAudioSize(g_audio);
        if (n_frames > 120 && ((__builtin_popcountll(late_mask & ((1ull << 60) - 1)) >= 5 && qn < 55u * 192u) || qn < 20u * 192u)) { c1h_def = true; g_rh_clock = false; ++n_enter; ok_run = 0; late_mask = 0; }
    }
    const bool topado = tope_wait();
    const std::uint64_t r = p57::now(); last_rel = static_cast<double>(r); t_rel_out = r;
    if (topado) { grid = static_cast<double>(r); ++n_regrid; cur_regrid = 1; }   // el tope perdona la deuda: sin eco del ultimo segundo
    return per;
}
} // namespace rh
#endif
#if defined(F1_RELOJ) && F1_RELOJ
namespace fid {                                         // F2: audio emulado antes de cualquier remuestreo (FNV-1a) y CPU por hilo en la ventana medida
std::uint64_t spu_frames = 0, spu_fnv = 1469598103934665603ull; DWORD main_tid = 0, ee_tid = 0, vu_tid = 0;
void spu(const std::int16_t *s, std::size_t frames) {
    const auto *b = reinterpret_cast<const unsigned char *>(s);
    for (std::size_t i = 0, n = frames * 4; i < n; ++i) { spu_fnv ^= b[i]; spu_fnv *= 1099511628211ull; }
    spu_frames += frames;
}
struct Th { DWORD tid; double s; };
std::vector<Th> snap0; std::uint64_t t_snap0 = 0; unsigned long long bench_a = 0, bench_b = 0; bool done = false; std::string out;
std::vector<Th> snap() {
    std::vector<Th> v; HANDLE h = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); if (h == INVALID_HANDLE_VALUE) return v;
    THREADENTRY32 te{}; te.dwSize = sizeof te; const DWORD pid = GetCurrentProcessId();
    const auto sec = [](FILETIME f) { return static_cast<double>((static_cast<std::uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 1e7; };
    if (Thread32First(h, &te)) do {
        if (te.th32OwnerProcessID != pid) continue;
        HANDLE t = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID); if (!t) continue;
        FILETIME c, e, k, u; if (GetThreadTimes(t, &c, &e, &k, &u)) v.push_back({te.th32ThreadID, sec(k) + sec(u)});
        CloseHandle(t);
    } while (Thread32Next(h, &te));
    CloseHandle(h); return v;
}
std::string desc(DWORD tid) {
    using Fn = HRESULT(WINAPI *)(HANDLE, PWSTR *);
    static Fn fn = reinterpret_cast<Fn>(reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription")));
    std::string r; if (!fn) return r; HANDLE t = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid); if (!t) return r; PWSTR w = nullptr;
    if (SUCCEEDED(fn(t, &w)) && w) { for (const wchar_t *p = w; *p && r.size() < 24; ++p) r += (*p > 32 && *p < 127 && *p != ':') ? static_cast<char>(*p) : '_'; LocalFree(w); }
    CloseHandle(t); return r;
}
void on_frame() {                                       // hilo EE, una vez por cuadro: instantaneas al inicio y al final de la ventana PS2_BENCH
    if (!ee_tid) { ee_tid = GetCurrentThreadId(); if (const char *b = std::getenv("PS2_BENCH")) std::sscanf(b, "%llu,%llu", &bench_a, &bench_b); }
    if (!bench_b || done) return;
    const unsigned long long f = static_cast<unsigned long long>(ps2::frame_count());
    if (f + 1 == bench_a) { snap0 = snap(); t_snap0 = p57::now(); }
    else if (f == bench_b && t_snap0) {
        done = true; const auto s1 = snap(); const double wall = static_cast<double>(p57::now() - t_snap0) / static_cast<double>(SDL_GetPerformanceFrequency());
        std::vector<std::pair<double, DWORD>> d; double tot = 0;
        for (const auto &x : s1) { double s0 = 0; for (const auto &y : snap0) if (y.tid == x.tid) s0 = y.s; d.push_back({x.s - s0, x.tid}); tot += x.s - s0; }
        std::sort(d.begin(), d.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        char buf[192]; std::snprintf(buf, sizeof buf, "[hilos] wall_s %.3f total_pct %.1f n %u |", wall, 100.0 * tot / wall, static_cast<unsigned>(d.size())); out = buf;
        for (std::size_t i = 0; i < d.size() && i < 12; ++i) {
            const DWORD t = d[i].second; const char *lab = t == ee_tid ? "EE" : t == main_tid ? "MAIN" : t == vu_tid ? "VU1" : "otro";
            std::snprintf(buf, sizeof buf, " %s:%lu:%s:%.1f", lab, static_cast<unsigned long>(t), desc(t).c_str(), 100.0 * d[i].first / wall); out += buf;
        }
    }
}
void dump() {
    std::fprintf(stderr, "[fid] spu_frames %llu spu_fnv %016llx\n", (unsigned long long)spu_frames, (unsigned long long)spu_fnv);
    if (!out.empty()) std::fprintf(stderr, "%s\n", out.c_str());
}
} // namespace fid
#endif
void pace() { ps2::cost::Scope scope(15);
#if defined(F1_RELOJ) && F1_RELOJ
    fid::on_frame();
#endif
    const PaceTimer timer;
    if (g_audio) {
#if defined(P59_PACER) && P59_PACER
        if (p59::on) {
#if defined(F3_P4_AUDIO) && F3_P4_AUDIO
            f3a::adapt_target(p57::now());
#endif
            const std::uint64_t f1ms = SDL_GetPerformanceFrequency() / 1000;
            p57::Frame dummy{}; p57::Frame &fr = (p57::on && p57::nf < p57::kF) ? p57::frames[p57::nf] : dummy;
#if defined(F1_RELOJ) && F1_RELOJ
            rh::inyectar();
#endif
            const std::uint64_t t_in = p57::now(); fr.t_in = t_in; fr.delays = 0; fr.dsum_us = 0; fr.dmax_us = 0;
            Uint32 q = SDL_GetQueuedAudioSize(g_audio); fr.q_in = q; p59::observe(t_in, p59::enq - q);
            p59::Rel rl{}; rl.t_in = t_in; rl.q_in = q; rl.e = p59::enq;
            std::uint32_t mode = 1, reason = 0, sleeps = 0, spacing = 0; double spin_us = 0; std::uint64_t target = 0;
#if defined(F1_RELOJ) && F1_RELOJ
            rh::frame_begin();
            if (rh::mode >= rh::B1 && !rh::c1h_def) {                                    // reloj del host / pantalla: el audio no frena al EE
                std::uint64_t t_rel = 0; const double per = rh::clock_release(t_in, t_rel, sleeps);
                p59::last_release = t_rel; q = SDL_GetQueuedAudioSize(g_audio); p59::observe(t_rel, p59::enq - q); fr.q_out = q;
                rh::controllers(t_rel, q); rh::frame_end(t_in, t_rel, q, per);
                rl.t_target = rh::cur_dead; rl.t_rel = t_rel; rl.chat = p59::chat_out; rl.mode = 4; rl.reason = rh::cur_late; rl.sleeps = sleeps; rl.spin_us = 0;
                if (p59::nrl < p59::rels.size()) p59::rels[p59::nrl++] = rl;
                if (p57::on && p57::nf < p57::kF) { fr.t_out = t_rel; fr.cpu_out = p57::cpu(); fr.audio_calls = p57::a_calls; fr.audio_frames = p57::a_frames; p57::a_calls = 0; p57::a_frames = 0; ++p57::nf; }
                return;
            }
#endif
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
#if defined(F1_RELOJ) && F1_RELOJ
                    if (rh::mode == rh::A1 || rh::mode == rh::A2 || rh::mode == rh::C1H) {
                        const bool obs = !audio_ok && goal <= t;                              // la estimacion necesita una observacion nueva
                        const std::uint64_t pre = rh::ticks(rh::lead_us + (rh::mode == rh::A2 ? 200.0 : 0.0));
                        if (obs || goal > t + pre) {
                            const std::uint64_t t0 = p57::now(); rh::hr_until(obs ? t0 + 1 : goal - pre); const std::uint64_t t1 = p57::now(); ++sleeps;
                            const double d = static_cast<double>(t1 - t0) * 1e6 / static_cast<double>(SDL_GetPerformanceFrequency()); ++fr.delays; fr.dsum_us += d; if (d > fr.dmax_us) fr.dmax_us = d;
                            q = SDL_GetQueuedAudioSize(g_audio); p59::observe(t1, p59::enq - q);
                            if (p57::on && p57::nd < p57::kD) p57::delays[p57::nd++] = {static_cast<std::uint32_t>(p57::nf), t0, t1, q};
                        } else if (rh::mode == rh::A2 && spin_us < rh::spin_cap_us) {
                            const std::uint64_t s0 = p57::now(); const std::uint64_t until = std::min(goal, s0 + rh::ticks(rh::spin_cap_us - spin_us));
                            while (p57::now() < until) YieldProcessor();
                            spin_us += static_cast<double>(p57::now() - s0) * 1e6 / static_cast<double>(SDL_GetPerformanceFrequency());
                        } else { ++rh::n_early; break; }                                     // dentro del cuanto del temporizador: liberar ya
                        continue;
                    }
#endif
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
#if defined(F1_RELOJ) && F1_RELOJ
            rh::tope_wait();
#endif
            const std::uint64_t t_rel = p57::now(); p59::last_release = t_rel; if (spacing) ++p59::n_spacing;
            if (mode == 0 || p59::allowed == 0) p59::allowed = t_rel;                    // fallback frames re-anchor the grid
            q = SDL_GetQueuedAudioSize(g_audio); fr.q_out = q;
            rl.t_target = target; rl.t_rel = t_rel; rl.chat = p59::chat_out; rl.mode = mode; rl.reason = reason; rl.sleeps = sleeps; rl.spacing = spacing; rl.spin_us = spin_us;
            if (p59::nrl < p59::rels.size()) p59::rels[p59::nrl++] = rl;
#if defined(F1_RELOJ) && F1_RELOJ
            rh::cur_dead = target; rh::frame_end(t_in, t_rel, q, 0.0);
            if (rh::mode == rh::C1H && rh::c1h_def) {          // c1h: vuelta al reloj de pantalla tras 180 cuadros con holgura y cola >= 60 ms
                ++rh::n_def_frames; rh::ok_run = (sleeps > 0 && q >= 60 * kAudioBytesPerMs) ? rh::ok_run + 1 : 0;
                if (rh::ok_run >= 180) { rh::c1h_def = false; g_rh_clock = true; rh::grid = static_cast<double>(t_rel); rh::last_rel = rh::grid; ++rh::n_exit; rh::late_mask = 0; }
            }
#endif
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
    const std::uint64_t now = p57::now();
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

}  // el registro vive fuera del espacio anonimo
namespace sesion {
void escribe(const char *t) {
#if defined(PS2_DIAG_ASYNC_LOG) && PS2_DIAG_ASYNC_LOG
    if (g_diag_log.running()) { g_diag_log.post("%s\n", t); return; }
#endif
    std::fprintf(stderr, "%s\n", t);
}
void evento(int que, int a, int b) {
    if (!activo()) return;
    const char *n = que == SDL_WINDOWEVENT_FOCUS_LOST ? "foco perdido" : que == SDL_WINDOWEVENT_FOCUS_GAINED ? "foco recuperado" : que == SDL_WINDOWEVENT_MINIMIZED ? "minimizada" : que == SDL_WINDOWEVENT_RESTORED ? "restaurada" : que == SDL_WINDOWEVENT_MAXIMIZED ? "maximizada" : que == SDL_WINDOWEVENT_SIZE_CHANGED ? "tamano" : nullptr;
    if (!n) return;
    char t[120];
    if (que == SDL_WINDOWEVENT_SIZE_CHANGED) std::snprintf(t, sizeof t, "[ventana] f %llu %s %dx%d", (unsigned long long)ps2::frame_count(), n, a, b);
    else std::snprintf(t, sizeof t, "[ventana] f %llu %s", (unsigned long long)ps2::frame_count(), n);
    escribe(t);
    if (que == SDL_WINDOWEVENT_FOCUS_LOST) ++g_total.perdidas;
    if (que == SDL_WINDOWEVENT_MINIMIZED) ++g_total.minimizadas;
}
// Una linea por segundo. Los tiempos son de trabajo por cuadro de juego; lo que no se puede medir sale como n/d.
void segundo(double s, double imagenes, double cpu_s, double emu_ms, double vu_ms, double gs_ms, bool hay_gpu, double gpu_ms, double cola) {
    if (!activo() || !ps2::gs::igs::g_on) return;
    static std::uint64_t ticks0 = 0, saltadas0 = 0, cortes0 = 0; static double espera0 = 0, silencio0 = 0; static std::string vivo;
    const std::uint64_t ticks = ps2::frame_count(), saltadas = ps2::gs::skipped_presents();
    const double espera = ps2::gs::igs::gpu_wait_ms();
    const double n = std::max(1.0, static_cast<double>(ticks - ticks0));
    const std::string ahora = ps2::gs::igs::session_live();
    if (!ticks0) {
        escribe(("[sesion] " + ps2::gs::igs::session_fixed()).c_str());
        escribe(("[sesion] controlador " + controlador(ps2::gs::igs::device()) + " | " + (ps2::g_horplus || ps2::g_options.widescreen ? "16:9" : "4:3")).c_str());
        escribe("[sesion] de fabrica, sin opcion para quitarlas: IronGS, agrupacion de primitivas, espera agrupada de VU1, presentacion independiente");
    }
    if (ahora != vivo) { escribe(("[sesion] f " + std::to_string(ticks) + " " + ahora).c_str()); vivo = ahora; }
    const Uint32 fl = SDL_GetWindowFlags(g_window);
    const bool foco = fl & SDL_WINDOW_INPUT_FOCUS, mini = fl & SDL_WINDOW_MINIMIZED;
#if defined(P59_PACER) && P59_PACER
    const bool hay_audio = p59::on;
    const double silencio = std::atomic_ref<double>(p59::silence).load(std::memory_order_relaxed) / 192.0;
    const std::uint64_t cortes = std::atomic_ref<std::uint64_t>(p59::n_starve).load(std::memory_order_relaxed);
#else
    const bool hay_audio = false; const double silencio = 0; const std::uint64_t cortes = 0;
#endif
    if (ticks0) {   // el primer segundo incluye el arranque: solo fija el origen
        const auto trabajo = [&](double esperado) { return std::max(0.0, s * 1000.0 - esperado) / n; };
        char g[24] = "n/d", a[48] = "n/d", t[300];
        if (hay_gpu) std::snprintf(g, sizeof g, "%.2f", gpu_ms / n);
        if (hay_audio) std::snprintf(a, sizeof a, "%.0f cortes %llu", silencio - silencio0, (unsigned long long)(cortes - cortes0));
        std::snprintf(t, sizeof t, "[s] f %llu sim %.1f img %.1f calladas %llu | ms/cuadro ee %.1f vu1 %.1f gs %.1f gpu %s espera_gpu %.1f | cpu %.0f%% | audio cola %.0f silencio_ms %s | foco %s%s%s",
                      (unsigned long long)ticks, n / s, imagenes / s, (unsigned long long)(saltadas - saltadas0), trabajo(emu_ms), trabajo(vu_ms), trabajo(gs_ms), g, (espera - espera0) / n, cpu_s / s * 100.0, cola, a,
                      foco ? "si" : "no", mini ? " minimizada" : "", fl & SDL_WINDOW_FULLSCREEN ? " pantalla completa" : "");
        escribe(t);
        g_total.s += s, g_total.imagenes += imagenes, g_total.cuadros += n, g_total.lentos += imagenes / s < 0.9 * n / s || n / s < 54.0 ? s : 0.0;
        if (!foco) g_total.sin_foco += s;
        if (mini) g_total.mini += s;
        g_total.silencio += silencio - silencio0, g_total.audio = hay_audio, g_total.optimizaciones = ps2::gs::igs::session_optimizations();
    }
    ticks0 = ticks, saltadas0 = saltadas, cortes0 = cortes, espera0 = espera, silencio0 = silencio;
}
void fin() {
    if (!activo() || g_total.s <= 0) return;
    char a[32] = "no disponible";
    if (g_total.audio) std::snprintf(a, sizeof a, "%.0f ms", g_total.silencio);
    std::fprintf(stderr, "[sesion-fin] %.0f s | simulacion %.1f | imagenes %.1f por segundo | segundos lentos %.0f | silencio %s | sin foco %.0f s (%d veces) | minimizada %.0f s (%d veces) | imagenes calladas %llu | %s\n", g_total.s, g_total.cuadros / g_total.s,
                 g_total.imagenes / g_total.s, g_total.lentos, a, g_total.sin_foco, g_total.perdidas, g_total.mini, g_total.minimizadas, (unsigned long long)ps2::gs::skipped_presents(), g_total.optimizaciones.c_str());
}
}
namespace {

void show_speed() {
    static std::uint64_t start = 0, frames = 0;
    static double cpu_start = 0.0, gpu_start = 0.0, emu_start = 0.0, vu_start = 0.0, gs_start = 0.0;
    static std::uint64_t interpreted_start = 0, last_frame = 0, ticks_start = 0;
    static double longest = 0.0, igs_start = 0.0;
    const auto emu_idle = [] { return ps2::thread_waited_ms(0) + g_paced_ms.load(); };
    const std::uint64_t now = p57::now();
    if (g_medir_de_nuevo.load(std::memory_order_relaxed)) g_medir_de_nuevo.store(false), start = frames = last_frame = ticks_start = 0, longest = 0.0;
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
    if (monitor_f1::nivel()) {
        if (last_frame) longest = std::max(longest, static_cast<double>(now - last_frame) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency()));
        last_frame = now;
        if (!ticks_start) ticks_start = ps2::frame_count();
    }
    const double seconds = static_cast<double>(now - start) / static_cast<double>(SDL_GetPerformanceFrequency());
    if (seconds < 1.0) return;
    const double cpu = process_cpu_seconds(), gpu = ps2::gpu_busy_ms(), emu = emu_idle(), vu = ps2::vu_thread_idle_ms(), gs = ps2::thread_waited_ms(2);
    const std::uint64_t interpreted = ps2::vu1_interpreted_calls();
    char title[256];
    const double queued = g_audio ? SDL_GetQueuedAudioSize(g_audio) / static_cast<double>(kAudioBytesPerMs) : 0.0;
    const double igs = ps2::gs::igs::g_on ? ps2::gs::igs::gpu_ms() : 0.0;   // IronGS mide aparte; el otro contador es del motor antiguo y daba 0
    const bool has_gpu = ps2::gs::igs::g_on ? igs > 0.0 : gpu > 0.0;         // sin marcas de tiempo no hay dato: nunca un 0 % falso
    static double igs_title = 0.0;
    char gpu_text[16] = "n/d";
    if (has_gpu) std::snprintf(gpu_text, sizeof gpu_text, "%.0f%%", (ps2::gs::igs::g_on ? igs - igs_title : gpu - gpu_start) / (seconds * 10.0));
    std::snprintf(title, sizeof title, "Tekken Tag Tournament \xE2\x80\x94 Native Recomp  %.1f fps  CPU %.0f%%  GPU %s  idle emu %.0f%% vu %.0f%% gs %.0f%%  RAM %.0f MB  audio %.0f ms",
                  static_cast<double>(frames) / seconds, (cpu - cpu_start) / seconds * 100.0, gpu_text,
                  (emu - emu_start) / (seconds * 10.0), (vu - vu_start) / (seconds * 10.0), (gs - gs_start) / (seconds * 10.0), resident_mb(), queued);
    sesion::segundo(seconds, static_cast<double>(frames), cpu - cpu_start, emu - emu_start, vu - vu_start, gs - gs_start, has_gpu, igs - igs_title, queued);
    igs_title = igs;
    if (interpreted > interpreted_start) {
        const std::size_t used = std::strlen(title);
        std::snprintf(title + used, sizeof title - used, "  vu1 interpreted %.0f/s", static_cast<double>(interpreted - interpreted_start) / seconds);
    }
    if (monitor_f1::nivel()) {
        const double busy = monitor_f1::nivel() == 2 ? ps2::gs::igs::gpu_ms() : 0.0;
        monitor_f1::Datos d;
        d.fps = static_cast<double>(frames) / seconds, d.velocidad = static_cast<double>(ps2::frame_count() - ticks_start) / seconds / (60000.0 / 1001.0) * 100.0;
        d.cuadro = seconds * 1000.0 / static_cast<double>(frames), d.cuadro_max = longest, d.gpu_ms = (busy - igs_start) / static_cast<double>(frames);
        d.cpu = (cpu - cpu_start) / seconds * 100.0;
        const auto work = [&](double waited) { return std::clamp(100.0 - waited / (seconds * 10.0), 0.0, 100.0); };
        d.ee = work(emu - emu_start), d.vu = work(vu - vu_start), d.gs = work(gs - gs_start), d.ram = resident_mb(), d.audio = queued;
        monitor_f1::resumen(d);
        ticks_start = ps2::frame_count(), longest = 0.0, igs_start = busy;
    }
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

int ganancia(int v) { return v * v * 65536 / 10000; }   // curva cuadratica: la mitad del mando suena a la mitad
void queue_audio(const std::int16_t *samples, std::size_t frames) {
#if defined(F1_RELOJ) && F1_RELOJ
    fid::spu(samples, frames);
#endif
    const int gain = g_ganancia.load(std::memory_order_relaxed);
    static std::vector<std::int16_t> scaled;
    if (gain != 65536) {
        scaled.resize(frames * 2);
        for (std::size_t i = 0; i < frames * 2; ++i) scaled[i] = static_cast<std::int16_t>((static_cast<std::int64_t>(samples[i]) * gain) >> 16);
        samples = scaled.data();
    }
#if defined(P57_TRACE) && P57_TRACE
    if (p57::on) {
        const Uint32 q = SDL_GetQueuedAudioSize(g_audio); const bool drop = q > 500 * kAudioBytesPerMs;
        if (p57::na < p57::kA) p57::aq[p57::na++] = {p57::now(), q, drop ? 0u : static_cast<std::uint32_t>(frames)}; else p57::ovf = true;
        ++p57::a_calls; if (!drop) p57::a_frames += static_cast<std::uint32_t>(frames);
        if (drop) return;
#if defined(P59_PACER) && P59_PACER
#if defined(F3_P4_AUDIO) && F3_P4_AUDIO
        if (p59::on) { p59::observe(p57::now(), p59::enq - q); p59::enq += f3a::submit(g_audio, samples, frames, q); return; }
#else
        if (p59::on) { p59::observe(p57::now(), p59::enq - q); p59::enq += static_cast<std::uint64_t>(frames) * 4u; }
#endif
#endif
        SDL_QueueAudio(g_audio, samples, static_cast<Uint32>(frames * 4));
        return;
    }
#endif
#if defined(P59_PACER) && P59_PACER
#if defined(F3_P4_AUDIO) && F3_P4_AUDIO
    if (p59::on) { const Uint32 q = SDL_GetQueuedAudioSize(g_audio); if (q > 500 * kAudioBytesPerMs) return; p59::observe(p57::now(), p59::enq - q);
        p59::enq += f3a::submit(g_audio, samples, frames, q); return; }
#else
    if (p59::on) { const Uint32 q = SDL_GetQueuedAudioSize(g_audio); if (q > 500 * kAudioBytesPerMs) return; p59::observe(p57::now(), p59::enq - q); p59::enq += static_cast<std::uint64_t>(frames) * 4u;
        SDL_QueueAudio(g_audio, samples, static_cast<Uint32>(frames * 4)); return; }
#endif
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
    // Silicio F5: PS2_DPI_AWARE=1 makes window and swap chain sizes physical pixels on scaled (HiDPI) Windows displays,
    // so 1440p/2160p outputs are rendered at that size instead of being upscaled by the compositor. Off by default.
    if (const char *dpi = std::getenv("PS2_DPI_AWARE"); dpi && std::strcmp(dpi, "0") != 0) SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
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
    int display = 0;
    if (const char *name = std::getenv("PS2_DISPLAY"); name && *name) {
        struct Find { const char *name; RECT r; bool ok; } find{name, {}, false};
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM p) -> BOOL {
            Find &f = *reinterpret_cast<Find *>(p);
            MONITORINFOEXA i{}; i.cbSize = sizeof i;
            if (GetMonitorInfoA(m, &i) && !std::strcmp(i.szDevice, f.name)) f.r = i.rcMonitor, f.ok = true;
            return !f.ok;
        }, reinterpret_cast<LPARAM>(&find));
        bool found = false;
        for (int i = 0; find.ok && !found && i < SDL_GetNumVideoDisplays(); ++i) {
            SDL_Rect r;
            if (!SDL_GetDisplayBounds(i, &r) && r.x == find.r.left && r.y == find.r.top) display = i, found = true;
        }
        std::fprintf(stderr, "[window] display %s %s: %d of %d\n", name, found ? "found" : "not found, using the main one", display + 1, SDL_GetNumVideoDisplays());
    }
    int first_w = std::getenv("PS2_NATIVE_OUTPUT") ? 640 : ((ps2::g_options.widescreen || ps2::g_horplus) ? 1280 : 960), first_h = std::getenv("PS2_NATIVE_OUTPUT") ? 448 : 720;
    if (const char *size = std::getenv("PS2_OUTPUT_SIZE")) {
        int width = 0, height = 0; char tail = 0;
        SDL_Rect room{};
        if (std::sscanf(size, "%dx%d%c", &width, &height, &tail) == 2 && width >= 640 && width <= 7680 && height >= 448 && height <= 4320) {
            if (std::getenv("PS2_DISPLAY") && !SDL_GetDisplayUsableBounds(display, &room) && (width > room.w || height > room.h - 40)) {  // no cabe: se reduce sin deformar
                const double k = std::min(static_cast<double>(room.w) / width, static_cast<double>(room.h - 40) / height);
                width = static_cast<int>(width * k), height = static_cast<int>(height * k);
            }
            first_w = width, first_h = height;
        }
    }
    g_window = SDL_CreateWindow("Tekken Tag Tournament \xE2\x80\x94 Native Recomp", SDL_WINDOWPOS_CENTERED_DISPLAY(display), SDL_WINDOWPOS_CENTERED_DISPLAY(display), first_w, first_h, flags);
    if (!g_window) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return false;
    }
    // TP2: window presentation only; no emulation or pacer changes.
    if (auto *icon = SDL_CreateRGBSurfaceFrom(tp2_icon,64,64,32,64*4,0xFF,0xFF00,0xFF0000,0xFF000000)) {
        SDL_SetWindowIcon(g_window,icon); SDL_FreeSurface(icon);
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
#if defined(F2_VPAD_TEST) && F2_VPAD_TEST
    vpad_attach();
#endif
    read_input_settings();
    std::fprintf(stderr,"[input] SDL joysticks=%d\n",SDL_NumJoysticks());
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        if (SDL_IsGameController(i)) open_pad(i);
    if (fullscreen) SDL_ShowCursor(SDL_DISABLE);
    return true;
}

int run_window(const std::function<int()> &emulate) {
    ps2::init_graphics();
    if (const char *e = std::getenv("PS2_VOLUME")) { const int v = std::clamp(std::atoi(e), 0, 100); std::fprintf(stderr, "[audio] volume %d\n", v); g_ganancia.store(ganancia(v)); }
    g_gpu_present = attach_gpu();
    std::fprintf(stderr, "[window] %s\n", g_gpu_present ? (std::getenv("PS2_GS") && !std::strcmp(std::getenv("PS2_GS"), "irongs") ? "presenting through IronGS" : "presenting through WebGPU") : "presenting through SDL");
    if (!g_gpu_present && !create_renderer()) return 1;
    monitor_f1::g_nivel = monitor_f1::inicial();
    if (monitor_f1::nivel()) {
        SDL_SysWMinfo info;
        SDL_VERSION(&info.version);
        if (SDL_GetWindowWMInfo(g_window, &info)) monitor_f1::empezar(info.info.win.window);
    }
    const bool threads = !std::getenv("PS2_ONE_THREAD") && !std::getenv("PS2_TIME") && ps2::g_options.frames_dir.empty();
    if (!threads) {
        ps2::g_options.on_vblank = on_vblank;
        return emulate();
    }
    ps2::g_options.on_vblank = [] {
#if defined(P57_TRACE) && P57_TRACE
        if (p57::on && p57::nf < p57::kF) { auto &fr = p57::frames[p57::nf]; fr.t_hook = p57::now(); fr.cpu_hook = p57::cpu(); ps2::post_present(); fr.t_post = p57::now(); im::gate(); pace(); return; }
#endif
        ps2::post_present();
        im::gate();
        pace();
    };
#if defined(PS2_DIAG_ASYNC_LOG) && PS2_DIAG_ASYNC_LOG
    if (std::getenv("PS2_BENCH")) g_diag_log.start();
#endif
#if defined(P57_TRACE) && P57_TRACE
    p57::init();
#if defined(P59_PACER) && P59_PACER
    p59::initialize();
#if defined(F3_P4_AUDIO) && F3_P4_AUDIO
    if (p59::on) f3a::init();
#if defined(F1_RELOJ) && F1_RELOJ
    if (p59::on) rh::init();
    fid::main_tid = GetCurrentThreadId();
#endif
#endif
#endif
#endif
    im::start();
    ps2::start_render_thread();
#if defined(F2_P3_THREADS) && F2_P3_THREADS && defined(_WIN32)
    HANDLE vu_handle = nullptr;
    if (!std::getenv("PS2_NO_VU_THREAD")) {
        ps2::start_vu_thread();
        std::thread vu(ps2::run_vu_thread);
        DuplicateHandle(GetCurrentProcess(), vu.native_handle(), GetCurrentProcess(), &vu_handle, 0, FALSE, DUPLICATE_SAME_ACCESS);
        vu.detach();
    }
#else
    if (!std::getenv("PS2_NO_VU_THREAD")) {
        ps2::start_vu_thread();
#if defined(F1_RELOJ) && F1_RELOJ
        { std::thread v(ps2::run_vu_thread); fid::vu_tid = GetThreadId(v.native_handle()); v.detach(); }
#else
        std::thread(ps2::run_vu_thread).detach();
#endif
    }
#endif
    std::atomic<bool> done{false};
    int result = 0;
    std::thread emulation([&] {
        result = emulate();
        done.store(true);
        ps2::wake_render_thread();
    });
#if defined(F2_P3_THREADS) && F2_P3_THREADS && defined(_WIN32)
    place_threads(emulation.native_handle(), vu_handle, GetCurrentThread());
    if (vu_handle) CloseHandle(vu_handle);
#endif
    const std::function<void(const std::uint32_t *, std::uint32_t, std::uint32_t)> copy = show_pixels, none;
    while (!done.load()) {
        poll();
#if defined(P57_TRACE) && P57_TRACE
        { const ps2::Rendered rd = ps2::render_pending(g_gpu_present, g_gpu_present ? none : copy, show_speed, 8.0);
#if defined(F1_RELOJ) && F1_RELOJ
          if (rd == ps2::Rendered::presented) rh::on_present(p57::now());
#endif
          if (p57::on && rd == ps2::Rendered::presented) { if (p57::np < p57::kP) p57::pr[p57::np++] = {p57::now(), p57::cpu()}; else p57::ovf = true; }
          if (rd == ps2::Rendered::idle) { im::idle(); ps2::wait_render_work(4); } }
#else
        if (ps2::render_pending(g_gpu_present, g_gpu_present ? none : copy, show_speed, 8.0) == ps2::Rendered::idle) ps2::wait_render_work(4);
#endif
    }
    emulation.join();
    sesion::fin();
#if defined(P57_TRACE) && P57_TRACE
    p57::dump();
#if defined(P59_PACER) && P59_PACER
    p59::dump();
#if defined(F3_P4_AUDIO) && F3_P4_AUDIO
    f3a::dump();
#if defined(F1_RELOJ) && F1_RELOJ
    if (p59::on) rh::dump();
    fid::dump();
#endif
#endif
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
    im::finish();
    monitor_f1::acabar();
    ps2::shutdown_graphics();
    SDL_Quit();
    im::relaunch();
    if (im::g_code) result = im::g_code;
    std::fflush(nullptr);
    std::_Exit(result);
}
