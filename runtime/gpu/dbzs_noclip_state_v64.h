#pragma once
#include <atomic>
#include <cstdint>

namespace dbzs_noclip_v64 {
inline std::atomic<bool>& Enabled() {
    static std::atomic<bool> v{false};return v;
}
inline std::atomic<uint32_t>& World() {
    static std::atomic<uint32_t> v{0};return v;
}
inline std::atomic<uint32_t>& Player() {
    static std::atomic<uint32_t> v{0};return v;
}
inline void Disable() {
    Enabled().store(false,std::memory_order_release);
}
inline void Activate(uint32_t world,uint32_t player) {
    Enabled().store(false,std::memory_order_release);
    World().store(world,std::memory_order_relaxed);
    Player().store(player,std::memory_order_relaxed);
    Enabled().store(true,std::memory_order_release);
}
}