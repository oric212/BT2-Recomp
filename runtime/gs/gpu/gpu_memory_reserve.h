// GPU memory reserved for fights (docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md, "Memory grown mid-fight"). A renderer
// that needs more GPU memory mid-fight got a 64 MB block from the driver on its GS thread: 2 to 6 ms, under the device's
// memory lock, so every thread that allocated or freed GPU memory waited too. In the user's recorded fights each such
// block was a late in-between picture (2026-12-15). Now, at the game's load before a fight (its loading waits come about
// 4 flips before the fight's first frame, whose own frames grew 12 blocks), a thread of its own makes ahead the blocks
// the renderers needed at most during a fight so far, and a spare of each kind (Granite patch
// granite_memory_reserve.patch), while the game's thread waits for it at the load (up to load_wait_seconds: without the
// wait the fight's first frames still grew 17 blocks); a spare taken mid-fight is made again at once. The reserve is held
// through the menus' loads (made once, not at each) until a fight has been: five seconds after its last frame and load
// the free blocks are given back to the driver (the user, 2026-12-15: reserve ahead of the fight, free at its end).
// Before a session's first fight nothing is learnt: the blocks the user's 7 recorded fights used at most (16x, HD, 60 fps)
// are the start, scaled to the super-sampling; the reserve aims at about 6 GB of video memory in use (the user), never
// past three quarters of the budget.
// BT2_GPU_MEMORY_RESERVE=0 turns it off.
#pragma once
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

namespace Vulkan {class Device;}

class GpuMemoryReserve {
public:
    GpuMemoryReserve(Vulkan::Device& device,unsigned super_sampling);
    ~GpuMemoryReserve();
    // With an HD texture pack: its textures' blocks too, no more than `budget_bytes`. Without one they were 768 MB made for
    // nothing (at 1x and 60 fps 2.75 GB in use, 2026-12-22).
    void expectTextures(std::uint64_t budget_bytes);
    // At each flip (the game's thread): whether the frame was a fight frame, and whether the game waited for a load.
    void flip(bool fight,bool loading);
    static constexpr unsigned end_flips=150; // Flips without a fight frame or a load that end a fight (5 s).
    static constexpr double load_wait_seconds=0.25;

private:
    void run();
    Vulkan::Device& device_;
    std::mutex lock_;std::condition_variable changed_;
    bool wanted_=false,release_=false,stop_=false,busy_=false;
    bool reserved_=false,fought_=false;unsigned since_fight_=0; // The game's thread's.
    void reserve(bool wait);
    std::thread thread_;
};
