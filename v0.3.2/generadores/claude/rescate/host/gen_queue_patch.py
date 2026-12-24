# Claude rescate host diagnostic - refinement of gen_queue.py output: notify timing (producer) and lock timing (consumer).
from pathlib import Path
p = Path(__file__).parent / 'gen_queue.py'; s = p.read_text(); NL = chr(10)
def rep(a, b):
    global s
    assert s.count(a) == 1, a; s = s.replace(a, b)
rep("struct Ev { std::uint64_t t0, t1; std::uint32_t ring,", "struct Ev { std::uint64_t t0, t_locked, t1, nt_lock, nt_done; std::uint32_t ring,")
rep("std::atomic<std::uint32_t> owner[2];", "std::atomic<std::uint32_t> owner[2];" + NL + "std::atomic<std::uint64_t> nt_lock[2], nt_done[2];   // producer: QPC before taking the mutex / after notify_one (last notify)")
rep("    std::unique_lock<std::mutex> lock(wake_mutex_);' + NL, '''#if defined(P70_QUEUE) && P70_QUEUE",
    "    std::unique_lock<std::mutex> lock(wake_mutex_);' + NL, '''#if defined(P70_QUEUE) && P70_QUEUE")
# consumer: time the mutex acquisition (inserted right after the unique_lock line of the copy)
rep("""    std::unique_lock<std::mutex> lock(wake_mutex_);
''')""", """    std::unique_lock<std::mutex> lock(wake_mutex_);
#if defined(P70_QUEUE) && P70_QUEUE
    const std::uint64_t p70_tl = p70q::qpc();
#endif
''')""")
rep("if (i < p70q::kN) p70q::ev[i] = {p70_t0, t1, static_cast<std::uint32_t>(p70_k),",
    "if (i < p70q::kN) p70q::ev[i] = {p70_t0, p70_tl, t1, p70q::nt_lock[p70_k].load(), p70q::nt_done[p70_k].load(), static_cast<std::uint32_t>(p70_k),")
# producer notify timing: replace the notify statements of the Windows branch of Ring::post
rep("rep('Ring g_render, g_vu;' + NL, 'Ring g_render, g_vu;' + NL + 'inline Ring &p70_vu() { return g_vu; }' + NL)",
    """rep('Ring g_render, g_vu;' + NL, 'Ring g_render, g_vu;' + NL + 'inline Ring &p70_vu() { return g_vu; }' + NL)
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
#endif''')""")
rep('"ring,t0,t1,timeout_ms,', '"ring,t0,t_locked,t1,nt_lock,nt_done,timeout_ms,')
rep('std::fprintf(f, "%s,%llu,%llu,%u,%u,%u,%u,%u', 'std::fprintf(f, "%s,%llu,%llu,%llu,%llu,%llu,%u,%u,%u,%u,%u')
rep('e.ring ? "render" : "vu", (unsigned long long)e.t0, (unsigned long long)e.t1,', 'e.ring ? "render" : "vu", (unsigned long long)e.t0, (unsigned long long)e.t_locked, (unsigned long long)e.t1, (unsigned long long)e.nt_lock, (unsigned long long)e.nt_done,')
p.write_text(s, newline=NL); print('patched')
