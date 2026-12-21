#include "probe/rerun_check.h"
#include "ee/ee_runtime.h"
#include "ee/frame_save.h"
#include "ee/state_hash.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace rerun_check {

namespace {
// What one run of the frame left at the next fight wait.
struct Result {
    std::vector<std::uint64_t> pages; // Per 4 KiB page: guest memory, scratchpad, VU0, VU1 data, VU1 code.
    R5900Context main{};
    std::uint64_t gs=0,services=0,gs_bytes=0;
    unsigned flips=0,fields=0,readbacks=0;
};

struct Region {const char* name;std::span<const std::uint8_t> bytes;};

struct Check {
    bool on=false;
    unsigned from_flip=0,count=1,done=0,equal=0;
    enum class Phase {Waiting,First,Second} phase=Phase::Waiting;
    FrameSave save;
    Result first;
    unsigned saved_flip=0,saved_readbacks=0;
    const R5900Context* main=nullptr;
    std::uint64_t gs_hash=0,gs_bytes=0;
    double save_ms=0,restore_ms=0;
    ~Check() {
        if(!on)return;
        std::cerr<<std::dec<<"Rerun check: "<<done<<" of "<<count<<" frames checked, "<<equal<<" equal"<<std::endl;
    }
};
Check& check() {static Check c;return c;}

std::vector<Region> regions(EeRuntime& rt) {
    return {{"ee",rt.memory()},{"sp",rt.scratchpad()},{"vu0",rt.vu0_memory_},{"vu1data",rt.vif1.vu.data},{"vu1code",rt.vif1.vu.program}};
}

Result note(EeRuntime& rt,const R5900Context& main) {
    rt.settleGsDownloads(); // Guest memory as a synchronous readback leaves it (ee/gs_downloads_later.h).
    Result r;
    for(const auto& region:regions(rt))
        for(std::size_t at=0;at<region.bytes.size();at+=StateHashLog::page_size)
            r.pages.push_back(StateHashLog::hashBytes(region.bytes.subspan(at,std::min(StateHashLog::page_size,region.bytes.size()-at)),0));
    r.main=main;r.gs=check().gs_hash;r.gs_bytes=check().gs_bytes;r.services=rt.service_request_hash;
    r.flips=rt.gs_display_flips;r.fields=rt.vblank_deliveries;r.readbacks=rt.gs_readback.downloads;
    return r;
}

// The main thread's registers that differ, by name.
std::string contextDifferences(const R5900Context& a,const R5900Context& b) {
    std::string out;
    const auto part=[&](const char* name,const void* x,const void* y,std::size_t size) {if(std::memcmp(x,y,size))out+=std::string(" ")+name;};
    for(unsigned n=0;n<32;++n)if(std::memcmp(&a.r[n],&b.r[n],sizeof a.r[n]))out+=" r"+std::to_string(n);
    part("pc",&a.pc,&b.pc,sizeof a.pc);part("hi",&a.hi,&b.hi,sizeof a.hi);part("lo",&a.lo,&b.lo,sizeof a.lo);
    part("hi1",&a.hi1,&b.hi1,sizeof a.hi1);part("lo1",&a.lo1,&b.lo1,sizeof a.lo1);part("sa",&a.sa,&b.sa,sizeof a.sa);
    part("fcr31",&a.fcr31,&b.fcr31,sizeof a.fcr31);part("f",a.f.data(),b.f.data(),sizeof a.f);part("f_acc",&a.f_acc,&b.f_acc,sizeof a.f_acc);
    part("vu0_vf",a.vu0_vf,b.vu0_vf,sizeof a.vu0_vf);part("vu0_acc",&a.vu0_acc,&b.vu0_acc,sizeof a.vu0_acc);
    part("vu0_q",&a.vu0_q,&b.vu0_q,sizeof a.vu0_q);part("vu0_r",&a.vu0_r,&b.vu0_r,sizeof a.vu0_r);part("vi",a.vi,b.vi,sizeof a.vi);
    part("vu0_clip",&a.vu0_clip_flags,&b.vu0_clip_flags,sizeof a.vu0_clip_flags);
    return out;
}

void compare(EeRuntime& rt,const Result& a,const Result& b) {
    auto& c=check();
    std::string differences;
    if(a.flips!=b.flips || a.fields!=b.fields)
        differences+="; flips "+std::to_string(a.flips)+"/"+std::to_string(b.flips)+", fields "+std::to_string(a.fields)+"/"+std::to_string(b.fields);
    const auto context=contextDifferences(a.main,b.main);
    if(!context.empty())differences+="; main registers:"+context;
    if(a.gs!=b.gs || a.gs_bytes!=b.gs_bytes)
        differences+="; GS input differs ("+std::to_string(a.gs_bytes)+" and "+std::to_string(b.gs_bytes)+" bytes)";
    if(a.services!=b.services)differences+="; service requests differ";
    const std::string readbacks=a.readbacks!=c.saved_readbacks?" (the frame read GS memory back "+std::to_string(a.readbacks-c.saved_readbacks)+" times)":"";
    // Pages by region.
    std::size_t index=0,different=0;std::string listed;
    for(const auto& region:regions(rt)) {
        for(std::size_t at=0;at<region.bytes.size();at+=StateHashLog::page_size,++index) {
            if(a.pages[index]==b.pages[index])continue;
            if(++different<=24) {char item[48];std::snprintf(item,sizeof item," %s:%zX",region.name,at);listed+=item;}
        }
    }
    if(different)differences+="; "+std::to_string(different)+" pages differ:"+listed+(different>24?" ...":"");
    ++c.done;
    char head[160];
    std::snprintf(head,sizeof head,"Rerun check, fight frame from flip %u (%zu pages saved, %zu put back, save %.2f ms, restore %.2f ms, %llu GS bytes): ",
        c.saved_flip,c.save.savedPages(),c.save.restoredPages(),c.save_ms,c.restore_ms,static_cast<unsigned long long>(a.gs_bytes));
    if(differences.empty()) {++c.equal;std::cerr<<std::dec<<head<<"equal"<<readbacks<<std::endl;}
    else std::cerr<<head<<"DIFFERENT"<<readbacks<<differences<<std::endl;
}

double millisecondsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
}
}

