#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include "probe/run_ahead_measure.h"
#include "ee/ee_runtime.h"
#include "ee/watched_memory.h"
#include "host/thread_time.h"
#include <algorithm>
#include <cstdio>
#include <iostream>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace run_ahead_measure {

namespace {
struct Record {
    std::vector<std::size_t> pages;           // Pages written per fight frame.
    double processor_seconds=0;               // The game's thread's processor time over the fight frames (charged by clock
                                              // ticks: only the mean means something).
    std::map<std::size_t,unsigned> regions;   // Pages written, by MiB of guest memory, over all fight frames.
    std::map<ULONG,std::pair<unsigned,unsigned>> chains; // The main thread's native call chain (hash): frames seen, depth.
    std::map<std::tuple<std::uint32_t,char,std::uint32_t>,unsigned> threads; // (id, state, guest pc): frames seen.
    double last_processor=-1;
    bool first=true;
    ~Record() {
        if(pages.empty())return;
        auto sorted=pages;std::sort(sorted.begin(),sorted.end());
        const auto at=[&](double q){return sorted[std::min(sorted.size()-1,std::size_t(q*double(sorted.size())))];};
        std::string text="Run-ahead measure: "+std::to_string(pages.size())+" fight frames; pages of guest memory written a frame: median "
            +std::to_string(at(0.5))+" ("+std::to_string(at(0.5)*4)+" KiB), p99 "+std::to_string(at(0.99))+", most "+std::to_string(sorted.back())
            +"; the game's thread a frame: "+std::to_string(processor_seconds*1000/double(pages.size()))+" ms (mean); main thread's native call chains at the wait: "
            +std::to_string(chains.size())+'\n';
        for(const auto& [hash,seen]:chains) {
            char line[96];std::snprintf(line,sizeof line,"  chain %08lX: %u frames, %u deep\n",hash,seen.first,seen.second);text+=line;
        }
        text+="  pages by MiB of guest memory (all fight frames):";
        for(const auto& [mib,count]:regions) {char item[40];std::snprintf(item,sizeof item," %zX:%u",mib,count);text+=item;}
        text+="\n  other guest threads at the wait (id, state, guest pc: frames):\n";
        for(const auto& [key,seen]:threads) {
            char line[96];std::snprintf(line,sizeof line,"    %u %c %06X: %u\n",std::get<0>(key),std::get<1>(key),std::get<2>(key),seen);text+=line;
        }
        std::cerr<<text<<std::flush;
    }
};
Record& record() {static Record r;return r;}
}

bool on() {return watched_memory::enabled();}

void fightWait(EeRuntime& runtime) {
    auto& r=record();
    const auto memory=runtime.memory();
    std::vector<std::size_t> offsets;
    const auto written=watched_memory::takeWritten(memory.data(),memory.size(),&offsets);
    const double now=threadProcessorSeconds();
    if(r.first) {r.first=false;r.last_processor=now;return;} // The first wait only starts the count.
    r.pages.push_back(written);
    r.processor_seconds+=now-r.last_processor;r.last_processor=now;
    for(const auto offset:offsets)++r.regions[offset>>20];
    void* frames[62];ULONG hash=0;
    const auto depth=RtlCaptureStackBackTrace(0,62,frames,&hash);
    auto& chain=r.chains[hash];++chain.first;chain.second=depth;
    for(const auto& t:runtime.threads) {
        if(t.deleted)continue;
        const char state=!t.context.pc?'d':t.suspended?'s':t.waiting?'w':t.ready?'r':'?';
        ++r.threads[{t.id,state,t.context.pc}];
    }
}

}
#else // Measured with Windows' write watch only (ee/watched_memory.cpp refuses BT2_RUN_AHEAD_MEASURE elsewhere).
#include "probe/run_ahead_measure.h"
#include "ee/watched_memory.h"
namespace run_ahead_measure {
bool on() {return watched_memory::enabled();}
void fightWait(EeRuntime&) {}
}
#endif
