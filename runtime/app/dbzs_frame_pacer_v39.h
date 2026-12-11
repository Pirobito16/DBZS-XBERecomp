#pragma once
#include <algorithm>
#include <cstdint>
namespace app::dbzs_v39 {
inline uint32_t ResolveCap(uint32_t selected,uint32_t refresh) {
    return selected==1u?(refresh>1u?refresh:60u):selected;
}
struct Deadline {
    int64_t next=0;
    uint32_t previous_cap=0;
    bool previous_vsync=false,armed=false;
    int64_t Advance(int64_t now,uint32_t cap,bool vsync) {
        if(!cap){next=now;previous_cap=0;previous_vsync=vsync;armed=false;return now;}
        const int64_t period=std::max<int64_t>(1,1000000000ull/cap);
        if(!armed||previous_cap!=cap||previous_vsync!=vsync)next=now;
        next+=period;
        if(next<now-period)next=now;
        previous_cap=cap;previous_vsync=vsync;armed=true;
        return next;
    }
};
}
