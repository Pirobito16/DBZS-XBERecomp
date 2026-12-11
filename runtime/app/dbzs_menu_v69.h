#pragma once
#include <atomic>
#include <cstdint>
#include "core/input.h"
struct ImFont;
namespace dbzs_pc {
inline ImFont*& SettingsFont(){static ImFont* font=nullptr;return font;}
enum class Screen : uint32_t { None, Main, Pause };
enum class Request : uint32_t { None, Settings, Exit };
inline std::atomic<Request> request{Request::None};
inline std::atomic<Screen> origin{Screen::None};
inline std::atomic<uint32_t> owner{0};
inline std::atomic<bool> block_input{false};
inline std::atomic<bool> native_quit{false};
inline bool& DebugOpen(){static bool value=false;return value;}
inline void Open(Request action,Screen from,uint32_t object){
 owner.store(object);origin.store(from);request.store(action,std::memory_order_release);
 block_input.store(true,std::memory_order_release);
}
inline void FilterPad(int port,input::Pad& pad){
 if(port<0||port>3)return;
 static std::atomic<bool> release[4]{};
 bool held=pad.buttons!=0;for(auto a:pad.analog)held|=a>30;
 if(block_input.load(std::memory_order_acquire))release[port].store(true);
 else if(!held)release[port].store(false);
 if(block_input.load()||release[port].load()){
  const bool connected=pad.connected;pad={};pad.connected=connected;
 }
}
}
