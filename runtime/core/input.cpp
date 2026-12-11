// controllers through SDL: Xbox, PlayStation and Switch pads read into the console controller's report
#include "core/input.h"
#include "app/dbzs_controls_v90.h"
#include "core/dbzs_keyboard_v79.h"
#include "app/dbzs_menu_v69.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <iterator>
#include <mutex>
#include <utility>

#include <SDL3/SDL.h>

#include "app/app.h"
#include "core/log.h"

namespace input {

namespace {

std::mutex g_lock;
bool g_sdl = false;
SDL_Gamepad* g_pads[4] = {};
uint32_t pad_masks[4] = {};
uint32_t keyboard_mask = 0;

struct KeyboardRoute {
    int player;
    int reserved; // A dedicated keyboard displaces the pad at this port.
};
KeyboardRoute KeyboardAssignment() {
    if (!dbzs_features::keyboard.load()) return {-1, -1};
    switch (dbzs_features::keyboard_seat.load()) {
    case 1: return {0, 0};
    case 2: return {1, 1};
    default: return {0, -1}; // Auto shares player one's report with the first pad.
    }
}
int PhysicalSlot(int port,int keyboard) {
    if(port<0||port>=4||port==keyboard)return -1;
    int ordinal=keyboard>=0&&port>keyboard?port-1:port;
    for(int slot=0;slot<4;++slot)if(g_pads[slot]&&ordinal--==0)return slot;
    return -1;
}
void AddPad(SDL_JoystickID id) {
    for (SDL_Gamepad* pad : g_pads)
        if (pad && SDL_GetGamepadID(pad) == id) return;
    SDL_Gamepad** slot = std::find(std::begin(g_pads), std::end(g_pads), nullptr);
    if (slot == std::end(g_pads)) return;
    *slot = SDL_OpenGamepad(id);
    const char* name = *slot ? SDL_GetGamepadName(*slot) : SDL_GetError();
    LOGI("input: controller %d %s: %s", int(slot - g_pads) + 1, *slot ? "plugged in" : "failed to open", name ? name : "");
}

void RemovePad(SDL_JoystickID id) {
    for (int i = 0; i < 4; i++) {
        if (!g_pads[i] || SDL_GetGamepadID(g_pads[i]) != id) continue;
        SDL_CloseGamepad(g_pads[i]);
        g_pads[i] = nullptr;
        pad_masks[i] = 0;
        LOGI("input: controller %d unplugged", i + 1);
    }
}

// once a millisecond at most, however many ports and threads read
void UpdatePads() {
    static uint64_t last = 0;
    uint64_t now = SDL_GetTicks();
    if (!g_sdl || now == last) return;
    last = now;
    SDL_PumpEvents();
    SDL_Event e;
    while (SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) == 1) {
        if (e.type == SDL_EVENT_GAMEPAD_ADDED) AddPad(e.gdevice.which);
        else if (e.type == SDL_EVENT_GAMEPAD_REMOVED) RemovePad(e.gdevice.which);
    }
}

}  // namespace

void Init() {
    if (g_sdl) return;  // started already for the game code window
    // WGI reads the triggers apart and HIDAPI takes PlayStation and Switch pads. Reads come from the guest's threads,
    // so SDL's own thread takes the device notices.
    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_WGI, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");
    SDL_SetHint(SDL_HINT_XINPUT_ENABLED, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        LOGE("input: SDL failed to start, no controllers: %s", SDL_GetError());
        return;
    }
    int v = SDL_GetVersion();
    LOGI("input: SDL %d.%d.%d", SDL_VERSIONNUM_MAJOR(v), SDL_VERSIONNUM_MINOR(v), SDL_VERSIONNUM_MICRO(v));
    std::lock_guard lock(g_lock);
    g_sdl = true;
    int count = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
        for (int i = 0; i < count; i++) AddPad(ids[i]);
        SDL_free(ids);
        if(count>0)dbzs_features::active_device=dbzs_features::Device::Gamepad;
    }
}

