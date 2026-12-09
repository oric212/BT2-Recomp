#include "ee/start_code_scan.h"
#include "ee/ee_runtime.h"
#include <cstring>

// The scan (0x2DCFE8) walks the bytes with a state for the zeros seen: 0 none, 1 one zero, 2 two or more, 3 after
// 00 00 01. In state 3 the byte just read ends a start code: the classifier (0x2DCE50) maps the four bytes to a kind
// bit (0x100: 4, 0x101: 3, 0x102 to 0x1AF: 1, 0x1B2: 0x20, 0x1B3: 0x40, 0x1B5: 0x10, 0x1B7: 0x80, 0x1B8: 8, others 0);
// a kind in the mask returns the code's address, otherwise the state goes back to 0 (that byte not looked at again).
// Each taken loop back-edge is one checkpoint. Main's thread, other memory than main RAM, a watched quadword or
// checkpoints that would stop the run take the generated function.
namespace {
constexpr std::uint32_t scan_address=0x2DCFE8,classify_address=0x2DCE50;
constexpr std::uint32_t scan_end=0x2DD0F0,classify_end=0x2DCEE4;
constexpr std::uint64_t scan_hash=0x0A49BFD441EEEDD4ull,classify_hash=0x53FFD5E6C1C966E8ull;
NativeFunction generated_scan=nullptr;

std::uint64_t extend(std::uint32_t value) {return static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(value)));}

// 0x2DCE50's result (it also leaves a3 the code, a2 0x100, t0 the kind, a1 the fourth byte).
std::uint32_t classify(std::uint32_t code) {
    switch(code) {
    case 0x100: return 4;
    case 0x101: return 3;
    case 0x1B2: return 0x20;
    case 0x1B3: return 0x40;
    case 0x1B5: return 0x10;
    case 0x1B7: return 0x80;
    case 0x1B8: return 8;
    default: return code-0x102u<0xAEu?1u:0u;
    }
}
}

bool startCodeScanCodeMatches(EeRuntime& runtime) {
    const auto ram=runtime.memory();
    if(ram.size()<scan_end)return false;
    return nativeCodeHash(ram.subspan(scan_address,scan_end-scan_address))==scan_hash
        && nativeCodeHash(ram.subspan(classify_address,classify_end-classify_address))==classify_hash;
}

NativeFunction installNativeStartCodeScan(EeRuntime& runtime) {
    generated_scan=runtime.replaceFunction(scan_address,nativeStartCodeScan);
    return generated_scan;
}

void nativeStartCodeScan(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    auto& rt=*static_cast<EeRuntime*>(base);
    auto& r=ctx->r;
    const std::uint64_t start=r[4].low,mask=r[6].low;
    const std::uint64_t end=extend(static_cast<std::uint32_t>(r[4].low)+static_cast<std::uint32_t>(r[5].low)); // addu
    const std::uint32_t sp=static_cast<std::uint32_t>(r[29].low);
    // The bytes [start, end) and the stack frame, in main RAM (directly or through the uncached alias).
    const auto physical=[&](std::uint64_t address,std::uint64_t size,bool& alias)->std::int64_t {
        if(address>0xFFFFFFFFull)return -1;
        alias=address>=0x20000000u && address<0x22000000u;
        const std::uint64_t offset=alias?address-0x20000000u:address;
        return offset+size<=EeRuntime::ram_size?std::int64_t(offset):-1;
    };
    bool alias=false,stack_alias=false;
    const std::uint64_t length=start<end?end-start:0;
    const auto bytes=physical(start,length,alias),frame=physical(sp-0x40u,0x40,stack_alias);
    if(ctx->pc!=scan_address || rdram!=rt.memory().data() || rt.current_thread_id==1 || start!=extend(std::uint32_t(start))
            || start>=0x80000000u || bytes<0 || frame<0 || stack_alias
            || (sp&7) || rt.on_watched_quadword) {
        generated_scan(rdram,ctx,base);return;
    }
    const std::uint8_t* data=rdram+bytes;
    // The walk, with the registers the guest code would leave.
    std::uint64_t v0=0,v1=0,back_edges=0;
    std::uint64_t a0=r[4].low,a1=r[5].low,a2=r[6].low,a3=r[7].low,t0=r[8].low,calls=0,at=0;
    while(at<length) {
        if(v1==0) {
            // State 0 stays until a zero byte: each byte before it is one more back-edge.
            const void* zero=std::memchr(data+at,0,static_cast<std::size_t>(length-at));
            const std::uint64_t next=zero?static_cast<std::uint64_t>(static_cast<const std::uint8_t*>(zero)-data):length;
            back_edges+=next-at;
            if(next==length) {--back_edges;at=length;break;} // The last byte read ends the loop: no back-edge after it.
            at=next;
        }
        const auto byte=static_cast<std::int8_t>(data[at]);++at;
        const std::uint64_t position=start+at; // s1 after its increment.
        if(v1==3) {
            const std::uint64_t code_at=extend(static_cast<std::uint32_t>(position)-4u);
            const std::uint8_t* code_bytes=data+(code_at-start);
            const std::uint32_t code=(std::uint32_t(code_bytes[0])<<24)|(std::uint32_t(code_bytes[1])<<16)
                |(std::uint32_t(code_bytes[2])<<8)|code_bytes[3];
            const std::uint32_t kind=classify(code);
            ++calls;
            a0=code_at;a1=code_bytes[3];a2=0x100;a3=code;t0=kind;
            v1=mask&kind;
            if(v1) {v0=code_at;goto done;}
            v1=0;
        } else if(v1==0) {if(byte==0)v1=1;}
        else if(v1==1) v1=byte?0:2;
        else /* 2 */ {if(byte==1)v1=3;else if(byte)v1=0;}
        if(at<length)++back_edges;
    }
    v0=0;
done:
    if(!rt.takeCheckpoints(back_edges)) {generated_scan(rdram,ctx,base);return;}
    // The frame's stores (entry values: each is saved before the register changes).
    std::uint8_t* stack=rdram+frame;
    const auto save=[&](unsigned offset,unsigned reg){std::memcpy(stack+offset,&r[reg].low,8);};
    save(0x00,16);save(0x08,17);save(0x10,18);save(0x18,19);save(0x20,20);save(0x28,21);save(0x30,22);save(0x38,31);
    rt.doubleword_writes+=8;
    if(alias)rt.uncached_byte_accesses+=static_cast<unsigned>(at+4*calls);
    r[2].low=v0;r[3].low=v1;
    r[4].low=a0;r[5].low=a1;r[6].low=a2;r[7].low=a3;r[8].low=t0;
    ctx->pc=static_cast<std::uint32_t>(r[31].low);
}
