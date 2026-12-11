#pragma once
// DBZ Sagas v9 - host presentation preferences, independent of save data.
// Does not change guest game logic or the game's original menu resources.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <algorithm>
#include <filesystem>
#include <string>
#include "app/app.h"
namespace dbzs_v9 {
struct VideoPrefs {
    // 0 = SDK automatic, 1 = 16:9 Xbox TV mode, 2 = 4:3 Xbox TV mode
    std::atomic<int> widescreen{0};
    // Presentation only: stretch final output; not true ultrawide camera support.
    std::atomic<bool> fill_output{false};
    // Presentation crop: can remove baked-in black bands; also hides some image.
    std::atomic<bool> correct_fixed_delta{true}; // DBZS_CLEAN_V19
    std::atomic<bool> preserve_texture_wrap{false}; // DBZS_TIMING_V21: sky sampling A/B test
};
inline std::atomic<uint64_t>& WrapBypassCount() { static std::atomic<uint64_t> v{0}; return v; } // DBZS_TIMING_V21
inline std::filesystem::path PreferenceFile() { return app::ExeDir() / L"dbzs_recomp.ini"; }
inline VideoPrefs& Prefs() {
    static VideoPrefs p;
    static const bool read = [] {
        const auto file = PreferenceFile().wstring();
        p.widescreen.store(std::clamp(int(GetPrivateProfileIntW(L"Video", L"widescreen", 0, file.c_str())), 0, 2));
        p.fill_output.store(GetPrivateProfileIntW(L"Video", L"fill_output", 0, file.c_str()) != 0);
        p.correct_fixed_delta.store(GetPrivateProfileIntW(L"Video", L"correct_fixed_delta", 1, file.c_str()) != 0); // DBZS_CLEAN_V19
        p.preserve_texture_wrap.store(GetPrivateProfileIntW(L"Video", L"preserve_texture_wrap", 0, file.c_str()) != 0); // DBZS_TIMING_V21
        return true;
    }();
    (void)read;
    return p;
}
inline void SavePrefs() {
    const auto path = PreferenceFile().wstring();
    auto set = [&](const wchar_t* name, int value) {
        auto val = std::to_wstring(value);
        WritePrivateProfileStringW(L"Video", name, val.c_str(), path.c_str());
    };
    auto& p = Prefs();
    set(L"widescreen", p.widescreen.load());
    set(L"fill_output", int(p.fill_output.load()));
    set(L"correct_fixed_delta", int(p.correct_fixed_delta.load())); // DBZS_CLEAN_V19
    set(L"preserve_texture_wrap", int(p.preserve_texture_wrap.load())); // DBZS_TIMING_V21
}
} // namespace dbzs_v9
