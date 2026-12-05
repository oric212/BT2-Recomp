// Threads that do optional work (the in-between pictures of 60 fps battles, the HD textures' loader) give
// way to the game's own threads when the processor is busy (docs/plans/ee/PERFORMANCE_PLAN.md, smaller
// processors): on a 4-core processor every thread of the port competes, and the game's speed must not
// depend on the enhancements. Called first on such a thread.
//
// reserveCoreForTheGame: the game's thread gets a core of its own, and the port's other threads (the GS
// threads, the predicted and in-between renderers, the presenter, sound, texture loading) keep off it.
// Measured 2026-12-09 (i9-10900K, 10 cores with 2 threads each, Balanced plan; the demo fight at 16x with the
// HD pack, 75 s): without it the game's busiest fields ran up to 2.5 times longer while the second renderer
// drew (Windows put the threads on the same core, or moved the game's): 303 to 456 fight fields late
// with predicted frames and 33 to 87 without; with it 11 and 7, the busiest fields' 97th percentile
// 12.6 ms instead of 31 (docs/plans/ee/RESPONSIVENESS_PLAN.md, step 7). With fewer than 6 cores it does nothing:
// the other threads need them. BT2_GAME_CORE=off leaves the threads where Windows puts them.
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <algorithm>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

inline void giveWayToTheGame() {SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);}

// Whether reserveCoreForTheGame gave the game's thread a core of its own (set once, before the other threads start).
inline bool game_has_own_core=false;

// The in-between pictures' threads: they give way only when the game shares the cores with them. With a core of its
// own the game cannot be slowed by them, and below normal they lost the processor to other programs: in a CPU fight at
// the user's settings (16x, HD, 60 fps; 2026-12-14) about 60 in-between pictures in 97 s were presented 2 to 13 ms
// after their moment, each a visible hitch (docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md, "Late in-between pictures").
inline void giveWayToTheGameIfSharing() {if(!game_has_own_core)giveWayToTheGame();}

// Called on the game's thread. Returns what it did, for the run's messages (empty: nothing).
inline std::string reserveCoreForTheGame() {
    if(const char* setting=std::getenv("BT2_GAME_CORE");setting && std::string_view(setting)=="off")return {};
    ULONG size=0;
    GetSystemCpuSetInformation(nullptr,0,&size,GetCurrentProcess(),0);
    if(!size)return {};
    std::vector<char> buffer(size);
    if(!GetSystemCpuSetInformation(reinterpret_cast<SYSTEM_CPU_SET_INFORMATION*>(buffer.data()),size,&size,GetCurrentProcess(),0))return {};
    struct Set {ULONG id;BYTE core,efficiency,logical;};
    std::vector<Set> sets;
    for(std::size_t at=0;at<size;at+=reinterpret_cast<SYSTEM_CPU_SET_INFORMATION*>(buffer.data()+at)->Size) {
        const auto& info=*reinterpret_cast<SYSTEM_CPU_SET_INFORMATION*>(buffer.data()+at);
        if(info.Type!=CpuSetInformation || info.CpuSet.Group!=0)continue;
        sets.push_back({info.CpuSet.Id,info.CpuSet.CoreIndex,info.CpuSet.EfficiencyClass,info.CpuSet.LogicalProcessorIndex});
    }
    std::vector<BYTE> cores;
    for(const auto& set:sets)if(std::find(cores.begin(),cores.end(),set.core)==cores.end())cores.push_back(set.core);
    if(cores.size()<6)return {};
    // The last of the fastest cores (a hybrid processor's performance cores have the highest class); core 0
    // takes most of the system's interrupts.
    BYTE fastest=0;for(const auto& set:sets)fastest=std::max(fastest,set.efficiency);
    int core=-1;for(const auto& set:sets)if(set.efficiency==fastest)core=std::max<int>(core,set.core);
    std::vector<ULONG> game,rest;std::string logical;
    for(const auto& set:sets) {
        if(set.core==core) {game.push_back(set.id);logical+=(logical.empty()?"":", ")+std::to_string(set.logical);}
        else rest.push_back(set.id);
    }
    if(!SetProcessDefaultCpuSets(GetCurrentProcess(),rest.data(),ULONG(rest.size())))return {};
    if(!SetThreadSelectedCpuSets(GetCurrentThread(),game.data(),ULONG(game.size()))) {SetProcessDefaultCpuSets(GetCurrentProcess(),nullptr,0);return {};}
    game_has_own_core=true;
    return "a core of its own (logical processors "+logical+"); the port's other threads on the other "+std::to_string(cores.size()-1)+" cores";
}
#elif defined(__linux__)
#include <sys/resource.h>
#include <unistd.h>
#include <string>
#include <thread>

// Linux shares the processor by weight rather than by priority: a nice value of 10 gives the thread about a tenth of
// a game thread's share while both want the processor, and all of it while the game's threads wait.
inline void giveWayToTheGame() {setpriority(PRIO_PROCESS,id_t(gettid()),10);}
// Linux: no core is set aside for the game (the scheduler moves threads less). As on Windows the in-between pictures'
// threads give way only where they compete with it: on processors with fewer than 6 cores (12 logical processors).
inline bool game_has_own_core=false;
inline void giveWayToTheGameIfSharing() {if(std::thread::hardware_concurrency()<12)giveWayToTheGame();}
inline std::string reserveCoreForTheGame() {return {};}
#else
#include <string>
inline void giveWayToTheGame() {}
inline bool game_has_own_core=false;
inline void giveWayToTheGameIfSharing() {}
inline std::string reserveCoreForTheGame() {return {};}
#endif
