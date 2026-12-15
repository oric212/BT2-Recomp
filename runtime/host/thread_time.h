// The calling thread's processor time, to tell a thread's work from its waits and from the time it was ready but
// not running (a thread below normal priority on a busy processor). On Windows it counts the thread's processor cycles
// (QueryThreadCycleTime, the time stamp counter's rate), so one frame's work can be measured: the thread times Windows
// charges by clock ticks (15.6 ms) meant something only summed over many items (2026-12-15). The counter's rate is
// learnt against the performance counter from the first call on; within the process's first 50 ms the clock ticks are
// used.
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <intrin.h>
#include <atomic>

inline double threadProcessorSeconds() {
    struct Rate {
        LARGE_INTEGER frequency{},start{};unsigned long long tsc=0;
        Rate() {QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&start);tsc=__rdtsc();}
    };
    static const Rate rate;
    static std::atomic<double> cycles_per_second{0};
    double per_second=cycles_per_second.load(std::memory_order_relaxed);
    if(per_second==0) {
        LARGE_INTEGER now;QueryPerformanceCounter(&now);
        const double elapsed=double(now.QuadPart-rate.start.QuadPart)/double(rate.frequency.QuadPart);
        if(elapsed>0.05) {per_second=double(__rdtsc()-rate.tsc)/elapsed;cycles_per_second.store(per_second,std::memory_order_relaxed);}
    }
    ULONG64 cycles=0;
    if(per_second>0 && QueryThreadCycleTime(GetCurrentThread(),&cycles))return double(cycles)/per_second;
    FILETIME created,exited,kernel,user;
    if(!GetThreadTimes(GetCurrentThread(),&created,&exited,&kernel,&user))return 0;
    const auto ticks=[](const FILETIME& t){return (unsigned long long)t.dwHighDateTime<<32|t.dwLowDateTime;};
    return double(ticks(kernel)+ticks(user))*1e-7;
}
#else
#include <ctime>
inline double threadProcessorSeconds() {
    timespec t{};clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);
    return double(t.tv_sec)+double(t.tv_nsec)*1e-9;
}
#endif
