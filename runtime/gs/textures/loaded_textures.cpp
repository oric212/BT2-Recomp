#include "gs/textures/loaded_textures.h"
#include <algorithm>
#include <cstring>
#define XXH_INLINE_ALL
#include "xxhash.h"

LoadedTextures::LoadedTextures(std::set<std::uint32_t> formats,std::function<bool(const Texture&)> known)
    :formats_(std::move(formats)),known_(std::move(known)) {names_.count_drawn=false;}

std::vector<LoadedTextures::Texture> LoadedTextures::scan(std::span<const std::uint8_t> ram) {
    const auto word=[&](std::size_t at) {std::uint64_t v;std::memcpy(&v,ram.data()+at,8);return v;};
    std::vector<Texture> found;std::unordered_map<std::size_t,std::uint64_t> seen;
    constexpr std::size_t head=80; // The A+D tag, its three registers and the IMAGE tag.
    for(std::size_t at=0;at+head<=ram.size();at+=16) {
        if(word(at)!=0x1000000000008003ull || word(at+8)!=0xE || word(at+24)!=0x51 || word(at+40)!=0x52 || word(at+56)!=0x53)continue;
        const auto size=word(at+32),tag=word(at+64);
        const unsigned width=unsigned(size&0xFFF),height=unsigned((size>>32)&0xFFF);
        const std::size_t bytes=std::size_t(width)*height*4;
        if((tag>>58)!=2 || (tag&0x7FFF)*16!=bytes || width<16 || bytes<512 || at+head+bytes>ram.size())continue;
        copy_.assign(ram.begin()+std::ptrdiff_t(at+head),ram.begin()+std::ptrdiff_t(at+head+bytes));
        const auto hash=XXH3_64bits(copy_.data(),bytes);
        seen[at]=hash;
        if(const auto before=seen_.find(at);before!=seen_.end() && before->second==hash)continue;
        const unsigned pages=std::max(1u,width/64);
        names_.reg(0x50,std::uint64_t(pages)<<48);names_.reg(0x51,0);names_.reg(0x52,size);names_.reg(0x53,0);names_.image(copy_);
        for(const auto format:formats_) {
            const unsigned psm=format&63,tw=(format>>6)&15,th=(format>>10)&15;
            const unsigned bits=psm==0x13?8:psm==0x14?4:psm==0?32:0;
            if(!bits || tw>10 || th>10)continue;
            const std::size_t part=((std::size_t(1)<<(tw+th))*bits)/8;
            if(part>bytes || part<256 || part*smallest_part<bytes)continue;
            for(std::size_t from=0;from+part<=bytes;from+=part) {
                const std::uint64_t tex0=(from/256)|std::uint64_t(psm?pages*2:pages)<<14|std::uint64_t(psm)<<20|std::uint64_t(tw)<<26|std::uint64_t(th)<<30;
                if(const auto name=names_.name(tex0,0);name && known_({name->texture,name->format}))found.push_back({name->texture,name->format});
            }
        }
    }
    seen_=std::move(seen);
    return found;
}
