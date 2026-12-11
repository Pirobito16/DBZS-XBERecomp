// the settings file beside the exe
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <fstream>
#include <mutex>
#include <sstream>

#include <toml++/toml.hpp>

#include "app/app.h"
#include "app/dbzs_controls_v90.h"
#include "app/dbzs_features_v79.h"
#include "gpu/dbzs_video_v9.h" // DBZS_RECOMP_V9
#include "core/log.h"

namespace app {

namespace {

const char* kModes[] = {"fullscreen", "borderless", "windowed"};

std::filesystem::path File() { return ExeDir() / kGame.settings; }

}  // namespace

Settings& Get() {
    static Settings s;
    return s;
}

void Load() {
    Settings& s = Get();
    toml::table t;
    try {
        t = toml::parse_file(File().string());
    } catch (...) {
        return;
    }
    std::string mode = t["display_mode"].value_or(std::string(kModes[uint32_t(s.display_mode)]));
    for (uint32_t i = 0; i < 3; i++)
        if (mode == kModes[i]) s.display_mode = DisplayMode(i);
    s.width = t["width"].value_or(s.width);
    s.height = t["height"].value_or(s.height);
    s.render_percent = t["render_percent"].value_or(s.render_percent);
    s.fps_cap = t["fps_cap"].value_or(s.fps_cap);
    s.vsync = t["vsync"].value_or(s.vsync);
    s.aniso = t["anisotropic_filtering"].value_or(s.aniso);
    s.custom_textures = t["custom_textures"].value_or(s.custom_textures);
    s.dump_textures = t["dump_textures"].value_or(s.dump_textures);
    s.texture_dump_format = std::min(t["texture_dump_format"].value_or(s.texture_dump_format), 1u);
    s.join_ip = t["join_ip"].value_or(s.join_ip);
    s.keyboard_support=t["keyboard_support"].value_or(s.keyboard_support);
    s.infinite_super_saiyan=t["infinite_super_saiyan"].value_or(s.infinite_super_saiyan);
    s.free_camera=t["free_camera"].value_or(s.free_camera);
    s.manual_camera=t["manual_camera"].value_or(s.manual_camera);
    s.camera_invert_x=t["camera_invert_x"].value_or(s.camera_invert_x);
    s.camera_invert_y=t["camera_invert_y"].value_or(s.camera_invert_y);
    s.camera_auto_center=t["camera_auto_center"].value_or(s.camera_auto_center);
    s.camera_distance=t["camera_distance"].value_or(s.camera_distance);
    s.camera_sensitivity=t["camera_sensitivity"].value_or(s.camera_sensitivity);
    s.camera_key=t["camera_key"].value_or(s.camera_key);
    s.target_mode=t["target_mode"].value_or(s.target_mode);
    s.aura_toggle=t["aura_toggle"].value_or(s.aura_toggle);
    s.aura_auto=t["aura_auto"].value_or(s.aura_auto);
    s.transform_impact=t["transform_impact"].value_or(s.transform_impact);
    s.aura_seconds=t["aura_seconds"].value_or(s.aura_seconds);
    s.aura_fade=t["aura_fade"].value_or(s.aura_fade);
    s.aura_improvements=t["aura_improvements"].value_or(s.aura_improvements);
    s.effects_budget=t["effects_budget"].value_or(s.effects_budget);
    s.hud_auto=t["hud_auto"].value_or(s.hud_auto);
    for(unsigned i=0;i<6;++i){const auto key="hud_"+std::to_string(i+1)+"_";
        s.hud_x[i]=t[key+"x"].value_or(s.hud_x[i]);s.hud_y[i]=t[key+"y"].value_or(s.hud_y[i]);s.hud_scale[i]=t[key+"scale"].value_or(s.hud_scale[i]);}
    s.keyboard_seat=t["keyboard_seat"].value_or(s.keyboard_seat);
    s.menu_mouse=t["menu_mouse"].value_or(s.menu_mouse);
    s.manual_super_saiyan=t["manual_super_saiyan"].value_or(s.manual_super_saiyan);
    s.super_saiyan_hud=t["super_saiyan_hud"].value_or(s.super_saiyan_hud);
    s.button_prompts=t["button_prompts"].value_or(s.button_prompts);
    s.hide_boss_bars=t["hide_boss_bars"].value_or(s.hide_boss_bars);
    s.skip_intro_videos=t["skip_intro_videos"].value_or(s.skip_intro_videos);
    s.device_save_text=t["device_save_text"].value_or(s.device_save_text);
    for (const Option& o : kGame.options) {
        if (o.flag) *o.flag = t[o.key].value_or(*o.flag);
        else *o.value = t[o.key].value_or(*o.value);
    }
    if (kGame.load) kGame.load(&t);
    Normalize(s);
    // Publish before guest initialization: effect pools and the startup
    // copyright/video path can run before the first host UI frame.
    dbzs_controls::aura_improvements=s.aura_improvements;
    dbzs_controls::effects_budget=s.effects_budget;
    dbzs_controls::follow_distance=s.camera_distance;dbzs_controls::follow_enabled=s.manual_camera;dbzs_controls::invert_x=s.camera_invert_x;dbzs_controls::invert_y=s.camera_invert_y;dbzs_controls::auto_center=s.camera_auto_center;
 dbzs_controls::camera_enabled=s.free_camera;dbzs_controls::sensitivity=s.camera_sensitivity;dbzs_controls::camera_shortcut=s.camera_key;dbzs_controls::target_mode=s.target_mode;
    dbzs_controls::transform_impact=s.transform_impact;
    dbzs_controls::aura_toggle=s.aura_toggle;dbzs_controls::aura_auto=s.aura_auto;dbzs_controls::aura_seconds=s.aura_seconds;dbzs_controls::aura_fade=s.aura_fade;
    dbzs_features::keyboard=s.keyboard_support;dbzs_features::keyboard_seat=s.keyboard_seat;dbzs_features::prompts=s.button_prompts;dbzs_features::menu_mouse=s.menu_mouse;
    dbzs_features::hide_bars=s.hide_boss_bars;dbzs_features::skip_intro=s.skip_intro_videos;dbzs_features::device_text=s.device_save_text;
    dbzs_features::ss_manual=s.manual_super_saiyan;dbzs_features::ss_infinite=s.infinite_super_saiyan;dbzs_features::ss_hud=s.super_saiyan_hud;
}

namespace {

toml::table Table() {
    const Settings& s = Get();
    toml::table t{{"display_mode", kModes[uint32_t(s.display_mode)]},
                  {"width", int64_t(s.width)},
                  {"height", int64_t(s.height)},
                  {"render_percent", int64_t(s.render_percent)},
                  {"fps_cap", int64_t(s.fps_cap)},
                  {"vsync", s.vsync},
                  {"anisotropic_filtering", int64_t(s.aniso)},
                  {"custom_textures", s.custom_textures},
                  {"dump_textures", s.dump_textures},
                  {"texture_dump_format", int64_t(s.texture_dump_format)},
                  {"join_ip", s.join_ip},
                  {"infinite_super_saiyan",s.infinite_super_saiyan},{"menu_mouse",s.menu_mouse},{"manual_super_saiyan",s.manual_super_saiyan},{"super_saiyan_hud",s.super_saiyan_hud},
                  {"free_camera",s.free_camera},{"camera_sensitivity",int64_t(s.camera_sensitivity)},{"camera_key",int64_t(s.camera_key)},{"target_mode",int64_t(s.target_mode)},{"keyboard_seat",int64_t(s.keyboard_seat)},{"keyboard_support",s.keyboard_support},{"button_prompts",int64_t(s.button_prompts)},
                  {"hide_boss_bars",s.hide_boss_bars},{"skip_intro_videos",s.skip_intro_videos},{"device_save_text",s.device_save_text}};
    t.insert("camera_distance",int64_t(s.camera_distance));
    t.insert("manual_camera",s.manual_camera);
    t.insert("camera_invert_x",s.camera_invert_x);
    t.insert("camera_invert_y",s.camera_invert_y);
    t.insert("camera_auto_center",s.camera_auto_center);
    t.insert("transform_impact",s.transform_impact);
    t.insert("aura_toggle",s.aura_toggle);
    t.insert("aura_auto",s.aura_auto);
    t.insert("aura_seconds",int64_t(s.aura_seconds));
    t.insert("aura_fade",int64_t(s.aura_fade));
    t.insert("aura_improvements",s.aura_improvements);
    t.insert("effects_budget",int64_t(s.effects_budget));
    t.insert("hud_auto",s.hud_auto);
    for(unsigned i=0;i<6;++i){const auto key="hud_"+std::to_string(i+1)+"_";t.insert(key+"x",int64_t(s.hud_x[i]));t.insert(key+"y",int64_t(s.hud_y[i]));t.insert(key+"scale",int64_t(s.hud_scale[i]));}
    for (const Option& o : kGame.options) {
        if (o.flag) t.insert(o.key, *o.flag);
        else t.insert(o.key, int64_t(*o.value));
    }
    if (kGame.save) kGame.save(&t);
    return t;
}

}  // namespace

void Save() {
    std::ofstream f(File());
    f << Table() << "\n";
}

void LogSettings() {
    std::ostringstream text;
    text << Table();
    std::istringstream lines(text.str());
    LOGR("Settings:");
    for (std::string line; std::getline(lines, line);)
        if (!line.empty()) LOGR("  %s", line.c_str());
}

Mode Desktop() {
    HMONITOR mon = MonitorFromWindow(static_cast<HWND>(Window()), MONITOR_DEFAULTTOPRIMARY);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    if (GetMonitorInfoW(mon, &mi) && EnumDisplaySettingsW(mi.szDevice, ENUM_REGISTRY_SETTINGS, &dm))
        return {dm.dmPelsWidth, dm.dmPelsHeight};
    return {uint32_t(GetSystemMetrics(SM_CXSCREEN)), uint32_t(GetSystemMetrics(SM_CYSCREEN))};
}

Mode Output() {
    const Settings& s = Get();
    if (s.width && s.height) return {s.width, s.height};
    return Desktop();
}

bool Widescreen() {
    const int force = dbzs_v9::Prefs().widescreen.load(); // DBZS_RECOMP_V9
    if (force == 1) return true;
    if (force == 2) return false;
    // asked per frame and per HUD quad: the desktop mode lookup only runs when the resolution setting changes
    static std::atomic<uint64_t> key{~0ull};
    static std::atomic<bool> wide{true};
    const Settings& s = Get();
    uint64_t k = uint64_t(s.width) << 32 | s.height;
    if (key.exchange(k) != k) {
        Mode m = Output();
        wide = m.width * 2 >= m.height * 3;  // 3:2 or wider
    }
    return wide;
}

// Output for every frame: the desktop mode lookup reads the registry, so it runs again only when the resolution
// setting or the window's monitor changes
Mode CachedOutput() {
    struct Key {
        uint32_t width;
        uint32_t height;
        HMONITOR monitor;
        bool operator==(const Key&) const = default;
    };
    static std::mutex lock;
    static Key key{};
    static Mode mode{};
    const Settings& s = Get();
    Key now{s.width, s.height, MonitorFromWindow(static_cast<HWND>(Window()), MONITOR_DEFAULTTOPRIMARY)};
    std::lock_guard<std::mutex> guard(lock);
    if (!(now == key) || !mode.height) {
        key = now;
        mode = Output();
    }
    return mode;
}

float RenderScale(uint32_t guest_height) {
    float h = CachedOutput().height * (Get().render_percent / 100.0f);
    return guest_height ? std::max(h / guest_height, 0.1f) : 1.0f;
}

}  // namespace app
