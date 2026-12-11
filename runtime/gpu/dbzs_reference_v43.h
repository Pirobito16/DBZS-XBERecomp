#pragma once
#include <cmath>
#include <cstdint>
namespace dbzs_reference {
constexpr uint32_t kHz=30;
constexpr int32_t kAnimationHz=300; // Asset clock units, independent of display FPS.
constexpr int32_t kTicks=kAnimationHz/int32_t(kHz);
inline double Units(double seconds){return seconds*double(kHz);}
// Preserve the original millisecond right-shift at the requested 30 Hz
// reference. Its 33/33/34 ms cadence is different from the old 16/17/17 cadence.
inline double SlowRatio(uint32_t shift){
    shift&=31u;uint32_t sum=0;
    for(uint32_t i=0;i<kHz;++i)sum+=(((i+1)*1000/kHz)-(i*1000/kHz))>>shift;
    return double(sum)*.001;
}
inline double ModeSeconds(double raw,uint32_t mode,uint32_t shift){
    shift&=31u;
    if(mode==0)return 0;
    if(mode==1)return raw*SlowRatio(shift);
    if(mode==2)return raw*double(uint32_t(1u)<<shift);
    return raw;
}
}
