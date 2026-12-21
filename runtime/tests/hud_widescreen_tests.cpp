#include "ee/hud_widescreen.h"
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>

// The fight HUD at 4:3 (ee/hud_widescreen.h) on records shaped as the game's (the CPU fight, 2026-12-13): each piece
// squeezed by 3/4 about its edge of the frame (the frame's middle across it); the right player's pieces (flag 0x20)
// and anything in the right half about 512; a health bar's mask (0x80) with its owner although it reaches across the
// middle; full-width pieces left; the radar's copy rectangle about 512.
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
    {   // The left panel (0..256) about 0; the right one (flag 0x20, 256..512) about 512.
        auto left=record(0x80000001,0,256),right=record(0x80000021,256,512);
        placeRecord(left,scale);placeRecord(right,scale);
        check(x(left,0)==0 && x(left,1)==192 && x(left,3)==192,"the left panel about 0");
        check(x(right,0)==320 && x(right,1)==512,"the right panel about 512");
        check(y(left,0)==8 && y(left,3)==28,"heights unchanged");
    }
    {   // The timer across the middle about 256; the radar in the right half about 512 without the right player's flag.
        auto timer=record(0x80000001,224,288),radar=record(0x80000001,384,512);
        placeRecord(timer,scale);placeRecord(radar,scale);
        check(x(timer,0)==232 && x(timer,1)==280,"the timer about the middle");
        check(x(radar,0)==416 && x(radar,1)==512,"the radar about 512");
    }
    {   // A clock's digits (a fight with a time limit) stay in its frame about 256, also shaken by a hit; pieces of a
        // player there keep his side.
        auto tens=record(0x80000001,233,265),ones=record(0x80000001,248,280),shaken=record(0x80000001,250,282),owned=record(0x80000021,260,280);
        placeRecord(tens,scale);placeRecord(ones,scale);placeRecord(shaken,scale);placeRecord(owned,scale);
        check(x(tens,0)==239 && x(tens,1)==263,"the clock's tens about the middle"); // 256-23*0.75=238.75, 256+9*0.75=262.75
        check(x(ones,0)==250 && x(ones,1)==274,"the clock's ones about the middle");
        check(x(shaken,0)==252 && x(shaken,1)==276,"a shaken digit about the middle"); // 251.5 and 275.5 round up
        check(x(owned,0)==323 && x(owned,1)==338,"the right player's piece there about 512");
    }
    {   // Health bar masks reach across the middle and go with their owner: 1P's (0x81) about 0, 2P's (0xA1) about 512.
        auto mask1=record(0x80000081,207,361),mask2=record(0x800000A1,151,305),fill2=record(0x80000021,294,448);
        placeRecord(mask1,scale);placeRecord(mask2,scale);placeRecord(fill2,scale);
        check(x(mask1,0)==155 && x(mask1,1)==271,"the 1P mask about 0"); // 155.25 and 270.75
        check(x(mask2,0)==241 && x(mask2,1)==357,"the 2P mask about 512"); // 512-361*0.75=241.25, 512-207*0.75=356.75
        check(x(fill2,0)==349 && x(fill2,1)==464,"the 2P fill about 512"); // 348.5 rounds up
    }
    {   // A hit shakes the HUD by up to 2 pixels: the 1P health bar's layer (0..256) at 2..258 stays about 0.
        auto shaken=record(0x80000001,2,258),back=record(0x80000001,-1,255);
        placeRecord(shaken,scale);placeRecord(back,scale);
        check(x(shaken,0)==2 && x(shaken,1)==194,"a shaken bar about 0"); // 1.5 and 193.5 round up
        check(x(back,0)==-1 && x(back,1)==191,"shaken the other way about 0");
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
        check(rect[0]==416 && rect[1]==332 && rect[2]==512 && rect[3]==460,"the radar copy about 512");
    }
    {   // A text's sprites (48 bytes each, the corners' x in 1/16 pixel from 1792) go together: a super attack's name on
        // the left (7 to 132) about 0, on the right about 512; its letters keep their distances, y stays.
        const auto text=[](std::initializer_list<std::array<int,2>> letters) {
            std::vector<std::uint8_t> s(letters.size()*48);std::size_t at=0;
            for(const auto& l:letters) {
                for(unsigned k=0;k<2;++k) {
                    const std::uint16_t v=std::uint16_t(1792*16+l[k]*16),row=std::uint16_t(1824*16+95*16);
                    std::memcpy(s.data()+at+24+16*k,&v,2);std::memcpy(s.data()+at+26+16*k,&row,2);
                }
                at+=48;
            }
            return s;
        };
        const auto at=[](const std::vector<std::uint8_t>& s,std::size_t p) {std::uint16_t v;std::memcpy(&v,s.data()+p,2);return int(v)-1792*16;};
        auto name=text({{8,16},{120,132}}),other=text({{380,392},{496,504}}),wide=text({{4,20},{490,508}});
        placeText(name,scale);placeText(other,scale);placeText(wide,scale);
        check(at(name,24)==6*16 && at(name,40)==12*16 && at(name,72)==90*16 && at(name,88)==99*16,"a name on the left about 0");
        check(at(other,24)==413*16 && at(other,88)==506*16,"a name on the right about 512");
        check(at(wide,24)==4*16 && at(wide,88)==508*16,"a full-width text stays");
        std::uint16_t row;std::memcpy(&row,name.data()+26,2);check(row==(1824+95)*16,"a text's heights unchanged");
    }
    std::cout<<"HUD widescreen tests passed\n";
    return 0;
}
