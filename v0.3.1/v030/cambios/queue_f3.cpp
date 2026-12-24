#include "queue.hpp"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstring>
#if defined(P45_W1_COUNT) && P45_W1_COUNT
#include <cstdio>
#include <intrin.h>
#endif
#if defined(P45_VU_SPIN_US) && P45_VU_SPIN_US > 0
#include <immintrin.h>
#endif

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/threading.h>
#elif defined(__linux__)
#include <ctime>
#include <linux/futex.h>
#include <sys/syscall.h>
#include <unistd.h>
#else
#include <chrono>
#include <thread>
#endif

namespace ps2::gs::queue {

namespace {

constexpr std::uint64_t align16(std::uint64_t n) { return (n + 15) & ~15ull; }

Ring g_render, g_vu;
// Espera agrupada de VU1: el hilo despierta con un lote o, como mucho, en 1 ms. Todo lo que no sea datos (barrera, VBlank,
// presentacion, reinicios) lo despierta siempre al momento. No omite ni reordena trabajo.
constexpr std::uint32_t kVuBatchBytes = 65536;
std::atomic<std::uint32_t> g_vu_urgent{0};
bool batchable(std::uint32_t t) { return t == kVif1 || t == kVif1Write || t == kGif || t == kPath3Idle; }
thread_local Role g_role = Role::Emulation;
std::atomic<std::uint64_t> g_waited_us[3] = {};

struct WaitTimer {
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    ~WaitTimer() {
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
        g_waited_us[static_cast<int>(g_role)].fetch_add(static_cast<std::uint64_t>(us), std::memory_order_relaxed);
    }
};

#if defined(P45_W1_COUNT) && P45_W1_COUNT
// Phase45A (P45_W1_COUNT, default OFF): passive counters for the two rings (index 0 = VU ring, 1 = render ring).
// Not part of Ring (queue.hpp is unchanged, so no other translation unit sees a different layout). Every counter has a
// single writer thread (producer-side ones: the ring's producer; consumer-side ones: its consumer) and is updated with
// relaxed load+store (plain moves on x86: no lock prefix, no fence). The only cross-thread datum, last_notify, is written by
// the producer before it takes wake_mutex_ and read by the consumer after wait_for returns (it re-acquires the mutex).
// Nothing here is read by the queue protocol itself; posts, notifies, predicates, timeouts and the mutex are unchanged.
// Times are raw TSC ticks; p45_dump prints a steady_clock pair so the analysis can convert them.
struct P45Counters {
    static constexpr int kB = 40;   // log2 buckets: bucket k holds values in [2^(k-1), 2^k), bucket 0 holds 0
    using A = std::atomic<std::uint64_t>;
    // producer side
    A posts{0}, bytes{0}, notifies{0}, full_waits{0}, last_post{0};
    A gap[kB] = {}, depth[kB] = {};
    // consumer side
    A wfw{0}, wfw_early{0}, blocked{0}, woke_work{0}, woke_empty{0}, notified{0};
    A spin_need[kB] = {}, wake_lat[kB] = {}, sleep_unnotified[kB] = {};
    // cross-thread
    A last_notify{0};
};
P45Counters g_p45[2];
inline int p45_bucket(std::uint64_t x) { int k = 0; while (x && k < P45Counters::kB - 1) { x >>= 1; ++k; } return k; }
inline void p45_add(std::atomic<std::uint64_t> &a, std::uint64_t v = 1) { a.store(a.load(std::memory_order_relaxed) + v, std::memory_order_relaxed); }
#endif

#if defined(__linux__) && !defined(__EMSCRIPTEN__)
void futex_wait(std::atomic<std::uint32_t> &word, std::uint32_t seen, int timeout_ms) {
    timespec limit{timeout_ms / 1000, static_cast<long>(timeout_ms % 1000) * 1000000L};
    syscall(SYS_futex, reinterpret_cast<std::uint32_t *>(&word), FUTEX_WAIT_PRIVATE, seen, timeout_ms < 0 ? nullptr : &limit, nullptr, 0);
}

void futex_wake(std::atomic<std::uint32_t> &word) { syscall(SYS_futex, reinterpret_cast<std::uint32_t *>(&word), FUTEX_WAKE_PRIVATE, INT_MAX, nullptr, nullptr, 0); }
#endif

}

#ifdef __EMSCRIPTEN__
EM_ASYNC_JS(void, ps2_wait_async, (std::atomic<std::uint32_t> *word, std::uint32_t seen, int timeout_ms), {
    const result = Atomics.waitAsync(HEAP32, word >> 2, seen, timeout_ms);
    if (result.async) await result.value;
});
#endif

double waited_ms(Role role) { return static_cast<double>(g_waited_us[static_cast<int>(role)].load(std::memory_order_relaxed)) / 1000.0; }

void wait(std::atomic<std::uint32_t> &value, std::uint32_t seen) {
    const WaitTimer timer;
#ifdef __EMSCRIPTEN__
    emscripten_futex_wait(&value, seen, INFINITY);
#elif defined(__linux__)
    futex_wait(value, seen, -1);
#else
    value.wait(seen);
#endif
}

void notify(std::atomic<std::uint32_t> &value) {
#ifdef __EMSCRIPTEN__
    emscripten_futex_wake(&value, INT_MAX);
#elif defined(__linux__)
    futex_wake(value);
#else
    value.notify_all();
#endif
}

Ring &render() { return g_render; }
Ring &vu() { return g_vu; }
Role &role() { return g_role; }

Ring &outbox() {
    if (g_role == Role::Emulation && g_vu.active()) return g_vu;
    return g_render;
}

bool active() { return g_render.active(); }
bool vu_active() { return g_vu.active(); }

void post(Type type, std::uint32_t arg0, std::uint32_t arg1, const void *data, std::uint32_t bytes) { outbox().post(type, arg0, arg1, data, bytes); }

void Ring::start(std::size_t capacity) {
    buffer_ = std::make_unique<std::uint8_t[]>(capacity);
    capacity_ = capacity;
}

void Ring::post(Type type, std::uint32_t arg0, std::uint32_t arg1, const void *data, std::uint32_t bytes) {
    const std::uint64_t need = sizeof(Header) + align16(bytes);
    std::uint64_t head = head_.load(std::memory_order_relaxed);
    for (;;) {
        const std::uint64_t pos = head % capacity_;
        const std::uint64_t pad = pos + need > capacity_ ? capacity_ - pos : 0;
        const std::uint32_t seen = freed_.load(std::memory_order_acquire);
        if (head + pad + need - tail_.load(std::memory_order_acquire) <= capacity_) {
            if (pad) {
                const Header wrap{kWrap, 0, 0, 0};
                std::memcpy(buffer_.get() + pos, &wrap, sizeof wrap);
                head += pad;
            }
            break;
        }
        producer_waiting_.store(1);
#if defined(P45_W1_COUNT) && P45_W1_COUNT
        p45_add(g_p45[this == &g_vu ? 0 : 1].full_waits);
#endif
#if defined(P47_SPSC_FULLWAIT_FIX) && P47_SPSC_FULLWAIT_FIX
        // Phase47 fix (default OFF): take the snapshot the producer sleeps on AFTER registering in producer_waiting_
        // (both seq_cst), and the consumer no longer clears the flag (pop() only loads it). Then every pop whose freed_
        // increment is not in this snapshot comes after the registration in the seq_cst order, reads the flag as 1 and
        // notifies; the pre-fix lost wake-up (a pop already counted in `seen` consuming the flag) cannot happen.
        const std::uint32_t seen_registered = freed_.load();
        if (head + pad + need - tail_.load() > capacity_) wait(freed_, seen_registered);
#else
        if (head + pad + need - tail_.load() > capacity_) wait(freed_, seen);
#endif
    }
#if defined(P47_SPSC_FULLWAIT_FIX) && P47_SPSC_FULLWAIT_FIX
    // The producer has space: deregister (only the producer writes 1 or clears it). A pop that still reads the old 1 only
    // issues a harmless notify with no waiter.
    if (producer_waiting_.load(std::memory_order_relaxed)) producer_waiting_.store(0, std::memory_order_relaxed);
#endif
    std::uint8_t *at = buffer_.get() + head % capacity_;
    const Header h{type, bytes, arg0, arg1};
    std::memcpy(at, &h, sizeof h);
    if (bytes) std::memcpy(at + sizeof h, data, bytes);
    head_.store(head + need, std::memory_order_release);
    posted_.fetch_add(1);
#if defined(P45_W1_COUNT) && P45_W1_COUNT
    P45Counters &pc = g_p45[this == &g_vu ? 0 : 1];
    const std::uint64_t p45_t = __rdtsc();
    {
        const std::uint64_t last = pc.last_post.load(std::memory_order_relaxed);
        p45_add(pc.posts); p45_add(pc.bytes, bytes);
        if (last) p45_add(pc.gap[p45_bucket(p45_t - last)]);
        pc.last_post.store(p45_t, std::memory_order_relaxed);
        p45_add(pc.depth[p45_bucket(head + need - tail_.load(std::memory_order_relaxed))]);
    }
#endif
    if (this == &g_vu) {
        if (!batchable(type)) g_vu_urgent.store(1);
        else if (head + need - tail_.load() < kVuBatchBytes) return;
    }
#if defined(_WIN32) && defined(PS2_WIN_QUEUE_WAKEUP) && PS2_WIN_QUEUE_WAKEUP
    if (consumer_waiting_.exchange(0)) {
#if defined(P45_W1_COUNT) && P45_W1_COUNT
        p45_add(pc.notifies); pc.last_notify.store(p45_t, std::memory_order_relaxed);
#endif
        // Same mutex as wait_for_work: closes the predicate-check/sleep race.
        std::lock_guard<std::mutex> lock(wake_mutex_);
        wake_cv_.notify_one(); // Ring is SPSC: exactly one consumer.
    }
#else
    if (consumer_waiting_.exchange(0)) notify(posted_);
#endif
}

bool Ring::peek(Header &header, const std::uint8_t *&payload) {
    std::uint64_t tail = tail_.load(std::memory_order_relaxed);
    const std::uint64_t head = head_.load(std::memory_order_acquire);
    while (tail != head) {
        const std::uint64_t pos = tail % capacity_;
        std::memcpy(&header, buffer_.get() + pos, sizeof header);
        if (header.type != kWrap) {
            payload = buffer_.get() + pos + sizeof header;
            return true;
        }
        tail += capacity_ - pos;
        tail_.store(tail, std::memory_order_release);
    }
    return false;
}

void Ring::pop(const Header &header) {
    tail_.store(tail_.load(std::memory_order_relaxed) + sizeof(Header) + align16(header.bytes), std::memory_order_release);
    freed_.fetch_add(1);
#if defined(P47_SPSC_FULLWAIT_FIX) && P47_SPSC_FULLWAIT_FIX
    if (producer_waiting_.load()) notify(freed_);   // phase47: load, not exchange(0): the consumer never deregisters the producer
#else
    if (producer_waiting_.exchange(0)) notify(freed_);
#endif
}

void Ring::wake() {
    posted_.fetch_add(1);
#if !defined(__EMSCRIPTEN__) && !defined(__linux__)
    if (consumer_waiting_.exchange(0)) {
        std::lock_guard<std::mutex> lock(wake_mutex_);
        wake_cv_.notify_all();
    }
#else
    if (consumer_waiting_.exchange(0)) notify(posted_);
#endif
}

void Ring::wait_for_work(int timeout_ms) {
    if (this == &g_vu) {
        const auto ready = [&] { consumer_waiting_.store(1); return g_vu_urgent.load() != 0 || head_.load() - tail_.load() >= kVuBatchBytes; };
        if (!ready()) { const WaitTimer timer; std::unique_lock<std::mutex> lock(wake_mutex_); wake_cv_.wait_for(lock, std::chrono::milliseconds(1), ready); }
        consumer_waiting_.store(0);
        g_vu_urgent.store(0);
        return;
    }
#if defined(P45_VU_SPIN_US) && P45_VU_SPIN_US > 0
    // Phase45B (P45_VU_SPIN_US, default undefined = OFF): bounded consumer spin on the VU ring only, BEFORE the unchanged
    // registration/predicate/sleep handshake below. It only reads head_/tail_ (the same acquire load peek() uses) and writes
    // no shared state: consumer_waiting_ stays 0 during the spin (every path below leaves it 0), so a producer posting meanwhile
    // takes its existing no-notify branch and the work is seen here. If nothing arrives within the bound, the original code
    // runs exactly as before, so no wake-up can be lost that the original handshake would not lose.
    // P45_SPIN_TEST_ALL_RINGS (SPSC test battery only) applies it to every Ring, because the harness rings are not g_vu.
#if defined(P45_SPIN_TEST_ALL_RINGS) && P45_SPIN_TEST_ALL_RINGS
    if (true) {
#else
    if (this == &g_vu) {
#endif
        const auto spin_end = std::chrono::steady_clock::now() + std::chrono::microseconds(P45_VU_SPIN_US);
        for (;;) {
            if (head_.load(std::memory_order_acquire) != tail_.load(std::memory_order_relaxed)) return;
            _mm_pause();
            if (std::chrono::steady_clock::now() >= spin_end) break;
        }
    }
#endif
#if defined(P45_W1_COUNT) && P45_W1_COUNT
    P45Counters &pc = g_p45[this == &g_vu ? 0 : 1];
    const std::uint64_t p45_t0 = __rdtsc();
    p45_add(pc.wfw);
#endif
    const std::uint32_t seen = posted_.load();
    consumer_waiting_.store(1);
    if (head_.load() != tail_.load()) {
        consumer_waiting_.store(0);
#if defined(P45_W1_COUNT) && P45_W1_COUNT
        p45_add(pc.wfw_early);
#endif
        return;
    }
    const WaitTimer timer;
#ifdef __EMSCRIPTEN__
    if (emscripten_is_main_browser_thread()) ps2_wait_async(&posted_, seen, timeout_ms);
    else emscripten_futex_wait(&posted_, seen, timeout_ms);
#elif defined(__linux__)
    futex_wait(posted_, seen, timeout_ms);
#else
    std::unique_lock<std::mutex> lock(wake_mutex_);
    const auto woken = [&] { consumer_waiting_.store(1); return posted_.load() != seen || head_.load() != tail_.load(); };   // F71_FIX=2: re-arm before each check
#if defined(P45_W1_COUNT) && P45_W1_COUNT
    const std::uint64_t p45_ts = __rdtsc();
#endif
    if (timeout_ms < 0) wake_cv_.wait(lock, woken);
    else wake_cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms), woken);
    consumer_waiting_.store(0);
#if defined(P45_W1_COUNT) && P45_W1_COUNT
    {
        // spin_need: time from this consumer's decision to sleep (p45_ts) to the post that notified it, i.e. how long a
        // bounded spin before registering would have had to last to see that post without a sleep (0 if it came first).
        const std::uint64_t p45_t1 = __rdtsc(), nt = pc.last_notify.load(std::memory_order_relaxed);
        p45_add(pc.blocked);
        p45_add(head_.load(std::memory_order_relaxed) != tail_.load(std::memory_order_relaxed) ? pc.woke_work : pc.woke_empty);
        if (nt >= p45_t0) {
            p45_add(pc.notified);
            p45_add(pc.spin_need[p45_bucket(nt > p45_ts ? nt - p45_ts : 0)]);
            p45_add(pc.wake_lat[p45_bucket(p45_t1 > nt ? p45_t1 - nt : 0)]);
        } else p45_add(pc.sleep_unnotified[p45_bucket(p45_t1 - p45_ts)]);
    }
#endif
#endif
}

