// Run-ahead (docs/plans/ee/RUN_AHEAD_PLAN.md, step 6): in fights the game runs one frame further than it shows, so a
// press reaches the screen a game frame (33 ms) sooner.
//
// At each fight frame's wait (0x28C790) the game's state is saved (ee/frame_save.h) and the next frame runs at once,
// ahead: unpaced, its sound kept, with the controllers held as last read. At its own wait its picture is shown and its
// fields are played: each waits for its deadline, is heard, and reads the controllers. While they are as the frame had
// them the frame is exactly what the game would run now, and stays: each frame runs once. When they changed, the save is
// put back and the frame's logic runs again with the new input, drawing nothing (its picture was shown), if that and the
// next frame ahead fit before the next deadline; if not, the frame stands and the next one gets the input. So a press is
// never later than without run-ahead, and the game keeps its time.
//
// The renderer keeps its GS memory on the GPU at each save, for the in-between pictures (60 fps) and for a frame that
// reads GS memory back, which is drawn again from it, with the registers set again from the save. The in-between
// pictures pair the shown frames: the frames ahead are recorded for them (recording), each closed at the next save
// (started), and the in-between picture goes out before the frame's own. Not in fast forward or fast loading, or online.
// BT2_RUN_AHEAD=1.
#pragma once
#include <array>
#include <cstdint>
#include <functional>

class EeRuntime;
struct R5900Context;

namespace run_ahead {
using Registers=std::array<std::uint64_t,15>; // The GS privileged registers (EeRuntime::gs_privileged).

struct Hooks {
    std::function<bool()> allowed;                       // May this fight frame run ahead (no fast forward, ...)?
    std::function<unsigned()> keep_gs;                   // The renderer's GS memory kept (on its thread, in order); its slot.
    std::function<void(unsigned slot)> take_gs;          // ... and put back, for a frame run again.
    std::function<void(unsigned slot)> started;          // After a save and keep_gs: a frame ahead starts (60 fps).
    std::function<bool(const Registers&)> present;       // Shows the frame ahead's picture, displayed with these registers.
    std::function<double()> time_left_ms;                // Until the running field's deadline (none: no pacing).
};

bool requested();                                        // BT2_RUN_AHEAD=1.
void install(EeRuntime& runtime,Hooks hooks);
void fightWait(EeRuntime& runtime,R5900Context& main);   // At the fight's wait, on the game's thread.
bool hidingFlips();                                      // Flips show nothing: pictures go out at the fight's waits.
bool recording();                                        // The GS input is a shown frame's (not a frame's run again).
void flipped(const Registers& registers);                // Each flip's display registers.
void fieldEnded();                                       // Each field's end: a frame ahead that runs too long is given up.
}
