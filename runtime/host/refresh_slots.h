// Presents placed at the display's refreshes (docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md, "Smooth on a 144 Hz
// display without VRR", step 1). Without variable refresh a picture is shown from a refresh on; a present that lands
// near a refresh's edge goes to one refresh or the next by chance, and two presents in one refresh drop the first
// (13 to 29% of presents never shown at 144 Hz, 2026-12-10). So each picture is presented in the middle of a refresh
// interval (a slot): the first slot at or after its time, and never in the slot of the picture before it.
// The refresh's period and the time of a recent refresh come from the system (the presenter asks DWM before each
// present), a different refresh each time and a little off: a reference within half a millisecond of the refreshes
// already known keeps them (else a picture due near a slot's edge went to one slot or the next by the reference's
// jitter), one further off (another refresh rate, a slow drift) replaces them.
#pragma once
#include <chrono>

class RefreshSlots {
public:
    using Clock=std::chrono::steady_clock;
    using Duration=Clock::duration;
    // `phase`: where in the refresh interval a slot lies (0 at a refresh, 0.5 halfway).
    explicit RefreshSlots(double phase=0.5):phase_(phase) {}
    // The slot for a picture due at `at`: the first slot at or after `at` that is not the last slot taken, given a
    // refresh at `refresh` and the refresh period `period` (positive). Taken: the next call goes past it.
    Clock::time_point take(Clock::time_point at,Clock::time_point refresh,Duration period) {
        if(known_) {
            auto off=(refresh-anchor_)%period;
            if(off>period/2)off-=period;else if(off< -period/2)off+=period;
            if(off<tolerance && off> -tolerance)refresh=anchor_;
        }
        anchor_=refresh;known_=true;
        const Duration offset=std::chrono::duration_cast<Duration>(period*phase_);
        const Clock::time_point first=refresh+offset;
        // Whole periods from the slot after `refresh` to `at`, rounded up (negative when `at` is before it).
        const auto ahead=at-first;
        auto n=ahead/period;
        if(first+n*period<at)++n;
        Clock::time_point slot=first+n*period;
        // Another slot than the last one: the last one's slot moves with the reference only by the reference's jitter,
        // so anything within half a period of it is the same refresh.
        if(taken_ && slot<last_+period/2)slot+=((last_+period/2-slot)/period+1)*period;
        last_=slot;taken_=true;
        return slot;
    }
    void forget() {taken_=false;known_=false;}
    static constexpr Duration tolerance=std::chrono::microseconds(500);

private:
    double phase_;
    Clock::time_point last_{},anchor_{};bool taken_=false,known_=false;
};
