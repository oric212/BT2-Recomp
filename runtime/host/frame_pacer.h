// Holds the run at the game's field rate by the host's clock. Every field has a deadline one period
// after the previous one; the run waits for it once per field, at the moment the field's picture is
// shown (or at the field's end when it shows none), so pictures appear at even intervals whatever
// the work before them took. A field that finishes late is not waited for, and after a long stall
// the deadlines start again from now instead of being caught up in a burst.
// The period can be nudged by a small factor, which is how the sound device's queue is kept level:
// the two clocks differ by a tiny amount, and running the fields a fraction of a percent faster or
// slower follows the device without touching the sound.
#pragma once
#include <cstdlib>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#else
// Linux: the sleeping part of a wait is clock_nanosleep on the steady clock's own clock (CLOCK_MONOTONIC), whose
// high-resolution timers wake within a fraction of a millisecond, as Windows' high-resolution waitable timer does.
#include <immintrin.h>
#include <time.h>
#endif
#include <algorithm>
#include <array>
#include <chrono>
#include <thread>

class FramePacer {
public:
    using Clock=std::chrono::steady_clock;
    static constexpr double field_seconds=1001.0/60000.0; // 59.94 fields per second.
    double waited_seconds=0; // Time spent waiting, for statistics: a field's work is its length minus this.
    unsigned late_fields=0;  // Fields whose deadline had passed when they asked.
    bool free_run=false;     // Fast forward: nothing is waited for; pacing starts afresh when it ends.
    bool loading_run=false;  // Fast loading (host/loading_skip.h): the same, while the game loads in silence.
    bool starting_run=false; // Quick start (probe/quick_start.h): the same, from the start to the main menu.
    // The end of a wait that keeps the core awake (waitUntil): longer under run-ahead, whose logic starts right after a field
    // in which the whole processor was nearly idle.
    static constexpr std::chrono::microseconds usual_wake{6000},run_ahead_wake{10000};
    std::chrono::microseconds wake=usual_wake;
    bool freeRun() const {return free_run || loading_run || starting_run;}

#ifdef _WIN32
    FramePacer() {
        timeBeginPeriod(1);
        // A timer that wakes within a fraction of a millisecond where the system has one (Windows 10 1803 on).
        timer_=CreateWaitableTimerExW(nullptr,nullptr,0x00000002 /* high resolution */,TIMER_ALL_ACCESS);
    }
    ~FramePacer() {if(timer_)CloseHandle(timer_);timeEndPeriod(1);}
#else
    FramePacer()=default;
#endif
    FramePacer(const FramePacer&)=delete;
    FramePacer& operator=(const FramePacer&)=delete;

    // The field just waited for something outside the game (an online battle's other player): the deadlines from the
    // next field on move later by `shift`, so the fields keep their pace instead of hurrying to make up the wait (which
    // would only bring the next wait sooner). A shift of the wait and a little more puts the next arrivals ahead of
    // their need, so their spread no longer reaches the pictures.
    void delayBy(Clock::duration shift) {if(started_)deadline_+=shift;}
    // A new field begins: its deadline is one period after the last one. `factor` scales the period
    // (within 1%).
    void fieldStarted(double factor=1.0) {
        const auto period=std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(field_seconds*std::clamp(factor,0.99,1.01)));
        const auto now=Clock::now();
        if(!started_ || now-deadline_>4*period) {deadline_=now;started_=true;} // First field, or a stall: start over.
        deadline_+=period;period_=period;waited_=false;late_=Clock::duration::zero();
    }
    // Before a picture is shown ahead of its deadline (the deadline is still waited for after it): waits to
    // the same moment in every field, so pictures stay evenly spaced, as early as they are usually ready.
    // The game read its input at the field's start, so this takes the time a picture sat waiting for its
    // deadline out of the delay between a button and the screen. The moment is when 99% of the last 120
    // pictures were ready, plus a millisecond; a later picture is shown when it is ready.
    // `ready`: when the picture was ready (60 fps: when its in-between picture was). Returns when it is shown.
    Clock::time_point waitToShow(Clock::time_point ready_at=Clock::now()) {
        if(freeRun() || !started_ || waited_)return Clock::now();
        const auto field_start=deadline_-period_;
        const auto ready=std::clamp(ready_at-field_start,Clock::duration::zero(),period_);
        ready_[ready_next_++%ready_.size()]=ready;ready_count_=std::min<std::size_t>(ready_count_+1,ready_.size());
        auto recent=ready_;std::sort(recent.begin(),recent.begin()+ready_count_);
        const auto usual=recent[std::min(ready_count_-1,ready_count_*99/100)]+std::chrono::milliseconds(1);
        waitUntil(field_start+std::min(usual,period_));
        return Clock::now();
    }
    Clock::duration period() const {return period_;}
    Clock::time_point deadline() const {return deadline_;}
    // How far ahead of their deadline pictures are shown now (statistics).
    double showAheadSeconds() const {
        if(!ready_count_)return 0;
        auto recent=ready_;std::sort(recent.begin(),recent.begin()+ready_count_);
        return std::chrono::duration<double>(period_-std::min(recent[std::min(ready_count_-1,ready_count_*99/100)]+std::chrono::milliseconds(1),period_)).count();
    }
    // Waits for the current field's deadline, once per field (a second call in the same field returns at once).
    void wait() {
        if(freeRun()) {started_=false;return;}
        if(!started_ || waited_)return;
        waited_=true;
        if(const auto now=Clock::now();now>=deadline_) {++late_fields;late_=now-deadline_;return;}
        waitUntil(deadline_);
    }
    // How far past its deadline the current field was when it waited (zero when on time, not yet waited, or run free).
    double fieldLateMs() const {return std::chrono::duration<double,std::milli>(late_).count();}
    // Whether this field's picture is shown: always at the game's speed; in fast forward only when a
    // field period has passed since the last one shown, so the run does not spend its time reading
    // back and drawing pictures nobody can see.
    bool pictureDue() {
        if(!freeRun())return true;
        const auto now=Clock::now();
        if(now-last_picture_<std::chrono::duration<double>(field_seconds))return false;
        last_picture_=now;return true;
    }

