// When a kind of picture is usually ready: the time after a reference moment (a field's start or end) by which 99% of
// the last 120 were ready, plus a margin (a millisecond unless given). Pictures presented at that moment in every field
// stay evenly spaced and as early as they usually can be; one ready later goes out when ready
// (docs/plans/ee/RESPONSIVENESS_PLAN.md, step 2).
// The moment rises at once (pictures must not wait past it) but falls by a quarter millisecond a picture, or by an
// eighth of how far it is more than 4 ms above where it should be: when a slow picture left the window the moment fell
// by up to 3.5 ms at once, and that one picture came that much less than a field after the one before it (60 fps fight
// at 16x, 2026-12-10); falling a quarter millisecond only, the run's first picture (95 ms on the GPU) held the
// presenter's pictures back for about 12 s, through a fight's intro (the user: its camera slow, then catching up,
// 2026-12-14).
// With a wide margin (Rise::Gentle, fights' pictures) it rises gently too, a quarter millisecond a picture or an eighth of
// the way, half a millisecond at most: the pictures are still ready before it meanwhile, and a rise at once was itself an uneven gap of 2 to 8 ms
// whenever a scene got heavier (6 of the last 8 at 60 fps in the user's fight, 2026-12-22).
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
    static constexpr Duration fall_per_picture=std::chrono::microseconds(250),gentle_fall=std::chrono::milliseconds(4),gentle_rise=std::chrono::microseconds(500);
    enum class Rise {AtOnce,Gentle};
    explicit UsualMoment(Duration margin=std::chrono::milliseconds(1),Rise rise=Rise::AtOnce):margin_(margin),rise_(rise) {}
    // One more picture, ready `after` the reference moment; returns the usual moment with it counted.
    Duration note(Duration after) {
        recent_[next_++%recent_.size()]=after;count_=std::min(count_+1,recent_.size());
        // The single slowest is left out from the second picture on, as the 99th percentile of 120 leaves it out: with
        // fewer counted that percentile was the slowest, and the run's first picture (95 ms) held the next 100 back.
        const auto target=(count_>=2?std::min(percentile(99),nth(count_-2)):percentile(99))+margin_;
        const auto fall=std::max(fall_per_picture,(moment_-target-gentle_fall)/8);
        // The first second of pictures sets the moment; later ones move it.
        const bool gentle=rise_==Rise::Gentle && next_>30;
        if(count_==1 || (target>moment_ && !gentle))moment_=target;
        else if(target>moment_)moment_=std::min(target,moment_+std::clamp<Duration>((target-moment_)/8,fall_per_picture,gentle_rise));
        else moment_=std::max(target,moment_-fall);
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
    Duration nth(std::size_t n) const {auto sorted=recent_;std::sort(sorted.begin(),sorted.begin()+count_);return sorted[n];}
    std::array<Duration,120> recent_{};std::size_t next_=0,count_=0;Duration margin_,moment_{};Rise rise_;
};
