#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <imgui.h>
#include "app/app.h"
#include "app/dbzs_features_v79.h"
#include "app/dbzs_controls_v90.h"
#include "app/dbzs_menu_v69.h"
#include "app/dbzs_native_settings_v73.h"
#include "gpu/dbzs_video_v9.h"
#include "gpu/dbzs_letterbox_v11.h"
#include "gpu/dbzs_timestep_v16.h"
namespace dbzs_v9 {
inline bool& OptionsOpen() { static bool value = false; return value; }
inline bool& ExitPrompt() { static bool value = false; return value; }
inline void ToggleOptions() { OptionsOpen() = !OptionsOpen(); }
inline void OpenOptions() { OptionsOpen() = true; }


inline void DrawSDKOptions(double fps) {
    if (!OptionsOpen()) return;
    ImGui::SetNextWindowSize(ImVec2(600.0f, 570.0f), ImGuiCond_FirstUseEver);
    bool open = OptionsOpen();
    if (ImGui::Begin("DBZ Sagas - Recomp Options (F10)", &open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::Text("PC renderer: %.1f FPS", fps);
        ImGui::TextDisabled("These are host-side options, not edits to Sagas' original Options screen.");
        ImGui::Separator();
        if (ImGui::CollapsingHeader("Display and Resolution", ImGuiTreeNodeFlags_DefaultOpen)) {
            auto& s = app::Get();
            static int mode = int(s.display_mode);
            const char* display_modes[] = {"Fullscreen (mode switch)", "Borderless", "Windowed"};
            ImGui::Combo("Window mode", &mode, display_modes, 3);
            static int choice = [&s]() {
                if (s.width == 0 && s.height == 0) return 0;
                if (s.width == 1280 && s.height == 720) return 1;
                if (s.width == 1600 && s.height == 900) return 2;
                if (s.width == 1920 && s.height == 1080) return 3;
                if (s.width == 2560 && s.height == 1440) return 4;
                if (s.width == 3840 && s.height == 2160) return 5;
                return 6;
            }();
            const char* res_names[] = {"Desktop / native", "1280 x 720", "1600 x 900", "1920 x 1080", "2560 x 1440", "3840 x 2160", "Custom"};
            const uint32_t ws[] = {0,1280,1600,1920,2560,3840};
            const uint32_t hs[] = {0,720,900,1080,1440,2160};
            ImGui::Combo("Output resolution", &choice, res_names, 7);
            static int custom_w = s.width ? int(s.width) : 1920;
            static int custom_h = s.height ? int(s.height) : 1080;
            if (choice == 6) { ImGui::InputInt("Width", &custom_w); ImGui::InputInt("Height", &custom_h); }
            if (ImGui::Button("Apply display settings")) {
                uint32_t w = choice == 6 ? uint32_t(std::clamp(custom_w, 640, 7680)) : ws[choice];
                uint32_t h = choice == 6 ? uint32_t(std::clamp(custom_h, 480, 4320)) : hs[choice];
                s.display_mode = app::DisplayMode(std::clamp(mode, 0, 2));
                s.width = w; s.height = h;
                app::Save();
                app::ApplyDisplay();
            }
            ImGui::TextDisabled("Changing the display resolution does not alter guest camera/HUD coordinates.");
            ImGui::Separator();
            int percent = int(s.render_percent);
            if (ImGui::SliderInt("Internal render scale (%%)", &percent, 100, 300, "%d%%")) {
                s.render_percent = uint32_t(percent);
                app::Save();
            }
            ImGui::TextWrapped("Higher internal scaling improves scene/depth-edge detail and may make shadows look cleaner. It does not change the original game's shadow-map dimensions.");
        }
        if (ImGui::CollapsingHeader("Widescreen and Presentation", ImGuiTreeNodeFlags_DefaultOpen)) {
            auto& p = Prefs();
            int ratio = p.widescreen.load();
            const char* ratios[] = {"Automatic (SDK)", "Force 16:9 TV flag", "Force 4:3 TV flag"};
            if (ImGui::Combo("Guest widescreen mode", &ratio, ratios, 3)) {
                p.widescreen.store(ratio); SavePrefs();
            }
            bool fill = p.fill_output.load();
            if (ImGui::Checkbox("Fill entire window (stretch image)", &fill)) {
                p.fill_output.store(fill); SavePrefs();
            }
            ImGui::TextDisabled("Boss bars are game-drawn; previous crop/viewport hacks were removed.");
            // DBZS_TIMING_V21: do not stretch/crop the sky; test original texture addressing.
            bool preserve_wrap = p.preserve_texture_wrap.load();
            if (ImGui::Checkbox("Preserve Xbox texture wrapping (fix sky seams)", &preserve_wrap)) {
                p.preserve_texture_wrap.store(preserve_wrap);
                SavePrefs();
            }
            ImGui::Text("Wrap->clamp bypassed: %llu", (unsigned long long)WrapBypassCount().load());
            ImGui::TextDisabled("Confirmed to fix sky seams in this build; disable only if a texture regresses.");
        }
        if (ImGui::CollapsingHeader("Frame Rate (experimental)", ImGuiTreeNodeFlags_DefaultOpen)) {
            auto& s = app::Get();
            constexpr uint32_t caps[] = {30,60,90,120,144,165,240,360,app::kFpsCapRefresh,0};
            const char* labels[] = {"30 FPS (reference)", "60 FPS", "90 FPS", "120 FPS", "144 FPS", "165 FPS", "240 FPS", "360 FPS", "Monitor refresh (adaptive)", "Unlimited (adaptive)", "Custom"};
            static bool custom_open=false;
            static int custom=165;
            int idx=10;
            for(int i=0;i<10;i++)if(s.fps_cap==caps[i]){idx=i;break;}
            const auto choose_cap=[&](uint32_t cap) {
                s.fps_cap=cap;app::Save();
            };
            if(custom_open)idx=10;
            if(ImGui::Combo("Host FPS cap",&idx,labels,11)) {
                custom_open=idx==10;
                if(custom_open)custom=int(std::clamp<uint32_t>(s.fps_cap,30u,10000u));
                else choose_cap(caps[idx]);
            }
            if(idx==10) {
                if(!custom_open)custom=int(std::clamp<uint32_t>(s.fps_cap,30u,10000u));
                if(ImGui::InputInt("Custom FPS (30-10000)",&custom,1,10,ImGuiInputTextFlags_EnterReturnsTrue))
                    choose_cap(uint32_t(std::clamp(custom,30,10000)));
            }
            bool vsync = s.vsync;
            if (ImGui::Checkbox("VSync", &vsync)) { s.vsync = vsync; app::Save(); }
            ImGui::TextWrapped("Timing build v110. F4 records 15 seconds of timing diagnostics.");
            const auto& timing = dbzs_v11::Stats();
            ImGui::Text("Guest frame swaps: %.1f/s | host presentations: %.1f/s", timing.guest_hz.load(), fps);
            ImGui::TextWrapped("Guest FPS measures game swaps. v53 measures frame duration directly for timing corrections; the FPS label is only telemetry.");
            ImGui::Separator(); // DBZS_CLEAN_V19
            bool dt_fix = dbzs_v9::Prefs().correct_fixed_delta.load();
            if (ImGui::Checkbox("Correct FPS-dependent game timing (v90)", &dt_fix)) {
                dbzs_v9::Prefs().correct_fixed_delta.store(dt_fix);
                dbzs_v9::SavePrefs();
            }
            ImGui::Text("v90 frame duration: %.3f ms", dbzs_v16::FrameSeconds()*1000.0);
            const auto& capture = dbzs_v16::FrameTime();
            if (capture.recording.load())
                ImGui::Text("F4 capture: %.1f / 15 s | %llu rows", capture.capture_elapsed.load(),
                            static_cast<unsigned long long>(capture.capture_rows.load()));
            else
                ImGui::Text("F4 records 15 s | last capture: %llu rows",
                            static_cast<unsigned long long>(capture.capture_rows.load()));
            ImGui::Text("Guest dt: %.5fs | scaled FPS: %d | update calls: %llu",
                dbzs_v16::AppliedDelta().load(), dbzs_v16::AppliedRate().load(),
                (unsigned long long)dbzs_v16::UpdateCalls().load());
            ImGui::Text("Per-swap time sync: %llu | delta writes: %llu",
                (unsigned long long)dbzs_v16::SwapSyncCalls().load(),
                (unsigned long long)dbzs_v16::DeltaWrites().load()); // DBZS_TIMING_V21
            ImGui::TextDisabled("Special attacks use native timing; obsolete V24 rescue removed.");
        }
        if(ImGui::CollapsingHeader("PC Features")){
            auto& s=app::Get();bool changed=false;
            changed|=ImGui::Checkbox("Keyboard controls",&s.keyboard_support);
            int seat=int(s.keyboard_seat);const char* seats[]={"Automatic: keyboard and first pad share P1","Keyboard P1 / pad P2","Pad P1 / keyboard P2"};
            if(ImGui::Combo("Keyboard player",&seat,seats,3)){s.keyboard_seat=uint32_t(seat);changed=true;}
            int prompt=int(s.button_prompts);const char* names[]={"Automatic","Keyboard","Controller"};
            if(ImGui::Combo("Button prompts",&prompt,names,3)){s.button_prompts=uint32_t(prompt);changed=true;}
            changed|=ImGui::Checkbox("Remove gameplay boss letterbox bars",&s.hide_boss_bars);
            changed|=ImGui::Checkbox("Skip startup screens and intro videos",&s.skip_intro_videos);
            changed|=ImGui::Checkbox("Use Device in save messages",&s.device_save_text);
            changed|=ImGui::Checkbox("Infinite Super Saiyan duration",&s.infinite_super_saiyan);
            changed|=ImGui::Checkbox("Mouse menu navigation",&s.menu_mouse);
            changed|=ImGui::Checkbox("Manual Super Saiyan toggle",&s.manual_super_saiyan);
            changed|=ImGui::Checkbox("Super Saiyan shortcut HUD",&s.super_saiyan_hud);
            changed|=ImGui::Checkbox("Transformation breaks nearby small props",&s.transform_impact);
            ImGui::TextDisabled("Toggle: D-pad Up / Up Arrow. Hold Up to show the medallion. Unlocked forms only; player 1.");
            if(ImGui::TreeNode("Camera and targeting")){
                changed|=ImGui::Checkbox("Enable free camera (View / Back)",&s.free_camera);
                changed|=ImGui::Checkbox("Manual Camera Mode (follow player)",&s.manual_camera);
                changed|=ImGui::Checkbox("Invert horizontal axis",&s.camera_invert_x);
                changed|=ImGui::Checkbox("Invert vertical axis",&s.camera_invert_y);
                changed|=ImGui::Checkbox("Camera auto-centering",&s.camera_auto_center);
                {int distance=int(s.camera_distance);if(ImGui::SliderInt("Follow distance",&distance,2,30)){s.camera_distance=uint32_t(distance);changed=true;}}
                int sensitivity=int(s.camera_sensitivity);if(ImGui::SliderInt("Camera sensitivity",&sensitivity,10,400)){s.camera_sensitivity=uint32_t(sensitivity);changed=true;}
                int key=int(s.camera_key);if(ImGui::InputInt("Camera key (Windows VK; F8 = 119)",&key)){s.camera_key=uint32_t(key);changed=true;}
                int targets=int(s.target_mode);const char* modes[]={"Automatic","LT + right-stick flick"};if(ImGui::Combo("Target switching",&targets,modes,2)){s.target_mode=uint32_t(targets);changed=true;}
                ImGui::TextWrapped("Mouse / right stick look; WASD / left stick fly; LT down, RT up. Pause exits camera mode. Hold LT and flick left/right to switch to an enemy on that side. Release LT to return look control to the active camera. Free camera takes priority.");
                if(ImGui::Button("Reset camera and targeting")){s.free_camera=false;s.camera_sensitivity=100;s.camera_key=0x77;s.target_mode=0;s.manual_camera=false;s.camera_invert_x=s.camera_invert_y=false;s.camera_auto_center=true;s.camera_distance=8;changed=true;}
                ImGui::TreePop();
            }
            if(ImGui::TreeNode("Super Saiyan aura")){
                changed|=ImGui::Checkbox("D-pad Down toggles persistent aura",&s.aura_toggle);
                changed|=ImGui::Checkbox("Automatically hide persistent aura",&s.aura_auto);
                int seconds=int(s.aura_seconds),fade=int(s.aura_fade);
                if(ImGui::SliderInt("Aura duration (seconds)",&seconds,1,99)){s.aura_seconds=uint32_t(seconds);changed=true;}
                if(ImGui::SliderInt("Aura fade (ms)",&fade,50,1000)){s.aura_fade=uint32_t(fade);changed=true;}
                ImGui::TextWrapped("Charging aura stays available: white in normal form, yellow in Super Saiyan. Manual reactivation restarts the timer.");
                if(ImGui::Button("Reset aura")){s.aura_toggle=true;s.aura_auto=false;s.aura_seconds=15;s.aura_fade=250;changed=true;}
                ImGui::TreePop();
            }
            if(ImGui::TreeNode("HUD layout")){
                changed|=ImGui::Checkbox("Scale offsets with screen dimensions",&s.hud_auto);
                static int widget=0;const char* widgets[]={"Player 1 status","Player 2 status","Radar","Boss status","Transformation","Mission timer"};ImGui::Combo("HUD element",&widget,widgets,6);
                int x=int(s.hud_x[widget])-500,y=int(s.hud_y[widget])-500,scale=int(s.hud_scale[widget]);
                if(ImGui::SliderInt("Horizontal offset",&x,-500,500)){s.hud_x[widget]=uint32_t(x+500);changed=true;}
                if(ImGui::SliderInt("Vertical offset",&y,-500,500)){s.hud_y[widget]=uint32_t(y+500);changed=true;}
                if(ImGui::SliderInt("HUD size (%)",&scale,25,250)){s.hud_scale[widget]=uint32_t(scale);changed=true;}
                ImGui::TextWrapped("Zero keeps the native anchor. Relative offsets use 500 units per screen width / height; otherwise offsets are guest pixels.");
                if(ImGui::Button("Reset this HUD element")){s.hud_x[widget]=s.hud_y[widget]=500;s.hud_scale[widget]=100;changed=true;}
                if(ImGui::Button("Reset all HUD")){s.hud_x.fill(500);s.hud_y.fill(500);s.hud_scale.fill(100);s.hud_auto=true;changed=true;}
                ImGui::TreePop();
            }
            changed|=ImGui::Checkbox("Aura improvements",&s.aura_improvements);
            int budget=s.effects_budget==2?0:s.effects_budget==8?2:1;const char* budgets[]={"2x","4x (default)","8x"};
            if(ImGui::Combo("Effect capacity (restart game)",&budget,budgets,3)){s.effects_budget=uint32_t(2<<budget);changed=true;}
            ImGui::TextWrapped("Native target validity, collision, AI combat decisions and difficulty remain in use. Off-screen locked-target teleport and movement stability fixes apply automatically.");
            if(changed){app::Normalize(s);app::Save();}
            ImGui::TextWrapped("WASD move; Alt walk; Space/Enter A; E/Backspace B; J X; K Y; F Black; Q White; Ctrl LT; Shift RT; Esc Start/Pause; Tab Back; Z/C stick clicks; arrows D-pad; numpad 4/6/8/2 camera.");
        }
        // F9 retains the developer tools.

// DBZS_MENU_CLEANUP_V56: old diagnostics and duplicate XYZ removed.
        ImGui::Separator();
        if (ImGui::Button("Exit Game...")) ExitPrompt() = true;
        ImGui::SameLine();
        if (ImGui::Button("Close Recomp Options")) open = false;
        if (ExitPrompt()) {
            ImGui::Separator();
            ImGui::TextWrapped("Exit to Windows? Make sure a save operation is not in progress.");
            if (ImGui::Button("Confirm Exit")) {
                ExitPrompt() = false;
                app::RequestExit();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel##exit")) ExitPrompt() = false;
        }
    }
    ImGui::End();
    OptionsOpen() = open;
}

// Native Settings and the optional F10 SDK testing panel share persistence.
inline void DrawOptions(double fps){
 if(ImGui::IsKeyPressed(ImGuiKey_F10,false))ToggleOptions();
 DrawSDKOptions(fps);
 using namespace dbzs_native;auto& s=app::Get();auto& p=Prefs();bool save=false,prefs=false,display=false;
 for(const auto& c:Drain()){
  switch(c.field){
   case Mode:s.display_mode=app::DisplayMode(std::min(c.value,2u));save=true;break;
   case Width:s.width=c.value;save=true;break;
   case Height:s.height=c.value;save=true;break;
   case Cap:s.fps_cap=c.value;save=true;break;
   case Vsync:s.vsync=c.value!=0;save=true;break;
   case Scale:s.render_percent=c.value;save=true;break;
   case Aniso:s.aniso=c.value;save=true;break;
   case CustomTextures:s.custom_textures=c.value!=0;save=true;break;
   case DumpTextures:s.dump_textures=c.value!=0;save=true;break;
   case DumpFormat:s.texture_dump_format=c.value;save=true;break;
   case Aspect:p.widescreen.store(std::min(c.value,2u));prefs=true;break;
   case Fill:p.fill_output.store(c.value!=0);prefs=true;break;
   case Wrap:p.preserve_texture_wrap.store(c.value!=0);prefs=true;break;
   case Timing:p.correct_fixed_delta.store(c.value!=0);prefs=true;break;
   case Keyboard:s.keyboard_support=c.value!=0;save=true;break;
   case Prompts:s.button_prompts=std::min(c.value,2u);save=true;break;
   case HideBars:s.hide_boss_bars=c.value!=0;save=true;break;
   case SkipIntro:s.skip_intro_videos=c.value!=0;save=true;break;
   case DeviceText:s.device_save_text=c.value!=0;save=true;break;
   case InfiniteSaiyan:s.infinite_super_saiyan=c.value!=0;save=true;break;
   case ManualSaiyan:s.manual_super_saiyan=c.value!=0;save=true;break;
   case TransformImpact:s.transform_impact=c.value!=0;save=true;break;
   case AuraToggle:s.aura_toggle=c.value!=0;save=true;break;
   case AuraAuto:s.aura_auto=c.value!=0;save=true;break;
   case AuraSeconds:s.aura_seconds=std::clamp(c.value,1u,99u);save=true;break;
   case AuraFade:s.aura_fade=std::clamp(c.value,50u,1000u);save=true;break;
   case AuraImprovements:s.aura_improvements=c.value!=0;save=true;break;
   case EffectsBudget:s.effects_budget=c.value==2||c.value==8?c.value:4;save=true;break;
   case HudAuto:s.hud_auto=c.value!=0;save=true;break;
   case ManualCamera:s.manual_camera=c.value!=0;save=true;break;
   case CameraInvertX:s.camera_invert_x=c.value!=0;save=true;break;
   case CameraInvertY:s.camera_invert_y=c.value!=0;save=true;break;
   case CameraAutoCenter:s.camera_auto_center=c.value!=0;save=true;break;
   case CameraDistance:s.camera_distance=std::clamp(c.value,2u,30u);save=true;break;
   case FreeCamera:s.free_camera=c.value!=0;save=true;break;
   case CameraSensitivity:s.camera_sensitivity=std::clamp(c.value,10u,400u);save=true;break;
   case CameraKey:s.camera_key=std::clamp(c.value,1u,254u);save=true;break;
   case TargetMode:s.target_mode=std::min(c.value,1u);save=true;break;
   case KeyboardSeat:s.keyboard_seat=std::min(c.value,2u);save=true;break;
   case MenuMouse:s.menu_mouse=c.value!=0;save=true;break;
   case SaiyanHUD:s.super_saiyan_hud=c.value!=0;save=true;break;
   case Address:s.join_ip=c.text.substr(0,255);save=true;break;
   case ApplyDisplay:s.display_mode=app::DisplayMode(std::min(c.value,2u));s.width=c.width;s.height=c.height;save=display=true;break;
   case Debug:dbzs_pc::DebugOpen()=true;break;
   case Exit:app::RequestExit();break;
   default:if(c.field>=Hud1X&&c.field<=Hud6Scale){const unsigned index=(c.field-Hud1X)/3,part=(c.field-Hud1X)%3;
    if(part==0)s.hud_x[index]=std::min(c.value,1000u);else if(part==1)s.hud_y[index]=std::min(c.value,1000u);else s.hud_scale[index]=std::clamp(c.value,25u,250u);save=true;}break;
  }
 }
 if(save){app::Normalize(s);app::Save();}if(prefs)SavePrefs();if(display)app::ApplyDisplay();
 dbzs_controls::transform_impact=s.transform_impact;
    dbzs_controls::aura_toggle=s.aura_toggle;dbzs_controls::aura_auto=s.aura_auto;dbzs_controls::aura_seconds=s.aura_seconds;dbzs_controls::aura_fade=s.aura_fade;
 dbzs_controls::aura_improvements=s.aura_improvements;
 dbzs_controls::effects_budget=s.effects_budget;dbzs_controls::follow_distance=s.camera_distance;dbzs_controls::follow_enabled=s.manual_camera;dbzs_controls::invert_x=s.camera_invert_x;dbzs_controls::invert_y=s.camera_invert_y;dbzs_controls::auto_center=s.camera_auto_center;
 dbzs_controls::camera_enabled=s.free_camera;dbzs_controls::sensitivity=s.camera_sensitivity;dbzs_controls::camera_shortcut=s.camera_key;dbzs_controls::target_mode=s.target_mode;
 dbzs_features::keyboard_seat=s.keyboard_seat;dbzs_features::menu_mouse=s.menu_mouse;dbzs_features::keyboard=s.keyboard_support;dbzs_features::prompts=s.button_prompts;dbzs_features::hide_bars=s.hide_boss_bars;dbzs_features::skip_intro=s.skip_intro_videos;dbzs_features::device_text=s.device_save_text;dbzs_features::ss_infinite=s.infinite_super_saiyan;dbzs_features::ss_manual=s.manual_super_saiyan;dbzs_features::ss_hud=s.super_saiyan_hud;
 dbzs_features::capture_keyboard=OptionsOpen()||dbzs_pc::DebugOpen()||ImGui::GetIO().WantTextInput;
 Snapshot out;out.values={uint32_t(s.display_mode),s.width,s.height,s.fps_cap,uint32_t(s.vsync),s.render_percent,s.aniso,
  uint32_t(s.custom_textures),uint32_t(s.dump_textures),s.texture_dump_format,uint32_t(p.widescreen.load()),
  uint32_t(p.fill_output.load()),uint32_t(p.preserve_texture_wrap.load()),uint32_t(p.correct_fixed_delta.load()),uint32_t(s.keyboard_support),s.button_prompts,uint32_t(s.hide_boss_bars),uint32_t(s.skip_intro_videos),uint32_t(s.device_save_text),uint32_t(s.infinite_super_saiyan),uint32_t(s.manual_super_saiyan),uint32_t(s.super_saiyan_hud),uint32_t(s.menu_mouse),s.keyboard_seat,uint32_t(s.free_camera),s.camera_sensitivity,s.camera_key,s.target_mode};
 out.values[CameraDistance]=s.camera_distance;out.values[ManualCamera]=s.manual_camera;out.values[CameraInvertX]=s.camera_invert_x;out.values[CameraInvertY]=s.camera_invert_y;out.values[CameraAutoCenter]=s.camera_auto_center;
 out.values[TransformImpact]=uint32_t(s.transform_impact);
 out.values[AuraToggle]=uint32_t(s.aura_toggle);out.values[AuraAuto]=uint32_t(s.aura_auto);out.values[AuraSeconds]=s.aura_seconds;out.values[AuraFade]=s.aura_fade;
 out.values[AuraImprovements]=uint32_t(s.aura_improvements);
 out.values[EffectsBudget]=s.effects_budget;
 out.values[HudAuto]=uint32_t(s.hud_auto);
 for(unsigned i=0;i<6;++i){out.values[Hud1X+i*3]=s.hud_x[i];out.values[Hud1Y+i*3]=s.hud_y[i];out.values[Hud1Scale+i*3]=s.hud_scale[i];}
 out.address=s.join_ip;out.ready=true;out.guest_fps=dbzs_v11::Stats().guest_hz.load();out.display_fps=fps;
 out.recording=dbzs_v16::FrameTime().recording.load();Publish(std::move(out));
 // Native lists receive controller input directly, including the A event that
 // entered the page. No ImGui input capture/filter belongs on these pages.
 dbzs_pc::block_input.store(OptionsOpen(),std::memory_order_release);
}
}