private:
    void waitUntil(Clock::time_point target) {
        const auto begin=Clock::now();
        for(auto now=begin;now<target;now=Clock::now()) {
            const auto left=target-now;
            // With 8 logical processors or more the wait's last 6 ms keep the game's core awake, spinning instead of
            // sleeping. A core that sleeps between the game's bursts (Windows' Balanced plan) starts the next one slowly:
            // in a 60 fps fight 12% of the flips came late in their field, the same VIF1 work taking 13 ms instead of 3,
            // and every picture was held for them (docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md, 2026-11-03). Spinning
            // only the last 6 ms keeps them on time as a whole wait's spin did (late by over 4 ms: 0.1% against 9.5%
            // sleeping, 3 ms 0.9%), for 0.67 of a core on the game's thread instead of 0.98. It does not yield the core
            // (a yield can lose it for a whole time slice, past the deadline); fewer processors keep the sleeping wait,
            // which leaves the core to the port's other threads. BT2_PACER_SLEEP=1: the sleeping wait everywhere;
            // BT2_PACER_SPIN_US=<n>: another spin window.
            // Run-ahead (2026-12-22, the user's recorded fight, Balanced plan): with 6 ms the logic now and then took two to
            // three times as long, the thread running all the while: 16 to 39 fight fields late; with 10 or 17 ms none.
            static const bool spins=!std::getenv("BT2_PACER_SLEEP") && std::thread::hardware_concurrency()>=8;
            static const long set_window=std::getenv("BT2_PACER_SPIN_US")?std::stol(std::getenv("BT2_PACER_SPIN_US")):-1;
            const auto spin_window=set_window>=0?std::chrono::microseconds(set_window):wake;
            if(spins && left<=spin_window) {spinOnce();continue;}
            const auto sleep=spins?left-spin_window:left-std::chrono::microseconds(200); // Up to the spin, or near the target.
#ifdef _WIN32
            if(timer_ && sleep>std::chrono::microseconds(100)) {
                LARGE_INTEGER due;due.QuadPart=-std::chrono::duration_cast<std::chrono::nanoseconds>(sleep).count()/100;
                if(SetWaitableTimer(timer_,&due,0,nullptr,nullptr,FALSE))WaitForSingleObject(timer_,INFINITE);
            } else if(!timer_ && left>std::chrono::milliseconds(2))Sleep(1);
#else
            if(sleep>std::chrono::microseconds(100)) {
                const auto until=std::chrono::duration_cast<std::chrono::nanoseconds>((now+sleep).time_since_epoch()).count();
                const timespec at{time_t(until/1000000000),long(until%1000000000)};
                clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&at,nullptr);
            }
#endif
            else spinOnce(); // The last fraction of a millisecond.
        }
        waited_seconds+=std::chrono::duration<double>(Clock::now()-begin).count();
    }
#ifdef _WIN32
    static void spinOnce() {YieldProcessor();}
    HANDLE timer_=nullptr;
#else
    static void spinOnce() {_mm_pause();} // What YieldProcessor is on x64.
#endif
    Clock::time_point deadline_{},last_picture_{};bool started_=false,waited_=false;
    Clock::duration period_{},late_{};
    std::array<Clock::duration,120> ready_{};std::size_t ready_next_=0,ready_count_=0; // When recent pictures were ready in their fields.
};
