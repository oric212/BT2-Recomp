#include "ee/native_functions.h"
#include "ee/ee_runtime.h"
#include "ee/ps2_runtime_macros.h"
#include "ee/sofdec_picture.h"
#include "ee/start_code_scan.h"
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
// The C library's memcpy in the main executable.
constexpr std::uint32_t memcpy_address=0x32512C,memcpy_size=0xB0;
constexpr std::uint64_t memcpy_hash=0xFCB403FF6C9A6111;
NativeFunction generated_memcpy=nullptr;
std::vector<NativeReplacement> installed_replacements;

std::uint64_t s32(std::uint32_t value) {return static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(value)));}

// memcpy(a0 destination, a1 source, a2 count), returning the destination. With both addresses 16-byte
// aligned and 32 bytes or more it copies rounds of two quadwords while 32 remain, then doublewords while 8
// remain; then (and otherwise for everything) bytes. Each chunk is read before it is written, as the
// generated loops do, so an overlapping copy gives the same bytes. Each loop's back-edge is one checkpoint.
// The registers end as the loops leave them: v0 and t0 the destination, a0 and a2 -1, a1 and v1 past the
// ends, a3 past the doublewords on the aligned path; lq loads all 128 bits, so v1 and v0 keep the upper
// halves of the last round's two quadwords.
void nativeMemcpy(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    auto& rt=*static_cast<EeRuntime*>(base);
    const auto destination=GPR_U32(ctx,4),source=GPR_U32(ctx,5),count=GPR_U32(ctx,6);
    const bool aligned=count>=32 && !((destination|source)&15);
    const std::uint32_t rounds=aligned?count/32:0,doublewords=aligned?count%32/8:0,bytes=aligned?count%8:count;
    const std::uint64_t checkpoints=(rounds?rounds-1:0)+(doublewords?doublewords-1:0)+(bytes?bytes-1:0);
    // The fast path: main RAM addresses (directly or through the uncached alias at 0x20000000, plain RAM here:
    // ee_runtime.h), no watched quadword, and the checkpoints without effect.
    const auto physical=[&](std::uint32_t address,bool& alias)->std::int64_t {
        alias=address>=0x20000000u && address<0x22000000u;
        const std::uint32_t offset=alias?address-0x20000000u:address;
        return std::uint64_t(offset)+count<=EeRuntime::ram_size?std::int64_t(offset):-1;
    };
    bool destination_alias=false,source_alias=false;
    const auto to=physical(destination,destination_alias),from=physical(source,source_alias);
    if(ctx->pc!=memcpy_address || rdram!=rt.memory().data() || to<0 || from<0 || rt.on_watched_quadword
            || !rt.takeCheckpoints(checkpoints)) {
        generated_memcpy(rdram,ctx,base);return;
    }
    const auto target=std::uint32_t(to),origin=std::uint32_t(from);
    const bool overlapping=target<origin+count && origin<target+count;
    if(!overlapping)std::memcpy(rdram+target,rdram+origin,count);
    else {
        std::uint32_t at=0;
        const auto chunk=[&](unsigned size){std::uint8_t data[16];std::memcpy(data,rdram+origin+at,size);std::memcpy(rdram+target+at,data,size);at+=size;};
        for(std::uint32_t n=0;n<rounds;++n){chunk(16);chunk(16);}
        for(std::uint32_t n=0;n<doublewords;++n)chunk(8);
        for(std::uint32_t n=0;n<bytes;++n)chunk(1);
    }
    // The alias's access counts, as the loads and stores through it count them.
    const unsigned aliased=unsigned(destination_alias)+unsigned(source_alias);
    rt.uncached_wide_accesses+=aliased*(2*rounds+doublewords);rt.uncached_byte_accesses+=aliased*bytes;
    rt.quadword_writes+=2ull*rounds;rt.doubleword_writes+=doublewords;rt.byte_writes+=bytes;
    const auto original_destination=ctx->r[4].low,original_a1=ctx->r[5].low;
    if(aligned) {
        // The last round's quadwords as copied (the destination holds them now).
        std::uint64_t high1,high0;const auto copied=target+(rounds-1)*32;std::memcpy(&high1,rdram+copied+8,8);std::memcpy(&high0,rdram+copied+24,8);
        ctx->r[3].high=high1;ctx->r[2].high=high0;
        ctx->r[7].low=s32(destination+rounds*32+doublewords*8);
    }
    ctx->r[3].low=aligned || bytes?s32(destination+count):original_destination;
    ctx->r[5].low=count?s32(source+count):original_a1;
    ctx->r[4].low=~0ull;ctx->r[6].low=~0ull;
    ctx->r[2].low=original_destination;ctx->r[8].low=original_destination;
    ctx->pc=GPR_U32(ctx,31);
}
}

std::uint64_t nativeCodeHash(std::span<const std::uint8_t> code) {
    std::uint64_t hash=0xCBF29CE484222325ull;
    for(const auto byte:code)hash=(hash^byte)*0x100000001B3ull;
    return hash;
}

std::uint32_t installNativeMemcpyForTest(EeRuntime& runtime) {
    generated_memcpy=runtime.replaceFunction(memcpy_address,nativeMemcpy);
    return memcpy_address;
}

std::span<const NativeReplacement> nativeReplacements() {return installed_replacements;}

unsigned registerNativeFunctions(EeRuntime& runtime) {
    const auto ram=runtime.memory();
    installed_replacements.clear();
    const auto install=[&](std::uint32_t address,NativeFunction native,NativeFunction generated,std::uint32_t dead,std::uint32_t dead_upper,bool hi_lo_dead)
        {installed_replacements.push_back({address,native,generated,dead,dead_upper,hi_lo_dead});};
    if(ram.size()>=memcpy_address+memcpy_size && nativeCodeHash(ram.subspan(memcpy_address,memcpy_size))==memcpy_hash) {
        generated_memcpy=runtime.replaceFunction(memcpy_address,nativeMemcpy);
        install(memcpy_address,nativeMemcpy,generated_memcpy,0,0,false);
    }
    // The film library's start-code scan and picture decode; BT2_NO_NATIVE_SOFDEC keeps the generated ones (a measurement).
    if(!std::getenv("BT2_NO_NATIVE_SOFDEC")) {
        if(startCodeScanCodeMatches(runtime))install(0x2DCFE8,nativeStartCodeScan,installNativeStartCodeScan(runtime),0,0,false);
        if(sofdecPictureCodeMatches(runtime))
            install(0x318FC8,nativeSofdecPicture,installNativeSofdecPicture(runtime),sofdec_picture_dead_registers,1u<<2,true);
    }
    return static_cast<unsigned>(installed_replacements.size());
}
