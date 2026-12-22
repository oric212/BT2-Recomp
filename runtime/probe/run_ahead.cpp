#include "probe/run_ahead.h"
#include "ee/ee_runtime.h"
#include "ee/frame_save.h"
#include "services/native_pad_state.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string_view>
#include <vector>

namespace run_ahead {

namespace {
enum class Mode {Off,Ahead,Redo}; // Redo: the frame ahead run again from the save, with input that came since.

struct State {
    bool installed=false;
    EeRuntime* rt=nullptr;
    Hooks hooks;
    Mode mode=Mode::Off;
    FrameSave save;
    unsigned slot=0;
    // The frame ahead's fields, played (paced and heard) once it is done: their sound, and how many were played.
    std::vector<std::vector<std::int16_t>> sound;unsigned fields=0,played=0;
    std::function<void(std::span<const std::int16_t>)> play_sound; // The run's own on_audio_field.
    std::vector<std::vector<std::int16_t>> heard; // Of a frame run again: the sound of the fields played before.
    std::chrono::steady_clock::time_point run_started{};double frame_ms=0; // What a frame costs the game's thread lately.
    // The controllers: as read at each field played, and how many of those reads the frame being run again has taken.
    std::vector<NativePadState> reads;std::size_t taken=0;
    NativePadState player;bool player_known=false;     // The controllers as the player holds them.
    std::uint16_t late_buttons=0xFFFF,late_buttons2=0xFFFF; // Buttons (active low) pressed in a frame that stood: also in the next.
    bool drew_readback=false;unsigned downloads=0;     // Whether the frame ahead read GS memory back.
    double rerun_ms=0;                                 // What a frame run again costs lately, its restore with it.
    unsigned fields_since_wait=0,flips_since_wait=0;
    std::array<Registers,2> history{};unsigned known=0; // The display registers of the last two flips shown in order.
    // Statistics, at the run's end.
    std::uint64_t frames=0,shown=0,not_shown=0,given_up=0,kept=0,redone=0,redrawn=0,put_off=0,sound_changed=0;
    double save_ms=0,restore_ms=0;
    ~State() {
        if(!installed || !frames)return;
        std::cerr<<std::dec<<"Run-ahead: "<<frames<<" fight frames run ahead, "<<shown<<" of their pictures shown ("<<not_shown
                 <<" not), "<<given_up<<" given up (the fight ended in them); "<<kept<<" kept as the game's own, "<<redone
                 <<" runs again for input that changed ("<<sound_changed<<" fields heard before with other sound; "<<redrawn<<" drawn again), "<<put_off<<" times input went into the next frame to stay on time; save "<<save_ms/double(frames)<<" ms a frame, restore "
                 <<(redone?restore_ms/double(redone):0.0)<<" ms a run again."<<std::endl;
    }
};
State& state() {static State s;return s;}

double millisecondsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
}

// The GS registers that hold drawing state, set again from the save after a restore: the renderer's copy of them went
// on with the frame ahead. Left out: the vertex kicks (XYZ2, XYZF2, XYZ3, XYZF3), TEX2 (a CLUT load), TEXFLUSH,
// TRXDIR (a transfer), HWREG, SIGNAL, FINISH, LABEL.
constexpr unsigned drawing_registers[]={0x00,0x01,0x02,0x03,0x06,0x07,0x08,0x09,0x0A,0x14,0x15,0x18,0x19,0x1A,0x1B,0x1C,0x22,
    0x34,0x35,0x36,0x37,0x3B,0x3D,0x40,0x41,0x42,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4A,0x4B,0x4C,0x4D,0x4E,0x4F,0x50,0x51,0x52};

void setRegistersAgain(EeRuntime& rt) {
    const auto saved=rt.gs_sink.state;
    if(saved.image_qwords_left || saved.download)return; // Inside a transfer: no tag may come between.
    std::vector<std::uint64_t> packet;
    const std::uint64_t count=std::size(drawing_registers);
    packet.push_back(count|(1ull<<15)|(1ull<<60)); // NLOOP, EOP, PACKED, one register: A+D.
    packet.push_back(0xE);
    for(const auto index:drawing_registers) {
        std::uint64_t value=saved.regs[index];
        if(index==0x06 || index==0x07)value&=~(7ull<<61); // TEX0 without its CLUT load (CLD 0): the CLUT is the renderer's.
        packet.push_back(value);packet.push_back(index);
    }
    rt.gs_sink.transfer({reinterpret_cast<const std::uint8_t*>(packet.data()),packet.size()*8});
    rt.gs_sink.state=saved; // TEX0's CLD as the game wrote it.
}

bool sameInput(const NativePadState& a,const NativePadState& b) {
    return a.pad.buttons==b.pad.buttons && a.pad.sticks==b.pad.sticks && a.pad2.buttons==b.pad2.buttons && a.pad2.sticks==b.pad2.sticks;
}

// Takes the controllers' input and their scripts' positions (not their modes or the service's buffers) into another state.
void takeControllers(NativePadState& to,const NativePadState& from) {
    const auto take=[](DualShock2& a,const DualShock2& b) {a.buttons=b.buttons;a.sticks=b.sticks;a.script=b.script;a.field=b.field;a.script_steps=b.script_steps;};
    take(to.pad,from.pad);take(to.pad2,from.pad2);
}

// Plays the next field of the frame ahead: waits for its deadline, its sound heard, then reads the controllers as the
// game's field would. Whether they are as the frame had them.
bool playField(EeRuntime& rt,State& s) {
    const auto n=s.played++;
    if(s.play_sound && n<s.sound.size())s.play_sound(s.sound[n]);
    if(!s.player_known) {s.player=*rt.openedPads();s.player_known=true;}
    rt.readPadInput(s.player);
    auto now=s.player;
    now.pad.buttons&=s.late_buttons;now.pad2.buttons&=s.late_buttons2;
    const bool same=sameInput(now,*rt.openedPads());
    s.reads.push_back(std::move(now));
    return same;
}

// The frame ahead is the game's own from here on: the controllers as the player holds them. `put_off`: with input it did not
// have, which the next frame gets, a button let go again meanwhile too.
void keep(EeRuntime& rt,State& s,bool put_off=false) {
    s.late_buttons=s.late_buttons2=0xFFFF;
    if(put_off)for(const auto& r:s.reads) {s.late_buttons&=r.pad.buttons;s.late_buttons2&=r.pad2.buttons;}
    if(s.player_known) {
        takeControllers(*rt.openedPads(),s.player);
        rt.openedPads()->pad.buttons&=s.late_buttons;rt.openedPads()->pad2.buttons&=s.late_buttons2;
    }
    s.reads.clear();s.sound.clear();s.heard.clear();s.fields=s.played=0;s.taken=0;
}

// Leaves run-ahead. A frame still ahead stays as the game's own, its fields played first.
void stop(EeRuntime& rt,State& s) {
    while(s.played<s.fields)playField(rt,s);
    if(rt.openedPads())keep(rt,s);
    s.mode=Mode::Off;s.known=0;s.player_known=false;rt.drawing_skipped=false;
}
}

