// Run-ahead (docs/plans/ee/RUN_AHEAD_PLAN.md, step 6): in fights the game runs one frame further than it shows, so a
// press reaches the screen a game frame (33 ms) sooner.
//
// At each fight frame's wait (0x28C790) after a real frame, the game's state is saved (ee/frame_save.h) and the next
// frame runs at once, ahead: unpaced, silent, with the controllers held as the real frame last read them. At that
// frame's wait its picture (the one just drawn) is shown, the save is put back and the same frame runs again for real:
// paced, heard, with the input of its own fields, its picture drawn but not shown. So the screen always shows the
// frame after the last real one, and the game's own results come from the real frames only.
//
// The renderer draws both frames into the same buffer, the real one last. Its GS memory is kept on the GPU at each
// save and put back only when the frame ahead read GS memory back (the game would see the frame ahead's drawing), and
// its registers are set again from the save after each restore. Not in fast forward or fast loading, online, or with
// 60 fps (the in-between pictures pair the shown frames: not yet). BT2_RUN_AHEAD=1.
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
    std::function<void()> keep_gs;                       // The renderer's GS memory kept (on its thread, in order).
    std::function<void()> take_gs;                       // ... and put back.
    std::function<bool(const Registers&)> present;       // Shows the picture just drawn, displayed with these registers.
};

bool requested();                                        // BT2_RUN_AHEAD=1.
void install(EeRuntime& runtime,Hooks hooks);
void fightWait(EeRuntime& runtime,R5900Context& main);   // At the fight's wait, on the game's thread.
bool ahead();                                            // A frame ahead is running: no pacing, no sound, no pictures.
bool hidingFlips();                                      // Flips show nothing: the frames ahead's pictures are shown.
void flipped(const Registers& registers);                // Each flip's display registers.
void fieldEnded();                                       // Each field's end: a frame ahead that runs too long is given up.
}
