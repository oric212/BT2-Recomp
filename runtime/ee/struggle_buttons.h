// Beam struggles by buttons (docs/plans/input/BEAM_STRUGGLE_PLAN.md), the player's setting: in a beam
// struggle a player-controlled fighter pushes by pressing Square (X on an Xbox pad) as well as by turning the sticks.
// The struggle measures each fighter's push once a frame with one function (0x217E58): the angle either
// stick turned since the previous frame, counted below 90 degrees, the larger of the two, in radians. The
// generated function still runs; for a fighter the player controls, its result is raised to what the
// presses give. CPU fighters and the sticks are unchanged.
#pragma once
#include <cstdint>

class EeRuntime;

namespace struggle_buttons {
// What one new press of Square is worth, in radians of stick turn, and the most a frame pays (the user, 2026-12-10:
// "beatable, not too easy"). The CPU's push in a struggle grows with its level: 4.3 radians a second at level 0, 22.4
// at 3, 34.1 at 5 and 45.3 at 7, where it turns a stick about as far as a frame counts (1.55 of 1.57); a frame's pay
// capped at the stick's 1.5 left the strongest CPU unbeatable however fast the presses. Now 8 presses a second (40
// radians a second) beat level 5, about 10 (50) level 7, and from 12 a second (60) presses add nothing.
constexpr float press_turn=5.0f;
constexpr float frame_turn=2.0f;

// One fighter's frame: the pressed buttons now and in the previous frame (active-high, PadScript bit order),
// what its sticks measured, and the turn the presses have not paid out yet (carried from frame to frame).
// Returns the frame's push; `owed` is updated.
float push(std::uint32_t held,std::uint32_t previous,float sticks,float& owed);

// Wraps the struggle's push measure when its code is the expected one; returns whether it did.
bool install(EeRuntime& runtime);
}
