#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>
namespace dbzs_native {
enum Field : uint32_t { Mode,Width,Height,Cap,Vsync,Scale,Aniso,CustomTextures,DumpTextures,DumpFormat,Aspect,Fill,Wrap,Timing,Keyboard,Prompts,HideBars,SkipIntro,DeviceText,InfiniteSaiyan,ManualSaiyan,SaiyanHUD,MenuMouse,KeyboardSeat,FreeCamera,CameraSensitivity,CameraKey,TargetMode,EffectsBudget,AuraToggle,AuraAuto,AuraSeconds,AuraFade,HudAuto,Hud1X,Hud1Y,Hud1Scale,Hud2X,Hud2Y,Hud2Scale,Hud3X,Hud3Y,Hud3Scale,Hud4X,Hud4Y,Hud4Scale,Hud5X,Hud5Y,Hud5Scale,Hud6X,Hud6Y,Hud6Scale,ManualCamera,CameraInvertX,CameraInvertY,CameraAutoCenter,CameraDistance,TransformImpact,AuraImprovements,Count,Address,ApplyDisplay,Debug,Exit };
struct Snapshot {std::array<uint32_t,Count> values{};std::string address;bool ready=false;double guest_fps=0,display_fps=0;bool recording=false;};
struct Command {Field field;uint32_t value=0,width=0,height=0;std::string text;};
inline std::mutex mutex;
inline Snapshot published;
inline std::vector<Command> pending;
inline std::atomic<bool> shortcut{false};
inline Snapshot Read(){std::lock_guard<std::mutex> guard(mutex);return published;}
inline void Publish(Snapshot s){std::lock_guard<std::mutex> guard(mutex);published=std::move(s);}
inline void Submit(Command c){std::lock_guard<std::mutex> guard(mutex);pending.push_back(std::move(c));}
inline std::vector<Command> Drain(){std::lock_guard<std::mutex> guard(mutex);std::vector<Command> out;out.swap(pending);return out;}
}
