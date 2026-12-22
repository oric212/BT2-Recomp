#include "ee/ee_runtime.h"
#include "services/native_pad_state.h"
#include "services/pad_block.h"
#include <array>
#include <cstdlib>

// Native controller service in place of DBCMAN (servers 0x80001300 main, 0x8000131C, 0x8000131E
// port 1, 0x8000131F port 0). One DualShock 2 is connected to port 0 and port 1 is empty. All
// requests carry 144 bytes (36 words) in and out; rules as DBCMAN answered them (traced 2026-10-11):
// - 0x80001363 init: {0x310}.
// - 0x80001304 init: {1, table}; a 128-byte socket table is written to the EE table address.
// - 0x80001301 open slot: echo, with word 9 = slot (word 2). Words 10/11 are the slot's two EE
//   receive buffers.
// - 0x80001303 attach: echo, with word 1 cleared.
// - 0x8000131A device query {port, query, ...}: port 0 answers word 2 = 1 and word 3 = 3 (query
//   0x1038002) or 1 (query 0x101800C); port 1 is unchanged. Word 35 is the result.
// - port requests (services 0x8000131E/F) {port, ...}: echo; word 35 is the result.
// Results: 1 for the connected port 0, -23 for the empty port 1.
// With BT2_PAD2_SCRIPT or live input for port 2 (the player's setting "Player 2 controller", or BT2_PAD2_LIVE in
// tool runs), port 1 (the game's port 2) answers as connected too, and its slot's buffers get that controller's blocks.
// The service's state: services/native_pad_state.h.

namespace {
constexpr std::uint32_t dbc_main=0x80001300,dbc_port1=0x8000131E,dbc_port0=0x8000131F;
constexpr std::uint32_t dbc_init_version=0x80001363,dbc_init_table=0x80001304,dbc_open=0x80001301,dbc_attach=0x80001303,dbc_query=0x8000131A;
constexpr std::uint32_t dbc_version=0x310,dbc_connected=1,dbc_no_device=static_cast<std::uint32_t>(-23);
constexpr unsigned dbc_words=36,dbc_result=35;
constexpr unsigned pad_detection_fields=27; // DBCMAN's detection and DualShock 2 mode setup.
// DBCMAN's initial socket table; 0x82640 is an IOP handle the game keeps and passes back.
constexpr std::array<std::uint32_t,32> dbc_initial_table={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,0,0x82640,0xFFFFFFFF,0xFFFFFFFF,0,0,0,0,1,1,0,0x82640};
// The table once DBCMAN has detected the DualShock 2 (written with the first pad transfer); 0x82290
// is another kept IOP handle.
constexpr std::array<std::uint32_t,32> dbc_detected_table={1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,3,1,0,0x82640,0,0,0xFFFFFF00,0xFFFFFFFF,0x82290,1,1,1,0,0x82640};
}

bool EeRuntime::nativePadCall(std::uint8_t* rdram,R5900Context* context,const SifRpcRequest& r,const NativeServer& server) {
    if(r.send_size!=dbc_words*4 || r.recv_size!=dbc_words*4 || r.receive!=r.send_source)throw UnsupportedSyscall(0x77,context->pc);
    auto& state=nativePadState();
    std::array<std::uint32_t,dbc_words> w;for(unsigned n=0;n<dbc_words;++n)w[n]=read32(rdram,r.send_source+n*4);
    const auto port_result=[&](std::uint32_t port){return port==0 || state.second?dbc_connected:dbc_no_device;};
    bool startup=false;
    if(server.id==dbc_main) {
        switch(r.rpc_number) {
        case dbc_init_version: w={};w[0]=dbc_version;startup=true;break;
        case dbc_init_table: {
            const auto table=w[1];checkMemory(rdram,table,128);state.table=table;
            for(unsigned n=0;n<dbc_initial_table.size();++n)write32(rdram,table+n*4,dbc_initial_table[n]);
            w[0]=1;startup=true;break;
        }
        case dbc_open:
            if(w[2]>1)throw UnsupportedSyscall(0x77,context->pc);
            w[9]=w[2];
            if(w[2]==0){if(!state.table)throw UnsupportedSyscall(0x77,context->pc);state.buffers={w[10],w[11]};state.open=true;}
            if(w[2]==1 && state.second){state.buffers2={w[10],w[11]};state.open2=true;}
            startup=true;break;
        case dbc_attach: w[1]=0;break;
        case dbc_query:
            if(w[1]!=0x1038002 && w[1]!=0x101800C)throw UnsupportedSyscall(0x77,context->pc);
            if(w[0]==0 || state.second){w[2]=1;w[3]=w[1]==0x1038002?3:1;}
            w[dbc_result]=port_result(w[0]);break;
        default: throw UnsupportedSyscall(0x77,context->pc);
        }
    } else if(server.id==dbc_port0 || server.id==dbc_port1) {
        if(w[0]>1)throw UnsupportedSyscall(0x77,context->pc);
        w[dbc_result]=port_result(w[0]);
    } else throw UnsupportedSyscall(0x77,context->pc);
    for(unsigned n=0;n<dbc_words;++n)write32(rdram,r.receive+n*4,w[n]);
    completeNativeCall(rdram,context,r,server);
    ++native_pad_requests;context->r[2].low=submitSifDma(context);
    if(startup)++dbc_rpc_calls;
    else if(server.id==dbc_main)++dbc_main_calls;
    else ++dbc_port_calls;
    return true;
}

