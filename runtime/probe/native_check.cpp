#include "probe_state.h"
#include "ee/ee_runtime.h"
#include "ee/native_functions.h"
#include <chrono>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// BT2_NATIVE_CHECK=<file>:<hex address>[:<calls>[:<first flip>]] (native_functions.h): calls of one replaced game
// function run twice from the same state, the native replacement first, then (the state restored) the generated
// function, whose results the run keeps. From the first flip on (default 0), for that many calls (default 1,000;
// each copies main RAM three times). Compared: main RAM but the 4 KB below the stack pointer (the callees' dead
// frames), the scratchpad, the IPU's and the DMA channels' registers, all GPRs (128 bits) but those the replacement
// declares dead, HI, LO, HI1 and LO1 (unless declared dead), pc and SA. The file gets a line per call that differs (its first ranges) and, every 100
// calls, the count and both versions' time.
namespace {
EeRuntime* check_runtime=nullptr;
NativeReplacement checked{};
std::unique_ptr<std::ofstream> check_out;
unsigned calls=0,differing=0,call_limit=1000,first_flip=0;
double native_seconds=0,generated_seconds=0;

constexpr std::uint32_t registers[]{0x10002000,0x10002004,0x10002010,0x10002020,0x10002030,0x10002034,
    0x1000B000,0x1000B010,0x1000B020,0x1000B400,0x1000B410,0x1000B420,0x1000B430,
    0x1000D400,0x1000D410,0x1000D420,0x1000D430,0x1000D480};

std::vector<std::uint32_t> registerValues(EeRuntime& rt) {
    std::vector<std::uint32_t> values;
    for(const auto a:registers) {std::uint32_t v=0xDEADBEEF;rt.ipuRead(a,v);values.push_back(v);}
    return values;
}

unsigned ranges(std::ostream& out,const char* name,std::span<const std::uint8_t> a,std::span<const std::uint8_t> b,
                std::uint32_t base,std::uint32_t skip_from,std::uint32_t skip_to) {
    unsigned shown=0,count=0;
    const auto skipped=[&](std::size_t at){return at>=skip_from && at<skip_to;};
    for(std::size_t at=0;at<a.size();) {
        if(a[at]==b[at] || skipped(at)) {++at;continue;}
        std::size_t end=at+1;
        while(end<a.size() && end-at<4096 && !skipped(end) && (a[end]!=b[end] || (end+1<a.size() && a[end+1]!=b[end+1])))++end;
        ++count;
        if(shown<6) {
            out<<"  "<<name<<' '<<std::hex<<base+at<<'-'<<base+end<<" native";
            for(std::size_t k=at;k<end && k<at+16;++k)out<<' '<<unsigned(a[k]);
            out<<" generated";
            for(std::size_t k=at;k<end && k<at+16;++k)out<<' '<<unsigned(b[k]);
            out<<std::dec<<'\n';++shown;
        }
        at=end;
    }
    return count;
}

void checkedCall(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    auto& rt=*check_runtime;
    if(ctx->pc!=checked.address || rt.on_watched_quadword || rt.gs_display_flips<first_flip || calls>=call_limit)
        {checked.native(rdram,ctx,base);return;}
    const std::vector<std::uint8_t> ram(rt.memory().begin(),rt.memory().end()),spr(rt.scratchpad().begin(),rt.scratchpad().end());
    const R5900Context entry=*ctx;
    const IpuDevice ipu=rt.ipu;const auto spr_dma=rt.scratchpad_dma;const auto transfers=rt.scratchpad_transfers;
    const auto started=std::chrono::steady_clock::now();
    checked.native(rdram,ctx,base);
    const auto middle=std::chrono::steady_clock::now();
    const R5900Context native=*ctx;
    const std::vector<std::uint8_t> native_ram(rt.memory().begin(),rt.memory().end()),native_spr(rt.scratchpad().begin(),rt.scratchpad().end());
    const auto native_registers=registerValues(rt);
    std::memcpy(rt.memory().data(),ram.data(),ram.size());std::memcpy(rt.scratchpad().data(),spr.data(),spr.size());
    *ctx=entry;rt.ipu=ipu;rt.scratchpad_dma=spr_dma;rt.scratchpad_transfers=transfers;
    const auto restored=std::chrono::steady_clock::now();
    checked.generated(rdram,ctx,base);
    const auto ended=std::chrono::steady_clock::now();
    native_seconds+=std::chrono::duration<double>(middle-started).count();
    generated_seconds+=std::chrono::duration<double>(ended-restored).count();
    ++calls;
    auto& out=*check_out;
    const std::uint32_t sp=static_cast<std::uint32_t>(entry.r[29].low)&0x01FFFFFF;
    std::ostringstream detail;
    unsigned count=ranges(detail,"ram",native_ram,rt.memory(),0,sp>=0x1000?sp-0x1000:0,sp);
    count+=ranges(detail,"spr",native_spr,rt.scratchpad(),0x70000000,1,0);
    const auto generated_registers=registerValues(rt);
    for(std::size_t i=0;i<generated_registers.size();++i)if(native_registers[i]!=generated_registers[i])
        {++count;detail<<"  register "<<std::hex<<registers[i]<<" native "<<native_registers[i]<<" generated "<<generated_registers[i]<<std::dec<<'\n';}
    for(unsigned r=0;r<32;++r)
        if(!(checked.dead_registers>>r&1) && (native.r[r].low!=ctx->r[r].low
                || (!(checked.dead_upper_halves>>r&1) && native.r[r].high!=ctx->r[r].high)))
            {++count;detail<<"  r"<<r<<" native "<<std::hex<<native.r[r].high<<':'<<native.r[r].low<<" generated "<<ctx->r[r].high<<':'<<ctx->r[r].low<<std::dec<<'\n';}
    if(native.pc!=ctx->pc || native.sa!=ctx->sa)
        {++count;detail<<"  pc/sa native "<<std::hex<<native.pc<<'/'<<native.sa<<" generated "<<ctx->pc<<'/'<<ctx->sa<<std::dec<<'\n';}
    if(!checked.hi_lo_dead && (native.hi!=ctx->hi || native.lo!=ctx->lo || native.hi1!=ctx->hi1 || native.lo1!=ctx->lo1))
        {++count;detail<<"  hi/lo/hi1/lo1 native "<<std::hex<<native.hi<<'/'<<native.lo<<'/'<<native.hi1<<'/'<<native.lo1<<" generated "
            <<ctx->hi<<'/'<<ctx->lo<<'/'<<ctx->hi1<<'/'<<ctx->lo1<<std::dec<<'\n';}
    if(count) {
        ++differing;
        out<<"call "<<calls<<" flip "<<rt.gs_display_flips<<" thread "<<rt.current_thread_id<<": "<<count<<" differences\n"<<detail.str();
    }
    if(calls%100==0 || calls==call_limit)
        out<<"calls "<<calls<<", differing "<<differing<<", native "<<native_seconds*1e6/calls<<" us a call, generated "
           <<generated_seconds*1e6/calls<<" us\n";
    out<<std::flush;
}
}

