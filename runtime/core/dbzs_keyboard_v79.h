#pragma once
#include <array>
#include <algorithm>
#include <utility>
#include <cmath>
#include "core/input.h"
#include "core/dbzs_mouse_v89.h"
#include "app/dbzs_features_v79.h"
#include "app/dbzs_controls_v90.h"
namespace dbzs_keyboard {
using Keys=std::array<bool,256>;
inline bool Active(const input::Pad& p){
 if(p.buttons)return true;for(auto a:p.analog)if(a>30)return true;
 return std::abs(int(p.lx))>8000||std::abs(int(p.ly))>8000||std::abs(int(p.rx))>8000||std::abs(int(p.ry))>8000;
}
// Track new button presses and stick excursions; repeated state polls and
// releases must not undo a more recent action from another device.
inline uint32_t ActionMask(const input::Pad& p){
 uint32_t mask=p.buttons;
 for(unsigned i=0;i<8;++i)if(p.analog[i]>30)mask|=1u<<(16+i);
 unsigned bit=24;
 for(int axis:{int(p.lx),int(p.ly),int(p.rx),int(p.ry)}){
  if(axis < -8000)mask|=1u<<bit;
  if(axis > 8000)mask|=1u<<(bit+1);
  bit+=2;
 }
 return mask;
}
inline thread_local bool escape_held=false,escape_back=false;
inline std::atomic<bool> transform_held{false};
inline bool TransformShortcut(input::Pad& p,bool allowed){
 const bool chord=p.connected&&(p.buttons&1u);
 const bool held=transform_held.exchange(chord);
 if(!allowed||!dbzs_features::ss_manual.load()){dbzs_features::ss_request=false;return false;}
 const bool pressed=chord&&!held;
 if(pressed)dbzs_features::ss_request=true;
 // Reserve Up only in eligible gameplay; RT retains its native function.
 if(chord)p.buttons&=uint16_t(~1u);
 return pressed;
}
inline uint32_t Merge(input::Pad& p,const Keys& k,bool focused,bool blocked){
 if(!dbzs_features::keyboard.load()){escape_held=false;return 0;}
 p.connected=true; // Port 1 remains available without a physical gamepad.
 if(!focused||blocked){escape_held=false;return 0;}
 if(k[0x1B]&&!escape_held)escape_back=dbzs_features::menu_context.load()&&!dbzs_features::start_screen.load();
 escape_held=k[0x1B];
 input::Pad kb;kb.connected=true;
 auto down=[&](unsigned key){return k[key];};
 for(auto [key,bit]:std::array<std::pair<unsigned,unsigned>,8>{{{0x26,0},{0x28,1},{0x25,2},{0x27,3},{0x1B,4},{0x09,5},{'Z',6},{'C',7}}})if(down(key))kb.buttons|=uint16_t(1u<<bit);
 // Tab emulates Back in native menus. In gameplay, an enabled free camera
 // uses the configured keyboard shortcut; only the physical View button
 // should arrive as its controller shortcut.
 if(dbzs_controls::camera_enabled.load()&&dbzs_features::ss_gameplay.load()&&!dbzs_features::menu_context.load())kb.buttons&=uint16_t(~0x20u);
 if(down(0x1B)&&escape_back)kb.buttons&=uint16_t(~(1u<<4));
 const unsigned face[]={0x20,'E','J','K','F','Q',0x11,0x10};
 for(unsigned i=0;i<8;++i)kb.analog[i]=down(face[i])?255:0;
 if(down(0x1B)&&escape_back)kb.analog[1]=255;
 if(down(0x0D)){
  if(dbzs_features::start_screen.load())kb.buttons|=1u<<4;
  else kb.analog[0]=255; // One native action: Start on title, Select elsewhere.
 }
 if(down(0x08))kb.analog[1]=255; // Backspace goes back in native menus.
 const int magnitude=down(0x12)?12000:32767; // Alt: analog walking.
 int x=int(down('D'))-int(down('A')),y=int(down('W'))-int(down('S'));
 const int amount=x&&y?int(magnitude*.70710678):magnitude;
 kb.lx=int16_t(x*amount);kb.ly=int16_t(y*amount);
 kb.rx=int16_t((int(down(0x66))-int(down(0x64)))*32767);kb.ry=int16_t((int(down(0x68))-int(down(0x62)))*32767);
 p.buttons|=kb.buttons;for(unsigned i=0;i<8;++i)p.analog[i]=std::max(p.analog[i],kb.analog[i]);
 for(auto [axis,value]:std::array<std::pair<int16_t*,int16_t>,4>{{{&p.lx,kb.lx},{&p.ly,kb.ly},{&p.rx,kb.rx},{&p.ry,kb.ry}}})if(std::abs(int(value))>std::abs(int(*axis)))*axis=value;
 return ActionMask(kb);
}
}