Pad Poll(int port) {
    Pad p;
    {
        std::lock_guard lock(g_lock);
        UpdatePads();
        const auto route=KeyboardAssignment();
        const int keyboard_port=route.player;
        const bool menu=dbzs_features::menu_context.load()||dbzs_features::start_screen.load()||!dbzs_features::ss_gameplay.load();
        bool gamepad_pressed=false;
        const int slot=PhysicalSlot(port,route.reserved);
        if (SDL_Gamepad* pad = slot>=0 ? g_pads[slot] : nullptr) {
            p.connected = true;
            constexpr SDL_GamepadButton kButtons[] = {
                SDL_GAMEPAD_BUTTON_DPAD_UP,   SDL_GAMEPAD_BUTTON_DPAD_DOWN,  SDL_GAMEPAD_BUTTON_DPAD_LEFT,
                SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_START,     SDL_GAMEPAD_BUTTON_BACK,
                SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK};
            for (int i = 0; i < 8; i++) p.buttons |= uint16_t(SDL_GetGamepadButton(pad, kButtons[i]) << i);
            // A B X Y black white
            constexpr SDL_GamepadButton kAnalog[] = {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST,
                                                     SDL_GAMEPAD_BUTTON_WEST,  SDL_GAMEPAD_BUTTON_NORTH,
                                                     SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER};
            for (int i = 0; i < 6; i++) p.analog[i] = SDL_GetGamepadButton(pad, kAnalog[i]) ? 0xFF : 0;
            auto axis = [&](SDL_GamepadAxis a) { return int(SDL_GetGamepadAxis(pad, a)); };
            // 0 to 32767 into 0 to 255
            p.analog[6] = uint8_t(std::max(axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER), 0) >> 7);
            p.analog[7] = uint8_t(std::max(axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER), 0) >> 7);
            // SDL's sticks have y down
            // not plain negation: -32768 has no positive
            p.lx = int16_t(axis(SDL_GAMEPAD_AXIS_LEFTX));
            p.ly = int16_t(-1 - axis(SDL_GAMEPAD_AXIS_LEFTY));
            p.rx = int16_t(axis(SDL_GAMEPAD_AXIS_RIGHTX));
            p.ry = int16_t(-1 - axis(SDL_GAMEPAD_AXIS_RIGHTY));
            const auto mask=dbzs_keyboard::ActionMask(p);
            gamepad_pressed=(menu||port==0||port==keyboard_port)&&(mask&~pad_masks[slot]);
            pad_masks[slot]=mask;
        }
        if(keyboard_port<0)keyboard_mask=0;
        if(port==keyboard_port||(keyboard_port>=0&&port==0&&menu)){
            dbzs_keyboard::Keys keys{};const bool focused=GetForegroundWindow()==static_cast<HWND>(app::Window());
            if(focused&&dbzs_features::keyboard.load()&&!dbzs_features::capture_keyboard.load()&&!dbzs_pc::block_input.load())
                for(unsigned key:{0x26u,0x28u,0x25u,0x27u,0x1Bu,0x09u,0x20u,0x0Du,0x08u,0x11u,0x10u,0x12u,0x64u,0x66u,0x68u,0x62u,unsigned('W'),unsigned('A'),unsigned('S'),unsigned('D'),unsigned('E'),unsigned('J'),unsigned('K'),unsigned('F'),unsigned('Q'),unsigned('Z'),unsigned('C')})keys[key]=(GetAsyncKeyState(int(key))&0x8000)!=0;
            const auto mask=dbzs_keyboard::Merge(p,keys,focused,dbzs_features::capture_keyboard.load()||dbzs_pc::block_input.load());
            if(mask&~keyboard_mask)dbzs_features::active_device=dbzs_features::Device::Keyboard;
            keyboard_mask=mask;
        }
        if(gamepad_pressed)dbzs_features::active_device=dbzs_features::Device::Gamepad;
    }

    if(port==0){const bool allowed=TransformInputAllowed();
        dbzs_controls::camera_key=allowed&&dbzs_features::keyboard.load()&&(GetAsyncKeyState(int(dbzs_controls::camera_shortcut.load()))&0x8000)!=0;}
    if(port==0&&dbzs_features::menu_mouse.load())p.connected=true;
    if(port==0)dbzs_features::ss_up_held=TransformInputAllowed()&&p.connected&&(p.buttons&1u);
    if (app::kGame.pad) app::kGame.pad(port, p);
    return p;
}

bool TransformInputAllowed() {
    return GetForegroundWindow()==static_cast<HWND>(app::Window()) &&
        !dbzs_features::capture_keyboard.load() && !dbzs_pc::block_input.load();
}
Pad ReadGameState(int port) {
    // The native controller boundary reserves the shortcut after this report
    // is delivered. Discovery/capability reads must never consume its edge.
    return Poll(port);
}

uint16_t HeldOnAnyController() {
    constexpr std::pair<SDL_GamepadButton, uint16_t> kFaceButtons[] = {
        {SDL_GAMEPAD_BUTTON_SOUTH, 0x1000}, {SDL_GAMEPAD_BUTTON_EAST, 0x2000},
        {SDL_GAMEPAD_BUTTON_WEST, 0x4000},  {SDL_GAMEPAD_BUTTON_NORTH, 0x8000}};
    std::lock_guard lock(g_lock);
    UpdatePads();
    uint16_t held = 0;
    for (SDL_Gamepad* pad : g_pads)
        for (auto [button, mask] : kFaceButtons)
            if (pad && SDL_GetGamepadButton(pad, button)) held |= mask;
    return held;
}

// the motors run until set again
void Rumble(int port, uint16_t left, uint16_t right) {
    if (app::kGame.rumble) app::kGame.rumble(port, left, right);
    std::lock_guard lock(g_lock);
    const int slot=PhysicalSlot(port,KeyboardAssignment().reserved);
    if(slot>=0&&g_pads[slot])SDL_RumbleGamepad(g_pads[slot],left,right,0);
}

}  // namespace input