void installNativeCheck(EeRuntime& runtime,const std::string& spec) {
    std::istringstream parts(spec);std::string file,address,limit,flip;
    std::getline(parts,file,':');
    // A drive letter: the path's first part.
    if(file.size()==1 && spec.size()>2 && spec[1]==':') {std::string rest;std::getline(parts,rest,':');file+=":"+rest;}
    std::getline(parts,address,':');std::getline(parts,limit,':');std::getline(parts,flip,':');
    if(address.empty())throw std::runtime_error("BT2_NATIVE_CHECK: expected <file>:<hex address>[:<calls>[:<first flip>]]");
    const auto wanted=static_cast<std::uint32_t>(std::stoul(address,nullptr,16));
    if(!limit.empty())call_limit=static_cast<unsigned>(std::stoul(limit));
    if(!flip.empty())first_flip=static_cast<unsigned>(std::stoul(flip));
    bool found=false;
    for(const auto& replacement:nativeReplacements())if(replacement.address==wanted) {checked=replacement;found=true;}
    if(!found)throw std::runtime_error("BT2_NATIVE_CHECK: no native replacement installed at "+address);
    check_out=std::make_unique<std::ofstream>(file);
    if(!*check_out)throw std::runtime_error("Cannot write "+file);
    check_runtime=&runtime;
    runtime.replaceFunction(wanted,checkedCall);
}
