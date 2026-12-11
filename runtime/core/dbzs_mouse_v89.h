#pragma once
#include <atomic>
#include "app/dbzs_features_v79.h"
#include <chrono>
#include <mutex>
#include <cmath>
namespace dbzs_mouse {
inline uint64_t Now(){return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
struct Pointer {float x=0,y=0,click_x=0,click_y=0;bool valid=false,moved=false,down=false;uint64_t motion=0,left=0,right=0;int64_t wheel=0;};
inline std::mutex lock;
inline Pointer pointer;
inline std::atomic<uint64_t> menu_time{0};
inline std::atomic<uint32_t> menu_owner{0};
inline std::atomic<bool> start_request{false};
inline bool UsingMouse(){return dbzs_features::active_device.load()==dbzs_features::Device::Mouse;}
inline void Menu(uint32_t owner=1){menu_owner=owner;menu_time=Now();}
inline void Inactive(uint32_t owner){auto old=owner;if(menu_owner.compare_exchange_strong(old,0))menu_time=0;}
inline bool Active(){const auto last=menu_time.load(),now=Now();return menu_owner.load()&&last&&now>=last&&now-last<150;}
inline Pointer Read(){std::lock_guard guard(lock);return pointer;}
// Coordinates are normalized within the actual game presentation rectangle.
inline void Publish(float x,float y,bool valid,bool moved,bool left,bool right,int wheel,bool down=false){
 std::lock_guard guard(lock);pointer.x=x;pointer.y=y;pointer.valid=valid;pointer.moved=moved;pointer.down=valid&&down;
 if(valid&&left){pointer.click_x=x;pointer.click_y=y;}
 if(valid){pointer.motion+=moved;pointer.left+=left;pointer.right+=right;pointer.wheel+=wheel;if(moved||left||right||wheel)dbzs_features::active_device=dbzs_features::Device::Mouse;}
}
}
