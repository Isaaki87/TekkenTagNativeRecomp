# Claude rescate F72 - queue sources for the in-game validation of F71_FIX=2 (originals are only read).
#   queue_fix2.cpp : F61E queue source (work/tekken-phase44-profile/runtime/src/gs/queue.cpp) with ONLY the F71_FIX=2 change:
#                    the wait_for_work predicate re-arms consumer_waiting_ = 1 before each check (under the mutex). Nothing else.
#   queue_p72.cpp  : outputs/claude/rescate/host/queue_p70.cpp (= same F61E source + phase70 P70_QUEUE sleep/notify log) plus
#                    - P72 gap trace of the producer window between posted_.fetch_add and the consumer_waiting_ exchange (VU ring):
#                      histogram of every gap, event log of gaps >= 10 us (QPC, gap, flag taken, stale = the consumer's registered
#                      `seen` already covered this post, i.e. the notify was for a message already consumed)
#                    - the F71_FIX=2 predicate when compiled with -DP72_FIX2=1 (instrumented A/B arms differ only by this macro)
from pathlib import Path
import hashlib
HERE = Path(__file__).parent; R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro')
SRC = R / 'work/tekken-phase44-profile/runtime/src/gs/queue.cpp'; P70 = R / 'outputs/claude/rescate/host/queue_p70.cpp'
NL = chr(10); BS = chr(92)
OLD_PRED = '    const auto woken = [&] { return posted_.load() != seen || head_.load() != tail_.load(); };'
NEW_PRED = '    const auto woken = [&] { consumer_waiting_.store(1); return posted_.load() != seen || head_.load() != tail_.load(); };   // F71_FIX=2: re-arm before each check'
s = SRC.read_text(); assert s.count(OLD_PRED) == 1
(HERE / 'queue_fix2.cpp').write_text(s.replace(OLD_PRED, NEW_PRED), newline=NL)
t = P70.read_text()
def rep(a, b):
    global t
    assert t.count(a) == 1, a; t = t.replace(a, b)
rep('namespace p70q {' + NL, 'namespace p70q {' + NL + '''#if defined(P72_FIX2) && P72_FIX2
#define P72_FIX2_ON 1
#else
#define P72_FIX2_ON 0
#endif
struct Gap { std::uint64_t t; std::uint32_t gap_ticks, taken, stale, my; };
constexpr std::uint32_t kG = 1u << 18;
Gap *gaps = new Gap[kG]; std::atomic<std::uint32_t> ng{0};
std::atomic<std::uint64_t> gap_hist[8], stale_taken{0}, seen_reg{0};   // gap_hist us: <1, 1-5, 5-10, 10-20, 20-50, 50-200, 200-1000, >=1000
''')
rep('    head_.store(head + need, std::memory_order_release);' + NL + '    posted_.fetch_add(1);' + NL + '#if defined(P45_W1_COUNT) && P45_W1_COUNT' + NL + '    P45Counters &pc = g_p45[this == &g_vu ? 0 : 1];',
    '    head_.store(head + need, std::memory_order_release);' + NL + '    const std::uint32_t p72_my = posted_.fetch_add(1) + 1; (void)p72_my;' + NL +
    '#if defined(P70_QUEUE) && P70_QUEUE' + NL + '    const std::uint64_t p72_ta = p70q::qpc();' + NL + '#endif' + NL +
    '#if defined(P45_W1_COUNT) && P45_W1_COUNT' + NL + '    P45Counters &pc = g_p45[this == &g_vu ? 0 : 1];')
rep('    const bool p70_flag = consumer_waiting_.exchange(0);' + NL,
    '''#if defined(P70_QUEUE) && P70_QUEUE
    const std::uint64_t p72_tb = p70q::qpc();
#endif
    const bool p70_flag = consumer_waiting_.exchange(0);
#if defined(P70_QUEUE) && P70_QUEUE
    if (this == &p70_vu()) {
        static const double us_per_tick = 1e6 / static_cast<double>(p70q::qfreq());
        const double g = static_cast<double>(p72_tb - p72_ta) * us_per_tick;
        p70q::gap_hist[g < 1 ? 0 : g < 5 ? 1 : g < 10 ? 2 : g < 20 ? 3 : g < 50 ? 4 : g < 200 ? 5 : g < 1000 ? 6 : 7].fetch_add(1, std::memory_order_relaxed);
        const bool stale = p70_flag && static_cast<std::uint32_t>(p70q::seen_reg.load(std::memory_order_relaxed)) >= p72_my;
        if (stale) p70q::stale_taken.fetch_add(1, std::memory_order_relaxed);
        if (g >= 10.0 || stale) { const std::uint32_t i = p70q::ng.fetch_add(1, std::memory_order_relaxed);
            if (i < p70q::kG) p70q::gaps[i] = {p72_ta, static_cast<std::uint32_t>(p72_tb - p72_ta), p70_flag ? 1u : 0u, stale ? 1u : 0u, p72_my}; }
    }
#endif
''')
rep('    const std::uint32_t seen = posted_.load();' + NL + '    consumer_waiting_.store(1);' + NL,
    '    const std::uint32_t seen = posted_.load();' + NL + '    consumer_waiting_.store(1);' + NL + '#if defined(P70_QUEUE) && P70_QUEUE' + NL + '    if (this == &p70_vu()) p70q::seen_reg.store(seen, std::memory_order_relaxed);' + NL + '#endif' + NL)
rep(OLD_PRED, '#if defined(P72_FIX2) && P72_FIX2' + NL + NEW_PRED + NL + '#else' + NL + OLD_PRED + NL + '#endif')
rep('extern "C" void p70_queue_dump(const char *dir) {' + NL, '''static void p72_gap_dump(const char *dir) {
    using namespace ps2::gs::queue;
    const std::uint32_t m = std::min(p70q::ng.load(), p70q::kG);
    char path[1024]; std::snprintf(path, sizeof path, "%s/p72_gaps.csv", dir);
    if (FILE *f = std::fopen(path, "w")) { std::fprintf(f, "t,gap_ticks,flag_taken,stale,post_index''' + BS + '''n");
        for (std::uint32_t i = 0; i < m; ++i) { const p70q::Gap &g = p70q::gaps[i]; std::fprintf(f, "%llu,%u,%u,%u,%u''' + BS + '''n", (unsigned long long)g.t, g.gap_ticks, g.taken, g.stale, g.my); }
        std::fclose(f); }
    std::snprintf(path, sizeof path, "%s/p72_gap_summary.txt", dir);
    if (FILE *f = std::fopen(path, "w")) { std::fprintf(f, "fix2 %d gap_hist_us(<1,1-5,5-10,10-20,20-50,50-200,200-1000,>=1000)", P72_FIX2_ON);
        for (int b = 0; b < 8; ++b) std::fprintf(f, " %llu", (unsigned long long)p70q::gap_hist[b].load());
        std::fprintf(f, "''' + BS + '''n"); std::fprintf(f, "stale_flag_taken %llu gap_events %u stored %u''' + BS + '''n", (unsigned long long)p70q::stale_taken.load(), p70q::ng.load(), m); std::fclose(f); }
}
extern "C" void p70_queue_dump(const char *dir) {
    p72_gap_dump(dir);
''')
(HERE / 'queue_p72.cpp').write_text(t, newline=NL)
for n in ('queue_fix2.cpp', 'queue_p72.cpp'): print(n, hashlib.sha256((HERE / n).read_bytes()).hexdigest())
print('source', hashlib.sha256(SRC.read_bytes()).hexdigest(), 'p70', hashlib.sha256(P70.read_bytes()).hexdigest())
