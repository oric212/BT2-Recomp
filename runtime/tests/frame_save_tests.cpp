#include "ee/frame_save.h"
#include <cstdlib>
#include <iostream>
#include <memory>
#include <vector>

// A save of the game's state (ee/frame_save.h): a restore puts back guest memory by the pages written since the
// save, and the runtime's records, the main thread's registers and VU1 as they were; a later save starts from the
// pages written since the last look. The game-level check is the probe's rerun check (probe/rerun_check.h).

namespace {
void require(bool condition,const char* what) {
    if(!condition){std::cerr<<"frame save test failed: "<<what<<std::endl;std::exit(1);}
}
}

int main() {
    _putenv_s("BT2_RERUN_CHECK","0"); // Guest memory watched for writes (ee/watched_memory.h).
    auto rt=std::make_unique<EeRuntime>();
    rt->loadMemory(std::vector<std::uint8_t>(EeRuntime::ram_size));
    auto memory=rt->memory();
    memory[0x1000]=1;memory[0x1600000]=2;
    rt->scratchpad()[16]=3;rt->vu0_memory_[8]=4;
    rt->vblank_deliveries=100;rt->gs_display_flips=50;rt->timer1.writeMode(0x83);rt->timer1.writeCount(7);
    rt->threads.push_back({});rt->threads.back().id=3;rt->threads.back().context.pc=0x32EB88;
    rt->semaphores.push_back({1,1,0});
    rt->gs_sink.state.regs[0x4C]=0x1234;rt->vif1.r.itop=9;
    rt->vif1.vu.data[0]=5;rt->vif1.vu.vi[1]=6;rt->vif1.vu.program[0]=7;
    R5900Context main{};main.r[4].low=0x1000;main.pc=0x28C790;

    FrameSave save;
    save.save(*rt,main);
    require(save.saved() && save.savedPages()==EeRuntime::ram_size/4096,"the first save copies all of guest memory");

    // One frame's changes.
    memory[0x1000]=9;memory[0x1600000]=9;memory[0x1600001]=9;memory[0x300000]=9;
    rt->scratchpad()[16]=9;rt->vu0_memory_[8]=9;
    rt->vblank_deliveries=102;rt->gs_display_flips=51;rt->timer1.writeCount(400);
    rt->threads.back().context.pc=0x100000;rt->threads.push_back({});
    rt->semaphores[0].count=0;rt->gs_sink.state.regs[0x4C]=0;rt->vif1.r.itop=0;
    rt->vif1.vu.data[0]=0;rt->vif1.vu.vi[1]=0;rt->vif1.vu.writeProgram(0,"\0\0\0\0\0\0\0\0");
    const auto generation=rt->vif1.vu.program_generation;
    main.r[4].low=0;main.pc=0;

    save.restore(*rt,main);
    require(save.restoredPages()==3,"a restore copies back the three pages written");
    require(memory[0x1000]==1 && memory[0x1600000]==2 && memory[0x1600001]==0 && memory[0x300000]==0,"guest memory put back");
    require(rt->scratchpad()[16]==3 && rt->vu0_memory_[8]==4,"scratchpad and VU0 put back");
    require(rt->vblank_deliveries==100 && rt->gs_display_flips==50 && rt->timer1.count()==7 && rt->timer1.mode()==0x83,"counters and Timer 1 put back");
    require(rt->threads.size()==1 && rt->threads.back().context.pc==0x32EB88 && rt->semaphores[0].count==1,"threads and semaphores put back");
    require(rt->gs_sink.state.regs[0x4C]==0x1234 && rt->vif1.r.itop==9,"GS and VIF1 registers put back");
    require(rt->vif1.vu.data[0]==5 && rt->vif1.vu.vi[1]==6 && rt->vif1.vu.program[0]==7,"VU1 put back");
    require(rt->vif1.vu.program_generation!=generation,"VU1's program caches see the restored program");
    require(main.r[4].low==0x1000 && main.pc==0x28C790,"the main thread's registers put back");

    // The next frame: a save copies only the pages written since the restore (those the restore wrote included).
    memory[0x1000]=8;
    save.save(*rt,main);
    require(save.savedPages()==3,"a later save copies the pages written since the last look");
    memory[0x1000]=0;memory[0x2000]=1;
    save.restore(*rt,main);
    require(memory[0x1000]==8 && memory[0x2000]==0 && memory[0x1600000]==2,"the later save is the one put back");

    // The sound mix: a frame ahead's voices are taken back, the player's volume as it is now.
    const std::uint8_t samples[4]={0x00,0x10,0x00,0x10};
    rt->audio_mixer.push(1,255,255,false,48000,samples);
    save.save(*rt,main);
    rt->audio_mixer.push(1,255,255,false,48000,samples);rt->audio_mixer.push(2,255,255,true,48000,samples);
    rt->audio_mixer.master_percent=40;
    save.restore(*rt,main);
    require(rt->audio_mixer.master_percent==40,"the player's volume is not taken back");
    rt->audio_mixer.master_percent=100;
    const auto field=rt->audio_mixer.field();
    require(field.size()>=2*514 && field[2*512]==0x1000 && field[2*513]==0x1000 && field[2*514]==0,"the mix holds the saved voice only");
    std::cout<<"frame save tests passed"<<std::endl;
}
