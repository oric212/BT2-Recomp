#include "probe_state.h"
#include "ee/ee_runtime.h"
#include <cstring>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

// BT2_SOFDEC_DIFF (docs/plans/video/NATIVE_PICTURE_DECODE_PLAN.md, step 1): what one call of the film library's
// picture decode (0x318FC8) changes. The function is wrapped: main RAM, the scratchpad, the registers and the IPU's
// registers are taken at its entry and compared at its return, for the first N calls. The spec: "<file>:<N>". Each
// call writes its thread, its arguments, the stack pointer, the changed registers, the IPU registers before and after,
// and the changed ranges of RAM and the scratchpad (gaps under 64 bytes joined). Local evidence, not committed.
namespace {
EeRuntime* diff_runtime=nullptr;
PS2Runtime::RecompiledFunction generated_picture=nullptr;
std::unique_ptr<std::ofstream> diff_out;
unsigned diff_left=0,diff_calls=0;

void ranges(std::ostream& out,const char* name,std::span<const std::uint8_t> before,std::span<const std::uint8_t> after,std::uint32_t base) {
    std::size_t changed=0;
    for(std::size_t at=0;at<before.size();) {
        if(before[at]==after[at]) {++at;continue;}
        std::size_t end=at+1,gap=0;
        for(std::size_t k=end;k<before.size() && gap<64;++k) {if(before[k]!=after[k]) {end=k+1;gap=0;} else ++gap;}
        std::size_t differing=0;for(std::size_t k=at;k<end;++k)differing+=before[k]!=after[k];
        changed+=differing;
        out<<"  "<<name<<' '<<std::hex<<base+at<<'-'<<base+end<<std::dec<<" ("<<end-at<<" bytes, "<<differing<<" changed)\n";
        at=end;
    }
    out<<"  "<<name<<" changed bytes: "<<changed<<'\n';
}

std::vector<std::uint32_t> ipuRegisters(EeRuntime& rt) {
    static constexpr std::uint32_t addresses[]{0x10002000,0x10002004,0x10002010,0x10002020,0x10002030,0x10002034,
        0x1000B000,0x1000B010,0x1000B020,0x1000B400,0x1000B410,0x1000B420,0x1000B430};
    std::vector<std::uint32_t> values;
    for(const auto a:addresses)values.push_back(rt.ipu.read32(a).value_or(0xDEADBEEF));
    return values;
}

void wrappedPicture(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    if(!diff_left || ctx->pc!=0x318FC8u) {generated_picture(rdram,ctx,base);return;}
    auto& rt=*diff_runtime;
    const std::vector<std::uint8_t> ram(rt.memory().begin(),rt.memory().end()),spr(rt.scratchpad().begin(),rt.scratchpad().end());
    const R5900Context entry=*ctx;
    const auto ipu_before=ipuRegisters(rt);
    const unsigned thread=rt.current_thread_id;
    generated_picture(rdram,ctx,base);
    --diff_left;
    auto& out=*diff_out;
    out<<std::hex<<"call "<<std::dec<<++diff_calls<<" flip "<<rt.gs_display_flips<<" thread "<<thread<<std::hex
       <<" a0 "<<entry.r[4].low<<" a1 "<<entry.r[5].low<<" sp "<<entry.r[29].low<<" ra "<<entry.r[31].low<<" -> pc "<<ctx->pc<<'\n';
    out<<"  registers changed:";
    for(unsigned r=1;r<32;++r)if(entry.r[r].low!=ctx->r[r].low || entry.r[r].high!=ctx->r[r].high)
        out<<" r"<<std::dec<<r<<std::hex<<'='<<ctx->r[r].high<<':'<<ctx->r[r].low;
    out<<"\n  ipu before:";for(const auto v:ipu_before)out<<' '<<v;
    out<<"\n  ipu after: ";for(const auto v:ipuRegisters(rt))out<<' '<<v;
    out<<'\n';
    ranges(out,"ram",ram,rt.memory(),0);
    ranges(out,"spr",spr,rt.scratchpad(),0x70000000);
    out<<std::flush;
}
}

void installSofdecDiff(EeRuntime& runtime,const std::string& spec) {
    const auto colon=spec.rfind(':');
    if(colon==std::string::npos || colon<2)throw std::runtime_error("BT2_SOFDEC_DIFF is <file>:<calls>");
    diff_out=std::make_unique<std::ofstream>(spec.substr(0,colon));
    if(!*diff_out)throw std::runtime_error("Cannot write "+spec.substr(0,colon));
    diff_left=static_cast<unsigned>(std::stoul(spec.substr(colon+1)));
    diff_runtime=&runtime;
    generated_picture=runtime.replaceFunction(0x318FC8u,wrappedPicture);
}
