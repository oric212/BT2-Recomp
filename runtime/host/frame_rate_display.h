// The number the frame rate display shows: the pictures a second over the last two seconds, from the presents counted
// where they happen (window_presenter.h, presents), noted every half second. The number stays until the rate is 0.75
// or more away from it. Over one second without that hold the number changed at nearly every update in a 120 fps fight
// (118, 119, 120, 121: the presents at the span's two ends a millisecond early or late; 51 changes in 65 s of a recorded
// fight, 17 this way, each a real dip of missing pictures; the user, 2026-12-14: "fps counter still flickers").
#pragma once
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>

class FrameRateDisplay {
public:
    using Clock=std::chrono::steady_clock;
    static constexpr double hold=0.75;
    // `count`: the presents so far; `last`: when the last of them was presented. Returns the number to show, or -1 while
    // there is not yet a span to measure.
    int note(std::uint64_t count,Clock::time_point last) {
        // Nothing presented since the last note (the game stands still): measured again from here, so the span after it
        // does not include the wait; the number stays meanwhile.
        if(noted_count_>0 && count==noted_[(next_+noted_.size()-1)%noted_.size()].count) {
            const int shown=shown_;reset();shown_=shown;
        }
        const auto& oldest=noted_[noted_count_<noted_.size()?0:next_]; // Two seconds ago, or the first note.
        int result=shown_;
        if(noted_count_>0 && count>oldest.count && last>oldest.last) {
            const double rate=double(count-oldest.count)/std::chrono::duration<double>(last-oldest.last).count();
            if(shown_<0 || std::abs(rate-shown_)>=hold)shown_=int(std::lround(rate));
            result=shown_;
        }
        noted_[next_]={count,last};next_=(next_+1)%noted_.size();
        if(noted_count_<noted_.size())++noted_count_;
        return result;
    }
    void reset() {*this=FrameRateDisplay{};}

private:
    struct Noted {std::uint64_t count=0;Clock::time_point last{};};
    std::array<Noted,4> noted_{}; // The last four notes: two seconds at a note every half second.
    std::size_t next_=0,noted_count_=0;
    int shown_=-1;
};
