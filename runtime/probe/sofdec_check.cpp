#include "probe_state.h"
#include "ee/ee_runtime.h"
#include "ee/sofdec_picture.h"
#include <chrono>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// BT2_SOFDEC_CHECK=<file> (docs/plans/video/NATIVE_PICTURE_DECODE_PLAN.md): every call of the film library's picture
// decode (0x318FC8) runs twice from the same state, the native replacement first, then (the state restored) the
// generated function, whose results the run keeps. Compared: main RAM (but the 4 KB below the stack pointer, the
// callees' dead frames), the scratchpad, the IPU's and its DMA channels' registers, the scratchpad channels, and the
// registers a caller may read (v0, the saved registers, gp, sp, fp, ra, pc, SA). The file gets a line per picture
// that differs (its first ranges) and a summary per 100 pictures with both versions' time.
namespace {
EeRuntime* check_runtime=nullptr;
std::unique_ptr<std::ofstream> check_out;
unsigned pictures=0,differing=0;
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
    for(std::size_t at=0;at<a.size();) {
        if(a[at]==b[at] || (at>=skip_from && at<skip_to)) {++at;continue;}
        std::size_t end=at+1;
        while(end<a.size() && end-at<4096 && !(end>=skip_from && end<skip_to) && (a[end]!=b[end] || (end+1<a.size() && a[end+1]!=b[end+1])))++end;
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

void checkedPicture(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    auto& rt=*check_runtime;
    const auto generated=generatedSofdecPicture();
    if(ctx->pc!=0x318FC8u || rt.current_thread_id==1 || rt.on_watched_quadword || !rt.ipuContext()) {generated(rdram,ctx,base);return;}
    const std::vector<std::uint8_t> ram(rt.memory().begin(),rt.memory().end()),spr(rt.scratchpad().begin(),rt.scratchpad().end());
    const R5900Context entry=*ctx;
    const IpuDevice ipu=rt.ipu;const auto spr_dma=rt.scratchpad_dma;const auto transfers=rt.scratchpad_transfers;
    const auto started=std::chrono::steady_clock::now();
    nativeSofdecPicture(rdram,ctx,base);
    const auto middle=std::chrono::steady_clock::now();
    const R5900Context native=*ctx;
    const std::vector<std::uint8_t> native_ram(rt.memory().begin(),rt.memory().end()),native_spr(rt.scratchpad().begin(),rt.scratchpad().end());
    const auto native_registers=registerValues(rt);
    std::memcpy(rt.memory().data(),ram.data(),ram.size());std::memcpy(rt.scratchpad().data(),spr.data(),spr.size());
    *ctx=entry;rt.ipu=ipu;rt.scratchpad_dma=spr_dma;rt.scratchpad_transfers=transfers;
    const auto restored=std::chrono::steady_clock::now();
    generated(rdram,ctx,base);
    const auto ended=std::chrono::steady_clock::now();
    native_seconds+=std::chrono::duration<double>(middle-started).count();
    generated_seconds+=std::chrono::duration<double>(ended-restored).count();
    ++pictures;
    auto& out=*check_out;
    const std::uint32_t sp=static_cast<std::uint32_t>(entry.r[29].low)&0x01FFFFFF;
    std::ostringstream detail;
    unsigned count=ranges(detail,"ram",native_ram,rt.memory(),0,sp>=0x1000?sp-0x1000:0,sp);
    count+=ranges(detail,"spr",native_spr,rt.scratchpad(),0x70000000,1,0);
    const auto generated_registers=registerValues(rt);
    for(std::size_t i=0;i<generated_registers.size();++i)if(native_registers[i]!=generated_registers[i])
        {++count;detail<<"  register "<<std::hex<<registers[i]<<" native "<<native_registers[i]<<" generated "<<generated_registers[i]<<std::dec<<'\n';}
    for(const unsigned r:{2u,16u,17u,18u,19u,20u,21u,22u,23u,28u,29u,30u,31u})
        if(native.r[r].low!=ctx->r[r].low || (r!=2 && native.r[r].high!=ctx->r[r].high))
            {++count;detail<<"  r"<<r<<" native "<<std::hex<<native.r[r].low<<" generated "<<ctx->r[r].low<<std::dec<<'\n';}
    if(native.pc!=ctx->pc || native.sa!=ctx->sa)
        {++count;detail<<"  pc/sa native "<<std::hex<<native.pc<<'/'<<native.sa<<" generated "<<ctx->pc<<'/'<<ctx->sa<<std::dec<<'\n';}
    if(count) {
        ++differing;
        out<<"picture "<<pictures<<" flip "<<rt.gs_display_flips<<": "<<count<<" differences\n"<<detail.str();
    }
    if(pictures%100==0)
        out<<"pictures "<<pictures<<", differing "<<differing<<", native "<<native_seconds*1000/pictures<<" ms a picture, generated "
           <<generated_seconds*1000/pictures<<" ms\n";
    out<<std::flush;
}
}

void installSofdecCheck(EeRuntime& runtime,const std::string& file) {
    if(!generatedSofdecPicture())throw std::runtime_error("BT2_SOFDEC_CHECK: the native picture decode is not installed");
    check_out=std::make_unique<std::ofstream>(file);
    if(!*check_out)throw std::runtime_error("Cannot write "+file);
    check_runtime=&runtime;
    runtime.replaceFunction(0x318FC8u,checkedPicture);
}
