#pragma once
// DBZ Sagas v7: opt-in, release-visible file/overlay diagnostics.
// Separate from emulation: never alters Xbox storage behavior.
#include <atomic>
#include <cstdint>
#include "core/log.h"
namespace dbzs_v7_diag {
inline std::atomic<bool> trace_files{false};
inline std::atomic<bool> trace_overlay{false};
inline std::atomic<unsigned> file_events{0};
inline std::atomic<unsigned> overlay_events{0};
inline bool ShouldFileLog() {
    if (!trace_files.load(std::memory_order_relaxed)) return false;
    return file_events.fetch_add(1, std::memory_order_relaxed) < 3000;
}
inline bool ShouldOverlayLog() {
    if (!trace_overlay.load(std::memory_order_relaxed)) return false;
    return overlay_events.fetch_add(1, std::memory_order_relaxed) < 600;
}
} // namespace dbzs_v7_diag
