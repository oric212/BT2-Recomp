#include "probe_state.h"
#include "ee/ee_runtime.h"
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

// BT2_IPU_TRACE (docs/plans/video/NATIVE_PICTURE_DECODE_PLAN.md, step 1): within a stretch of display flips, every
// guest call into the film library's code (0x316000 to 0x31C000 and 0x338000 to 0x339000) with its thread and
// arguments, and every IPU and IPU DMA register access with its value, in the order they happen. The spec:
// "<file>:<first flip>:<last flip>". Lines: "c <flip> <thread> <source> <target> <a0> <a1> <a2> <a3>",
// "r|w <address> <value>" and "d <command>" (a command that completed after waiting). Local evidence, not committed.
// Another guest-call hook installed before keeps running.
void installIpuTrace(EeRuntime& runtime,const std::string& spec) {
    const auto last=spec.rfind(':');
    const auto middle=last==std::string::npos||last==0?std::string::npos:spec.rfind(':',last-1);
    if(middle==std::string::npos||middle==1)throw std::runtime_error("BT2_IPU_TRACE is <file>:<first flip>:<last flip>");
    auto out=std::make_shared<std::ofstream>(spec.substr(0,middle));
    if(!*out)throw std::runtime_error("Cannot write the IPU trace "+spec.substr(0,middle));
    const auto first=static_cast<unsigned>(std::stoul(spec.substr(middle+1,last-middle-1)));
    const auto end=static_cast<unsigned>(std::stoul(spec.substr(last+1)));
    const auto inside=[&runtime,first,end]{return runtime.gs_display_flips>=first && runtime.gs_display_flips<=end;};
    auto previous=std::move(runtime.on_guest_call);
    runtime.on_guest_call=[&runtime,out,inside,previous](const R5900Context& context,std::uint32_t source,std::uint32_t target) {
        if(previous)previous(context,source,target);
        if(!inside() || !((target>=0x316000 && target<0x31C000) || (target>=0x338000 && target<0x339000)))return;
        *out<<std::hex<<"c "<<std::dec<<runtime.gs_display_flips<<' '<<runtime.current_thread_id<<std::hex<<' '<<source<<' '<<target;
        for(unsigned reg=4;reg<8;++reg)*out<<' '<<context.r[reg].low;
        *out<<'\n';
    };
    runtime.ipu.on_access=[out,inside](char kind,std::uint32_t address,std::uint32_t value) {
        if(!inside())return;
        *out<<std::hex<<kind<<' '<<address<<' '<<value<<'\n';
    };
}
