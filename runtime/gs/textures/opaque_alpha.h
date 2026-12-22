#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

// The PS2 counts an alpha of 128 as opaque, and BT2 draws solid textures where alpha is at least 127. A replacement compressed as BC3 holds
// much of its solid area at 126, which that test then leaves out: trees on the horizon showed as hollow outlines (the user, 2026-12-22).
// So alphas of 124 to 127 are made 128 as a file is read; the block compression cannot tell them apart, nor can the eye.
namespace opaque_alpha {
constexpr unsigned nearly=124,opaque=128,reach=8;
constexpr bool isNearly(unsigned a) {return a>=nearly && a<opaque;}
// The eight alphas of a BC3 block's first two bytes.
inline std::array<unsigned,8> palette(unsigned a,unsigned b) {
    std::array<unsigned,8> p{a,b};
    if(a>b)for(unsigned i=1;i<7;++i)p[i+1]=((7-i)*a+i*b+3)/7;
    else {for(unsigned i=1;i<5;++i)p[i+1]=((5-i)*a+i*b+2)/5;p[6]=0;p[7]=255;}
    return p;
}
inline void fixBlock(std::uint8_t* block) {
    unsigned a=block[0],b=block[1];
    if(std::max(a,b)<nearly || std::min(a,b)>=opaque)return;
    std::uint64_t indices=0;
    for(unsigned i=0;i<6;++i)indices|=std::uint64_t(block[2+i])<<(8*i);
    const bool eight=a>b;
    if(isNearly(a))a=opaque;
    if(isNearly(b))b=opaque;
    if(eight && a==b)indices=0; // All of it opaque; equal ends would give the last two indices another meaning.
    const auto p=palette(a,b);
    // Still nearly opaque between two ends that are not: the nearest alpha above, where one is near. Across a steep edge there is none, and a
    // texel of the edge is left as it is.
    std::array<unsigned,8> to{0,1,2,3,4,5,6,7};bool moved=false;
    for(unsigned i=0;i<8;++i)if(isNearly(p[i])) {
        unsigned best=i,value=opaque+reach;
        for(unsigned k=0;k<8;++k)if(p[k]>=opaque && p[k]<value) {best=k;value=p[k];}
        to[i]=best;moved=true;
    }
    if(moved) {
        std::uint64_t changed=0;
        for(unsigned t=0;t<16;++t)changed|=std::uint64_t(to[(indices>>(3*t))&7])<<(3*t);
        indices=changed;
    }
    block[0]=std::uint8_t(a);block[1]=std::uint8_t(b);
    for(unsigned i=0;i<6;++i)block[2+i]=std::uint8_t(indices>>(8*i));
}
// A level of 16-byte BC3 blocks.
inline void fix(std::span<std::uint8_t> blocks) {for(std::size_t at=0;at+16<=blocks.size();at+=16)fixBlock(blocks.data()+at);}
}
