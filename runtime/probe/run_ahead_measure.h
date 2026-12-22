// Run-ahead (docs/plans/ee/RUN_AHEAD_PLAN.md, "Ways not taken"): what a save at each fight frame would hold. At each fight
// frame's wait (0x28C790 while the fight's frame functions run) it notes the pages of guest memory written since the
// last (ee/watched_memory.h), the main thread's native call chain there, and where every other guest thread is.
// BT2_RUN_AHEAD_MEASURE=1; summed up at the run's end. Changes nothing the game sees.
#pragma once
#include <cstdint>

class EeRuntime;

namespace run_ahead_measure {
bool on();
void fightWait(EeRuntime& runtime); // On the game's thread, at the wait's start.
}
