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
// The writer of one text's sprites (a0: where the packet's end is kept, a1: the text), found 2026-12-21 from a super
// attack's name (its slot at 0x8C6240, drawn by 0x2A0818).
constexpr std::uint32_t text_address=0x2A16F8,text_size=0x200;
constexpr std::uint64_t text_hash=0x85768E1761648F9Full;
constexpr std::uint32_t record_size=0x60,vertices=0x20;
constexpr std::size_t sprite_size=48,sprite_first=24,sprite_second=40; // TEX0, RGBAQ, UV, XYZ2, UV, XYZ2.
constexpr int origin=1792*16; // The frame's left edge in the GS's coordinates (1/16 pixel).

PS2Runtime::RecompiledFunction generated_transform=nullptr,generated_copy=nullptr,generated_text=nullptr;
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

namespace {
void text(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    auto& rt=*static_cast<EeRuntime*>(base);
    const std::uint32_t end_pointer=ctx->r[4].low;
    const auto end=[&]() -> std::uint32_t {const auto at=guest(rt,end_pointer,4);return at.empty()?0:std::uint32_t(read32(at,0));};
    const std::uint32_t from=end();
    generated_text(rdram,ctx,base);
    const std::uint32_t to=end();
    if(!rt.fight_step || from>>28==7 || to<=from)return; // Not a packet in the scratchpad.
    if(const auto data=guest(rt,from,to-from);!data.empty()) {hud_widescreen::placeText(data,hud_scale);++placed.texts;}
}
}

namespace hud_widescreen {
int side(std::uint32_t flags,int left,int right) {
    // A piece may reach `slack` pixels past the middle and stay its half's: a hit shakes the HUD by up to 2 pixels,
    // and the 1P health bar's layer (0 to 256) then reached 257 or 258 and was squeezed about the middle for those
    // frames (the user: the health bar warped when hit; measured at record 0x199A770, 2026-12-14).
    const int middle=int(frame_width/2),slack=8;
    // The clock of a fight with a time limit: its frame (224 to 288) crosses the middle, but its digits are pieces of
    // their own (233 to 265 and 248 to 280), and the second one went with the right half, out of the frame (the user,
    // 2026-12-21). No other piece lies inside the frame's place (the CPU fight with a limit, 493 frames).
    constexpr int clock_half=32;
    if(!(flags&(flag_right|flag_mask)) && left>=middle-clock_half-slack && right<=middle+clock_half+slack)return 1;
    if(flags&flag_right || left>=middle-slack)return 2;
    if(right<=middle+slack || flags&flag_mask)return 0;
    return 1;
}

int squeeze(int x,int side,float scale) {
    const double anchor=side*double(frame_width)/2;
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

void placeText(std::span<std::uint8_t> sprites,float scale) {
    if(sprites.empty() || sprites.size()%sprite_size || scale>=1.0f)return;
    const auto x=[&](std::size_t at) {std::uint16_t v;std::memcpy(&v,sprites.data()+at,2);return int(v)-origin;};
    int left=x(sprite_first),right=left;
    for(std::size_t at=0;at<sprites.size();at+=sprite_size)
        for(const auto corner:{sprite_first,sprite_second}) {left=std::min(left,x(at+corner));right=std::max(right,x(at+corner));}
    if(right-left>=int(frame_width*9/10)*16)return;
    const double anchor=side(0,left/16,(right+15)/16)*double(frame_width)*8; // 1/16 pixel.
    for(std::size_t at=0;at<sprites.size();at+=sprite_size)
        for(const auto corner:{sprite_first,sprite_second}) {
            const auto v=std::uint16_t(std::lround(anchor+(x(at+corner)-anchor)*double(scale))+origin);
            std::memcpy(sprites.data()+at+corner,&v,2);
        }
}

bool install(EeRuntime& runtime,float scale) {
    const auto ram=runtime.memory();
    if(ram.size()<transform_address+transform_size || nativeCodeHash(ram.subspan(transform_address,transform_size))!=transform_hash
       || nativeCodeHash(ram.subspan(copy_address,copy_size))!=copy_hash
       || ram.size()<text_address+text_size || nativeCodeHash(ram.subspan(text_address,text_size))!=text_hash)return false;
    hud_scale=scale;placed={};
    generated_transform=runtime.replaceFunction(transform_address,transform);
    generated_copy=runtime.replaceFunction(copy_address,copyRectangle);
    generated_text=runtime.replaceFunction(text_address,text);
    return true;
}

Counts counts() {return placed;}
}