bool requested() {
    static const bool on=[] {const char* v=std::getenv("BT2_RUN_AHEAD");return v && std::string_view(v)=="1";}();
    return on;
}

void install(EeRuntime& rt,Hooks hooks) {
    auto& s=state();
    s.installed=true;s.rt=&rt;s.hooks=std::move(hooks);
    auto previous=std::move(rt.on_field_end);
    rt.on_field_end=[previous] {
        if(previous)previous();
        fieldEnded();
    };
    if(rt.on_audio_field) {
        s.play_sound=std::move(rt.on_audio_field);
        rt.on_audio_field=[](std::span<const std::int16_t> pcm) {
            auto& s=state();
            if(s.mode==Mode::Off)s.play_sound(pcm);else s.sound.emplace_back(pcm.begin(),pcm.end());
        };
    }
    // A frame ahead has the controllers held; one run again has those read since at their fields, then the last held.
    rt.pad_input_instead=[](NativePadState& pads) {
        auto& s=state();
        if(s.mode==Mode::Off)return false;
        ++s.fields;
        if(s.mode==Mode::Redo && s.taken<s.reads.size())takeControllers(pads,s.reads[s.taken++]);
        return true;
    };
}

bool hidingFlips() {return state().mode!=Mode::Off;}
bool recording() {return state().mode!=Mode::Redo;}

void flipped(const Registers& registers) {
    auto& s=state();
    ++s.flips_since_wait;
    // Two flips without the fight's wait: the fight's loop has ended. Flips are shown again, this one already.
    if(s.mode!=Mode::Off && s.flips_since_wait>=2) {++s.given_up;stop(*s.rt,s);}
    // A frame run again repeats its flip: counted once.
    if(s.mode!=Mode::Redo) {s.history[0]=s.history[1];s.history[1]=registers;if(s.known<2)++s.known;}
}

