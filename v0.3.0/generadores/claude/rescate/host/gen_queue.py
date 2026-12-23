# Claude rescate host diagnostic - instrumented copy of the F61E gs queue.
# F61E's ps2runtime.lib member queue.cpp.obj == work/tekken-phase44-profile/runtime/src/gs/queue.cpp compiled at that path with the
# phase47 command (-DPS2_WIN_QUEUE_WAKEUP=1 -O3 -DP45_VU_SPIN_US=20 -DP47_SPSC_FULLWAIT_FIX=1 ...): verified identical (dc798028...).
#   queue_p70.cpp : that source + P70_QUEUE log (only with -DP70_QUEUE=1):
#     every consumer sleep that reaches the condition variable (Ring::wait_for_work): QPC enter/exit, ring, timeout,
#     posts / notifying posts by the producer during the sleep, whether work was present at exit; events >= 1 ms are stored
#     (lock-free append, preallocated), all sleeps are counted in a duration histogram; plus SPSC check: posts per ring coming from
#     a thread different from the first producer seen on that ring. Dump called by the host after the emulation thread joined.
# The original file is only read.
from pathlib import Path
import hashlib
HERE = Path(__file__).parent; SRC = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/work/tekken-phase44-profile/runtime/src/gs/queue.cpp')
NL = chr(10); BS = chr(92)
s = SRC.read_text()
def rep(old, new):
    global s
    assert s.count(old) == 1, old; s = s.replace(old, new)
