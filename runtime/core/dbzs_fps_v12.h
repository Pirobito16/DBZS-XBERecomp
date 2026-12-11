#pragma once
// Lightweight guest-swap timing telemetry. Does not change game time or physics.
#include <atomic>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <string>
namespace dbzs_v12_fps {
struct FrameStats {
    std::atomic<float> mean_ms{0},min_ms{0},max_ms{0};
    std::atomic<uint64_t> sample_count{0};
};
inline FrameStats& Stats(){static FrameStats s;return s;}
inline void Reset(){auto& s=Stats();s.mean_ms.store(0);s.min_ms.store(0);s.max_ms.store(0);s.sample_count.store(0);}
inline void GuestTick(){
    using Clock=std::chrono::steady_clock;
    static Clock::time_point last=Clock::now();
    const auto now=Clock::now();
    const float dt=float(std::chrono::duration<double,std::milli>(now-last).count());
    last=now;
    if(!(dt>0 && dt<500))return;
    auto& s=Stats();
    uint64_t n=s.sample_count.fetch_add(1)+1;
    if(n==1){s.mean_ms.store(dt);s.min_ms.store(dt);s.max_ms.store(dt);return;}
    float prev=s.mean_ms.load();s.mean_ms.store(prev+(dt-prev)/float(n<10000?n:10000));
    if(dt<s.min_ms.load())s.min_ms.store(dt);
    if(dt>s.max_ms.load())s.max_ms.store(dt);
}
inline bool WriteReport(const std::string& path){
    std::ofstream f(path,std::ios::trunc);if(!f)return false;
    auto& s=Stats();
    f<<std::fixed<<std::setprecision(3);
    f<<"Game frame samples: "<<s.sample_count.load()<<"\n";
    f<<"Average guest-frame interval ms: "<<s.mean_ms.load()<<"\n";
    f<<"Min interval ms: "<<s.min_ms.load()<<"\n";
    f<<"Max interval ms: "<<s.max_ms.load()<<"\n";
    f<<"NOTE: no proof of unique animated frames or physics stability.\n";
    return bool(f);
}
} // namespace dbzs_v12_fps
