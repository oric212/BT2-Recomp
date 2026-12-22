#include "ee/ee_runtime.h"
#include "probe/run_ahead.h"
#include "services/native_pad_state.h"
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

// Run-ahead (probe/run_ahead.h): a fight frame's prelude runs at the fight's wait, its picture is shown at its list, then its
// two fields are played in order, and the game has the controller blocks it would have without run-ahead.

namespace {
void require(bool condition,const char* what) {
    if(!condition) {std::cerr<<"run-ahead test failed: "<<what<<std::endl;std::exit(1);}
}
constexpr std::uint32_t first_buffer=0x2000,second_buffer=0x2100;

std::unique_ptr<EeRuntime> runtime() {
    auto rt=std::make_unique<EeRuntime>();
    rt->loadMemory(std::vector<std::uint8_t>(EeRuntime::ram_size));
    rt->nativePadVblank(rt->memory().data()); // Field 1 starts the controller service.
    auto& pads=*rt->openedPads();
    pads.buffers={first_buffer,second_buffer};pads.table=0x3000;pads.open=true;pads.fields_open=100;
    return rt;
}
// The end of a field as the runtime orders it: its sound, its end, then the next field's controller reading.
void field(EeRuntime& rt,std::int16_t sound) {
    const std::vector<std::int16_t> pcm(4,sound);
    rt.on_audio_field(pcm);
    if(rt.on_field_end)rt.on_field_end();
    rt.nativePadVblank(rt.memory().data());
}
std::vector<std::uint8_t> blocks(EeRuntime& rt) {return {rt.memory().begin()+first_buffer,rt.memory().begin()+second_buffer+128};}
}

int main() {
#ifdef _WIN32
    _putenv_s("BT2_PAD_SCRIPT","3:cross,4:square+lx=20,6:-");
#else
    setenv("BT2_PAD_SCRIPT","3:cross,4:square+lx=20,6:-",1);
#endif
    std::string plain_order,order;
    auto plain=runtime();plain->on_audio_field=[&](std::span<const std::int16_t> pcm) {plain_order+=char('0'+pcm[0]);};
    auto ahead=runtime();ahead->on_audio_field=[&](std::span<const std::int16_t> pcm) {order+=char('0'+pcm[0]);};
    bool allowed=true;
    run_ahead::install(*ahead,{[&] {return allowed;},[&] {order+='s';},[&](const run_ahead::Registers& r) {order+=r[7]==1?'a':'b';return true;}});
    run_ahead::Registers one{},two{};one[7]=1;two[7]=2;

    run_ahead::flipped(one);
    require(!run_ahead::hidingFlips(),"flips show before the first fight wait");
    std::int16_t sound=1;
    for(int frame=0;frame<3;++frame) {
        run_ahead::fightWait(*ahead);
        const auto before=order.size();
        for(const auto n:{0,1}) {field(*plain,std::int16_t(sound+n));field(*ahead,std::int16_t(sound+n));}
        require(order.size()==before,"the prelude's fields are kept until its list is drawn");
        run_ahead::flipped(frame%2?one:two);
        require(run_ahead::hidingFlips(),"the fight's flips show nothing");
        ahead->on_vif1_list_drawn();
        require(blocks(*plain)==blocks(*ahead),"the game has the controller blocks of the fields played");
        require(plain->openedPads()->transfers==ahead->openedPads()->transfers,"as many controller blocks");
        sound+=2;
    }
    require(plain_order=="123456","fields without run-ahead");
    require(order=="sb12sa34sb56","each picture at its list, displayed as at its flip, then its fields in order");

    // The fight ends: a prelude without a list plays its fields at the third field's end, and flips show again.
    run_ahead::fightWait(*ahead);
    for(int n=0;n<3;++n) {field(*plain,7);field(*ahead,7);}
    require(!run_ahead::hidingFlips(),"without a list run-ahead ends");
    require(order=="sb12sa34sb56s777" && plain->openedPads()->pad.field==ahead->openedPads()->pad.field,"no field is lost or read twice");

    allowed=false;run_ahead::fightWait(*ahead);
    require(!run_ahead::hidingFlips(),"not in fast forward");
    std::cout<<"run-ahead tests passed"<<std::endl;
}