NativePadState& EeRuntime::nativePadState() {
    if(!native_pad_) {
        native_pad_=std::make_shared<NativePadState>();
        // Repeatable input (pad_script.h); live input takes its place.
        if(const char* script=std::getenv("BT2_PAD_SCRIPT");script && !on_pad_input)native_pad_->pad.script=PadScript::parse(script);
        if(const char* script=std::getenv("BT2_PAD2_SCRIPT");script && !on_pad2_input) {native_pad_->pad2.script=PadScript::parse(script);native_pad_->second=true;}
        if(on_pad2_input)native_pad_->second=true;
    }
    return *native_pad_;
}

bool EeRuntime::padButtonsHeld() const {
    return native_pad_ && native_pad_->pad.buttons!=0xFFFF;
}

std::optional<PadInput> EeRuntime::padHeld(unsigned port) const {
    if(!native_pad_ || (port && !native_pad_->second))return std::nullopt;
    const auto& pad=port?native_pad_->pad2:native_pad_->pad;
    return PadInput{std::uint16_t(~pad.buttons),pad.sticks};
}

// The controllers' input for this field: a pad script's step, then the live input (each port's own).
void EeRuntime::readPadInput(NativePadState& state) {
    const auto steps=state.pad.script_steps;
    state.pad.advanceField(); // Scripted input changes at field starts; fields count every VBlank.
    if(on_pad_step && state.pad.script_steps!=steps)on_pad_step(state.pad.field,{std::uint16_t(~state.pad.buttons),state.pad.sticks});
    if(state.second) {
        state.pad2.advanceField();
        if(on_pad2_input) {
            const auto input=on_pad2_input();
            const PadInput before{std::uint16_t(~state.pad2.buttons),state.pad2.sticks};state.pad2.hold(input);
            if(on_pad2_change && input!=before)on_pad2_change(state.pad2.field,input);
        }
    }
    if(on_pad_input) {
        const auto input=on_pad_input();
        const PadInput before{std::uint16_t(~state.pad.buttons),state.pad.sticks};state.pad.hold(input);
        if(on_pad_change && input!=before)on_pad_change(state.pad.field,input);
    }
}

void EeRuntime::nativePadVblank(std::uint8_t* rdram) {
    auto& state=nativePadState();
    const bool written=state.open && state.fields_open+1>=pad_detection_fields;
    if(!on_pad_field || !on_pad_field(state.transfers,state.transfers2,written))readPadInput(state);
    if(!state.open || ++state.fields_open<pad_detection_fields)return;
    if(!state.transfers) {
        // Detection complete: the socket table reports the connected device.
        checkMemory(rdram,state.table,128);
        for(unsigned n=0;n<dbc_detected_table.size();++n)write32(rdram,state.table+n*4,dbc_detected_table[n]);
        if(state.second)write32(rdram,state.table+4,1);
    }
    writePadBlocks(state,state.transfers,state.transfers2);
    ++state.transfers;++native_pad_transfers;
    if(state.open2)++state.transfers2;
}

void EeRuntime::writePadBlocks(NativePadState& state,unsigned first,unsigned second) {
    auto* const rdram=memory_.data();
    const auto buffer=state.buffers[first%2];checkMemory(rdram,buffer,128);
    // Presses made for the player go into what the game reads this field only (the buttons are active low).
    const std::uint16_t own=state.pad.buttons;
    if(pad_presses)state.pad.buttons&=std::uint16_t(~pad_presses());
    const auto block=nativePadBlock(state.pad,first);
    state.pad.buttons=own;
    for(unsigned n=0;n<block.size();++n)write32(rdram,buffer+n*4,block[n]);
    if(state.open2) {
        const auto buffer2=state.buffers2[second%2];checkMemory(rdram,buffer2,128);
        const auto block2=nativePadBlock(state.pad2,second+1);
        for(unsigned n=0;n<block2.size();++n)write32(rdram,buffer2+n*4,block2[n]);
    }
}
