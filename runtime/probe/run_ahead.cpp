#include "probe/run_ahead.h"
#include "ee/ee_runtime.h"
#include "services/native_pad_state.h"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

namespace run_ahead {

namespace {
struct State {
    bool installed=false;
    EeRuntime* rt=nullptr;
    Hooks hooks;
    bool on=false;       // Pictures go out at the lists, not at the flips.
    bool prelude=false;  // Between a fight's wait and its list: fields are kept, to be played after.
    std::vector<std::vector<std::int16_t>> sound;                  // The prelude's fields, as mixed.
    struct Blocks {unsigned first,second;bool written;};           // A field's controller blocks: their transfer numbers.
    std::vector<Blocks> pads;
    std::function<void(std::span<const std::int16_t>)> play_sound; // The run's own on_audio_field: paces the field and is heard.
    unsigned fields_since_wait=0,flips_since_wait=0;
    std::array<Registers,2> history{};unsigned known=0;            // The display registers of the last two flips.
    std::uint64_t frames=0,shown=0,not_shown=0,no_list=0;
    ~State() {
        if(!installed || !frames)return;
        std::cerr<<std::dec<<"Run-ahead: "<<frames<<" fight frames, "<<shown<<" of their pictures shown when drawn ("<<not_shown
                 <<" not), "<<no_list<<" without a list after their flip."<<std::endl;
    }
};
State& state() {static State s;return s;}

// The prelude's fields in the game's time: each waits for its deadline and is heard, then the controllers are read, and
// what the game's field wrote of them is written again.
void playFields(State& s) {
    s.prelude=false;
    const auto count=std::max(s.sound.size(),s.pads.size());
    for(std::size_t n=0;n<count;++n) {
        if(n<s.sound.size())s.play_sound(s.sound[n]);
        if(n>=s.pads.size())continue;
        auto& pads=*s.rt->openedPads();
        s.rt->readPadInput(pads);
        if(s.pads[n].written)s.rt->writePadBlocks(pads,s.pads[n].first,s.pads[n].second);
    }
    s.sound.clear();s.pads.clear();
}

void stop(State& s) {
    if(s.prelude) {++s.no_list;playFields(s);}
    s.on=false;s.known=0;
}

void listDrawn() {
    auto& s=state();
    // Not a list before the frame's flip: the picture is the one sent after it.
    if(!s.prelude || !s.flips_since_wait)return;
    if(s.known==2 && s.history[0]!=s.history[1] && s.hooks.present && s.hooks.present(s.history[1]))++s.shown;else ++s.not_shown;
    playFields(s);
}

void fieldEnded() {
    auto& s=state();
    if(!s.on)return;
    // A prelude has two fields; a fight's frame, slowed down, has a few more. Else the fight's loop has ended.
    if(++s.fields_since_wait>(s.prelude?2u:6u))stop(s);
}
}

bool requested() {
    static const bool on=[] {
        if(const char* v=std::getenv("BT2_RUN_AHEAD"))return std::string_view(v)=="1";
        const char* setting=std::getenv("BT2_LOW_INPUT_LAG");
        return setting && std::string_view(setting)=="1" && !std::getenv("BT2_RERUN_CHECK");
    }();
    return on;
}

void install(EeRuntime& rt,Hooks hooks) {
    auto& s=state();
    s.installed=true;s.rt=&rt;s.hooks=std::move(hooks);
    rt.on_field_end=[previous=std::move(rt.on_field_end)] {
        if(previous)previous();
        fieldEnded();
    };
    if(rt.on_audio_field) {
        s.play_sound=std::move(rt.on_audio_field);
        rt.on_audio_field=[](std::span<const std::int16_t> pcm) {
            auto& s=state();
            if(s.prelude)s.sound.emplace_back(pcm.begin(),pcm.end());else s.play_sound(pcm);
        };
    }
    rt.on_pad_field=[](unsigned first,unsigned second,bool written) {
        auto& s=state();
        if(s.prelude)s.pads.push_back({first,second,written});
        return s.prelude;
    };
    rt.on_vif1_list_drawn=listDrawn;
}

bool hidingFlips() {return state().on;}

void flipped(const Registers& registers) {
    auto& s=state();
    // Two flips without the fight's wait: the fight's loop has ended. Flips are shown again, this one already.
    if(++s.flips_since_wait>=2 && s.on)stop(s);
    s.history[0]=s.history[1];s.history[1]=registers;if(s.known<2)++s.known;
}

void fightWait(EeRuntime& rt) {
    auto& s=state();
    if(!s.installed || !rt.openedPads())return;
    if(s.on && (s.prelude || s.flips_since_wait!=1))stop(s); // Not one flip a frame: not the fight's loop.
    s.fields_since_wait=s.flips_since_wait=0;
    if(s.hooks.allowed && !s.hooks.allowed()) {stop(s);return;}
    if(s.hooks.started)s.hooks.started();
    s.on=s.prelude=true;++s.frames;
}

}
