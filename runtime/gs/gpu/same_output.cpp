#include "gs/gpu/same_output.h"
#define XXH_INLINE_ALL
#include "xxhash.h"
#include <cstring>
#include <unordered_map>

namespace {
std::uint64_t word64(const std::uint8_t* p) {std::uint64_t v;std::memcpy(&v,p,8);return v;}
void addXyz(GsVertexBox& box,std::uint64_t raw) { // XYZ2/XYZF2 as written by A+D or REGLIST: X bits 0-15, Y 16-31 (12.4).
    box.add(float(raw&0xFFFF)/16.0f,float((raw>>16)&0xFFFF)/16.0f);
}
}

GsVertexBox gsVertexBox(std::span<const std::uint8_t> t) {
    GsVertexBox box;
    std::size_t at=0;
    while(at+16<=t.size()) {
        const std::uint64_t lo=word64(&t[at]),hi=word64(&t[at+8]);
        at+=16;
        const std::size_t nloop=lo&0x7FFF;const unsigned flg=unsigned(lo>>58)&3;unsigned nreg=unsigned(lo>>60)&0xF;
        if(!nreg)nreg=16;
        if(flg==0) { // PACKED: a quadword per register.
            for(std::size_t n=0;n<nloop;++n)for(unsigned r=0;r<nreg;++r) {
                if(at+16>t.size())return box;
                const unsigned reg=unsigned(hi>>(4*r))&0xF;
                const std::uint64_t a=word64(&t[at]),b=word64(&t[at+8]);
                if(reg==0x4 || reg==0x5)box.add(float(a&0xFFFF)/16.0f,float((a>>32)&0xFFFF)/16.0f);
                else if(reg==0xE && ((b&0xFF)==0x4 || (b&0xFF)==0x5 || (b&0xFF)==0xC || (b&0xFF)==0xD))addXyz(box,a);
                at+=16;
            }
        } else if(flg==1) { // REGLIST: 64 bits per register, padded to a quadword.
            const std::size_t words=nloop*nreg;
            for(std::size_t n=0;n<words;++n) {
                if(at+8*(n+1)>t.size())return box;
                const unsigned reg=unsigned(hi>>(4*(n%nreg)))&0xF;
                if(reg==0x4 || reg==0x5 || reg==0xC || reg==0xD)addXyz(box,word64(&t[at+8*n]));
            }
            at+=(words*8+15)/16*16;
        } else {at+=nloop*16;box.image_bytes+=nloop*16;} // IMAGE: texture data.
    }
    return box;
}

SameOutput compareOutput(const std::vector<std::span<const std::uint8_t>>& older,const std::vector<std::span<const std::uint8_t>>& newer) {
    SameOutput out;
    const auto hashes=[](const std::vector<std::span<const std::uint8_t>>& ts) {
        std::vector<std::uint64_t> h;h.reserve(ts.size());
        for(const auto& t:ts)h.push_back(XXH3_64bits(t.data(),t.size())^t.size());
        return h;
    };
    const auto a=hashes(older),b=hashes(newer);
    out.transfers=newer.size();
    for(const auto& t:newer)out.bytes+=t.size();
    // Matched by content, not order: a transfer of the newer frame is unchanged when the older frame has an equal one
    // not yet matched (an ordered alignment cost the in-between thread its pace).
    std::unordered_map<std::uint64_t,std::vector<std::size_t>> by_hash;
    for(std::size_t i=a.size();i-->0;)by_hash[a[i]].push_back(i);
    std::vector<bool> older_same(older.size()),newer_same(newer.size());
    for(std::size_t j=0;j<b.size();++j) {
        const auto found=by_hash.find(b[j]);
        if(found==by_hash.end() || found->second.empty())continue;
        older_same[found->second.back()]=newer_same[j]=true;found->second.pop_back();
        ++out.same_transfers;out.same_bytes+=newer[j].size();
    }
    GsVertexBox all,changed;
    for(std::size_t i=0;i<older.size();++i) {const auto box=gsVertexBox(older[i]);all.add(box);if(!older_same[i])changed.add(box);}
    for(std::size_t j=0;j<newer.size();++j) {
        const auto box=gsVertexBox(newer[j]);all.add(box);if(!newer_same[j])changed.add(box);
        out.image_bytes+=box.image_bytes;if(newer_same[j])out.same_image_bytes+=box.image_bytes;
    }
    out.changed_area=all.area()>0?changed.area()/all.area():0.0;
    return out;
}
