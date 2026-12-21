// SDL3 stands in on Linux for the Win32 calls of the host layer: the window and its Vulkan surface, the keyboard
// and gamepads, the sound device and the clipboard (docs/plans/linux/LINUX_PORT_PLAN.md). Each part starts the
// subsystems it needs; SDL counts them, so starting one twice is harmless. They are never stopped: the process
// ends with them.
#pragma once
#include <SDL3/SDL.h>
#include <stdexcept>
#include <string>

inline void sdlStart(SDL_InitFlags subsystems) {
    static const bool hinted=[] {
        SDL_SetHint(SDL_HINT_APP_NAME,"BT2 Recomp");
        SDL_SetHint(SDL_HINT_APP_ID,"bt2-recomp");
        // The controller counts while the window is in the background too (an online battle starts while the players
        // are in a chat; host/player_session.h), as Windows' XInput and HID reads do.
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
        // The game keeps its own pace: the desktop's compositor is not asked to skip it.
        SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR,"0");
        return true;
    }();
    (void)hinted;
    if(!SDL_InitSubSystem(subsystems))throw std::runtime_error(std::string("SDL could not start: ")+SDL_GetError());
}
