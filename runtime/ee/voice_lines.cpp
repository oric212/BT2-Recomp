#include "ee/voice_lines.h"
#include "ee/ee_runtime.h"
#include "ee/native_functions.h"
#include <cstring>

namespace {
// Plays a fighter's line: the slot in a0, the fighter in a1, the line in a2, the volume and pan in a3 and t0. The
// language is bit 0 of the word at +0x1008 of the record at 0x387F2C (set: English).
constexpr std::uint32_t play_address=0x101608,play_size=0xF8;
constexpr std::uint64_t play_hash=0x9D6679FB4993C00Dull;
constexpr std::uint32_t settings_pointer=0x387F2C,settings_language=0x1008;
constexpr std::uint32_t fighter_shifted=2,first_shifted=30,last_shifted=37,shift=2; // Super Saiyan 2 Goku's win lines.

PS2Runtime::RecompiledFunction generated_play=nullptr;

std::uint32_t word(std::span<const std::uint8_t> ram,std::uint32_t address) {
    address&=0x1FFFFFF;
    if(std::uint64_t(address)+4>ram.size())return 0;
    std::uint32_t value;std::memcpy(&value,ram.data()+address,4);return value;
}

void play(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    // A resumed call (a thread switch inside the function) keeps the line it was entered with.
    if(ctx->pc==play_address) {
        const auto ram=static_cast<EeRuntime*>(base)->memory();
        const bool english=word(ram,word(ram,settings_pointer)+settings_language)&1;
        const auto line=std::uint32_t(ctx->r[6].low),wanted=voice_lines::file(std::uint32_t(ctx->r[5].low),line,english);
        if(wanted!=line)ctx->r[6].low=wanted;
    }
    generated_play(rdram,ctx,base);
}
}

namespace voice_lines {
std::uint32_t file(std::uint32_t fighter,std::uint32_t line,bool english) {
    return english && fighter==fighter_shifted && line>=first_shifted && line<=last_shifted?line-shift:line;
}

bool install(EeRuntime& runtime) {
    const auto ram=runtime.memory();
    if(ram.size()<play_address+play_size || nativeCodeHash(ram.subspan(play_address,play_size))!=play_hash)return false;
    generated_play=runtime.replaceFunction(play_address,play);
    return true;
}
}
