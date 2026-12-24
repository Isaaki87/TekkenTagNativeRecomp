# Claude rescate F71 - generates queue_f71.cpp: the F61E queue source (work/tekken-phase44-profile/runtime/src/gs/queue.cpp, read
# only) with bench-only hooks, all compiled out unless the matching macro is defined:
#   F71_HOOKS : counters + optional fault injection, through extern "C" globals the bench sets:
#       f71_delay_every / f71_delay_us : every N-th post of the VU ring, spin `us` between posted_.fetch_add and the notify flag
#                                         exchange (the exact window of the hypothesised race); 0 = off
#       counters: posts, notifies, STALE notifies (the post's own index is already covered by the consumer's current `seen`,
#                 i.e. the consumer had already consumed it and registered a NEW sleep when the notify consumed its flag),
#                 registrations, delays injected
#   F71_FIX=1 : producer only LOADS consumer_waiting_ (does not clear it); the consumer clears it when it leaves wait_for_work
#               (same pattern as the phase47 producer-full fix)
#   F71_FIX=2 : the consumer re-arms consumer_waiting_ = 1 inside the predicate before each check (under the mutex)
# Nothing else changes; without macros the file compiles to the same protocol as the original.
from pathlib import Path
import hashlib
HERE = Path(__file__).parent; SRC = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/work/tekken-phase44-profile/runtime/src/gs/queue.cpp')
NL = chr(10)
s = SRC.read_text()
def rep(old, new):
    global s
    assert s.count(old) == 1, old; s = s.replace(old, new)
hooks = '''#if defined(F71_HOOKS) && F71_HOOKS
#include <intrin.h>
extern "C" {
volatile unsigned f71_delay_every = 0, f71_delay_us = 0; double f71_qpf_per_us = 10.0;
volatile unsigned long long f71_posts = 0, f71_notifies = 0, f71_stale = 0, f71_registers = 0, f71_delays = 0, f71_seen_reg = 0;
}
#define NOMINMAX
#include <windows.h>
static inline unsigned long long f71_qpc() { LARGE_INTEGER x; QueryPerformanceCounter(&x); return static_cast<unsigned long long>(x.QuadPart); }
#endif
'''
rep('namespace ps2::gs::queue {' + NL, hooks + 'namespace ps2::gs::queue {' + NL)
# producer: index of this post + injected delay in the race window
rep('    head_.store(head + need, std::memory_order_release);' + NL + '    posted_.fetch_add(1);' + NL,
    '    head_.store(head + need, std::memory_order_release);' + NL + '    const std::uint32_t f71_my = posted_.fetch_add(1) + 1; (void)f71_my;' + NL + '''#if defined(F71_HOOKS) && F71_HOOKS
    if (this == &g_vu) { const unsigned long long n = ++f71_posts;
        if (f71_delay_every && n % f71_delay_every == 0) { ++f71_delays; const unsigned long long until = f71_qpc() + static_cast<unsigned long long>(f71_delay_us * f71_qpf_per_us); while (f71_qpc() < until) _mm_pause(); } }
#endif
''')
rep('''#if defined(_WIN32) && defined(PS2_WIN_QUEUE_WAKEUP) && PS2_WIN_QUEUE_WAKEUP
    if (consumer_waiting_.exchange(0)) {''', '''#if defined(_WIN32) && defined(PS2_WIN_QUEUE_WAKEUP) && PS2_WIN_QUEUE_WAKEUP
#if defined(F71_FIX) && F71_FIX == 1
    if (consumer_waiting_.load()) {          // F71 fix 1: the producer never clears the consumer's registration
#else
    if (consumer_waiting_.exchange(0)) {
#endif
#if defined(F71_HOOKS) && F71_HOOKS
        if (this == &g_vu) { ++f71_notifies; if (static_cast<std::uint32_t>(f71_seen_reg) >= f71_my) ++f71_stale; }
#endif''')
rep('    const std::uint32_t seen = posted_.load();' + NL + '    consumer_waiting_.store(1);' + NL,
    '    const std::uint32_t seen = posted_.load();' + NL + '    consumer_waiting_.store(1);' + NL + '''#if defined(F71_HOOKS) && F71_HOOKS
    if (this == &g_vu) { f71_seen_reg = seen; ++f71_registers; }
#endif
''')
rep('    const auto woken = [&] { return posted_.load() != seen || head_.load() != tail_.load(); };',
    '''#if defined(F71_FIX) && F71_FIX == 2
    const auto woken = [&] { consumer_waiting_.store(1); return posted_.load() != seen || head_.load() != tail_.load(); };   // F71 fix 2: re-arm before each check
#else
    const auto woken = [&] { return posted_.load() != seen || head_.load() != tail_.load(); };
#endif''')
(HERE / 'queue_f71.cpp').write_text(s, newline=NL)
print('source', hashlib.sha256(SRC.read_bytes()).hexdigest(), 'queue_f71.cpp', hashlib.sha256((HERE / 'queue_f71.cpp').read_bytes()).hexdigest())