#if defined(P45_W1_COUNT) && P45_W1_COUNT
// Called by the bench code (system.cpp) at the start and end of the bench window, from the emulation thread. One complete
// line per ring, emitted with a single fputs so it cannot be split by another thread's stderr writes.
void p45_dump(const char *tag) {
    const std::uint64_t tsc = __rdtsc();
    const long long ns = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    for (int i = 0; i < 2; ++i) {
        const P45Counters &c = g_p45[i];
        char line[8192]; int n = std::snprintf(line, sizeof line, "[p45] %s ring %s tsc %llu ns %lld", tag, i ? "render" : "vu", (unsigned long long)tsc, ns);
        auto put = [&](const char *name, const std::atomic<std::uint64_t> &a) { n += std::snprintf(line + n, sizeof line - n, " %s %llu", name, (unsigned long long)a.load(std::memory_order_relaxed)); };
        auto hist = [&](const char *name, const std::atomic<std::uint64_t> *h) {
            n += std::snprintf(line + n, sizeof line - n, " %s", name);
            for (int k = 0; k < P45Counters::kB; ++k) n += std::snprintf(line + n, sizeof line - n, "%c%llu", k ? ',' : ' ', (unsigned long long)h[k].load(std::memory_order_relaxed));
        };
        put("posts", c.posts); put("bytes", c.bytes); put("notifies", c.notifies); put("full_waits", c.full_waits);
        put("wfw", c.wfw); put("wfw_early", c.wfw_early); put("blocked", c.blocked); put("woke_work", c.woke_work); put("woke_empty", c.woke_empty); put("notified", c.notified);
        hist("gap", c.gap); hist("depth", c.depth); hist("spin_need", c.spin_need); hist("wake_lat", c.wake_lat); hist("sleep_unnotified", c.sleep_unnotified);
        n += std::snprintf(line + n, sizeof line - n, "\n");
        std::fputs(line, stderr);
    }
}
#endif

}
