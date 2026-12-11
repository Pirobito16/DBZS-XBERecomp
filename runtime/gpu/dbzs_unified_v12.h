#pragma once
// DBZ Sagas unified debugging UI (v12). Does not modify core game timing or gameplay hooks.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <windows.h>
#include <imgui.h>
#include "app/app.h"
#include "gpu/backend.h"
#include "gpu/dbzs_v7_tools.h"
#include "gpu/dbzs_letterbox_v11.h"
#include "core/dbzs_fps_v12.h"
#include "core/dbzs_save_backups_v12.h"
namespace dbzs_v12 {
struct State {
    float bookmark[3]{};
    bool bookmarked=false;
    std::string status="Load the known XYZ preset, confirm it follows Goku, then enable flight.";
    bool restoreConfirm=false;
    bool backupConfirm=false;
    bool teleportConfirm=false;
    bool showAdvanced=false;
};
inline State& S() { static State s; return s; }
inline bool Live(float* out) {
    auto& p=dbzs_v7_tools::S();
    return p.x && p.y && p.z && dbzs_v7_tools::ReadF(p.x,out[0]) &&
        dbzs_v7_tools::ReadF(p.y,out[1]) && dbzs_v7_tools::ReadF(p.z,out[2]);
}
inline void Preset() {
    auto& p=dbzs_v7_tools::S();
    p.x=0x02130CB4u; p.y=0x02130CB8u; p.z=0x02130CBCu;
    p.fly=false; p.verified=false;
    S().status="Preset loaded. Confirm the live XYZ changes when Goku walks in THIS level.";
}
inline void Bookmark() {
    float a[3];
    if (!Live(a)) { S().status="Cannot read player XYZ. Load/verify the preset first."; return; }
    std::copy(a,a+3,S().bookmark); S().bookmarked=true;
    S().status="Position bookmarked (XYZ only, not an emulator savestate).";
}
inline void Teleport() {
    auto& st=S(); auto& p=dbzs_v7_tools::S();
    if (!st.bookmarked || !p.verified) { st.status="Bookmark and verify player XYZ before teleporting."; return; }
    float current[3]{};
    if (!Live(current)) { st.status="Player XYZ unavailable."; return; }
    // Avoid teleporting across levels or a replaced pointer; let the user set a new bookmark.
    const float dx=current[0]-st.bookmark[0],dy=current[1]-st.bookmark[1],dz=current[2]-st.bookmark[2];
    if (dx*dx+dy*dy+dz*dz > 400.0f*400.0f) {
        st.status="Bookmark is over 400 world units away. Restore blocked for scene safety.";return;
    }
    if (dbzs_v7_tools::WriteF(p.x,st.bookmark[0]) &&
        dbzs_v7_tools::WriteF(p.y,st.bookmark[1]) &&
        dbzs_v7_tools::WriteF(p.z,st.bookmark[2])) {
        p.fly=false;
        st.status="Position restored. This does NOT restore enemies, level state or progress.";
    } else st.status="Position restore failed.";
}
inline bool CanUseKeys() {
    if (GetForegroundWindow()!=static_cast<HWND>(app::Window())) return false;
    return !ImGui::GetIO().WantCaptureKeyboard && !ImGui::GetIO().WantTextInput;
}
inline void Tick() {
    if (!CanUseKeys()) return;
    if (ImGui::IsKeyPressed(ImGuiKey_F5,false)) Bookmark();
    if (ImGui::IsKeyPressed(ImGuiKey_F7,false)) Teleport();
    // V63: F6 now belongs to F9 noclip; old coordinate flight hotkey retired.
}
inline void DrawGameplay() {
    auto& st=S();auto& p=dbzs_v7_tools::S();
    ImGui::TextWrapped("Noclip / free flight: the known player coordinate address may change with level reloads. This is coordinate-based flight, not a proven collision flag bypass.");
    if (ImGui::Button("Use Goku XYZ preset (02130CB4)")) Preset();
    float a[3]{};
    const bool ok=Live(a);
    if (ok) ImGui::Text("Live XYZ: %.2f  %.2f  %.2f",a[0],a[1],a[2]);
    else ImGui::TextDisabled("XYZ not readable; use F9 scanner if necessary.");
    if (!ok) {p.verified=false;p.fly=false;ImGui::BeginDisabled();}
    ImGui::Checkbox("These coordinates follow Goku in this level",&p.verified);
    if (!p.verified) ImGui::BeginDisabled();
    ImGui::Checkbox("Coordinate flight / noclip test (F6)",&p.fly);
    if (!p.verified) ImGui::EndDisabled();
    if (!ok) ImGui::EndDisabled();
    ImGui::SetNextItemWidth(130);ImGui::SliderFloat("Flight speed",&p.speed,0.5f,80.0f,"%.1f");
    const char* axes[]={"X", "Y", "Z"}; ImGui::Combo("Vertical axis",&p.up_axis,axes,3);
    ImGui::TextWrapped("F6 flight toggle. WASD move; Space / Ctrl move vertically. Close F9/F10 while flying. Game collisions may still push the player back.");
    if (ImGui::Button("F5: Bookmark current position")) Bookmark();
    ImGui::SameLine();
    if (ImGui::Button("F7: Teleport to bookmark")) Teleport();
    if (st.bookmarked) ImGui::Text("Bookmark: %.2f %.2f %.2f",st.bookmark[0],st.bookmark[1],st.bookmark[2]);
    ImGui::TextWrapped("%s",st.status.c_str());
}
inline void DrawSave() {
    auto& st=S();
    ImGui::TextWrapped("Quick Save Backup copies an existing Xbox save on disk. It does NOT capture unsaved progress, enemies, or all game RAM. Finish a normal in-game save BEFORE backing it up.");
    if (ImGui::Button("Back up last manual save")) st.backupConfirm=true;
    if (st.backupConfirm) {
        ImGui::TextWrapped("Only proceed if the game is not currently writing a save.");
        if (ImGui::Button("Confirm backup")) {
            dbzs_v12_save::Backup(app::ExeDir()/"hdd",st.status);st.backupConfirm=false;
        }
        ImGui::SameLine(); if (ImGui::Button("Cancel backup"))st.backupConfirm=false;
    }
    ImGui::Separator();
    if (ImGui::Button("Restore latest backup at next launch"))st.restoreConfirm=true;
    if (st.restoreConfirm) {
        ImGui::TextWrapped("This replaces the game's on-disk saves at NEXT launch, after the game is closed. The old saves are automatically preserved as a pre_restore backup.");
        if (ImGui::Button("Queue restore")) {dbzs_v12_save::QueueRestore(app::ExeDir()/"hdd",st.status);st.restoreConfirm=false;}
        ImGui::SameLine(); if (ImGui::Button("Cancel restore"))st.restoreConfirm=false;
    }
    ImGui::TextWrapped("%s",st.status.c_str());
    ImGui::TextDisabled("Full emulator savestates and instant quicksave during gameplay are not implemented.");
}
inline void DrawGraphics() {
    ImGui::TextWrapped("For actual boss-bar draw analysis, click Capture Next Guest Frame while the bars are visible. This records draw calls without changing the picture.");
    if (ImGui::Button("Capture next guest frame (no F3 needed)")) {
        gpu::g_capture.store(true, std::memory_order_relaxed);
        S().status="Frame capture armed: captures_dbzs/<time>/frame.txt after a presentation.";
    }
    ImGui::Text("Output: captures_dbzs (beside DBZSagas.exe)");
    ImGui::TextDisabled("The old viewport expansion did not match any boss viewport; it is not a reliable bar remover.");
    auto& st=dbzs_v12_fps::Stats();
    ImGui::Separator();
    ImGui::Text("Guest FPS: %.1f",dbzs_v11::Stats().guest_hz.load());
    ImGui::Text("Guest frame time: avg %.2f ms, min %.2f, max %.2f",st.mean_ms.load(),st.min_ms.load(),st.max_ms.load());
    if(ImGui::Button("Reset frame-time samples"))dbzs_v12_fps::Reset();
    if(ImGui::Button("Write FPS diagnostic report")) {
        std::string path=(app::ExeDir()/"dbzs_fps_v12_report.txt").string();
        if(dbzs_v12_fps::WriteReport(path))S().status="Wrote dbzs_fps_v12_report.txt next to game executable.";
        else S().status="Could not write FPS diagnostic report.";
    }
    ImGui::TextWrapped("True 120+ FPS with full effect compatibility is NOT yet fixed. Effects-safe high refresh retains 60 Hz game updates; unrestricted mode can still break effect and physics timing. This profiler helps identify the real game-timing problem.");
}
} // namespace dbzs_v12
