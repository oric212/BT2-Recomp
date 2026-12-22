// Run-ahead (docs/plans/ee/RUN_AHEAD_PLAN.md): in fights a frame's picture is drawn as soon as the frame's logic has built
// it, so a press reaches the screen a game frame (33 ms) sooner.
//
// A fight frame starts with a short prelude (under a millisecond): it waits for two fields, whose controller readings it
// gets, flips, and sends the display list the frame before built; then its logic runs, with those readings. So at a frame's
// wait (0x28C790) the list is complete, and nothing in the prelude depends on what the player does in the two fields. The
// prelude runs there at once, its fields' sound kept and the controllers as last read. When its list is drawn the picture
// is shown; then the two fields pass in the game's time, each heard at its deadline, and the controllers are read and
// written into the blocks the prelude's fields wrote (EeRuntime::writePadBlocks). The logic then runs with what the game
// would have read. Nothing runs twice and no state is saved; the game computes what it does without run-ahead.
//
// 60 fps: the in-between renderer's recording closes at each fight wait (started) and the pair goes out at the list
// (present). Not in fast forward or fast loading, or online. Part of the setting "Low input lag"
// (BT2_LOW_INPUT_LAG=1); BT2_RUN_AHEAD=0 or 1 turns it off or on by itself (comparisons, runs without a window).
#pragma once
#include <array>
#include <cstdint>
#include <functional>

class EeRuntime;

namespace run_ahead {
using Registers=std::array<std::uint64_t,15>; // The GS privileged registers (EeRuntime::gs_privileged).

struct Hooks {
    std::function<bool()> allowed;                       // May this fight frame's prelude run ahead (no fast forward, ...)?
    std::function<void()> started;                       // A prelude starts (60 fps: the recording up to here closes).
    std::function<bool(const Registers&)> present;       // Shows the picture of the list just drawn, displayed with these registers.
};

bool requested();                                        // The setting, or BT2_RUN_AHEAD.
void install(EeRuntime& runtime,Hooks hooks);
void fightWait(EeRuntime& runtime);                      // At the fight's wait, on the game's thread.
bool hidingFlips();                                      // Flips show nothing: pictures go out when their lists are drawn.
void flipped(const Registers& registers);                // Each flip's display registers.
}
