// The stall watchdog on Linux (host/stall_watchdog.h), with the Windows one's interface. The game thread's call stack is
// taken by that thread itself, in the handler of a signal the watchdog sends it (Windows suspends the thread and walks its
// stack from outside); a thread that does not answer within a second is said to be so. A game function's stack ends where
// its cooperative stack begins (ee/retained_ee_stack.cpp).
#pragma once
#include "host/crash_handler.h"
#include "host/stop_reasons.h"
#include <execinfo.h>
#include <pthread.h>
#include <signal.h>
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <string>
#include <thread>

namespace stall_watchdog {
namespace detail {
inline std::atomic<std::uint64_t>& beats() {static std::atomic<std::uint64_t> b{0};return b;}
inline std::atomic<int>& paused() {static std::atomic<int> p{0};return p;}
inline void* stack_frames[48];
inline std::atomic<int> stack_count{-1};

inline void takeStack(int) {const int saved=errno;stack_count=::backtrace(stack_frames,48);errno=saved;}
inline std::string stackOf(pthread_t thread) {
    if(::pthread_kill(thread,SIGUSR2))return "  (the game thread could not be asked)\n";
    for(int n=0;n<100 && stack_count.load()<0;++n)std::this_thread::sleep_for(std::chrono::milliseconds(10));
    const int count=stack_count.load();
    return count<0?"  (the game thread did not answer)\n":crash_handler::detail::stackText(stack_frames,count);
}
inline bool debuggerAttached() {
    std::ifstream in("/proc/self/status");std::string line;
    while(std::getline(in,line))if(line.rfind("TracerPid:",0)==0)return std::atoi(line.c_str()+10)!=0;
    return false;
}
}

// Once per field on the game thread: it made progress.
inline void beat() {detail::beats().fetch_add(1,std::memory_order_relaxed);}
// While one is alive, the game thread is waiting for the player or for the desktop, not stalled.
struct Paused {
    Paused() {detail::paused().fetch_add(1);}
    ~Paused() {detail::paused().fetch_sub(1);beat();}
    Paused(const Paused&)=delete;Paused& operator=(const Paused&)=delete;
};

// Watches the calling thread (the game thread) from now on: `limit` without a beat outside a Paused scope stops the
// run. The count starts at the first beat.
inline void start(std::chrono::milliseconds limit) {
    void* first[1];::backtrace(first,1); // Its first call loads the unwinder, which must not happen in the handler.
    struct sigaction action{};action.sa_handler=detail::takeStack;action.sa_flags=SA_RESTART;
    sigemptyset(&action.sa_mask);::sigaction(SIGUSR2,&action,nullptr);
    std::thread([game=::pthread_self(),limit] {
        using Clock=std::chrono::steady_clock;
        const auto step=std::min<std::chrono::milliseconds>(limit/4,std::chrono::milliseconds(250));
        std::uint64_t seen=detail::beats().load();
        auto last=Clock::now(),checked=last;
        for(;;) {
            std::this_thread::sleep_for(step);
            const auto now=Clock::now();
            const std::uint64_t beats=detail::beats().load();
            const bool asleep=now-checked>step*8+std::chrono::seconds(1); // This check came far later than asked.
            checked=now;
            if(beats!=seen || !seen || asleep || detail::paused().load()) {seen=beats;last=now;continue;}
            if(now-last<limit)continue;
            if(detail::debuggerAttached()) {last=now;continue;}
            const auto seconds=std::chrono::duration_cast<std::chrono::seconds>(now-last).count();
            std::string lines="Stall watchdog: no field for "+std::to_string(seconds)+" s after field "+std::to_string(beats)
                              +". The game thread's call stack (most recent first):\n"+detail::stackOf(game);
            crash_handler::stopRun(stop_reasons::stalled_exit_code,"the game thread stopped making progress",lines);
        }
    }).detach();
}
}
