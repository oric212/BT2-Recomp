// The rerun check (run-ahead, docs/plans/ee/RUN_AHEAD_PLAN.md, "Ways not taken"): at a fight frame's wait the game's state is
// saved (ee/frame_save.h), one fight frame runs, its result is noted, the save is put back and the same frame runs
// again with the same input. The two runs must end byte-equal: guest memory (by 4 KiB page), the scratchpad, VU0
// and VU1, the main thread's registers, the GS input and the native service requests (hashed in order).
//
// BT2_RERUN_CHECK=<flip>[:<count>]: from the first fight frame at or after that flip, `count` checks (default 1),
// one after another. Each result goes to the error stream; a summary at the run's end. Tool runs only.
#pragma once

class EeRuntime;
struct R5900Context;

namespace rerun_check {
bool on();
void install(EeRuntime& runtime); // Before the run: hashes the service requests and the GS input.
void fightWait(EeRuntime& runtime,R5900Context& main); // On the game's thread, at the fight's wait.
}
