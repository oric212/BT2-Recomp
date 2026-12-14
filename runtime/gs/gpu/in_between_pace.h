// When the in-between pictures of 60 fps fights rest (gs/gpu/in_between_frames.h, keepPace; docs/plans/launcher/
// ROBUSTNESS_AND_SPEED_PLAN.md, D8 step 3). The in-between thread may run up to a frame behind the game; past that the
// game's thread waits for it at a flip, and each such wait is a late field (a stutter in a super attack). Resting
// replays the frames instead (no VIF1/VU1 run, no blend): a steady 30 for `rest_flips`, then the pictures resume.
// Since 2026-12-14 a rest starts at the first sign instead of the third wait in eight flips (each of those waits was
// a late flip of the user's): one wait over 2 ms, or two in-between pictures in a row that took longer than a frame
// (the thread then uses up its frame of slack, and the next flip would wait).
#pragma once
#include <atomic>
#include <bitset>
#include <cstddef>

class InBetweenPace {
public:
    static constexpr unsigned rest_flips=90;
    static constexpr double frame_seconds=1001.0/30000.0;

    // At an in-between picture drawn (the thread's): how long it took.
    void picture(double seconds) {slow_in_row_=seconds>frame_seconds?slow_in_row_+1:0;}
    // At a flip (the game's thread): whether it waited over 2 ms, and whether the game keeps the PS2's time (unpaced
    // runs outrun the thread by design: slow pictures rest them only when paced). Returns whether the pictures rest now.
    bool flip(bool long_wait,bool paced=true) {
        if(resting_)--resting_;
        else if(long_wait || (paced && slow_in_row_>=2)) {resting_=rest_flips;slow_in_row_=0;++rests;}
        rested_[rested_at_++%rested_.size()]=resting_!=0;
        return resting_!=0;
    }
    bool resting() const {return resting_!=0;}
    // Rested on over half of the last 1,024 flips: the processor is too slow for the pictures.
    bool tooSlow() const {return rested_.count()>rested_.size()/2;}
    std::size_t restedRecently() const {return rested_.count();}
    static constexpr std::size_t window=1024;
    unsigned rests=0;

private:
    unsigned resting_=0;
    std::atomic<unsigned> slow_in_row_{0}; // Written by the in-between thread, read at flips.
    std::bitset<window> rested_;std::size_t rested_at_=0;
};
