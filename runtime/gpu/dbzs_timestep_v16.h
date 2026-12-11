#pragma once
// v43: elapsed-time correction with a 30 Hz behavioral reference.
// This is intentionally separate from the movie/pad/fiber hooks and the separate
// slow-motion interpolator at guest VA 0x00301990.
#include "gpu/dbzs_reference_v43.h"
#include <atomic>
#include <cmath>
#include <cstdint>
#include "gpu/dbzs_letterbox_v11.h" // guest FPS telemetry; no v13 scheduler dependency
#include "gpu/dbzs_video_v9.h" // preferences and app::Get

namespace dbzs_v16 {
// V55: runtime A/B switch; defaults to the installed V53 spring correction.
inline std::atomic<bool>& SpringResponseV55(){static std::atomic<bool> enabled{true};return enabled;}
constexpr uint32_t kDeltaAddress = 0x00301984u;
constexpr uint32_t kSlowDeltaAddress = 0x00301990u;
// Original XBE startup value; telemetry initialization only, never forced per swap.
constexpr float kOriginalDelta = 0.017000000923871994f;

inline std::atomic<uint64_t>& UpdateCalls() { static std::atomic<uint64_t> v{0}; return v; }
inline std::atomic<uint64_t>& SwapSyncCalls() { static std::atomic<uint64_t> v{0}; return v; } // DBZS_TIMING_V21
inline std::atomic<uint64_t>& DeltaWrites() { static std::atomic<uint64_t> v{0}; return v; }
inline std::atomic<float>& AppliedDelta() { static std::atomic<float> v{kOriginalDelta}; return v; }
inline std::atomic<float>& ObservedSlowDelta() { static std::atomic<float> v{0}; return v; }
inline std::atomic<int>& AppliedRate() { static std::atomic<int> v{0}; return v; }

// v43: correction uses the requested 30 Hz reference at every output rate,
// including 30 and 60. Turning it off leaves native clocks untouched.
inline bool HighFPSModeEnabled() {
    return dbzs_v9::Prefs().correct_fixed_delta.load(std::memory_order_relaxed);
}
inline uint32_t CorrectedRate() {
    if (!dbzs_v9::Prefs().correct_fixed_delta.load(std::memory_order_relaxed)) return 0;
    const float observed = dbzs_v11::Stats().guest_hz.load(std::memory_order_relaxed);
    if (!std::isfinite(observed) || observed < 15.0f || observed > 2000.0f) return 0;
    return static_cast<uint32_t>(std::lround(observed));
}

// DBZS_FRAME_CLOCK_V38: presentation timing is measured, never inferred from
// the rolling FPS label. The guest clock remains authoritative when it ran.
struct FrameTimeV38 {
    std::atomic<uint32_t> configured_cap{0};
    std::atomic<double> seconds{0.0};
    std::atomic<uint64_t> sequence{0};
    std::atomic<double> native_seconds{0};
    std::atomic<uint64_t> native_sequence{UINT64_MAX};
    std::atomic<void(*)()> observer{nullptr};
    std::atomic<bool> recording{false};
    std::atomic<uint64_t> capture_rows{0};
    std::atomic<double> capture_elapsed{0};
};
inline FrameTimeV38& FrameTime() { static FrameTimeV38 s; return s; }
inline double PresentFrameSeconds() {
    const double dt=FrameTime().seconds.load(std::memory_order_relaxed);
    return std::isfinite(dt) && dt>0 && dt<=.25 ? dt : 0.0;
}
inline double FrameSeconds() {
    auto& s=FrameTime();
    if(s.native_sequence.load(std::memory_order_acquire)==s.sequence.load(std::memory_order_relaxed)) {
        const double dt=s.native_seconds.load(std::memory_order_relaxed);
        if(std::isfinite(dt)&&dt>=0&&dt<=.25)return dt;
    }
    return PresentFrameSeconds();
}
inline bool FrameSecondsAvailable() {
    auto& s=FrameTime();
    if(s.native_sequence.load(std::memory_order_acquire)==s.sequence.load(std::memory_order_relaxed)) {
        const double dt=s.native_seconds.load(std::memory_order_relaxed);
        if(std::isfinite(dt)&&dt>=0&&dt<=.25)return true;
    }
    return PresentFrameSeconds()>0;
}
inline void PublishNativeFrameSeconds(double elapsed) {
    auto& s=FrameTime();s.native_seconds.store(elapsed,std::memory_order_relaxed);
    s.native_sequence.store(s.sequence.load(std::memory_order_relaxed),std::memory_order_release);
}
inline double SampleFrameSeconds(double elapsed,double limit,double fallback) {
    if(!std::isfinite(limit)||limit<=0||limit>.25)limit=.25;
    if(!std::isfinite(elapsed)||elapsed<=0)elapsed=fallback;
    if(!std::isfinite(elapsed)||elapsed<=0)elapsed=1.0/double(dbzs_reference::kHz);
    return elapsed>limit?limit:elapsed;
}
inline void PublishFrameSeconds(double elapsed) {
    FrameTime().seconds.store(elapsed,std::memory_order_relaxed);
    FrameTime().sequence.fetch_add(1,std::memory_order_relaxed);
}
inline double ModeSeconds(double raw,uint32_t mode,uint32_t shift) {
    return dbzs_reference::ModeSeconds(raw,mode,shift);
}
inline void ObserveFrame() {
    const auto callback=FrameTime().observer.load(std::memory_order_acquire);
    if(callback)callback();
}

}  // namespace dbzs_v16
