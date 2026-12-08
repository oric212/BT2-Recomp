#include "ipu_csc.h"
#include <array>

namespace {
std::uint8_t component(int value) {
    value=(value+1)>>1;
    return std::uint8_t(value<0?0:value>255?255:value);
}
}

void ipuConvertMacroblock(const std::uint8_t* raw8,std::uint32_t thresholds,std::uint8_t* rgb32) {
    const unsigned th0=thresholds&0x1FF,th1=(thresholds>>16)&0x1FF;
    const std::uint8_t* cb_plane=raw8+256;
    const std::uint8_t* cr_plane=raw8+320;
    // The same arithmetic per pixel as before, with each chroma sample's terms computed once for its 2 x 2 pixels and
    // the luma's scaled value from a table (the films' conversion was 5% of their time, 2026-12-09).
    static const auto luma_table=[] {
        std::array<int,256> t{};
        for(int v=0;v<256;++v) {const int luma=v-16;t[std::size_t(v)]=(0x95*(luma<0?0:luma))>>6;}
        return t;
    }();
    int red[64],green[64],blue[64];
    for(unsigned n=0;n<64;++n) {
        const int cb=int(cb_plane[n])-128,cr=int(cr_plane[n])-128;
        red[n]=(0xCC*cr)>>6;green[n]=((-0x68*cr)>>6)+((-0x32*cb)>>6);blue[n]=(0x102*cb)>>6;
    }
    for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x) {
        const unsigned c=(y/2)*8+x/2;
        const int lum=luma_table[raw8[y*16+x]];
        std::uint8_t* pixel=rgb32+(y*16+x)*4;
        pixel[0]=component(lum+red[c]);
        pixel[1]=component(lum+green[c]);
        pixel[2]=component(lum+blue[c]);
        pixel[3]=0x80;
        const auto below=[&](unsigned limit){return pixel[0]<limit && pixel[1]<limit && pixel[2]<limit;};
        if(th0 && below(th0))pixel[0]=pixel[1]=pixel[2]=pixel[3]=0;
        else if(th1 && below(th1))pixel[3]=0x40;
    }
}
