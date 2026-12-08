#include "ipu_input.h"
#include <cstring>
#include <stdexcept>
#include <string>

void IpuInput::start(std::uint32_t chcr,std::span<const std::uint8_t> ram) {
    const unsigned mode=(chcr>>2)&3;
    if((chcr&1)!=1 || mode>1 || (chcr&0xC0))throw std::runtime_error("Unsupported toIPU DMA mode, CHCR "+std::to_string(chcr));
    ram_=ram;last_tag_=mode==0;
    if(mode==0 && !channel.qwc)throw std::runtime_error("toIPU normal transfer without QWC");
    // A chain start with QWC 0 reads its first tag at TADR; the TAG field keeps its last value.
    channel.chcr=(channel.chcr&0xFFFF0000u)|(chcr&0xFFFFu);
    ++dma_starts;topUp();
}

void IpuInput::push(const std::array<std::uint8_t,16>& qword) {
    if(fifoQwords()>=8)throw std::runtime_error("IPU input FIFO overflow");
    std::memcpy(pushSlot(),qword.data(),16);
}

void IpuInput::clear(unsigned bit_pointer) {head_=0;count_=0;bit_=bit_pointer&0x7F;held_=0;topUp();}

std::uint8_t* IpuInput::pushSlot() {
    if(count_==ring_slots)throw std::logic_error("IPU input ring full");
    return ring_.data()+((head_+count_++)%ring_slots)*16;
}

bool IpuInput::pull() {
    if(!running())return false;
    while(!channel.qwc) {
        if(last_tag_) {channel.chcr&=~0x100u;return false;} // Transfer complete.
        const auto tag=channel.tadr;
        if(tag%16 || tag+16>ram_.size())throw std::runtime_error("toIPU DMA tag outside RAM");
        std::uint64_t lo;std::memcpy(&lo,ram_.data()+tag,8);
        const std::uint32_t qwc=std::uint32_t(lo&0xFFFF),id=std::uint32_t((lo>>28)&7),addr=std::uint32_t((lo>>32)&0x7FFFFFF0);
        if(lo&0x80000000u)throw std::runtime_error("toIPU DMA tag IRQ is not modelled");
        if(id==5 || id==6)throw std::runtime_error("toIPU DMA call/ret tags are not modelled");
        channel.chcr=(channel.chcr&0xFFFFu)|(std::uint32_t(lo)&0xFFFF0000u);channel.qwc=qwc;
        switch(id) {
        case 0: channel.madr=addr;channel.tadr=tag+16;last_tag_=true;break;          // REFE
        case 1: channel.madr=tag+16;channel.tadr=tag+16+qwc*16;break;              // CNT
        case 2: channel.madr=tag+16;channel.tadr=addr;break;                       // NEXT
        case 3: case 4: channel.madr=addr;channel.tadr=tag+16;break;               // REF, REFS
        case 7: channel.madr=tag+16;channel.tadr=tag+16+qwc*16;last_tag_=true;break; // END
        }
    }
    if(channel.madr%16 || channel.madr+16>ram_.size())throw std::runtime_error("toIPU DMA data outside RAM");
    std::memcpy(pushSlot(),ram_.data()+channel.madr,16);
    channel.madr+=16;--channel.qwc;++dma_qwords;
    if(!channel.qwc && last_tag_)channel.chcr&=~0x100u;
    return true;
}

bool IpuInput::pullFor(unsigned bits) {
    while(bufferedBits()<bits)if(fifoQwords()>=8 || !pull())return false;
    holdFor(bits);
    return true;
}

void IpuInput::skipQuadwords() {
    while(bit_>=128){head_=(head_+1)%ring_slots;--count_;bit_-=128;if(held_)--held_;}
    topUp();
}



std::uint32_t IpuInput::bpRegister() const {
    return bit_|(fifoQwords()<<8)|(held_<<16);
}

unsigned IpuInput::readBytes(std::uint8_t* out,unsigned count) {
    unsigned taken=0;
    while(taken<count) {
        if(bit_%8 || bufferedBits()<8) {
            if(!available(8))break;
            out[taken++]=std::uint8_t(peek(8));skip(8);
            continue;
        }
        // The rest of the front quadword: its bytes are buffered, and reading the last of them holds it as reading
        // each would.
        const unsigned in_front=(128-bit_)/8,n=count-taken<in_front?count-taken:in_front;
        holdFor(n*8);
        std::memcpy(out+taken,ring_.data()+head_*16+bit_/8,n);
        taken+=n;skip(n*8);
    }
    return taken;
}

bool IpuInput::takeBytes(std::uint8_t* out,unsigned count) {
    if(!available(count*8))return false;
    for(unsigned n=0;n<count;++n){out[n]=std::uint8_t(peek(8));skip(8);}
    return true;
}
