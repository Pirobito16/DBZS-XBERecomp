#pragma once
#include <atomic>
#include <cstdint>
namespace dbzs_features {
inline std::atomic<uint32_t> ss_chords{0},ss_input{0};
enum class Device { Keyboard, Gamepad, Mouse };
inline std::atomic<Device> active_device{Device::Keyboard};
inline std::atomic<bool> keyboard{true},capture_keyboard{false};
inline std::atomic<bool> menu_context{false},start_screen{false};
inline std::atomic<bool> ss_infinite{false},ss_manual{false},ss_hud{true},ss_request{false};
inline std::atomic<bool> menu_mouse{true},ss_up_held{false};
inline std::atomic<bool> ss_gameplay{false}; // Published by live gameplay HUD, cleared by visible menus/teardown.
inline std::atomic<uint32_t> keyboard_seat{0}; // Auto shares player 1. Explicit assignments reserve the keyboard port.
inline std::atomic<uint32_t> prompts{0}; // Auto, Keyboard, Controller
inline std::atomic<bool> hide_bars{true},skip_intro{false},device_text{true};
inline Device PromptDevice(){
 const auto mode=prompts.load();
 if(mode==2)return Device::Gamepad;
 if(mode==1)return Device::Keyboard;
 const auto device=active_device.load();
 return device==Device::Keyboard&&!keyboard.load()?Device::Gamepad:device;
}
inline bool KeyboardPrompts(){return PromptDevice()!=Device::Gamepad;}
inline const char* Keycap(uint32_t image){
 switch(image){case 0:return "ARROWS";case 6:return "E";case 7:return "J";case 8:return "K";case 10:return "SPACE";default:return nullptr;}
}
}
