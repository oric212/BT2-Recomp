#include "ee/hud_widescreen.h"
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>

// The fight HUD at 4:3 (ee/hud_widescreen.h) on records shaped as the game's (the CPU fight, 2026-12-13): each piece
// squeezed by 3/4 about the middle of its half (the frame's middle across it); the right player's pieces (flag 0x20)
// and anything in the right half about 384; a health bar's mask (0x80) with its owner although it reaches across the
// middle; full-width pieces left; the radar's copy rectangle about 384.
namespace {
void check(bool value,const char* what) {if(!value){std::cerr<<"HUD widescreen check failed: "<<what<<'\n';std::exit(1);}}

std::vector<std::uint8_t> record(std::uint32_t flags,int left,int right) {
    std::vector<std::uint8_t> r(0x60);
    std::memcpy(r.data(),&flags,4);
        const std::array<int,4> xs{left,right,left,right};
    for(unsigned k=0;k<4;++k) {const std::int32_t x=xs[k],y=8+int(k/2)*20;std::memcpy(r.data()+0x20+16*k,&x,4);std::memcpy(r.data()+0x24+16*k,&y,4);}
    return r;
}
int x(const std::vector<std::uint8_t>& r,unsigned k) {std::int32_t v;std::memcpy(&v,r.data()+0x20+16*k,4);return v;}
int y(const std::vector<std::uint8_t>& r,unsigned k) {std::int32_t v;std::memcpy(&v,r.data()+0x24+16*k,4);return v;}
}

int main() {
    using namespace hud_widescreen;
    const float scale=0.75f;
    {   // The left panel (0..256) about 128; the right one (flag 0x20, 256..512) about 384.
        auto left=record(0x80000001,0,256),right=record(0x80000021,256,512);
        placeRecord(left,scale);placeRecord(right,scale);
        check(x(left,0)==32 && x(left,1)==224 && x(left,3)==224,"the left panel about 128");
        check(x(right,0)==288 && x(right,1)==480,"the right panel about 384");
        check(y(left,0)==8 && y(left,3)==28,"heights unchanged");
    }
    {   // The timer across the middle about 256; the radar in the right half about 384 without the right player's flag.
        auto timer=record(0x80000001,224,288),radar=record(0x80000001,384,512);
        placeRecord(timer,scale);placeRecord(radar,scale);
        check(x(timer,0)==232 && x(timer,1)==280,"the timer about the middle");
        check(x(radar,0)==384 && x(radar,1)==480,"the radar about 384");
    }
    {   // Health bar masks reach across the middle and go with their owner: 1P's (0x81) about 128, 2P's (0xA1) about 384.
        auto mask1=record(0x80000081,207,361),mask2=record(0x800000A1,151,305),fill2=record(0x80000021,294,448);
        placeRecord(mask1,scale);placeRecord(mask2,scale);placeRecord(fill2,scale);
        check(x(mask1,0)==187 && x(mask1,1)==303,"the 1P mask about 128"); // 128+79*0.75=187.25, 128+233*0.75=302.75
        check(x(mask2,0)==209 && x(mask2,1)==325,"the 2P mask about 384"); // 384-233*0.75=209.25, 384-79*0.75=324.75
        check(x(fill2,0)==317 && x(fill2,1)==432,"the 2P fill about 384"); // 316.5 rounds up
    }
    {   // A hit shakes the HUD by up to 2 pixels: the 1P health bar's layer (0..256) at 2..258 stays about 128.
        auto shaken=record(0x80000001,2,258),back=record(0x80000001,-1,255);
        placeRecord(shaken,scale);placeRecord(back,scale);
        check(x(shaken,0)==34 && x(shaken,1)==226,"a shaken bar about 128"); // 128-126*0.75=33.5, 128+130*0.75=225.5
        check(x(back,0)==31 && x(back,1)==223,"shaken the other way about 128");
    }
    {   // A piece as wide as the frame (a fade) is left; scale 1 leaves everything.
        auto fade=record(0x80000001,0,512),panel=record(0x80000001,0,256);
        placeRecord(fade,scale);placeRecord(panel,1.0f);
        check(x(fade,0)==0 && x(fade,1)==512,"a full-width piece stays");
        check(x(panel,0)==0 && x(panel,1)==256,"scale 1 changes nothing");
    }
    {   // The radar's copy rectangle (left, top, right, bottom halfwords) reads where its squeezed paste goes.
        std::array<std::int16_t,4> rect{384,332,512,460};
        placeCopy(std::span<std::uint8_t>(reinterpret_cast<std::uint8_t*>(rect.data()),8),scale);
        check(rect[0]==384 && rect[1]==332 && rect[2]==480 && rect[3]==460,"the radar copy about 384");
    }
    std::cout<<"HUD widescreen tests passed\n";
    return 0;
}
