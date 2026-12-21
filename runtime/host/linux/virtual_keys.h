// Keys on Linux by the Windows virtual-key codes the rest of the host layer uses: the settings file stores them
// (host/input_mapping.h, host/settings.h), so a settings file moves between the two systems unchanged. Each code is
// read from SDL's keyboard state: letters and digits by what the key types in the keyboard's layout (as Windows'
// codes for them are), the other keys by their place on the keyboard.
#pragma once
#include "host/linux/sdl_host.h"
#include <cstdint>
#include <array>
#include <string>

// The Windows values, so the code written against them reads the same on both systems.
enum : unsigned {
    VK_BACK=0x08,VK_TAB=0x09,VK_RETURN=0x0D,VK_SHIFT=0x10,VK_CONTROL=0x11,VK_MENU=0x12,VK_PAUSE=0x13,VK_CAPITAL=0x14,
    VK_ESCAPE=0x1B,VK_SPACE=0x20,VK_PRIOR=0x21,VK_NEXT=0x22,VK_END=0x23,VK_HOME=0x24,VK_LEFT=0x25,VK_UP=0x26,VK_RIGHT=0x27,
    VK_DOWN=0x28,VK_SNAPSHOT=0x2C,VK_INSERT=0x2D,VK_DELETE=0x2E,VK_LWIN=0x5B,VK_RWIN=0x5C,VK_APPS=0x5D,
    VK_NUMPAD0=0x60,VK_NUMPAD1,VK_NUMPAD2,VK_NUMPAD3,VK_NUMPAD4,VK_NUMPAD5,VK_NUMPAD6,VK_NUMPAD7,VK_NUMPAD8,VK_NUMPAD9,
    VK_MULTIPLY=0x6A,VK_ADD=0x6B,VK_SUBTRACT=0x6D,VK_DECIMAL=0x6E,VK_DIVIDE=0x6F,
    VK_F1=0x70,VK_F2,VK_F3,VK_F4,VK_F5,VK_F6,VK_F7,VK_F8,VK_F9,VK_F10,VK_F11,VK_F12,VK_F24=0x87,VK_NUMLOCK=0x90,VK_SCROLL=0x91,VK_LSHIFT=0xA0,VK_RSHIFT=0xA1,VK_LCONTROL=0xA2,VK_RCONTROL=0xA3,
    VK_LMENU=0xA4,VK_RMENU=0xA5,VK_OEM_1=0xBA,VK_OEM_PLUS=0xBB,VK_OEM_COMMA=0xBC,VK_OEM_MINUS=0xBD,VK_OEM_PERIOD=0xBE,
    VK_OEM_2=0xBF,VK_OEM_3=0xC0,VK_OEM_4=0xDB,VK_OEM_5=0xDC,VK_OEM_6=0xDD,VK_OEM_7=0xDE,VK_OEM_102=0xE2,
};