void fieldEnded() {
    auto& s=state();
    if(s.mode==Mode::Off || ++s.fields_since_wait<=6)return;
    // No fight wait for six fields: the fight ended in this frame, which stays as the game's own.
    ++s.given_up;
    stop(*s.rt,s);
}

void fightWait(EeRuntime& rt,R5900Context& main) {
    auto& s=state();
    if(!s.installed || !rt.openedPads())return;
    if(s.mode!=Mode::Off) {
        // The frame ahead's picture is drawn (its list, sent after its flip): the game shows it at the flip after next,
        // displayed as at the frame ahead's own flip (the display alternates).
        if(s.mode==Mode::Ahead) {
            if(s.known==2 && s.history[0]!=s.history[1] && s.hooks.present && s.hooks.present(s.history[1]))++s.shown;else ++s.not_shown;
        }
        rt.drawing_skipped=false;
        const double ran=millisecondsSince(s.run_started);
        if(s.mode==Mode::Ahead) {s.frame_ms=std::max(ran,0.9*s.frame_ms);s.drew_readback=rt.gs_readback.downloads!=s.downloads;}
        else {
            s.rerun_ms=std::max(ran,0.9*s.rerun_ms);
            // The sound of its fields already played is what was heard, unless the input reached it already.
            for(std::size_t n=0;n<s.heard.size() && n<s.sound.size();++n)s.sound_changed+=s.heard[n]!=s.sound[n];
        }
        // Its fields in the game's time. Input as the frame had it: the frame is what the game would run now, and stays.
        // Changed input: the same frame again from the save, with the controllers as read; after an earlier field when that
        // fits before the next deadline, else after the last. Where it and the next frame ahead would not be done by the next
        // deadline, the frame stands as it is and the next one gets the input: a frame later, as without run-ahead, on time.
        const auto left=[&] {return s.hooks.time_left_ms?s.hooks.time_left_ms():1e9;};
        const double again=s.rerun_ms>0?s.rerun_ms:s.frame_ms;
        bool changed=false;
        while(s.played<s.fields) {
            changed|=!playField(rt,s);
            if(!changed)continue;
            if(s.played<s.fields) {if(left()<again+2)continue;}
            else if(left()<again+s.frame_ms+2) {++s.put_off;break;}
            // The game never shows this run: nothing is drawn (as RetroArch's preemptive frames and the BT3 port's rollback),
            // unless the frame reads GS memory back. BT2_RUN_AHEAD_REDRAW=1: always drawn (the gate's exact comparison).
            static const bool redraw=std::getenv("BT2_RUN_AHEAD_REDRAW") && std::string_view(std::getenv("BT2_RUN_AHEAD_REDRAW"))=="1";
            const bool drawing=redraw || s.drew_readback;
            s.run_started=std::chrono::steady_clock::now();
            s.save.restore(rt,main,drawing);
            s.restore_ms+=millisecondsSince(s.run_started);
            if(drawing) {
                // GS memory as before the frame, for what the game reads back and effects that build on the last picture.
                if(s.hooks.take_gs)s.hooks.take_gs(s.slot);
                setRegistersAgain(rt);++s.redrawn;
            }
            rt.drawing_skipped=!drawing;
            s.heard.assign(s.sound.begin(),s.sound.begin()+std::min<std::size_t>(s.played,s.sound.size()));
            s.mode=Mode::Redo;s.fields_since_wait=0;s.flips_since_wait=0;s.fields=0;s.taken=0;s.sound.clear();++s.redone;
            return;
        }
        ++s.kept;keep(rt,s,changed);
        if(s.flips_since_wait!=1) {stop(rt,s);return;} // Not one flip a frame: not the fight's loop.
    }
    if(s.hooks.allowed && !s.hooks.allowed()) {stop(rt,s);return;}
    // The next frame runs ahead.
    const auto start=std::chrono::steady_clock::now();
    s.save.save(rt,main);
    s.save_ms+=millisecondsSince(start);
    if(s.hooks.keep_gs)s.slot=s.hooks.keep_gs();
    if(s.hooks.started)s.hooks.started(s.slot);
    s.mode=Mode::Ahead;s.fields_since_wait=0;s.flips_since_wait=0;++s.frames;
    s.downloads=rt.gs_readback.downloads;
    s.run_started=start; // Its save with it.
}

}
