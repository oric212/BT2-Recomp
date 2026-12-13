#include "ee/hud_widescreen.h"
#include "ee/ee_runtime.h"
#include "ee/native_functions.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
// The record's transform and the copy rectangle's reader (main executable), found 2026-12-13 by watching the stores
// to a HUD vertex and to the radar copy's packet.
constexpr std::uint32_t transform_address=0x113620,transform_size=0x140;
constexpr std::uint64_t transform_hash=0x89B18A7F13E8BD18;
constexpr std::uint32_t copy_address=0x113510,copy_size=0x18;
constexpr std::uint64_t copy_hash=0xE3A7D3E6027189B3;
constexpr std::uint32_t record_size=0x60,vertices=0x20;

PS2Runtime::RecompiledFunction generated_transform=nullptr,generated_copy=nullptr;
float hud_scale=1.0f;
hud_widescreen::Counts placed;

std::int32_t read32(std::span<const std::uint8_t> data,std::size_t at) {std::int32_t v;std::memcpy(&v,data.data()+at,4);return v;}
void write32(std::span<std::uint8_t> data,std::size_t at,std::int32_t v) {std::memcpy(data.data()+at,&v,4);}
std::int16_t read16(std::span<const std::uint8_t> data,std::size_t at) {std::int16_t v;std::memcpy(&v,data.data()+at,2);return v;}
void write16(std::span<std::uint8_t> data,std::size_t at,std::int16_t v) {std::memcpy(data.data()+at,&v,2);}

std::span<std::uint8_t> guest(EeRuntime& rt,std::uint32_t address,std::size_t size) {
    const auto ram=rt.memory();
    address&=0x1FFFFFF;
    if(std::uint64_t(address)+size>ram.size())return {};
    return ram.subspan(address,size);
}

void transform(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    auto& rt=*static_cast<EeRuntime*>(base);
    const std::uint32_t record=ctx->r[4].low;
    generated_transform(rdram,ctx,base);
    if(!rt.fight_step)return;
    if(const auto data=guest(rt,record,record_size);!data.empty()) {
        hud_widescreen::placeRecord(data,hud_scale);++placed.records;}
}

void copyRectangle(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    auto& rt=*static_cast<EeRuntime*>(base);
    const std::uint32_t rectangle=ctx->r[4].low;
    generated_copy(rdram,ctx,base);
    if(!rt.fight_step)return;
    if(const auto data=guest(rt,rectangle,8);!data.empty()) {hud_widescreen::placeCopy(data,hud_scale);++placed.copies;}
}
}

namespace hud_widescreen {
int side(std::uint32_t flags,int left,int right) {
    // A piece may reach `slack` pixels past the middle and stay its half's: a hit shakes the HUD by up to 2 pixels,
    // and the 1P health bar's layer (0 to 256) then reached 257 or 258 and was squeezed about the middle for those
    // frames (the user: the health bar warped when hit; measured at record 0x199A770, 2026-12-14).
    const int middle=int(frame_width/2),slack=8;
    if(flags&flag_right || left>=middle-slack)return 2;
    if(right<=middle+slack || flags&flag_mask)return 0;
    return 1;
}

int squeeze(int x,int side,float scale) {
    const double anchor=(1+side)*double(frame_width)/4;
    return int(std::lround(anchor+(x-anchor)*double(scale)));
}

void placeRecord(std::span<std::uint8_t> record,float scale) {
    if(record.size()<record_size || scale>=1.0f)return;
    int left=read32(record,vertices),right=left;
    for(unsigned k=1;k<4;++k) {const int x=read32(record,vertices+16*k);left=std::min(left,x);right=std::max(right,x);}
    if(right-left>=int(frame_width*9/10))return; // Full-screen pieces (fades) as drawn.
    const int s=side(std::uint32_t(read32(record,0)),left,right);
    for(unsigned k=0;k<4;++k)write32(record,vertices+16*k,squeeze(read32(record,vertices+16*k),s,scale));
}

void placeCopy(std::span<std::uint8_t> rectangle,float scale) {
    if(rectangle.size()<8 || scale>=1.0f)return;
    const int left=read16(rectangle,0),right=read16(rectangle,4);
    const int s=side(0,left,right);
    write16(rectangle,0,std::int16_t(squeeze(left,s,scale)));write16(rectangle,4,std::int16_t(squeeze(right,s,scale)));
}

bool install(EeRuntime& runtime,float scale) {
    const auto ram=runtime.memory();
    if(ram.size()<transform_address+transform_size || nativeCodeHash(ram.subspan(transform_address,transform_size))!=transform_hash
       || nativeCodeHash(ram.subspan(copy_address,copy_size))!=copy_hash)return false;
    hud_scale=scale;placed={};
    generated_transform=runtime.replaceFunction(transform_address,transform);
    generated_copy=runtime.replaceFunction(copy_address,copyRectangle);
    return true;
}

Counts counts() {return placed;}
}