namespace virtual_keys {
// The scancodes of a key by its place, up to two (SDL_SCANCODE_UNKNOWN: none; none at all for letters and digits,
// which go by the layout).
using Placed=std::array<SDL_Scancode,2>;
inline Placed placed(unsigned key) {
    switch(key) {
    case VK_BACK:return {SDL_SCANCODE_BACKSPACE,SDL_SCANCODE_UNKNOWN};
    case VK_TAB:return {SDL_SCANCODE_TAB,SDL_SCANCODE_UNKNOWN};
    case VK_RETURN:return {SDL_SCANCODE_RETURN,SDL_SCANCODE_KP_ENTER}; // Windows gives both Enter keys this code.
    case VK_SHIFT:return {SDL_SCANCODE_LSHIFT,SDL_SCANCODE_RSHIFT};
    case VK_CONTROL:return {SDL_SCANCODE_LCTRL,SDL_SCANCODE_RCTRL};
    case VK_MENU:return {SDL_SCANCODE_LALT,SDL_SCANCODE_RALT};
    case VK_PAUSE:return {SDL_SCANCODE_PAUSE,SDL_SCANCODE_UNKNOWN};
    case VK_CAPITAL:return {SDL_SCANCODE_CAPSLOCK,SDL_SCANCODE_UNKNOWN};
    case VK_ESCAPE:return {SDL_SCANCODE_ESCAPE,SDL_SCANCODE_UNKNOWN};
    case VK_SPACE:return {SDL_SCANCODE_SPACE,SDL_SCANCODE_UNKNOWN};
    case VK_PRIOR:return {SDL_SCANCODE_PAGEUP,SDL_SCANCODE_UNKNOWN};
    case VK_NEXT:return {SDL_SCANCODE_PAGEDOWN,SDL_SCANCODE_UNKNOWN};
    case VK_END:return {SDL_SCANCODE_END,SDL_SCANCODE_UNKNOWN};
    case VK_HOME:return {SDL_SCANCODE_HOME,SDL_SCANCODE_UNKNOWN};
    case VK_LEFT:return {SDL_SCANCODE_LEFT,SDL_SCANCODE_UNKNOWN};
    case VK_UP:return {SDL_SCANCODE_UP,SDL_SCANCODE_UNKNOWN};
    case VK_RIGHT:return {SDL_SCANCODE_RIGHT,SDL_SCANCODE_UNKNOWN};
    case VK_DOWN:return {SDL_SCANCODE_DOWN,SDL_SCANCODE_UNKNOWN};
    case VK_SNAPSHOT:return {SDL_SCANCODE_PRINTSCREEN,SDL_SCANCODE_UNKNOWN};
    case VK_INSERT:return {SDL_SCANCODE_INSERT,SDL_SCANCODE_UNKNOWN};
    case VK_DELETE:return {SDL_SCANCODE_DELETE,SDL_SCANCODE_UNKNOWN};
    case VK_LWIN:return {SDL_SCANCODE_LGUI,SDL_SCANCODE_UNKNOWN};
    case VK_RWIN:return {SDL_SCANCODE_RGUI,SDL_SCANCODE_UNKNOWN};
    case VK_APPS:return {SDL_SCANCODE_APPLICATION,SDL_SCANCODE_UNKNOWN};
    case VK_NUMPAD0:return {SDL_SCANCODE_KP_0,SDL_SCANCODE_UNKNOWN};
    case VK_NUMPAD0+1:return {SDL_SCANCODE_KP_1,SDL_SCANCODE_UNKNOWN};
    case VK_NUMPAD0+2:return {SDL_SCANCODE_KP_2,SDL_SCANCODE_UNKNOWN};
    case VK_NUMPAD0+3:return {SDL_SCANCODE_KP_3,SDL_SCANCODE_UNKNOWN};
    case VK_NUMPAD0+4:return {SDL_SCANCODE_KP_4,SDL_SCANCODE_UNKNOWN};
    case VK_NUMPAD0+5:return {SDL_SCANCODE_KP_5,SDL_SCANCODE_UNKNOWN};
    case VK_NUMPAD0+6:return {SDL_SCANCODE_KP_6,SDL_SCANCODE_UNKNOWN};
    case VK_NUMPAD0+7:return {SDL_SCANCODE_KP_7,SDL_SCANCODE_UNKNOWN};
    case VK_NUMPAD0+8:return {SDL_SCANCODE_KP_8,SDL_SCANCODE_UNKNOWN};
    case VK_NUMPAD9:return {SDL_SCANCODE_KP_9,SDL_SCANCODE_UNKNOWN};
    case VK_MULTIPLY:return {SDL_SCANCODE_KP_MULTIPLY,SDL_SCANCODE_UNKNOWN};
    case VK_ADD:return {SDL_SCANCODE_KP_PLUS,SDL_SCANCODE_UNKNOWN};
    case VK_SUBTRACT:return {SDL_SCANCODE_KP_MINUS,SDL_SCANCODE_UNKNOWN};
    case VK_DECIMAL:return {SDL_SCANCODE_KP_PERIOD,SDL_SCANCODE_UNKNOWN};
    case VK_DIVIDE:return {SDL_SCANCODE_KP_DIVIDE,SDL_SCANCODE_UNKNOWN};
    case VK_F1:return {SDL_SCANCODE_F1,SDL_SCANCODE_UNKNOWN};
    case VK_F1+1:return {SDL_SCANCODE_F2,SDL_SCANCODE_UNKNOWN};
    case VK_F1+2:return {SDL_SCANCODE_F3,SDL_SCANCODE_UNKNOWN};
    case VK_F1+3:return {SDL_SCANCODE_F4,SDL_SCANCODE_UNKNOWN};
    case VK_F1+4:return {SDL_SCANCODE_F5,SDL_SCANCODE_UNKNOWN};
    case VK_F1+5:return {SDL_SCANCODE_F6,SDL_SCANCODE_UNKNOWN};
    case VK_F1+6:return {SDL_SCANCODE_F7,SDL_SCANCODE_UNKNOWN};
    case VK_F1+7:return {SDL_SCANCODE_F8,SDL_SCANCODE_UNKNOWN};
    case VK_F1+8:return {SDL_SCANCODE_F9,SDL_SCANCODE_UNKNOWN};
    case VK_F1+9:return {SDL_SCANCODE_F10,SDL_SCANCODE_UNKNOWN};
    case VK_F1+10:return {SDL_SCANCODE_F11,SDL_SCANCODE_UNKNOWN};
    case VK_F1+11:return {SDL_SCANCODE_F12,SDL_SCANCODE_UNKNOWN};
    case VK_NUMLOCK:return {SDL_SCANCODE_NUMLOCKCLEAR,SDL_SCANCODE_UNKNOWN};
    case VK_SCROLL:return {SDL_SCANCODE_SCROLLLOCK,SDL_SCANCODE_UNKNOWN};
    case VK_LSHIFT:return {SDL_SCANCODE_LSHIFT,SDL_SCANCODE_UNKNOWN};
    case VK_RSHIFT:return {SDL_SCANCODE_RSHIFT,SDL_SCANCODE_UNKNOWN};
    case VK_LCONTROL:return {SDL_SCANCODE_LCTRL,SDL_SCANCODE_UNKNOWN};
    case VK_RCONTROL:return {SDL_SCANCODE_RCTRL,SDL_SCANCODE_UNKNOWN};
    case VK_LMENU:return {SDL_SCANCODE_LALT,SDL_SCANCODE_UNKNOWN};
    case VK_RMENU:return {SDL_SCANCODE_RALT,SDL_SCANCODE_UNKNOWN};
    case VK_OEM_1:return {SDL_SCANCODE_SEMICOLON,SDL_SCANCODE_UNKNOWN};
    case VK_OEM_PLUS:return {SDL_SCANCODE_EQUALS,SDL_SCANCODE_UNKNOWN};
    case VK_OEM_COMMA:return {SDL_SCANCODE_COMMA,SDL_SCANCODE_UNKNOWN};
    case VK_OEM_MINUS:return {SDL_SCANCODE_MINUS,SDL_SCANCODE_UNKNOWN};
    case VK_OEM_PERIOD:return {SDL_SCANCODE_PERIOD,SDL_SCANCODE_UNKNOWN};
    case VK_OEM_2:return {SDL_SCANCODE_SLASH,SDL_SCANCODE_UNKNOWN};
    case VK_OEM_3:return {SDL_SCANCODE_GRAVE,SDL_SCANCODE_UNKNOWN};
    case VK_OEM_4:return {SDL_SCANCODE_LEFTBRACKET,SDL_SCANCODE_UNKNOWN};
    case VK_OEM_5:return {SDL_SCANCODE_BACKSLASH,SDL_SCANCODE_UNKNOWN};
    case VK_OEM_6:return {SDL_SCANCODE_RIGHTBRACKET,SDL_SCANCODE_UNKNOWN};
    case VK_OEM_7:return {SDL_SCANCODE_APOSTROPHE,SDL_SCANCODE_UNKNOWN};
    case VK_OEM_102:return {SDL_SCANCODE_NONUSBACKSLASH,SDL_SCANCODE_UNKNOWN};
    default:return {SDL_SCANCODE_UNKNOWN,SDL_SCANCODE_UNKNOWN};
    }
}
// A letter's or digit's key in the keyboard's layout; SDL_SCANCODE_UNKNOWN for other codes.
inline SDL_Scancode typed(unsigned key) {
    if((key>='0' && key<='9') || (key>='A' && key<='Z'))
        return SDL_GetScancodeFromKey(SDL_Keycode(key>='A'?key-'A'+'a':key),nullptr);
    return SDL_SCANCODE_UNKNOWN;
}
// Whether the key of a code is down now, by SDL's keyboard state (the window's events bring it up to date).
inline bool down(unsigned key) {
    int count=0;
    const bool* state=SDL_GetKeyboardState(&count);
    const auto held=[&](SDL_Scancode code){return code>SDL_SCANCODE_UNKNOWN && int(code)<count && state[code];};
    if(const SDL_Scancode code=typed(key);code!=SDL_SCANCODE_UNKNOWN)return held(code);
    for(const SDL_Scancode code:placed(key))if(held(code))return true;
    return false;
}
// The code of a key SDL names by its scancode (the event watch of host/linux/host_input.h); 0 for keys without one.
inline unsigned fromScancode(SDL_Scancode code) {
    if(code==SDL_SCANCODE_UNKNOWN)return 0;
    const SDL_Keycode typed_key=SDL_GetKeyFromScancode(code,SDL_KMOD_NONE,false);
    if(typed_key>='a' && typed_key<='z')return unsigned(typed_key-'a'+'A');
    if(typed_key>='0' && typed_key<='9')return unsigned(typed_key);
    // The left and right forms of Shift, Control and Alt, as Windows' key state gives them.
    for(unsigned key=VK_BACK;key<0xFF;++key) {
        if(key==VK_SHIFT || key==VK_CONTROL || key==VK_MENU)continue;
        for(const SDL_Scancode placed_code:placed(key))if(placed_code==code)return key;
    }
    return 0;
}
// A key's name for the settings screens.
inline std::string name(unsigned key) {
    SDL_Scancode code=typed(key);
    if(code==SDL_SCANCODE_UNKNOWN)code=placed(key)[0];
    if(code==SDL_SCANCODE_UNKNOWN)return {};
    const char* text=SDL_GetKeyName(SDL_GetKeyFromScancode(code,SDL_KMOD_NONE,false));
    if(!text || !*text)text=SDL_GetScancodeName(code);
    return text?text:"";
}
}
