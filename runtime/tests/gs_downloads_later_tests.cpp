// Deferred GS readbacks: where each part of a local->host transfer lands and when (synthetic bytes; no game data).
#include "ee/gs_downloads_later.h"
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void check(bool value,const char* what) {if(!value){std::cerr<<"Deferred GS readback check failed: "<<what<<'\n';std::exit(1);}}
template<class F> bool throws(F f) {try{f();}catch(const std::runtime_error&){return true;}return false;}
// The renderer's deferred transfers in order: transfer n's byte i is n*16+i (mod 256); counts how many were taken.
struct Renderer {
    unsigned taken=0;
    GsDownloadsLater::Take take() {return [this](std::span<std::uint8_t> out) {for(std::size_t i=0;i<out.size();++i)out[i]=std::uint8_t(taken*16+i);++taken;};}
};
}

int main() {
    {   // Two DMA parts wait, then land in place when settled; memory around them untouched.
        std::vector<std::uint8_t> ram(0x400,0xEE);Renderer r;GsDownloadsLater later;
        later.started(64);later.toMemory(ram,0x100,32);later.toMemory(ram,0x200,32);
        check(r.taken==0 && ram[0x100]==0xEE && later.pending(),"nothing taken or written before settling");
        check(later.overlaps(0x110,4) && later.overlaps(0x1F0,0x20) && !later.overlaps(0x120,0xE0) && !later.overlaps(0x300,16),"pending ranges");
        later.settle(ram,r.take());
        check(r.taken==1 && ram[0x100]==0 && ram[0x11F]==31 && ram[0x200]==32 && ram[0x21F]==63,"parts in transfer order");
        check(ram[0xFF]==0xEE && ram[0x120]==0xEE && ram[0x220]==0xEE && !later.pending() && later.transfers()==0,"surroundings kept, transfer done");
        check(later.settled_parts==2,"parts counted");
    }
    {   // Settled halfway: the rest of the transfer is written at once.
        std::vector<std::uint8_t> ram(0x400,0xEE);Renderer r;GsDownloadsLater later;
        later.started(32);later.toMemory(ram,0x100,16);later.settle(ram,r.take());
        later.toMemory(ram,0x180,16);
        check(r.taken==1 && ram[0x180]==16 && ram[0x18F]==31 && later.transfers()==1,"a taken transfer writes at once");
        later.settle(ram,r.take());
        check(later.transfers()==0 && r.taken==1,"read to its end, then dropped");
    }
    {   // A FIFO read settles earlier transfers first and reads the current one at once.
        std::vector<std::uint8_t> ram(0x400,0xEE);Renderer r;GsDownloadsLater later;
        later.started(16);later.toMemory(ram,0x100,16);
        later.started(32);later.toMemory(ram,0x200,16);
        std::vector<std::uint8_t> fifo(16);later.now(ram,fifo,r.take());
        check(r.taken==2 && ram[0x100]==0 && ram[0x200]==16 && fifo[0]==32 && fifo[15]==47,"FIFO after the DMA part, in order");
    }
    {   // An abandoned transfer (started, never read) is still taken in order and dropped.
        std::vector<std::uint8_t> ram(0x400,0xEE);Renderer r;GsDownloadsLater later;
        later.started(0);later.started(16);later.toMemory(ram,0x100,16);later.settle(ram,r.take());
        check(r.taken==2 && ram[0x100]==16,"the abandoned transfer's bytes do not land");
    }
    {   // Refusals: reading past a transfer, outside guest memory, or with no transfer.
        std::vector<std::uint8_t> ram(0x100);GsDownloadsLater later;Renderer r;
        check(throws([&]{later.toMemory(ram,0,16);}),"no transfer");
        later.started(16);
        check(throws([&]{later.toMemory(ram,0,32);}),"past the transfer");
        check(throws([&]{later.toMemory(ram,0xF8,16);}),"outside guest memory");
        std::vector<std::uint8_t> fifo(32);
        check(throws([&]{later.now(ram,fifo,r.take());}),"FIFO read past the transfer");
    }
    std::cout<<"Deferred GS readback tests passed\n";
    return 0;
}
