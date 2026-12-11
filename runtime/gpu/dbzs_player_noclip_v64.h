#pragma once
// V64: player noclip, separate from V63 Free Camera.
// Player wall repulsion is bypassed; other collision systems remain native.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <windows.h>
#include <imgui.h>
#include "gpu/dbzs_noclip_state_v64.h"
#include "gpu/dbzs_debug_noclip_v63.h"

namespace dbzs_player_noclip_v64 {
// V65: XInput for debug noclip, not regular game controls.
namespace pad_v65 {
struct Gamepad {
    std::uint16_t buttons;
    std::uint8_t left_trigger, right_trigger;
    std::int16_t left_x, left_y, right_x, right_y;
};
struct State {std::uint32_t packet; Gamepad pad;};
static_assert(sizeof(Gamepad)==12 && sizeof(State)==16);
using Getter = DWORD (WINAPI*)(DWORD,State*);
inline Getter Resolve() {
    static Getter get=[]()->Getter {
        constexpr const wchar_t* dlls[]={L"xinput1_4.dll",L"xinput1_3.dll",L"xinput9_1_0.dll"};
        for(const auto* name:dlls) {
            HMODULE mod=LoadLibraryW(name);
            if(!mod)continue;
            if(auto proc=GetProcAddress(mod,"XInputGetState"))
                return reinterpret_cast<Getter>(proc);
        }
        return nullptr;
    }();
    return get;
}
inline bool Read(int slot,Gamepad& result) {
    const Getter get=Resolve();
    if(!get)return false;
    if(slot>=1 && slot<=4) {
        State state{};
        if(get(DWORD(slot-1),&state)!=ERROR_SUCCESS)return false;
        result=state.pad;return true;
    }
    bool found=false;Gamepad first{};
    for(DWORD i=0;i<4;++i) {
        State state{};
        if(get(i,&state)!=ERROR_SUCCESS)continue;
        if(!found){found=true;first=state.pad;}
        const auto& p=state.pad;
        if(std::abs(int(p.left_x))>6000 || std::abs(int(p.left_y))>6000 ||
           p.right_trigger>20 || p.left_trigger>20 || p.buttons) {
            result=p;return true;
        }
    }
    if(found)result=first;
    return found;
}
inline void Stick(std::int16_t sx,std::int16_t sy,float& x,float& y) {
    x=std::clamp(float(sx)/32767.0f,-1.0f,1.0f);
    y=std::clamp(float(sy)/32767.0f,-1.0f,1.0f);
    const float length=std::sqrt(x*x+y*y);
    constexpr float deadzone=.18f;
    if(length<=deadzone){x=0;y=0;return;}
    const float magnitude=std::clamp((length-deadzone)/(1.0f-deadzone),0.0f,1.0f);
    x=x/length*magnitude;y=y/length*magnitude;
}
inline float Trigger(std::uint8_t raw) {
    return std::clamp((float(raw)-18.0f)/237.0f,0.0f,1.0f);
}
} // namespace pad_v65


struct State {
    bool enabled=false;
    float speed=8.0f;
    bool gamepad_enabled=true;
    int controller_slot=0; // Auto / XInput 1-4
    int up_axis=1;
    uint32_t world=0, actor=0, motor=0;
    std::array<float,3> start{},target{};
    std::string status="Off. Enable inside a level, then use F11.";
};

inline State& S(){
    static State v;return v;
}

// V66: Xbox controller/motor is the owner of character position.
// sub_000C20F0 writes motor+0x520..0x528 into actor+0x34..0x3C.
// Only update the selected player's authoritative motor, never the camera.
inline bool ReadMotor(uint32_t& world, uint32_t& actor,
                      uint32_t& motor, std::array<float,3>& p) {
    std::array<float,3> actorPosition{};
    if(!dbzs_debug_noclip_v63::ReadPlayer(world,actor,actorPosition))return false;
    if(!dbzs_debug_noclip_v63::ReadU32(actor+0x720u,motor)||
       motor<0x10000u||motor>0x10000000u)return false;
    uint32_t motorBody=0;
    if(!dbzs_debug_noclip_v63::ReadU32(motor+4u,motorBody)||motorBody!=actor)return false;
    for(int i=0;i<3;++i)
        if(!dbzs_debug_noclip_v63::ReadFloat(motor+0x520u+i*4u,p[i]))return false;
    return true;
}
inline bool WriteMotor(uint32_t actor,uint32_t motor,
                       const std::array<float,3>& p) {
    uint32_t body=0;
    if(!dbzs_debug_noclip_v63::ReadU32(motor+4u,body)||body!=actor)return false;
    float height=0;
    if(!dbzs_debug_noclip_v63::ReadFloat(motor+0x598u,height)||
       std::fabs(height)>1000.f)return false;
    for(float v:p)
        if(!std::isfinite(v)||std::fabs(v)>100000.f)return false;
    // Native C37A6 stores motor position, then adjusts actor's Y by 0x598.
    for(int i=0;i<3;++i)
        if(!dbzs_debug_noclip_v63::WriteFloat(motor+0x520u+i*4u,p[i]))return false;
    for(int i=0;i<3;++i) {
        const float rendered=p[i]-(i==1?height:0.f);
        if(!dbzs_debug_noclip_v63::WriteFloat(actor+0x34u+i*4u,rendered))return false;
    }
    // Prevent the engine's previous motion from fighting the new position.
    for(int i=0;i<3;++i)
        if(!dbzs_debug_noclip_v63::WriteFloat(actor+0x64u+i*4u,0.f))return false;
    return true;
}

inline void SetEnabled(bool on){
    auto& s=S();

    if(!on){
        s.enabled=false;
        dbzs_noclip_v64::Disable();
        s.status="Player noclip disabled.";
        return;
    }

    uint32_t w=0,a=0;
    std::array<float,3> p{};

    uint32_t m=0;
    if(!ReadMotor(w,a,m,p)){
        s.enabled=false;
        dbzs_noclip_v64::Disable();
        s.status="No active player found. Enter a level first.";
        return;
    }

    dbzs_debug_noclip_v63::SetEnabled(false);
    dbzs_v7_tools::S().fly=false;

    s.world=w;s.actor=a;s.motor=m;s.start=p;s.target=p;s.enabled=true;

    dbzs_noclip_v64::Activate(w,a);
    s.status="Enabled: keyboard and gamepad; RT/LT vertical, LB boost.";
}

inline void ReturnToStart(){
    auto& s=S();
    uint32_t w=0,a=0,m=0;
    std::array<float,3> current{};

    if(!s.actor||
       !ReadMotor(w,a,m,current)||
       w!=s.world||a!=s.actor||m!=s.motor){
        SetEnabled(false);
        s.status="Player changed; return canceled.";
        return;
    }

    if(WriteMotor(a,m,s.start)){
        s.target=s.start;
        SetEnabled(false);
        s.status="Returned to noclip start.";
    }else{
        SetEnabled(false);
        s.status="Could not restore player position.";
    }
}

inline void Tick(){
    auto& s=S();

    if(s.enabled&&!dbzs_noclip_v64::Enabled().load(std::memory_order_acquire)){
        s.enabled=false;
        s.status="Disabled when switching modes.";
    }

    if(dbzs_debug_noclip_v63::Focused() &&
       !ImGui::GetIO().WantCaptureKeyboard &&
       !ImGui::GetIO().WantTextInput &&
       ImGui::IsKeyPressed(ImGuiKey_F11,false)){
        SetEnabled(!s.enabled);
    }

    if(!s.enabled)return;

    uint32_t w=0,a=0,m=0;
    std::array<float,3> current{};

    if(!ReadMotor(w,a,m,current)||
       w!=s.world||a!=s.actor||m!=s.motor){
        SetEnabled(false);
        s.status="Level/player changed: noclip disabled.";
        return;
    }

    double drift=0;

    for(int i=0;i<3;++i){
        const double d=double(current[i])-s.target[i];
        drift+=d*d;
    }

    if(drift>250.0*250.0){
        SetEnabled(false);
        s.status="Large position jump: noclip disabled.";
        return;
    }

    if(dbzs_debug_noclip_v63::Focused()&&
       !ImGui::GetIO().WantCaptureKeyboard&&
       !ImGui::GetIO().WantTextInput){

        const float dt=std::clamp(
            ImGui::GetIO().DeltaTime,0.0f,0.05f
        );

        const int side=s.up_axis==0?1:0;
        const int forward=s.up_axis==2?1:2;

        std::array<float,3> direction{};

        if(dbzs_debug_noclip_v63::Down('D'))direction[side]+=1;
        if(dbzs_debug_noclip_v63::Down('A'))direction[side]-=1;
        if(dbzs_debug_noclip_v63::Down('W'))direction[forward]+=1;
        if(dbzs_debug_noclip_v63::Down('S'))direction[forward]-=1;

        if(dbzs_debug_noclip_v63::Down(VK_SPACE))
            direction[s.up_axis]+=1;

        if(dbzs_debug_noclip_v63::Down(VK_CONTROL))direction[s.up_axis]-=1;
        bool boost=dbzs_debug_noclip_v63::Down(VK_SHIFT);
        pad_v65::Gamepad pad{};
        if(s.gamepad_enabled && pad_v65::Read(s.controller_slot,pad)) {
            float x=0,y=0;
            pad_v65::Stick(pad.left_x,pad.left_y,x,y);
            direction[side]+=x;
            direction[forward]-=y; // XInput Y is positive up; correct only gamepad noclip forward.
            direction[s.up_axis]+=pad_v65::Trigger(pad.right_trigger);
            direction[s.up_axis]-=pad_v65::Trigger(pad.left_trigger);
            boost=boost||((pad.buttons&0x0100u)!=0); // LB
        }

        const float length=std::sqrt(
            direction[0]*direction[0]+
            direction[1]*direction[1]+
            direction[2]*direction[2]
        );

        if(length>0){
            const float step=s.speed*(boost?3.0f:1.0f)*dt*std::min(1.0f,length)/length;

            for(int i=0;i<3;++i)
                s.target[i]+=direction[i]*step;
        }
    }

    // Apply position after normal physics.
    // The guest hook also skips player wall repulsion.
    if(!WriteMotor(a,m,s.target)){
        SetEnabled(false);
        s.status="Noclip position write failed.";
    }
}

inline void Draw(){
    auto& s=S();

    if(!ImGui::CollapsingHeader(
        "Player Noclip (F11)",
        ImGuiTreeNodeFlags_DefaultOpen
    ))return;

    uint32_t w=0,a=0,m=0;
    std::array<float,3> p{};
    const bool found=ReadMotor(w,a,m,p);

    if(!found&&!s.enabled)ImGui::BeginDisabled();

    bool enabled=s.enabled;

    if(ImGui::Checkbox("Enable player noclip (F11)",&enabled))
        SetEnabled(enabled);

    if(!found&&!s.enabled)ImGui::EndDisabled();

    if(found)
        ImGui::Text(
            "Character motor XYZ: %.2f / %.2f / %.2f",
            p[0],p[1],p[2]
        );

    ImGui::SetNextItemWidth(200.f);

    ImGui::SliderFloat(
        "Noclip speed",&s.speed,
        1.f,80.f,"%.1f"
    );

    ImGui::Checkbox("Gamepad movement (XInput)",&s.gamepad_enabled);
    const char* controllers[]={"Auto","Controller 1","Controller 2","Controller 3","Controller 4"};
    ImGui::Combo("Noclip controller",&s.controller_slot,controllers,5);
    const char* axes[]={"X","Y","Z"};
    ImGui::Combo("Noclip vertical axis",&s.up_axis,axes,3);

    if(s.actor&&found&&w==s.world&&a==s.actor&&
       ImGui::Button("Return noclip player to start")){
        ReturnToStart();
    }

    ImGui::TextWrapped("F11: noclip. Keyboard WASD / Space / Ctrl / Shift. " "Gamepad: left stick, RT/LT up/down, LB faster. F6: Free Camera.");

    ImGui::TextDisabled(
        "Moves the character motor; camera input stays native."
    );

    ImGui::TextWrapped("%s",s.status.c_str());
}

} // namespace dbzs_player_noclip_v64