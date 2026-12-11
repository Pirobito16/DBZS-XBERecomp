#pragma once
// DBZ Sagas v7: assists locating XYZ triplets and controls optional coordinate-only flight.
// No automatic collision flag bypass; leave fly OFF until verified using a backed-up save.
// Designed for use from SDK D3D12Backend::RenderUi on the ImGui/render thread.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <utility>
#include <cstring>
#include <string>
#include <vector>
#include <windows.h>
#include <imgui.h>
#include "gpu/dbzs_coin_scanner.h"
#include "core/dbzs_v7_diag.h"
namespace dbzs_v7_tools {
namespace coin = dbzs_coin_scanner;
struct Triple { uint32_t addr; float x, y, z; };
struct Page { uint32_t addr; std::array<uint8_t,4096> bytes; };
struct State {
    // Sampling is restricted by default to game heap and is configurable with start/end.
    uint32_t first=0x01000000u, last=0x04000000u;
    uint32_t cursor=0;
    int phase=0; // 0 idle, 1 capture, 2 compare pages, 3 filter results
    size_t page_index=0, candidate_index=0;
    std::vector<Page> baseline;
    std::vector<Triple> matches, next_matches;
    int list_page=0;
    std::string message="Stand still, Capture baseline; move in-game; then Filter moving XYZ.";
    bool capped=false;
    uint32_t x=0,y=0,z=0;
    float speed=5.0f;
    int up_axis=1;
    bool verified=false, fly=false;
    bool can_read=false;
    float shown[3]{};
    uint32_t overlay_device=0xFFFFFFFFu, overlay_context=0xFFFFFFFFu;
};
inline State& S(){ static State s; return s; }
inline bool ReadF(uint32_t a,float& f) {
    uint32_t bits=0;
    if (!coin::ReadAt(a,4,bits)) return false;
    std::memcpy(&f,&bits,4);
    return std::isfinite(f) && std::fabs(f)<100000.0f;
}
inline bool WriteF(uint32_t a,float f) {
    if (!std::isfinite(f)||std::fabs(f)>100000.0f) return false;
    uint32_t bits=0; std::memcpy(&bits,&f,4);
    return coin::WriteAt(a,4,bits);
}
inline bool ReadXYZ(uint32_t a,float& x,float& y,float& z){
    return ReadF(a,x)&&ReadF(a+4,y)&&ReadF(a+8,z);
}
inline bool Changed(float a,float b) {
    float delta=std::fabs(b-a);
    return delta>=0.03f && delta<=1000.0f;
}
inline void BeginCapture() {
    State& s=S();
    if (s.phase) return;
    if (s.first<0x10000 || s.first>=s.last || s.last-s.first>0x08000000u ||
        (s.first&4095u)||(s.last&4095u)) {
        s.message="Enter page-aligned guest start/end with <=128 MiB range."; return;
    }
    s.baseline.clear(); s.matches.clear(); s.next_matches.clear(); s.list_page=0;
    s.cursor=s.first; s.page_index=0; s.phase=1; s.fly=false; s.verified=false;
    s.message="Capturing readable game pages. Remain stationary until done.";
}
inline void BeginFilter() {
    State& s=S();
    if(s.phase) return;
    if(!s.matches.empty()) {s.phase=3;s.candidate_index=0;s.next_matches.clear();s.message="Filtering previous matches after movement...";}
    else if(!s.baseline.empty()){s.phase=2;s.page_index=0;s.next_matches.clear();s.message="Comparing with baseline after movement...";}
    else s.message="Capture baseline first.";
}
inline void EndFilter(){
    State& s=S();
    s.matches.swap(s.next_matches);s.next_matches.clear();s.baseline.clear();s.phase=0;s.list_page=0;
    s.message=std::to_string(s.matches.size())+" candidate XYZ triplets. Move again and filter, then select a row.";
    if(s.capped) s.message+=" Candidate cap hit: narrow scan range.";
}
inline bool ValidTriple(const uint8_t* b, size_t off, float& x, float& y, float& z) {
    std::memcpy(&x,b+off,4);std::memcpy(&y,b+off+4,4);std::memcpy(&z,b+off+8,4);
    return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)&&
       std::fabs(x)<100000 && std::fabs(y)<100000 && std::fabs(z)<100000;
}
inline bool HasMoved(const Triple& prev,const Triple& next) {
    const int diff=int(Changed(prev.x,next.x))+int(Changed(prev.y,next.y))+int(Changed(prev.z,next.z));
    return diff>=1;
}
inline void TickScan() {
    State& s=S();
    if(s.phase==1){
        for(int n=0;n<96 && s.cursor<s.last;++n){
            Page p; p.addr=s.cursor;s.cursor+=4096u;
            SIZE_T done=0;
            if(ReadProcessMemory(GetCurrentProcess(), kernel::g_base+p.addr,p.bytes.data(),4096,&done) && done==4096)
                s.baseline.emplace_back(std::move(p));
        }
        if(s.cursor>=s.last){s.phase=0;s.message="Baseline captured: "+std::to_string(s.baseline.size())+" readable pages. Move, then Filter.";}
        return;
    }
    if(s.phase==2){
        for(int n=0;n<64 && s.page_index<s.baseline.size();++n){
            const Page& p=s.baseline[s.page_index++];
            std::array<uint8_t,4096> current{}; SIZE_T got=0;
            if(!ReadProcessMemory(GetCurrentProcess(), kernel::g_base+p.addr,current.data(),4096,&got)||got!=4096)continue;
            for(size_t i=0;i+12<=4096;i+=4){
                float x,y,z,nx,ny,nz;
                if(!ValidTriple(p.bytes.data(),i,x,y,z)||!ValidTriple(current.data(),i,nx,ny,nz))continue;
                Triple old{p.addr+uint32_t(i),x,y,z}, now{p.addr+uint32_t(i),nx,ny,nz};
                if(HasMoved(old,now)){
                    s.next_matches.push_back(now);
                    if(s.next_matches.size()>=150000){s.capped=true;EndFilter();return;}
                }
            }
        }
        if(s.page_index>=s.baseline.size())EndFilter();
    } else if(s.phase==3){
        for(int n=0;n<1000 && s.candidate_index<s.matches.size();++n){
            Triple old=s.matches[s.candidate_index++], now=old;
            if(ReadXYZ(old.addr,now.x,now.y,now.z)&&HasMoved(old,now))s.next_matches.push_back(now);
        }
        if(s.candidate_index>=s.matches.size())EndFilter();
    }
}
inline bool Key(int k){return (GetAsyncKeyState(k)&0x8000)!=0;}
inline bool InForeground(){DWORD p=0;GetWindowThreadProcessId(GetForegroundWindow(),&p);return p==GetCurrentProcessId();}
inline void TickFly(){ // DBZS_UNIFIED_V12: persistent target flight resists per-frame gravity/physics
    State& s=S();
    static bool was_flying=false;
    static float target[3]{};
    if(!s.fly){was_flying=false;return;}
    if(!s.verified||!InForeground()) {s.fly=false;was_flying=false;return;}
    if(!s.x||!s.y||!s.z||s.x==s.y||s.x==s.z||s.y==s.z){s.fly=false;was_flying=false;return;}
    float current[3]{};
    if(!ReadF(s.x,current[0])||!ReadF(s.y,current[1])||!ReadF(s.z,current[2])){
        s.fly=false;was_flying=false;return;
    }
    if(!was_flying){std::copy(current,current+3,target);was_flying=true;}
    // An implausible displacement usually means scene transition or player object replacement.
    const float dx=current[0]-target[0],dy=current[1]-target[1],dz=current[2]-target[2];
    if(dx*dx+dy*dy+dz*dz>200.0f*200.0f){s.fly=false;was_flying=false;s.message="Flight disabled after a large position jump. Verify XYZ again.";return;}
    if(!ImGui::GetIO().WantCaptureKeyboard && !ImGui::GetIO().WantTextInput){
        const float dt=std::clamp(ImGui::GetIO().DeltaTime,0.0f,0.05f);
        const float step=s.speed*dt;
        const int a=s.up_axis==0?1:0;
        const int b=s.up_axis==2?1:2;
        if(Key('D'))target[a]+=step;
        if(Key('A'))target[a]-=step;
        if(Key('W'))target[b]+=step;
        if(Key('S'))target[b]-=step;
        if(Key(VK_SPACE))target[s.up_axis]+=step;
        if(Key(VK_CONTROL))target[s.up_axis]-=step;
    }
    // Writes after the guest's frame can hold the chosen XYZ even while normal movement tries to pull it back.
    // This is not a confirmed collision-disable hook, and some surfaces may still block movement.
    if(!WriteF(s.x,target[0])||!WriteF(s.y,target[1])||!WriteF(s.z,target[2])){
        s.fly=false;was_flying=false;s.message="Flight memory write failed.";
    }
}
inline void TickOverlay(){
    auto& s=S();
    if(!dbzs_v7_diag::trace_overlay.load())return;
    static uint32_t counter=0;
    if(++counter % 90!=0)return;
    uint32_t device=0, context=0, status=0;
    if(!coin::ReadAt(0x00265A58,4,device))return;
    if(device)coin::ReadAt(device+0x934,4,context);
    if(context)coin::ReadAt(context+0x8700,4,status);
    if(dbzs_v7_diag::ShouldOverlayLog())
        LOGR("DBZS_V7 OVERLAY: device=%08X context=%08X busy=%08X",device,context,status);
    s.overlay_device=device;s.overlay_context=context;
}
inline void Tick(){if(!kernel::g_base)return;TickScan();TickFly();TickOverlay();}
inline void DrawUi(){
    State& s=S();
    ImGui::Separator();
    if(ImGui::CollapsingHeader("Noclip / player XYZ (experimental)",ImGuiTreeNodeFlags_DefaultOpen)){
        ImGui::TextWrapped("Find player coordinates before flying. Collision bypass is not yet implemented; coordinate flight may be pulled back by the physics engine.");
        ImGui::Text("Scanner: %s",s.phase?"busy":"idle");
        ImGui::SetNextItemWidth(120);ImGui::InputScalar("Scan start##v7",ImGuiDataType_U32,&s.first,nullptr,nullptr,"%08X",ImGuiInputTextFlags_CharsHexadecimal);
        ImGui::SameLine();ImGui::SetNextItemWidth(120);ImGui::InputScalar("Scan end##v7",ImGuiDataType_U32,&s.last,nullptr,nullptr,"%08X",ImGuiInputTextFlags_CharsHexadecimal);
        if(s.phase)ImGui::BeginDisabled();
        if(ImGui::Button("1. Capture while standing still"))BeginCapture();
        ImGui::SameLine();if(ImGui::Button("2. Filter after moving"))BeginFilter();
        if(s.phase)ImGui::EndDisabled();
        ImGui::TextWrapped("%s",s.message.c_str());
        if(s.phase==1)ImGui::Text("At 0x%08X (%zu pages saved)",s.cursor,s.baseline.size());
        if(s.phase==2||s.phase==3)ImGui::Text("Filtering (%zu candidates)",s.next_matches.size());
        ImGui::Text("Remaining candidates: %zu",s.matches.size());
        ImGui::SetNextItemWidth(110);ImGui::InputInt("Candidate page (80 per page)",&s.list_page);
        const int total_pages=std::max<int>(1,int((s.matches.size()+79)/80));
        s.list_page=std::clamp(s.list_page,0,total_pages-1);
        if(ImGui::BeginChild("xyz_candidates",ImVec2(0,112),true)){
            const size_t start=size_t(s.list_page)*80;
            const size_t limit=std::min<size_t>(s.matches.size(),start+80);
            for(size_t i=start;i<limit;++i){
                const Triple& t=s.matches[i];
                char label[128];
                std::snprintf(label,sizeof(label),"%08X  %.2f, %.2f, %.2f##%zu",t.addr,t.x,t.y,t.z,i);
                if(ImGui::Selectable(label,s.x==t.addr)){
                    s.x=t.addr;s.y=t.addr+4;s.z=t.addr+8;s.fly=false;s.verified=false;
                }
            }
        }ImGui::EndChild();
        ImGui::TextDisabled("Browse candidate pages or move and filter repeatedly to narrow results.");
        ImGui::SetNextItemWidth(145);if(ImGui::InputScalar("X guest address",ImGuiDataType_U32,&s.x,nullptr,nullptr,"%08X",ImGuiInputTextFlags_CharsHexadecimal)){s.fly=false;s.verified=false;}
        ImGui::SetNextItemWidth(145);if(ImGui::InputScalar("Y guest address",ImGuiDataType_U32,&s.y,nullptr,nullptr,"%08X",ImGuiInputTextFlags_CharsHexadecimal)){s.fly=false;s.verified=false;}
        ImGui::SetNextItemWidth(145);if(ImGui::InputScalar("Z guest address",ImGuiDataType_U32,&s.z,nullptr,nullptr,"%08X",ImGuiInputTextFlags_CharsHexadecimal)){s.fly=false;s.verified=false;}
        s.can_read=s.x&&s.y&&s.z&&ReadF(s.x,s.shown[0])&&ReadF(s.y,s.shown[1])&&ReadF(s.z,s.shown[2]);
        if(s.can_read)ImGui::Text("Live XYZ: %.3f  %.3f  %.3f",s.shown[0],s.shown[1],s.shown[2]);
        else ImGui::TextDisabled("Address unset, unreadable, or not finite floats");
        if(!s.can_read){s.verified=false;s.fly=false;ImGui::BeginDisabled();}
        ImGui::Checkbox("I verified this is my player's XYZ",&s.verified);
        ImGui::SetNextItemWidth(125);ImGui::InputFloat("Fly speed",&s.speed,0,0,"%.2f");
        s.speed=std::clamp(s.speed,0.1f,150.f);
        const char* axes[] = {"X", "Y", "Z"};
        ImGui::Combo("Vertical axis",&s.up_axis,axes,3);
        if(!s.verified)ImGui::BeginDisabled();
        ImGui::Checkbox("Coordinate fly (WASD / Space / Ctrl)",&s.fly);
        if(!s.verified)ImGui::EndDisabled();
        if(!s.can_read)ImGui::EndDisabled();
        ImGui::TextDisabled("WARNING: writes guest memory; not full collision noclip.");
    }
    ImGui::Separator();
    // DBZS_MENU_CLEANUP_V56: legacy save/overlay tracing UI hidden.

}
} // namespace dbzs_v7_tools
