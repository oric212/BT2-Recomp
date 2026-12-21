// The stall watchdog (docs/plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md, R5). A game thread that stops making progress
// (a wait that never ends: a lock, the GPU, a host call) used to leave a window that no longer answered, with nothing
// in the messages. The game thread beats once per field; a thread of the watchdog's own checks the beats, and when
// none came for the limit it writes the game thread's call stack, then ends the run through the crash handler (its
// dump holds every thread's stack) with `stalled_exit_code`, which the game program explains (host/stop_reasons.h).
// Guest code that runs on without reaching a field is not a stall: the runtime's checkpoint budget stops it by name.
// Not counted as a stall: the time the game thread spends in a Paused scope (the in-game menu, the window's own
// message loop, which Windows keeps while the window is dragged or resized), a debugger attached, and the PC asleep
// (a check that comes far later than asked restarts the count).
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#include "host/crash_handler.h"
#include "host/stop_reasons.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

namespace stall_watchdog {
namespace detail {
inline std::atomic<std::uint64_t>& beats() {static std::atomic<std::uint64_t> b{0};return b;}
inline std::atomic<int>& paused() {static std::atomic<int> p{0};return p;}

// The call stack of a suspended thread, as module + offset, most recent first.
inline std::string stackOf(HANDLE thread) {
    std::string text;
    if(SuspendThread(thread)==DWORD(-1))return "  (the game thread could not be suspended)\n";
    CONTEXT context{};context.ContextFlags=CONTEXT_FULL;
    if(GetThreadContext(thread,&context)) {
        STACKFRAME64 frame{};
        frame.AddrPC.Offset=context.Rip;frame.AddrPC.Mode=AddrModeFlat;
        frame.AddrFrame.Offset=context.Rbp;frame.AddrFrame.Mode=AddrModeFlat;
        frame.AddrStack.Offset=context.Rsp;frame.AddrStack.Mode=AddrModeFlat;
        const HANDLE process=GetCurrentProcess();
        static const bool symbols=SymInitialize(process,nullptr,TRUE)!=FALSE; // The unwinder needs the modules' tables.
        (void)symbols;
        for(int n=0;n<48 && StackWalk64(IMAGE_FILE_MACHINE_AMD64,process,thread,&frame,&context,nullptr,SymFunctionTableAccess64,SymGetModuleBase64,nullptr);++n) {
            if(!frame.AddrPC.Offset)break;
            text+="  "+crash_handler::detail::where(reinterpret_cast<const void*>(frame.AddrPC.Offset))+"\n";
        }
    }
    ResumeThread(thread);
    return text.empty()?"  (no frames)\n":text;
}
}

// Once per field on the game thread: it made progress.
inline void beat() {detail::beats().fetch_add(1,std::memory_order_relaxed);}
// While one is alive, the game thread is waiting for the player or for Windows, not stalled.
struct Paused {
    Paused() {detail::paused().fetch_add(1);}
    ~Paused() {detail::paused().fetch_sub(1);beat();}
    Paused(const Paused&)=delete;Paused& operator=(const Paused&)=delete;
};

// Watches the calling thread (the game thread) from now on: `limit` without a beat outside a Paused scope stops the
// run. The count starts at the first beat (the start-up before it compiles pipelines and loads, and has no fields).
inline void start(std::chrono::milliseconds limit) {
    HANDLE game=nullptr;
    DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),&game,THREAD_ALL_ACCESS,FALSE,0);
    std::thread([game,limit] {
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
            if(beats!=seen || !seen || asleep || detail::paused().load() || IsDebuggerPresent()) {seen=beats;last=now;continue;}
            if(now-last<limit)continue;
            const auto seconds=std::chrono::duration_cast<std::chrono::seconds>(now-last).count();
            std::string lines="Stall watchdog: no field for "+std::to_string(seconds)+" s after field "+std::to_string(beats)
                              +". The game thread's call stack (most recent first):\n"+detail::stackOf(game);
            crash_handler::stopRun(stop_reasons::stalled_exit_code,"the game thread stopped making progress",lines);
        }
    }).detach();
}
}
#else
#include "host/linux/stall_watchdog.h"
#endif
