// A save of the whole game's state at a fight frame's boundary (run-ahead, docs/plans/ee/RUN_AHEAD_PLAN.md, step 2):
// guest memory, the scratchpad, VU0 and VU1, the main thread's registers and the runtime's records the game can
// see (threads, semaphores, interrupts, timers, DMA, VIF1 and GS registers, the SIF and the native services' small
// records), so that the game can be put back there and run the same frame again.
//
// Taken only at the fight's frame wait (0x28C790), where the main thread is at the same native call chain in every
// fight frame and every other guest thread is parked at the same site: their native stacks are alike at save and
// restore, and generated code keeps no guest state outside its context and guest memory.
//
// Guest memory is saved by pages: a shadow copy is brought up to date with the pages written since the last look
// (ee/watched_memory.h, Windows' write watch), and a restore copies back the pages written since the save.
#pragma once
#include "ee/ee_runtime.h"
#include <cstdint>
#include <memory>
#include <vector>

class FrameSave {
public:
    FrameSave();
    ~FrameSave();
    // Needs guest memory to be watched (watched_memory::enabled()); throws otherwise.
    void save(EeRuntime& runtime,const R5900Context& main);
    void restore(EeRuntime& runtime,R5900Context& main,bool drawing=true); // drawing: VIF1, VU1 and the GS registers too.
    bool saved() const {return saved_;}
    // Pages of guest memory copied by the last save and the last restore (4 KiB each).
    std::size_t savedPages() const {return saved_pages_;}
    std::size_t restoredPages() const {return restored_pages_;}

private:
    struct Worker {R5900Context context;std::vector<unsigned> returns;unsigned depth=0,expected=0;};
    struct Records;
    std::unique_ptr<Records> records_;
    std::vector<std::uint8_t> shadow_; // Guest memory as at the last look.
    std::vector<std::size_t> pages_;
    bool saved_=false,shadow_whole_=false;
    std::size_t saved_pages_=0,restored_pages_=0;
    void bringShadowUpToDate(EeRuntime& runtime);
    static Worker workerOf(const struct EeExecutionOwner& owner);
};
