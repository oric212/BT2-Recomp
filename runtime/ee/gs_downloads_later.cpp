#include "ee/gs_downloads_later.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

GsDownloadsLater::Transfer& GsDownloadsLater::current() {
    if(transfers_.empty())throw std::runtime_error("GS readback: data read without a local-to-host transfer");
    return transfers_.back();
}

void GsDownloadsLater::toMemory(std::span<std::uint8_t> ram,std::uint32_t address,std::size_t size) {
    auto& t=current();
    if(t.at+size>t.total || address>ram.size() || size>ram.size()-address)throw std::runtime_error("GS readback: a part outside its transfer or guest memory");
    if(t.taken)std::memcpy(ram.data()+address,t.bytes.data()+t.at,size);else t.parts.push_back({address,t.at,size});
    t.at+=size;
}

void GsDownloadsLater::now(std::span<std::uint8_t> ram,std::span<std::uint8_t> out,const Take& take) {
    settle(ram,take);
    auto& t=current();
    if(t.at+out.size()>t.total)throw std::runtime_error("GS readback: a FIFO read past its transfer");
    std::memcpy(out.data(),t.bytes.data()+t.at,out.size());
    t.at+=out.size();
}

void GsDownloadsLater::settle(std::span<std::uint8_t> ram,const Take& take) {
    for(auto& t:transfers_) {
        if(!t.taken) {t.bytes.resize(t.total);take(t.bytes);t.taken=true;}
        for(const auto& part:t.parts)std::memcpy(ram.data()+part.address,t.bytes.data()+part.offset,part.size);
        settled_parts+=t.parts.size();t.parts.clear();
    }
    // Only the newest transfer can still be read; the others are done or abandoned.
    while(transfers_.size()>1)transfers_.pop_front();
    if(!transfers_.empty() && transfers_.back().at>=transfers_.back().total)transfers_.pop_front();
}
