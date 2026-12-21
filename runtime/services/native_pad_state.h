// The native controller service's state (services/pad_service.cpp): the controllers and the slots' EE buffers.
// In a header of its own so that a save of the game's state (ee/frame_save.h) can copy it.
#pragma once
#include "services/devices/dualshock2.h"
#include <array>
#include <cstdint>

// Each VBlank, once slot 0 is open and DBCMAN's detection has run (27 fields), the pad state is
// written to the slot's two buffers alternately: a 128-byte block in the DualShock 2 report layout.
struct NativePadState {
    DualShock2 pad;
    std::array<std::uint32_t,2> buffers{};std::uint32_t table=0;bool open=false;
    unsigned fields_open=0,transfers=0;
    // A second DualShock 2 in port 2 (slot 1), scripted (BT2_PAD2_SCRIPT) or live (on_pad2_input).
    bool second=false;DualShock2 pad2;
    std::array<std::uint32_t,2> buffers2{};bool open2=false;unsigned transfers2=0;
};