rep('#include "queue.hpp"' + NL, '#include "queue.hpp"' + NL + '''#if defined(P70_QUEUE) && P70_QUEUE
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#endif
''')
diag = '''#if defined(P70_QUEUE) && P70_QUEUE
namespace p70q {
struct Ev { std::uint64_t t0, t_locked, t1, nt_lock, nt_done; std::uint32_t ring, timeout_ms, posts_d, notified_d, work_at_exit, waiting_exit; };
constexpr std::uint32_t kN = 1u << 20;
Ev *ev = new Ev[kN]; std::atomic<std::uint32_t> n{0};
std::atomic<std::uint64_t> posts[2], notified[2], foreign[2], sleeps[2], hist[2][8];   // hist: <1, 1-4, 4-8, 8-16, 16-32, 32-48, 48-60, >=60 ms
std::atomic<std::uint32_t> owner[2];
std::atomic<std::uint64_t> nt_lock[2], nt_done[2];   // producer: QPC before taking the mutex / after notify_one (last notify)
inline std::uint64_t qpc() { LARGE_INTEGER x; QueryPerformanceCounter(&x); return static_cast<std::uint64_t>(x.QuadPart); }
inline std::uint64_t qfreq() { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return static_cast<std::uint64_t>(x.QuadPart); }
}
#endif
'''
rep('Ring g_render, g_vu;' + NL, 'Ring g_render, g_vu;' + NL + diag)
rep('''#if defined(_WIN32) && defined(PS2_WIN_QUEUE_WAKEUP) && PS2_WIN_QUEUE_WAKEUP
    if (consumer_waiting_.exchange(0)) {
#if defined(P45_W1_COUNT) && P45_W1_COUNT''', '''#if defined(_WIN32) && defined(PS2_WIN_QUEUE_WAKEUP) && PS2_WIN_QUEUE_WAKEUP
    const bool p70_flag = consumer_waiting_.exchange(0);
#if defined(P70_QUEUE) && P70_QUEUE
    { const int k = this == &p70_vu() ? 0 : 1; const std::uint32_t me = GetCurrentThreadId(); std::uint32_t o = p70q::owner[k].load(std::memory_order_relaxed);
      if (!o) { p70q::owner[k].compare_exchange_strong(o, me); o = p70q::owner[k].load(); }
      if (o != me) p70q::foreign[k].fetch_add(1, std::memory_order_relaxed);
      p70q::posts[k].fetch_add(1, std::memory_order_relaxed); if (p70_flag) p70q::notified[k].fetch_add(1, std::memory_order_relaxed); }
#endif
    if (p70_flag) {
#if defined(P45_W1_COUNT) && P45_W1_COUNT''')
rep('    std::unique_lock<std::mutex> lock(wake_mutex_);' + NL, '''#if defined(P70_QUEUE) && P70_QUEUE
    const int p70_k = this == &p70_vu() ? 0 : 1; const std::uint64_t p70_t0 = p70q::qpc();
    const std::uint64_t p70_p0 = p70q::posts[p70_k].load(), p70_n0 = p70q::notified[p70_k].load();
#endif
    std::unique_lock<std::mutex> lock(wake_mutex_);
#if defined(P70_QUEUE) && P70_QUEUE
    const std::uint64_t p70_tl = p70q::qpc();
#endif
''')
rep('    else wake_cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms), woken);' + NL, '''    else wake_cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms), woken);
#if defined(P70_QUEUE) && P70_QUEUE
    { const std::uint64_t t1 = p70q::qpc(); static const double tick_ms = 1000.0 / static_cast<double>(p70q::qfreq()); const double d = static_cast<double>(t1 - p70_t0) * tick_ms;
      p70q::sleeps[p70_k].fetch_add(1, std::memory_order_relaxed);
      p70q::hist[p70_k][d < 1 ? 0 : d < 4 ? 1 : d < 8 ? 2 : d < 16 ? 3 : d < 32 ? 4 : d < 48 ? 5 : d < 60 ? 6 : 7].fetch_add(1, std::memory_order_relaxed);
      if (d >= 1.0) { const std::uint32_t i = p70q::n.fetch_add(1, std::memory_order_relaxed);
        if (i < p70q::kN) p70q::ev[i] = {p70_t0, p70_tl, t1, p70q::nt_lock[p70_k].load(), p70q::nt_done[p70_k].load(), static_cast<std::uint32_t>(p70_k), static_cast<std::uint32_t>(timeout_ms),
            static_cast<std::uint32_t>(p70q::posts[p70_k].load() - p70_p0), static_cast<std::uint32_t>(p70q::notified[p70_k].load() - p70_n0),
            head_.load() != tail_.load() ? 1u : 0u, consumer_waiting_.load()}; } }
#endif
''')
# g_vu lives in an anonymous namespace declared before Ring's members: expose it to the hooks through a tiny accessor
rep('Ring g_render, g_vu;' + NL, 'Ring g_render, g_vu;' + NL + 'inline Ring &p70_vu() { return g_vu; }' + NL)
rep('''        std::lock_guard<std::mutex> lock(wake_mutex_);
        wake_cv_.notify_one(); // Ring is SPSC: exactly one consumer.''', '''#if defined(P70_QUEUE) && P70_QUEUE
        const std::uint64_t p70_nt0 = p70q::qpc();
#endif
        {
        std::lock_guard<std::mutex> lock(wake_mutex_);
        wake_cv_.notify_one(); // Ring is SPSC: exactly one consumer.
        }
#if defined(P70_QUEUE) && P70_QUEUE
        { const int k = this == &p70_vu() ? 0 : 1; p70q::nt_lock[k].store(p70_nt0); p70q::nt_done[k].store(p70q::qpc()); }
#endif''')
s += '''
#if defined(P70_QUEUE) && P70_QUEUE
extern "C" void p70_queue_dump(const char *dir) {
    using namespace ps2::gs::queue;
    const std::uint32_t m = std::min(p70q::n.load(), p70q::kN);
    char path[1024]; std::snprintf(path, sizeof path, "%s/p70_queue.csv", dir);
    if (FILE *f = std::fopen(path, "w")) {
        std::fprintf(f, "ring,t0,t_locked,t1,nt_lock,nt_done,timeout_ms,posts_during,notified_during,work_at_exit,waiting_exit''' + BS + '''n");
        for (std::uint32_t i = 0; i < m; ++i) { const p70q::Ev &e = p70q::ev[i]; std::fprintf(f, "%s,%llu,%llu,%llu,%llu,%llu,%u,%u,%u,%u,%u''' + BS + '''n", e.ring ? "render" : "vu", (unsigned long long)e.t0, (unsigned long long)e.t_locked, (unsigned long long)e.t1, (unsigned long long)e.nt_lock, (unsigned long long)e.nt_done,
            e.timeout_ms, e.posts_d, e.notified_d, e.work_at_exit, e.waiting_exit); }
        std::fclose(f); }
    std::snprintf(path, sizeof path, "%s/p70_queue_summary.txt", dir);
    if (FILE *f = std::fopen(path, "w")) {
        for (int k = 0; k < 2; ++k) { std::fprintf(f, "%s posts %llu notified %llu foreign_posts %llu sleeps %llu hist_ms(<1,1-4,4-8,8-16,16-32,32-48,48-60,>=60)", k ? "render" : "vu",
            (unsigned long long)p70q::posts[k].load(), (unsigned long long)p70q::notified[k].load(), (unsigned long long)p70q::foreign[k].load(), (unsigned long long)p70q::sleeps[k].load());
            for (int b = 0; b < 8; ++b) std::fprintf(f, " %llu", (unsigned long long)p70q::hist[k][b].load()); std::fprintf(f, "''' + BS + '''n"); }
        std::fprintf(f, "events_ge_1ms %u stored %u''' + BS + '''n", p70q::n.load(), m); std::fclose(f); }
    std::fprintf(stderr, "[p70q] events>=1ms %u stored %u vu posts %llu notified %llu foreign %llu | render posts %llu notified %llu foreign %llu''' + BS + '''n", p70q::n.load(), m,
        (unsigned long long)p70q::posts[0].load(), (unsigned long long)p70q::notified[0].load(), (unsigned long long)p70q::foreign[0].load(),
        (unsigned long long)p70q::posts[1].load(), (unsigned long long)p70q::notified[1].load(), (unsigned long long)p70q::foreign[1].load());
}
#endif
'''
(HERE / 'queue_p70.cpp').write_text(s, newline=NL)
print('source', hashlib.sha256(SRC.read_bytes()).hexdigest(), 'queue_p70.cpp', hashlib.sha256((HERE / 'queue_p70.cpp').read_bytes()).hexdigest())
