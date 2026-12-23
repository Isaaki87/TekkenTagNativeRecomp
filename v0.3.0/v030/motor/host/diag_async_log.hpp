#pragma once
// Phase38 (PS2_DIAG_ASYNC_LOG, default OFF): decoupled writer for diagnostic lines.
// Single producer (the window/presentation thread) and single consumer (a dedicated writer thread).
// The producer never waits: it formats into a fixed slot, publishes with release, bumps a wake counter and returns.
// If the ring is full the line is counted as dropped. The consumer performs the original stdio write.
// No allocation, no mutex and no condition variable on the producer path.
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <thread>

namespace ps2diag {

class AsyncLog {
public:
    static constexpr unsigned kSlots = 64;   // power of two: index = counter % kSlots stays valid across uint32 wrap
    static constexpr unsigned kBytes = 320;  // "[present-callback] f <u64> <title<=255>\n" fits
    static_assert((kSlots & (kSlots - 1)) == 0, "slots must be a power of two");
    using Sink = void (*)(void *ctx, const char *line);
    struct Stats {
        std::uint64_t produced, accepted, dropped, written, truncated;
        std::uint32_t max_pending;
        std::uint64_t max_enqueue_ns, max_write_ns;
    };

    explicit AsyncLog(std::uint32_t initial_counter = 0) : head_(initial_counter), tail_(initial_counter) {}
    AsyncLog(const AsyncLog &) = delete;
    AsyncLog &operator=(const AsyncLog &) = delete;

    // Not on the producer's hot path: called once before any post.
    void start(Sink sink = &stderr_sink, void *ctx = nullptr) {
        if (running_.load(std::memory_order_acquire)) return;
        sink_ = sink; ctx_ = ctx; stop_.store(false, std::memory_order_relaxed);
        thread_ = std::thread([this] { consume(); });
        running_.store(true, std::memory_order_release);
    }
    bool running() const { return running_.load(std::memory_order_acquire); }

    // Producer. Returns false if the line was dropped (ring full). Never blocks.
    bool post(const char *fmt, ...) {
        const auto t0 = std::chrono::steady_clock::now();
        ++produced_;
        const std::uint32_t h = head_.load(std::memory_order_relaxed);
        const std::uint32_t t = tail_.load(std::memory_order_acquire);
        bool ok = false;
        if (static_cast<std::uint32_t>(h - t) < kSlots) {
            char *slot = slots_[h % kSlots];
            va_list ap; va_start(ap, fmt);
            const int n = std::vsnprintf(slot, kBytes, fmt, ap);
            va_end(ap);
            if (n < 0) slot[0] = 0;
            if (n >= static_cast<int>(kBytes)) ++truncated_;
            head_.store(h + 1, std::memory_order_release);
            wake_.fetch_add(1, std::memory_order_release);
            wake_.notify_one();
            ++accepted_;
            const std::uint32_t pending = h + 1 - t;
            if (pending > max_pending_) max_pending_ = pending;
            ok = true;
        } else {
            ++dropped_;
        }
        const auto ns = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
        if (ns > max_enqueue_ns_) max_enqueue_ns_ = ns;
        return ok;
    }

    // Stops the writer after draining every accepted line. Waits for the writer (it may be blocked in its write).
    void stop() {
        if (!running_.load(std::memory_order_acquire)) return;
        stop_.store(true, std::memory_order_release);
        wake_.fetch_add(1, std::memory_order_release);
        wake_.notify_one();
        thread_.join();
        running_.store(false, std::memory_order_release);
    }

    // Valid after stop() (or from the producer thread for producer-side fields).
    Stats stats() const {
        return {produced_, accepted_, dropped_, written_.load(std::memory_order_acquire), truncated_, max_pending_, max_enqueue_ns_,
                max_write_ns_.load(std::memory_order_acquire)};
    }

    static void stderr_sink(void *, const char *line) { std::fputs(line, stderr); }

private:
    void consume() {
        for (;;) {
            const std::uint32_t w = wake_.load(std::memory_order_acquire);
            const std::uint32_t t = tail_.load(std::memory_order_relaxed);
            const std::uint32_t h = head_.load(std::memory_order_acquire);
            if (h != t) {
                const auto t0 = std::chrono::steady_clock::now();
                sink_(ctx_, slots_[t % kSlots]);
                const auto ns = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
                if (ns > max_write_ns_.load(std::memory_order_relaxed)) max_write_ns_.store(ns, std::memory_order_relaxed);
                written_.fetch_add(1, std::memory_order_relaxed);
                tail_.store(t + 1, std::memory_order_release);   // slot is reusable only after the write returned
                continue;
            }
            if (stop_.load(std::memory_order_acquire)) {
                if (head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_relaxed)) break;
                continue;
            }
            wake_.wait(w, std::memory_order_acquire);   // returns at once if a post/stop bumped wake_ after we read w
        }   // thread exit + join() publish the consumer counters to the stopping thread
    }

    alignas(64) std::atomic<std::uint32_t> head_;
    alignas(64) std::atomic<std::uint32_t> tail_;
    alignas(64) std::atomic<std::uint32_t> wake_{0};
    std::atomic<bool> stop_{false}, running_{false};
    std::atomic<std::uint64_t> written_{0}, max_write_ns_{0};
    // producer-only counters
    std::uint64_t produced_ = 0, accepted_ = 0, dropped_ = 0, truncated_ = 0, max_enqueue_ns_ = 0;
    std::uint32_t max_pending_ = 0;
    Sink sink_ = &stderr_sink;
    void *ctx_ = nullptr;
    std::thread thread_;
    char slots_[kSlots][kBytes]{};
};

}  // namespace ps2diag
