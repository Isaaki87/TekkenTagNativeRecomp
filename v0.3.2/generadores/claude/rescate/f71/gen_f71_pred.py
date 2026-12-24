# Claude rescate F71 - second pass over queue_f71.cpp (after gen_f71.py): counts predicate evaluations of each VU-ring wait_for
# (F71_HOOKS only). With the MSVC predicate overload, a wait that returns after a real CV wake-up evaluates the predicate twice
# (false, true); a pure timeout without work twice (false, false); a wait in which the CV DID wake the consumer but the predicate was
# still false (stale notify) and it slept again evaluates it >= 3 times. Counter f71_rewaits = waits with >= 3 evaluations.
from pathlib import Path
import hashlib
HERE = Path(__file__).parent; p = HERE / 'queue_f71.cpp'; s = p.read_text(); NL = chr(10)
def rep(a, b):
    global s
    assert s.count(a) == 1, a; s = s.replace(a, b)
rep('volatile unsigned long long f71_posts = 0,', 'volatile unsigned long long f71_rewaits = 0, f71_rewaits_timeout = 0, f71_posts = 0,')
rep('    const auto woken = [&] { consumer_waiting_.store(1); return posted_.load() != seen || head_.load() != tail_.load(); };',
    '    unsigned f71_calls = 0; (void)f71_calls;' + NL + '    const auto woken = [&] { ++f71_calls; consumer_waiting_.store(1); return posted_.load() != seen || head_.load() != tail_.load(); };')
rep('    const auto woken = [&] { return posted_.load() != seen || head_.load() != tail_.load(); };',
    '    unsigned f71_calls = 0; (void)f71_calls;' + NL + '    const auto woken = [&] { ++f71_calls; return posted_.load() != seen || head_.load() != tail_.load(); };')
rep('    if (timeout_ms < 0) wake_cv_.wait(lock, woken);' + NL + '    else wake_cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms), woken);' + NL,
    '''#if defined(F71_HOOKS) && F71_HOOKS
    const unsigned long long f71_w0 = f71_qpc();
#endif
    if (timeout_ms < 0) wake_cv_.wait(lock, woken);
    else wake_cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms), woken);
#if defined(F71_HOOKS) && F71_HOOKS
    if (this == &g_vu && f71_calls >= 3) { ++f71_rewaits; if ((f71_qpc() - f71_w0) >= static_cast<unsigned long long>(45000.0 * f71_qpf_per_us)) ++f71_rewaits_timeout; }
#endif
''')
p.write_text(s, newline=NL); print('queue_f71.cpp', hashlib.sha256(p.read_bytes()).hexdigest())