bool on() {
    static const bool value=std::getenv("BT2_RERUN_CHECK")!=nullptr;
    return value;
}

void install(EeRuntime& rt) {
    auto& c=check();
    const std::string spec=std::getenv("BT2_RERUN_CHECK");
    c.on=true;
    c.from_flip=static_cast<unsigned>(std::stoul(spec));
    if(const auto colon=spec.find(':');colon!=std::string::npos)c.count=static_cast<unsigned>(std::stoul(spec.substr(colon+1)));
    rt.hash_service_requests=true;
    auto previous=std::move(rt.gs_sink.on_input);
    rt.gs_sink.on_input=[previous](std::span<const std::uint8_t> data) {
        auto& c=check();
        c.gs_hash=StateHashLog::hashBytes(data,c.gs_hash);c.gs_bytes+=data.size();
        if(previous)previous(data);
    };
}

void fightWait(EeRuntime& rt,R5900Context& main) {
    auto& c=check();
    if(c.done>=c.count)return;
    switch(c.phase) {
    case Check::Phase::Waiting: {
        if(rt.gs_display_flips<c.from_flip)return;
        const auto start=std::chrono::steady_clock::now();
        c.save.save(rt,main);
        c.save_ms=millisecondsSince(start);
        c.saved_flip=rt.gs_display_flips;c.saved_readbacks=rt.gs_readback.downloads;c.main=&main;c.gs_hash=0;c.gs_bytes=0;
        c.phase=Check::Phase::First;
        return;
    }
    case Check::Phase::First: {
        if(&main!=c.main)throw std::runtime_error("Rerun check: the main thread's context moved between fight waits");
        c.first=note(rt,main);
        const auto start=std::chrono::steady_clock::now();
        c.save.restore(rt,main);
        c.restore_ms=millisecondsSince(start);
        c.gs_hash=0;c.gs_bytes=0;
        c.phase=Check::Phase::Second;
        return;
    }
    case Check::Phase::Second: {
        compare(rt,c.first,note(rt,main));
        c.phase=Check::Phase::Waiting;
        // The next check starts here: this wait is the next frame's boundary.
        if(c.done<c.count)fightWait(rt,main);
        return;
    }
    }
}

}
