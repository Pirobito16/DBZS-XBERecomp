#pragma once
#include <atomic>
#include <algorithm>
#include <cmath>
namespace dbzs_controls {
inline std::atomic<bool> camera_enabled{false},camera_active{false},camera_key{false};
inline std::atomic<bool> follow_enabled{false},follow_active{false},invert_x{false},invert_y{false},auto_center{true};
inline std::atomic<bool> aura_toggle{true},aura_auto{false};
inline std::atomic<bool> aura_improvements{true};
inline std::atomic<bool> transform_impact{true};
inline std::atomic<unsigned> aura_seconds{15},aura_fade{250};
inline std::atomic<unsigned> effects_budget{4};
inline std::atomic<unsigned> camera_shortcut{0x77},sensitivity{100},target_mode{0},follow_distance{8}; // F8; auto / right-stick
inline std::atomic<float> mouse_x{0},mouse_y{0};
struct Axes {float x=0,y=0,look_x=0,look_y=0,up=0;};
// Guest input and camera updates execute on the same cooperative game thread.
inline thread_local Axes axes;
inline thread_local bool toggle_held=false,stick_held=false;
inline std::atomic<int> target_step{0};
inline std::atomic<bool> target_held{false};
inline float Axis(int v){const float x=float(v)/32767.f;return std::abs(x)<.2f?0.f:std::clamp((std::abs(x)-.2f)/.8f,0.f,1.f)*(x<0?-1.f:1.f);}
}
