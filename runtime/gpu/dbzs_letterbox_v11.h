#pragma once
// Guest FPS telemetry retained from v11. The unsuccessful boss viewport manipulation was removed in v19.
#include <atomic>
#include <chrono>
#include <cstdint>
namespace dbzs_v11 {
struct Telemetry {
    std::atomic<uint64_t> guest_ticks{0};
    std::atomic<float> guest_hz{0.0f};
};
inline Telemetry& Stats() { static Telemetry s; return s; }
inline void GuestFrameTick() {
    auto& t = Stats();
    t.guest_ticks.fetch_add(1, std::memory_order_relaxed);
    using Clock = std::chrono::steady_clock;
    static auto start = Clock::now();
    static uint32_t frames = 0;
    ++frames;
    const auto now = Clock::now();
    const double elapsed = std::chrono::duration<double>(now-start).count();
    if (elapsed >= 1.0) {
        t.guest_hz.store(float(double(frames)/elapsed), std::memory_order_relaxed);
        frames = 0;
        start = now;
    }
}
} // namespace dbzs_v11
