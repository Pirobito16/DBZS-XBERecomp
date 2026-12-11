#pragma once
#include <algorithm>
#include "imgui.h"
#include "core/dbzs_mouse_v89.h"
#include "core/input.h"
#include "core/dbzs_keyboard_v79.h"
#include "core/log.h"
#include "app/dbzs_controls_v90.h"
#include "app/dbzs_features_v79.h"
namespace dbzs_mouse {
inline void Render(float width,float height,bool wide,bool fill,bool focused,bool blocked){
 auto& io=ImGui::GetIO();
 if(focused&&!blocked&&(dbzs_controls::camera_active.load()||dbzs_controls::follow_active.load()))ImGui::SetMouseCursor(ImGuiMouseCursor_None);
 else dbzs_controls::mouse_x=dbzs_controls::mouse_y=0;
 // A raw, non-consuming read also clears the transformation badge on release
 // when the guest input task is not scheduled during a menu transition.
 const auto pad=input::Poll(0);dbzs_features::ss_up_held=focused&&!blocked&&pad.connected&&(pad.buttons&1u);
 const float aspect=fill&&height>0?width/height:wide?16.f/9.f:4.f/3.f;
 const float w=std::min(width,height*aspect),h=w/aspect,x=(width-w)*.5f,y=(height-h)*.5f;
 const auto pos=io.MousePos;
 const float mx=io.DisplaySize.x>0?pos.x*width/io.DisplaySize.x:-1;
 const float my=io.DisplaySize.y>0?pos.y*height/io.DisplaySize.y:-1;
 const bool inside=w>0&&h>0&&mx>=x&&my>=y&&mx<x+w&&my<y+h;
 const bool valid=dbzs_features::menu_mouse.load()&&Active()&&focused&&!blocked&&inside;
 bool moved=io.MouseDelta.x!=0||io.MouseDelta.y!=0;
 // Subpixel jitter and a cursor reposition during menu navigation do not
 // transfer ownership. Accumulate slow intentional movement from its origin.
 static ImVec2 origin{};
 static bool tracking=false;
 if(!valid||UsingMouse()||dbzs_keyboard::Active(pad))tracking=false;
 if(valid&&!UsingMouse()){
  if(!tracking){origin=ImVec2(pos.x-io.MouseDelta.x,pos.y-io.MouseDelta.y);tracking=true;}
  if(dbzs_keyboard::Active(pad))origin=pos;
  const float dx=pos.x-origin.x,dy=pos.y-origin.y;
  moved=moved&&(dx*dx+dy*dy>=9.f);
 }
 Publish(w>0?(mx-x)/w:0,h>0?(my-y)/h:0,valid,moved,ImGui::IsMouseClicked(0),ImGui::IsMouseClicked(1),int(io.MouseWheel),io.MouseDown[0]);
 if(!valid||!UsingMouse())return;
 ImGui::SetMouseCursor(ImGuiMouseCursor_None);
 auto* d=ImGui::GetForegroundDrawList();const float scale=std::clamp(height/900.f,.8f,2.f);
 auto p=[&](float a,float b){return ImVec2(pos.x+a*scale,pos.y+b*scale);};
 // Approved minimal fuller Capsule Corp Arrow: the silhouette and inset reflect exactly
 // across the x=y centerline. The click hotspot remains the pointed tip.
 const ImVec2 outline[]={p(0,0),p(27,13),p(18,18),p(13,27)};
 d->AddPolyline(outline,4,IM_COL32(50,255,15,31),ImDrawFlags_Closed,3.f*scale);
 d->AddConcavePolyFilled(outline,4,IM_COL32(0,12,3,255));
 const ImVec2 inset[]={p(4,4),p(22.4f,13.6f),p(17,17),p(13.6f,22.4f)};
 d->AddConcavePolyFilled(inset,4,IM_COL32(7,87,22,255));
 d->AddPolyline(inset,4,IM_COL32(101,255,24,255),ImDrawFlags_Closed,2.f*scale);
 static bool reported=false;
 if(!reported){
  reported=true;
  LOGR("DBZS cursor: narrower Option D drawn, hotspot=tip, scale=%.3f",scale);
 }

}
}
