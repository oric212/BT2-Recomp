#include "probe/run_ahead.h"
#include "ee/ee_runtime.h"
#include "ee/frame_save.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string_view>
#include <vector>

namespace run_ahead {

namespace {
enum class Mode {Off,Ahead,Real};

struct State {
    bool installed=false;
    EeRuntime* rt=nullptr;
    Hooks hooks;
    Mode mode=Mode::Off;
    FrameSave save;
    unsigned readbacks_at_save=0,slot=0;
    unsigned fields_since_wait=0,flips_since_wait=0;
    std::array<Registers,2> history{};unsigned known=0; // The display registers of the last two flips shown in order.
    // Statistics, at the run's end.
    std::uint64_t frames=0,shown=0,not_shown=0,given_up=0,gs_put_back=0;
    double save_ms=0,restore_ms=0;
    ~State() {
        if(!installed || !frames)return;
        std::cerr<<std::dec<<"Run-ahead: "<<frames<<" fight frames run ahead, "<<shown<<" of their pictures shown ("<<not_shown
                 <<" not), "<<given_up<<" given up (the fight ended in them), GS memory put back "<<gs_put_back<<" times; save "
                 <<save_ms/double(frames)<<" ms, restore "<<restore_ms/double(frames)<<" ms a frame."<<std::endl;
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

void stop(EeRuntime& rt,State& s) {
    s.mode=Mode::Off;rt.pad_input_held=false;s.known=0;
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
}

bool ahead() {return state().mode==Mode::Ahead;}
bool hidingFlips() {return state().mode!=Mode::Off;}
bool recording() {return state().mode!=Mode::Real;}

void flipped(const Registers& registers) {
    auto& s=state();
    ++s.flips_since_wait;
    // Two flips without the fight's wait: the fight's loop has ended. Flips are shown again, this one already.
    if(s.mode!=Mode::Off && s.flips_since_wait>=2) {if(s.mode==Mode::Ahead)++s.given_up;stop(*s.rt,s);}
    // A real frame's flip repeats the frame ahead's: only the frames ahead's (and those outside run-ahead) count.
    if(s.mode!=Mode::Real) {s.history[0]=s.history[1];s.history[1]=registers;if(s.known<2)++s.known;}
}

void fieldEnded() {
    auto& s=state();
    if(s.mode==Mode::Off || ++s.fields_since_wait<=6)return;
    // No fight wait for six fields: the fight ended in this frame. A frame ahead stays, as the game's real frame.
    if(s.mode==Mode::Ahead)++s.given_up;
    stop(*s.rt,s);
}

void fightWait(EeRuntime& rt,R5900Context& main) {
    auto& s=state();
    if(!s.installed)return;
    if(s.mode==Mode::Ahead) {
        // The frame ahead's picture is drawn (its list, sent after its flip): the game shows it at the flip after next,
        // displayed as at the frame ahead's own flip (the display alternates).
        if(s.known==2 && s.history[0]!=s.history[1] && s.hooks.present && s.hooks.present(s.history[1]))++s.shown;else ++s.not_shown;
        const bool read_back=rt.gs_readback.downloads!=s.readbacks_at_save;
        const auto start=std::chrono::steady_clock::now();
        s.save.restore(rt,main);
        s.restore_ms+=millisecondsSince(start);
        // GS memory as the real frame before left it: the frame ahead's drawing stays out of what the game reads back and
        // of the effects that build on the last frame's picture. BT2_RUN_AHEAD_GS=readbacks: only after a readback (a study).
        static const bool only_readbacks=std::getenv("BT2_RUN_AHEAD_GS") && std::string_view(std::getenv("BT2_RUN_AHEAD_GS"))=="readbacks";
        if((read_back || !only_readbacks) && s.hooks.take_gs) {s.hooks.take_gs(s.slot);++s.gs_put_back;}
        s.mode=Mode::Real;s.fields_since_wait=0;s.flips_since_wait=0; // Before the registers: they are the real frame's input.
        setRegistersAgain(rt);
        rt.pad_input_held=false;
        return;
    }
    // After a real frame (or the first fight frame): the next one runs ahead, unless it may not.
    if(s.mode==Mode::Real && s.flips_since_wait!=1) {stop(rt,s);return;} // Not one flip a frame: not the fight's loop.
    if(s.hooks.allowed && !s.hooks.allowed()) {stop(rt,s);return;}
    const auto start=std::chrono::steady_clock::now();
    s.save.save(rt,main);
    s.save_ms+=millisecondsSince(start);
    if(s.hooks.keep_gs)s.slot=s.hooks.keep_gs();
    if(s.hooks.started)s.hooks.started(s.slot);
    s.readbacks_at_save=rt.gs_readback.downloads;
    rt.pad_input_held=true;
    s.mode=Mode::Ahead;s.fields_since_wait=0;s.flips_since_wait=0;++s.frames;
}

}
