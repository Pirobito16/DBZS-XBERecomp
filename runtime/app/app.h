#pragma once
#include <cstdint>
#include <array>
#include <filesystem>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace input {
struct Pad;
}

// the host side: window, settings
namespace app {

enum class DisplayMode : uint32_t { Fullscreen, Borderless, Windowed };
inline constexpr uint32_t kFpsCapRefresh = 1;  // fps_cap: the monitor's refresh rate

struct Settings {
    DisplayMode display_mode = DisplayMode::Borderless;
    uint32_t width = 0, height = 0;  // 0 is the desktop mode
    uint32_t render_percent = 100;   // of the output height
    uint32_t fps_cap = 60;           // 0 unlimited, kFpsCapRefresh the monitor's refresh rate
    bool vsync = true;
    uint32_t aniso = 0;              // 0 as the game asks
    bool custom_textures = true;     // images in textures\replacement\ beside the exe replace the game's
    bool dump_textures = false;      // each texture once into textures\dumps\ beside the exe
    uint32_t texture_dump_format = 0;  // 0 PNG, 1 DDS
    bool menu_mouse=true, keyboard_support=true, hide_boss_bars=true, skip_intro_videos=false, device_save_text=true;
    bool infinite_super_saiyan=false, manual_super_saiyan=false, super_saiyan_hud=true;
    bool aura_toggle=true,aura_auto=false;
    bool aura_improvements=true;
    bool transform_impact=true;
    uint32_t aura_seconds=15,aura_fade=250;
    uint32_t effects_budget=4;
    bool hud_auto=true;
    std::array<uint32_t,6> hud_x{500,500,500,500,500,500},hud_y{500,500,500,500,500,500},hud_scale{100,100,100,100,100,100};
    bool free_camera=false;
    bool manual_camera=false,camera_invert_x=false,camera_invert_y=false,camera_auto_center=true;
    uint32_t camera_sensitivity=100,camera_key=0x77,target_mode=0;
    uint32_t camera_distance=8;
    uint32_t keyboard_seat=0; // Auto, player 1, player 2.
    uint32_t button_prompts=0; // Auto, Keyboard, Controller
    std::string join_ip;                   // co-op: a host past the LAN the system link search also asks
};

// Bounds shared by settings-file loading and the recomp settings screen.
inline void Normalize(Settings& s) {
 if(uint32_t(s.display_mode)>2)s.display_mode=DisplayMode::Borderless;
 if(!s.width||!s.height)s.width=s.height=0;
 else {s.width=s.width<640?640:s.width>7680?7680:s.width;s.height=s.height<480?480:s.height>4320?4320:s.height;}
 s.render_percent=s.render_percent<25?25:s.render_percent>300?300:s.render_percent;
 if(s.fps_cap>10000)s.fps_cap=10000;
 if(s.aniso>16)s.aniso=16;
 if(s.aniso>1){uint32_t value=2;while(value<s.aniso)value*=2;s.aniso=value;}
 s.aura_seconds=s.aura_seconds<1?1:s.aura_seconds>99?99:s.aura_seconds;
 s.aura_fade=s.aura_fade<50?50:s.aura_fade>1000?1000:s.aura_fade;
 if(s.effects_budget!=2&&s.effects_budget!=4&&s.effects_budget!=8)s.effects_budget=4;
 for(unsigned i=0;i<6;++i){if(s.hud_x[i]>1000)s.hud_x[i]=1000;if(s.hud_y[i]>1000)s.hud_y[i]=1000;s.hud_scale[i]=s.hud_scale[i]<25?25:s.hud_scale[i]>250?250:s.hud_scale[i];}
 s.camera_distance=s.camera_distance<2?2:s.camera_distance>30?30:s.camera_distance;
 s.camera_sensitivity=s.camera_sensitivity<10?10:s.camera_sensitivity>400?400:s.camera_sensitivity;
 if(s.camera_key<1||s.camera_key>254)s.camera_key=0x77;
 for(unsigned reserved:{0x72u,0x73u,0x74u,0x75u,0x76u,0x78u,0x79u,0x7Au})if(s.camera_key==reserved)s.camera_key=0x77;
 if(s.target_mode>1)s.target_mode=0;
 if(s.keyboard_seat>2)s.keyboard_seat=0;
 if(s.button_prompts>2)s.button_prompts=0;
 if(s.texture_dump_format>1)s.texture_dump_format=1;
 if(s.join_ip.size()>255)s.join_ip.resize(255);
}

Settings& Get();
void Load();
void Save();
void LogSettings();  // every setting, as the settings file has them
void LogSystem();    // the machine and the settings, at a run's start
void ApplyDisplay();  // any thread
void RequestExit();   // any thread: close via the window thread before HWND teardown
struct Mode {
    uint32_t width, height;
};
Mode Desktop();
Mode Output();
float RenderScale(uint32_t guest_height);
// the output is 3:2 or wider: the console reports a widescreen TV and the frame is shown 16:9, else 4:3 as on a 4:3 TV
bool Widescreen();

std::filesystem::path ExeDir();
// the game in assets (game_files.cpp): its folder and this executable's xbe, from the extracted files or a disc
// image (.iso), which it mounts as D:; false after telling the player what is missing
struct GameFiles {
    std::filesystem::path dir;
    std::vector<uint8_t> xbe;
};
bool FindGame(GameFiles& game);
std::string Sha1(const std::vector<uint8_t>& data);  // lower case hex
// the recompiled code, <exe>.dll, built from the game in assets when missing or out of date (game_code.cpp) and
// loaded; false after telling the player why the game cannot start, or when they chose not to start it yet
bool PrepareGameCode(const GameFiles& game);
int Instance();  // --instance N on the command line, 0 without: a second copy on this PC for system link tests
void* Window();  // HWND
// boot splash: GameInfo::splash .bmp or .png beside the exe, up before the game window
bool OpenSplash();        // window thread, at launch; false without one, and the game window opens at once
void SplashFirstFrame();  // the game's first Swap: waits out the splash's minimum, then opens the game window
void CloseSplash();       // window thread
void OpenGameWindow(bool apply = true);  // any thread but the window thread's; returns once the window is up
// relaunched: the previous instance keeps its window up until this one has shown its first frames (handover.cpp)
bool StartHandover();   // window thread, at launch; true: the game window starts hidden
bool HandingOver();
void FinishHandover();  // any thread but the window thread's: opens the game window, lets the old instance go

// held around ImGui: the window thread's messages and the renderer's frame
std::recursive_mutex& UiLock();

// what the game repo defines once
struct Option {  // a setting in the settings file, flag or value
    const char* key;
    bool* flag;
    uint32_t* value;
};
struct GameInfo {
    const wchar_t* title;        // window and splash
    const wchar_t* short_title;  // message boxes
    const wchar_t* name;         // window classes, crash dumps, handover event
    const char* log;             // log prefix
    const char* settings;        // settings file beside the exe
    const wchar_t* splash;       // .bmp or .png beside the exe
    const wchar_t* missing;      // message when neither the game files nor a disc image are found
    std::vector<std::pair<const char*, const char*>> images;  // xbe file name, executable name
    std::vector<Option> options;
    // the settings file's toml::table, for what options cannot hold
    void (*load)(const void* table);
    void (*save)(void* table);
    void (*init)();                // after the settings load, before the window and boot
    void (*loaded)();              // image in memory, before its entry runs
    void (*window)(void* hwnd);    // the game window is up, before boot
    // window thread, each message after ImGui's; true returns result instead of the host's handling
    bool (*message)(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);
    void (*ui)(double fps);        // each frame inside the ImGui frame, UiLock held
    void (*pad)(int port, input::Pad& pad);  // a polled pad before the game gets it
    void (*rumble)(int port, uint16_t& left, uint16_t& right);
};
extern const GameInfo kGame;

// sleeps out the rest of the frame for the fps cap
void Pace();

}  // namespace app
