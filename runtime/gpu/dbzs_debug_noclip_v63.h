#pragma once
// V63: debug-only position-override flight.
// No guest physics/animation hooks.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <windows.h>
#include <imgui.h>
#include "gpu/dbzs_coin_scanner.h"
#include "gpu/dbzs_v7_tools.h"

namespace dbzs_debug_noclip_v63 {

namespace mem = dbzs_coin_scanner;

struct State {
    bool enabled=false;
    float speed=12.0f;
    int up_axis=1;
    uint32_t world=0, actor=0;
    std::array<float,3> target{}, start{};
    std::string status="Off. F6 enables Free Camera mode after loading a level.";
};

inline State& S(){
    static State s;
    return s;
}

inline bool ReadU32(uint32_t a,uint32_t& v) {
    return mem::ReadAt(a,4,v);
}

inline bool ReadFloat(uint32_t a,float& f) {
    uint32_t bits=0;
    if(!ReadU32(a,bits))return false;
    std::memcpy(&f,&bits,sizeof(f));
    return std::isfinite(f)&&std::fabs(f)<100000.f;
}

inline bool WriteFloat(uint32_t a,float f) {
    if(!std::isfinite(f)||std::fabs(f)>=100000.f)return false;
    uint32_t bits=0;
    std::memcpy(&bits,&f,sizeof(f));
    return mem::WriteAt(a,4,bits);
}

inline bool ReadPlayer(
    uint32_t& world,
    uint32_t& actor,
    std::array<float,3>& pos
) {
    if(!ReadU32(0x003163DCu,world)||
       world<0x10000u||world>0x10000000u)return false;

    if(!ReadU32(world+0x244u,actor)||
       actor<0x10000u||actor>0x10000000u)return false;

    for(int i=0;i<3;++i)
        if(!ReadFloat(actor+0x34u+4u*i,pos[i]))return false;

    return true;
}

inline bool WritePos(uint32_t actor,const std::array<float,3>& p) {
    for(float v:p)
        if(!std::isfinite(v)||std::fabs(v)>=100000.f)return false;

    for(int i=0;i<3;++i)
        if(!WriteFloat(actor+0x34u+4u*i,p[i]))return false;

    return true;
}

inline void SetEnabled(bool enabled) {
    auto& s=S();

    if(!enabled) {
        s.enabled=false;
        s.status="Free Camera disabled. Original movement restored.";
        return;
    }

    uint32_t w=0,a=0;
    std::array<float,3> p{};

    if(!ReadPlayer(w,a,p)) {
        s.enabled=false;
        s.status="No readable active player; enter a level first.";
        return;
    }

    s.world=w;
    s.actor=a;
    s.target=p;
    s.start=p;
    s.enabled=true;

    dbzs_v7_tools::S().fly=false; // old XYZ flight disabled
    dbzs_noclip_v64::Disable(); // mutually exclusive modes

    s.status="Free Camera enabled. Close F9; WASD + Space/Ctrl, Shift boosts.";
}

inline bool Focused() {
    DWORD pid=0;
    GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    return pid==GetCurrentProcessId();
}

inline bool Down(int vk) {
    return (GetAsyncKeyState(vk)&0x8000)!=0;
}

inline void Tick() {
    auto& s=S();

    if(Focused() &&
       !ImGui::GetIO().WantTextInput &&
       ImGui::IsKeyPressed(ImGuiKey_F6,false))
        SetEnabled(!s.enabled);

    if(!s.enabled)return;

    uint32_t w=0,a=0;
    std::array<float,3> current{};

    if(!ReadPlayer(w,a,current)||
       w!=s.world||a!=s.actor) {
        s.enabled=false;
        s.status="Scene/player changed. Noclip disabled safely.";
        return;
    }

    double drift=0;
    for(int i=0;i<3;++i){
        const double d=double(current[i])-s.target[i];
        drift+=d*d;
    }

    if(drift>250.0*250.0) {
        s.enabled=false;
        s.status="Large position jump; noclip stopped.";
        return;
    }

    if(Focused() &&
       !ImGui::GetIO().WantCaptureKeyboard &&
       !ImGui::GetIO().WantTextInput) {

        const float dt=std::clamp(
            ImGui::GetIO().DeltaTime,0.0f,0.05f
        );

        const int side=s.up_axis==0?1:0;
        const int forward=s.up_axis==2?1:2;

        std::array<float,3> dir{};

        if(Down('D'))dir[side]+=1;
        if(Down('A'))dir[side]-=1;
        if(Down('W'))dir[forward]+=1;
        if(Down('S'))dir[forward]-=1;
        if(Down(VK_SPACE))dir[s.up_axis]+=1;
        if(Down(VK_CONTROL))dir[s.up_axis]-=1;

        const float len=std::sqrt(
            dir[0]*dir[0]+dir[1]*dir[1]+dir[2]*dir[2]
        );

        if(len>0){
            const float move=(
                s.speed*(Down(VK_SHIFT)?3.0f:1.0f)*dt
            )/len;

            for(int i=0;i<3;++i)
                s.target[i]+=dir[i]*move;
        }
    }

    // Override player position after normal guest physics.
    // Native collision flags are not changed.
    if(!WritePos(s.actor,s.target)) {
        s.enabled=false;
        s.status="Player position write failed. Noclip disabled.";
    }
}

inline void ReturnToStart(){
    auto& s=S();
    uint32_t w=0,a=0;
    std::array<float,3> p{};

    if(!s.actor||
       !ReadPlayer(w,a,p)||
       w!=s.world||a!=s.actor) {
        s.enabled=false;
        s.status="Cannot return: player/level changed.";
        return;
    }

    if(WritePos(a,s.start)) {
        s.target=s.start;
        s.enabled=false;
        s.status="Returned to noclip starting position.";
    }
    else {
        s.enabled=false;
        s.status="Return to start failed.";
    }
}

inline void Draw() {
    auto& s=S();

    ImGui::Separator();

    if(ImGui::CollapsingHeader(
        "Free Camera mode (F6)",
        ImGuiTreeNodeFlags_DefaultOpen
    )) {
        uint32_t w=0,a=0;
        std::array<float,3> pos{};

        bool player=ReadPlayer(w,a,pos);
        bool active=s.enabled;

        const bool disabled=!player&&!active;
        if(disabled)ImGui::BeginDisabled();

        if(ImGui::Checkbox("Enable Free Camera (F6)",&active))
            SetEnabled(active);

        if(disabled)ImGui::EndDisabled();

        if(player)
            ImGui::Text(
                "Player XYZ: %.2f / %.2f / %.2f",
                pos[0],pos[1],pos[2]
            );
        else
            ImGui::TextDisabled(
                "No active player; enter a level first."
            );

        ImGui::SetNextItemWidth(200.f);
        ImGui::SliderFloat(
            "Flight speed",&s.speed,
            1.0f,100.0f,"%.1f"
        );

        const char* axes[]={"X","Y","Z"};
        ImGui::Combo("Vertical axis",&s.up_axis,axes,3);

        if(s.actor&&player&&a==s.actor&&w==s.world){
            if(ImGui::Button("Return to start position"))
                ReturnToStart();
        }

        ImGui::TextWrapped(
            "F6: on/off. Close F9; WASD: move, "
            "Space/Ctrl: up/down, Shift: faster."
        );

        ImGui::TextDisabled(
            "Free Camera: existing position-flight mode; character/camera may remain linked."
        );
        ImGui::TextWrapped("%s",s.status.c_str());
    }
}

} // namespace dbzs_debug_noclip_v63