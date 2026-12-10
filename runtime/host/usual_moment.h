// When a kind of picture is usually ready: the time after a reference moment (a field's start or end) by which 99% of
// the last 120 were ready, plus a margin (a millisecond unless given). Pictures presented at that moment in every field
// stay evenly spaced and as early as they usually can be; one ready later goes out when ready
// (docs/plans/ee/RESPONSIVENESS_PLAN.md, step 2).
// The moment rises at once (pictures must not wait past it) but falls by at most a quarter millisecond a picture: when
// a slow picture left the window the moment fell by up to 3.5 ms at once, and that one picture came that much less
// than a field after the one before it (60 fps fight at 16x, 2026-12-10).
// Used by Low input lag's pictures, the 60 fps fights' early in-between pictures, predicted fight frames and the GPU
// presenter's pictures (gpu_window_presenter.h, usualCompletion).
#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>

class UsualMoment {
public:
    using Duration=std::chrono::steady_clock::duration;
    static constexpr Duration fall_per_picture=std::chrono::microseconds(250);
    explicit UsualMoment(Duration margin=std::chrono::milliseconds(1)):margin_(margin) {}
    // One more picture, ready `after` the reference moment; returns the usual moment with it counted.
    Duration note(Duration after) {
        recent_[next_++%recent_.size()]=after;count_=std::min(count_+1,recent_.size());
        const auto target=percentile(99)+margin_;
        moment_=count_==1 || target>moment_?target:std::max(target,moment_-fall_per_picture);
        return moment_;
    }
    // The usual moment (20 ms before any picture was counted).
    Duration now() const {return count_?moment_:std::chrono::milliseconds(20);}
    std::size_t count() const {return count_;}
    // The p-th percentile of the recent pictures (for reports); zero before any.
    Duration percentile(std::size_t p) const {
        if(!count_)return Duration::zero();
        auto sorted=recent_;std::sort(sorted.begin(),sorted.begin()+count_);
        return sorted[std::min(count_-1,count_*p/100)];
    }

private:
    std::array<Duration,120> recent_{};std::size_t next_=0,count_=0;Duration margin_,moment_{};
};
