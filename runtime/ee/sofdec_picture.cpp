#include "ee/sofdec_picture.h"
#include "ee/ee_runtime.h"
#include "ee/native_functions.h"
#include <array>
#include <cstring>
#include <initializer_list>
#include <stdexcept>
#include <string>

// The film library's picture decode as host code (sofdec_picture.h). Each member stands for one guest function (its
// address in the comment) and has the same effects: the object's fields, the IPU's and the DMA channels' registers
// (written and read through the runtime, in the same order, since a read of IPU_TOP can pull input), main RAM,
// the scratchpad and the decoder thread's stack frames (dead after the call, written as the game does). The error
// reports, the input refill and the dual-prime and field-picture prediction paths, which the films do not reach,
// run the generated functions.
namespace {
using u8=std::uint8_t;using u32=std::uint32_t;using s32=std::int32_t;using u64=std::uint64_t;using u16=std::uint16_t;

constexpr u32 picture_address=0x318FC8;
constexpr u32 ipu_cmd=0x10002000,ipu_ctrl=0x10002010,ipu_bp=0x10002020,ipu_top=0x10002030;
constexpr u32 from_chcr=0x1000B000,from_madr=0x1000B010,from_qwc=0x1000B020,to_chcr=0x1000B400,to_qwc=0x1000B420;
constexpr u32 spr_chcr=0x1000D400,spr_qwc=0x1000D420,spr_tadr=0x1000D430,spr_sadr=0x1000D480;
constexpr u32 luma_kernels=0x368228,chroma_kernels=0x368248,chain=0x3A6D80;
// The guest functions the replacement still calls (paths the films do not take).
constexpr u32 refill_input=0x3164C8,input_error=0x317C40,decode_error=0x317CE0,report=0x317DA8,report_value=0x317E00,
    build_jobs_generated=0x317FC8;
// Kernel addresses in table order: luma, then chroma; index (average << 2) | (horizontal half << 1) | vertical half.
constexpr std::array<u32,16> kernel_addresses{0x31AAF8,0x31AC08,0x31AD90,0x31AEF8,0x31B0F0,0x31B240,0x31B408,0x31B5B0,
    0x31AB70,0x31ACC0,0x31AE40,0x31AFF0,0x31B190,0x31B320,0x31B4E0,0x31B6D0};

NativeFunction generated_picture=nullptr;

s32 asSigned(u32 value) {return static_cast<s32>(value);}
u64 extend(u32 value) {return static_cast<u64>(static_cast<std::int64_t>(static_cast<s32>(value)));}

class Decoder {
public:
    Decoder(EeRuntime& runtime,u8* rdram,R5900Context* context)
        :rt_(runtime),rdram_(rdram),ctx_(context),ram_(runtime.memory()),spr_(runtime.scratchpad()),
         o_(static_cast<u32>(context->r[4].low)),entry_sp_(static_cast<u32>(context->r[29].low)),object_(at(o_,object_size)) {}

    u32 picture(); // 0x318FC8

private:
    // The decoder object's fields end below 0x880 (the input state at 0x878, 0x87C).
    static constexpr u32 object_size=0x880;
    EeRuntime& rt_;u8* rdram_;R5900Context* ctx_;std::span<u8> ram_,spr_;u32 o_,entry_sp_;u8* object_;

    // Guest memory: main RAM through any of its segments (cached, uncached, uncached accelerated) and the scratchpad.
    u8* at(u32 address,u32 size) {
        if(std::size_t(address)+size<=ram_.size())return ram_.data()+address; // Plain main RAM, the usual case.
        return atOther(address,size);
    }
    u8* atOther(u32 address,u32 size); // The scratchpad and RAM's other segments; out of line, so at() inlines.
    u32 lw(u32 a) {u32 v;std::memcpy(&v,at(a,4),4);return v;}
    void sw(u32 a,u32 v) {std::memcpy(at(a,4),&v,4);}
    // The object's fields through its host address, resolved once (it does not move during a call).
    u32 field(u32 offset) {u32 v;std::memcpy(&v,object_+offset,4);return v;}
    void setField(u32 offset,u32 v) {std::memcpy(object_+offset,&v,4);}
    u32 job(u32 offset) {return o_+offset+field(0x820)*0x140;} // The current buffer's job record field.
    u32 reg(u32 address) {
        u32 v=0;
        if(!rt_.ipuRead(address,v))throw std::runtime_error("Sofdec picture: register read refused "+std::to_string(address));
        return v;
    }
    u64 reg64(u32 address) {const u64 low=reg(address);return low|(u64(reg(address+4))<<32);}
    void setReg(u32 address,u32 v) {
        if(!rt_.ipuWrite(address,v))throw std::runtime_error("Sofdec picture: register write refused "+std::to_string(address));
    }

    // A generated function called from here: arguments in a0-a3 and t0-t3, the stack pointer below the row's
    // frame (shallower than the game's own calls), the return address the game's call site has.
    u32 call(u32 target,u32 resume,std::initializer_list<u32> arguments) {
        auto& c=*ctx_;
        const auto sp=c.r[29].low;
        unsigned n=0;for(const auto a:arguments)c.r[n<4?4+n:8+n-4].low=extend(a),++n;
        c.r[29].low=extend(rowFrame()-0x100);c.r[31].low=extend(resume);
        rt_.dispatchGuestBranch(rdram_,ctx_,target,resume-8,resume,PS2Runtime::GuestBranchKind::DirectCall,"JAL");
        c.r[29].low=sp;
        return static_cast<u32>(c.r[2].low);
    }
    u32 rowFrame() const {return entry_sp_-0x80-0xE0;} // 0x319208's stack frame, where its locals live.

    // Bitstream (0x31A6C8, 0x31A1D0, 0x31A338, 0x31A4B8, 0x31A5A0, 0x31A630).
    void waitIdle();
    void waitBusy();
    u32 commandResult();
    bool pollInput(int& tries,int limit,u32 refill_resume,u32 refill_resume2,u32 error_resume);
    u32 getBits(u32 n);
    u32 showBits(u32 n);
    void skipBits(u32 n);
    void topBits();
    void topBitsAfterWait(); // The picture's and the row's form of it.
    s32 vlc(u32 command);
    void align();
    // Headers and vectors (0x31B888, 0x31A058, 0x319B00, 0x319960, 0x319538, 0x31A708).
    u32 slice(u32 mbaddr,u32 increment,u32 pmv);
    s32 addressIncrement();
    u32 macroblockHeader(u32 type,u32 motion,u32 dct,u32 pmv,u32 select,u32 dmv);
    void motionVectors(u32 pmv,u32 dmv,u32 select,u32 s,u32 count,u32 format,u32 h_size,u32 v_size,u32 dmv_flag,u32 field);
    void motionVector(u32 pmv,u32 dmv,u32 h_size,u32 v_size,u32 dmv_flag,u32 field,u32 full_pel);
    u32 skipped(u32 pmv,u32 motion,u32 select,u32 type);
    // Blocks and prediction (0x3186D0, 0x317FC8, 0x318920, 0x31A978, 0x31B7E8, 0x318DA8).
    u32 startBlocks(u32 mbaddr,u32 increment,u32 type,u32 motion,u32 pmv,u32 select,u32 dmv);
    void buildJobs(u32 x,u32 y,u32 type,u32 motion,u32 pmv,u32 select,u32 dmv);
    void buildJob(u32 reference,u32 select,u32 a3,u32 t0,u32 rows,u32 x,u32 y,u32 mvx,u32 mvy,u32 field,u32 average);
    void copyReferences();
    void startOutput(u32 address,u32 bytes);
    void finish(u32 buffer);
    void kernel(u32 address,u32 descriptor,u32 resume);
    u32 row(u32 count);
    // Output (0x31A8B8, 0x31A7C8).
    void pack(u32 destination,u32 source);
    void packSum(u32 destination,u32 prediction,u32 residual);
    // Prediction kernels.
    void storeHalves(u32 a,const u16* v,unsigned count) {std::memcpy(at(a&~15u,count*2),v,count*2);}
    void loadHalves(u32 a,u16* v,unsigned count) {std::memcpy(v,at(a&~15u,count*2),count*2);}
    void lumaWindow(u32 l,u32 r,u32 shift,u16* out,unsigned count); // count 16 or 17 values from the shift on.
    void chromaWindow(u32 l,u32 r,u32 shift,u16* out,unsigned count); // count 8 or 9.
    void lumaKernel(u32 d,unsigned mode,bool average);
    void chromaKernel(u32 d,unsigned mode,bool average);
};

u8* Decoder::atOther(u32 address,u32 size) {
    if((address>>28)==7) {
        const u32 offset=address&0x3FFF;
        if(offset+size>spr_.size())throw std::runtime_error("Sofdec picture: scratchpad access past its end");
        return spr_.data()+offset;
    }
    const u32 segment=address>>28,offset=address&0x0FFFFFFF;
    if((segment!=0 && segment!=2 && segment!=3) || std::size_t(offset)+size>ram_.size())
        throw std::runtime_error("Sofdec picture: unsupported address "+std::to_string(address));
    return ram_.data()+offset;
}

// 0x31A6C8 (and 0x31C7F8): waits while the IPU is busy without an error.
void Decoder::waitIdle() {
    if((reg(ipu_ctrl)&0x80004000u)!=0x80000000u)return;
    waitBusy();
}

// The wait loops' input check (0x31A1D0 and 0x31A338): when the last command reads the bitstream and the input
// holds fewer than 32 bits with the toIPU channel idle, the input is refilled; past `limit` tries, too. False when
// the refill reports the end of the input (an error report followed).
bool Decoder::pollInput(int& tries,int limit,u32 refill_resume,u32 refill_resume2,u32 error_resume) {
    const u32 bp=reg(ipu_bp),kind=field(0x82C);
    const u32 available=((bp&0xFF00u)>>1)+((bp&0x30000u)>>9)-(bp&0x7Fu);
    s32 count=tries;
    if((kind==0x20000000u || kind==0x30000000u || kind==0x40000000u) && available<32 && reg(to_qwc)==0) {
        call(refill_input,refill_resume,{field(0x868)});
        tries=0;
        if(field(0x878)) {call(input_error,error_resume,{static_cast<u32>(ctx_->r[4].low)});return false;}
        count=0;
    }
    ++tries;
    if(count<limit+1)return true;
    call(refill_input,refill_resume2,{field(0x868)});
    tries=0;
    if(!field(0x878))return true;
    call(input_error,error_resume,{static_cast<u32>(ctx_->r[4].low)});
    return false;
}

// 0x31A1D0.
void Decoder::waitBusy() {
    if((reg(ipu_ctrl)&0x80004000u)==0x80000000u) {
        int tries=0;
        do {if(!pollInput(tries,5000,0x31A2B4,0x31A2D8,0x31A2EC))break;}
        while((reg(ipu_ctrl)&0x80004000u)==0x80000000u);
    }
    setField(0x82C,0);
}

// 0x31A338: the command's result once it is done (IPU_CMD's low word).
u32 Decoder::commandResult() {
    u64 result=reg64(ipu_cmd);
    if(std::int64_t(result)>=0 || (reg(ipu_ctrl)&0x4000u)) {setField(0x82C,0);return u32(result);}
    int tries=0;
    for(;;) {
        if(!pollInput(tries,500,0x31A424,0x31A448,0x31A45C))break;
        result=reg64(ipu_cmd);
        if(std::int64_t(result)>=0)break;
        if(reg(ipu_ctrl)&0x4000u)break;
    }
    setField(0x82C,0);
    return u32(result);
}

// The bit cache after a VLC decode (0x31A058, 0x319B00, 0x319538): the next 32 bits and how many of them hold.
void Decoder::topBits() {
    const u32 bp=reg(ipu_bp);const u64 top=reg64(ipu_top);
    setField(0x848,u32(top));
    setField(0x84C,std::int64_t(top)>=0?32u:(0u-(bp&31u))&31u);
}
void Decoder::topBitsAfterWait() {topBits();} // 0x318FC8 and 0x319208 compute the same count.

// A VLC decode (VDEC): its value, sign-extended from 16 bits; field 0x12C flags an invalid code.
s32 Decoder::vlc(u32 command) {
    waitIdle();
    setReg(ipu_cmd,command);
    setField(0x828,0);setField(0x82C,0x30000000u);
    const u32 result=commandResult();
    topBits();
    setField(0x12C,result==0);
    return static_cast<std::int16_t>(result&0xFFFFu);
}

// 0x31A4B8: n bits (FDEC), refreshing the 32-bit cache first when it is stale or short.
u32 Decoder::getBits(u32 n) {
    waitIdle();
    if(field(0x828) || asSigned(field(0x84C))<asSigned(n)) {
        setReg(ipu_cmd,0x40000000u);
        setField(0x828,0);setField(0x82C,0x40000000u);
        setField(0x848,commandResult());
    }
    setField(0x84C,32);
    const u32 command=n|0x40000000u;
    const u32 cache=field(0x848);
    setReg(ipu_cmd,command);
    setField(0x82C,command&0xF0000000u);
    const u32 value=cache>>((32-n)&31);
    const u32 kind=command&0xF0000000u;
    setField(0x828,(kind==0x20000000u || kind==0x30000000u || kind==0x40000000u)?0u:1u);
    setField(0x848,commandResult());
    return value;
}

// 0x31A5A0: the next n bits without consuming them.
u32 Decoder::showBits(u32 n) {
    if(field(0x828) || asSigned(field(0x84C))<asSigned(n)) {
        waitIdle();
        setReg(ipu_cmd,0x40000000u);
        setField(0x828,0);setField(0x82C,0x40000000u);
        setField(0x848,commandResult());
        setField(0x84C,32);
    }
    return field(0x848)>>((0u-n)&31);
}

// 0x31A630 (and 0x31A700, 0x31C830): skips n bits.
void Decoder::skipBits(u32 n) {
    waitIdle();
    const u32 command=n|0x40000000u;
    setReg(ipu_cmd,command);
    const u32 kind=command&0xF0000000u;
    setField(0x82C,kind);
    setField(0x828,(kind==0x20000000u || kind==0x30000000u || kind==0x40000000u)?0u:1u);
    const u32 result=commandResult();
    setField(0x84C,32);setField(0x848,result);
}

// 0x31C998: to the next byte boundary.
void Decoder::align() {
    waitIdle();
    const u32 n=(0u-(reg(ipu_bp)&7u))&7u;
    if(n)skipBits(n);
}

// 0x31A058: the macroblock address increment, with stuffing and escapes.
s32 Decoder::addressIncrement() {
    s32 total=0;
    for(;;) {
        const s32 code=vlc(0x30000000u);
        if(code==0x22)continue;
        if(u32(code)<0x23) {
            if(code) {total+=code;return total;}
            const u32 next=showBits(11);
            if(field(0x858) && next==0xF) {skipBits(11);continue;}
            call(report_value,0x31A190,{o_,0x3822A0,0});
            setField(0x12C,1);
            return 1;
        }
        if(code!=0x23) {total+=code;return total;}
        total+=0x21;
    }
}

// 0x31B888: the slice header; writes the row's first macroblock address and increment. 0, or 1 or 2 on errors.
u32 Decoder::slice(u32 mbaddr,u32 increment,u32 pmv) {
    setField(0x12C,0);
    align();
    while(showBits(24)!=1 && !field(0x878))skipBits(8);
    const u32 code=showBits(32);
    if(code-0x101u>=0xAFu) {call(report_value,0x31B91C,{o_,0x3822D8,code});return 2;}
    skipBits(32);
    setField(0x1C4,getBits(5));
    if(getBits(1)) {
        getBits(1);skipBits(7);
        while(getBits(1))skipBits(8);
    }
    const s32 first=addressIncrement();
    sw(increment,u32(first));
    if(field(0x12C)) {call(report,0x31B9B4,{o_,0x382300});return 1;}
    const u32 row_number=(code&0xFF)-1;
    sw(mbaddr,row_number*field(0x13C)+u32(first)-1);
    sw(increment,1);
    setField(0x1C0,1);
    for(u32 i=0;i<32;i+=4)sw(pmv+i,0);
    return 0;
}

// 0x319538: one motion vector's two components (horizontal, then vertical) predicted from and written to pmv.
void Decoder::motionVector(u32 pmv,u32 dmv,u32 h_size,u32 v_size,u32 dmv_flag,u32 field_flag,u32 full_pel) {
    const auto component=[&](u32 at,u32 size,bool halve) {
        const s32 code=vlc(0x38000000u);
        const u32 residual=(size && code)?getBits(size):0u;
        if(halve)sw(at,u32(asSigned(lw(at))>>1));
        s32 prediction=asSigned(lw(at));
        if(full_pel)prediction>>=1;
        const s32 range=16<<size;
        s32 value=prediction;
        if(code>0) {
            value=prediction+1+((code-1)<<size)+s32(residual);
            if(value>=range)value-=range*2;
        } else if(code<0) {
            value=prediction-1-((~code)<<size)-s32(residual);
            if(value<-range)value+=range*2;
        }
        sw(at,u32(full_pel?value*2:value));
    };
    component(pmv,h_size,false);
    if(dmv_flag)sw(dmv,u32(vlc(0x3C000000u)));
    component(pmv+4,v_size,field_flag!=0);
    if(field_flag)sw(pmv+4,lw(pmv+4)<<1);
    if(dmv_flag)sw(dmv+4,u32(vlc(0x3C000000u)));
}

// 0x319960: an MPEG-2 macroblock's vectors for one direction s (0 forward, 1 backward).
void Decoder::motionVectors(u32 pmv,u32 dmv,u32 select,u32 s,u32 count,u32 format,u32 h_size,u32 v_size,u32 dmv_flag,
                            u32 field_flag) {
    if(count==1) {
        if(!format && !dmv_flag) {
            const u32 bit=getBits(1);
            sw(select+s*4+8,bit);sw(select+s*4,bit);
        }
        const u32 first=pmv+s*8;
        motionVector(first,dmv,h_size,v_size,dmv_flag,field_flag,0);
        sw(first+0x10,lw(first));sw(first+0x14,lw(first+4));
        return;
    }
    sw(select+s*4,getBits(1));
    motionVector(pmv+s*8,dmv,h_size,v_size,dmv_flag,field_flag,0);
    sw(select+s*4+8,getBits(1));
    motionVector(pmv+s*8+0x10,dmv,h_size,v_size,dmv_flag,field_flag,0);
}

// 0x319B00: the macroblock's type, motion type, DCT type, quantiser and vectors; starts its block decode (BDEC)
// into the current buffer's residual area. 1, or 0 when the stream is invalid.
u32 Decoder::macroblockHeader(u32 type,u32 motion,u32 dct,u32 pmv,u32 select,u32 dmv) {
    setReg(ipu_ctrl,(reg(ipu_ctrl)&0xF8FFFFFFu)|(field(0x160)<<24));
    waitIdle();
    setReg(ipu_cmd,0x34000000u);
    setField(0x828,0);setField(0x82C,0x30000000u);
    const u32 result=commandResult();
    topBits();
    setField(0x12C,result==0);
    const s32 code=static_cast<std::int16_t>(result&0xFFFFu);
    sw(type,u32(code));
    if(!code) {call(report,0x319C14,{o_,0x382280});setField(0x12C,1);return 0;}
    if(code&0xC) {
        if(field(0x184)==3 && field(0x18C))sw(motion,2);
        else sw(motion,getBits(2));
    } else if((code&1) && field(0x190))
        sw(motion,(field(0x184)^3)?1u:2u);
    const u32 structure=field(0x184),motion_type=lw(motion);
    u32 count,format;
    if(structure==3) {count=(motion_type==1)?2u:1u;format=motion_type==2;}
    else {count=(motion_type==2)?2u:1u;format=0;}
    const u32 dmv_flag=motion_type==3;
    const u32 field_flag=format?0u:u32(structure==3);
    u32 dct_value=0;
    if(structure==3 && !field(0x18C) && (lw(type)&3))dct_value=getBits(1);
    sw(dct,dct_value);
    if(lw(type)&0x10)setField(0x1C4,getBits(5));
    u32 flags=lw(type);
    if((flags&8) || ((flags&1) && field(0x190))) {
        if(field(0x858))motionVectors(pmv,dmv,select,0,count,format,field(0x174)-1,field(0x178)-1,dmv_flag,field_flag);
        else {const u32 size=field(0x168)-1;motionVector(pmv,dmv,size,size,0,0,field(0x164));}
    }
    if(field(0x12C))return 0;
    if(lw(type)&4) {
        if(field(0x858))motionVectors(pmv,dmv,select,1,count,format,field(0x17C)-1,field(0x180)-1,0,field_flag);
        else {const u32 size=field(0x170)-1;motionVector(pmv+8,dmv,size,size,0,0,field(0x16C));}
        if(field(0x12C))return 0;
    }
    flags=lw(type);
    if((flags&1) && field(0x190)) {skipBits(1);flags=lw(type);}
    if(flags&3) {
        startOutput(lw(job(0x5A4)),0x300);
        waitIdle();
        const u32 command=0x20000000u|(field(0x1C4)<<16)|((lw(type)&1)<<27)|(lw(dct)<<25)|(field(0x1C0)<<26);
        setReg(ipu_cmd,command);
        setField(0x82C,command&0xF0000000u);
        setField(0x828,0);
    } else sw(job(0x6DC),1);
    const u32 invalid=field(0x12C);
    setField(0x1C0,0);
    if(invalid)return 0;
    if(!(lw(type)&1))setField(0x1C0,1);
    if((lw(type)&1) && !field(0x190))for(const u32 i:{0x14u,0x10u,4u,0u,0x1Cu,0x18u,0xCu,8u})sw(pmv+i,0);
    const u32 picture_type=field(0x160);
    if(picture_type!=2 || (lw(type)&9))return 1;
    for(const u32 i:{0u,0x14u,0x10u,4u})sw(pmv+i,0);
    if(field(0x184)==3) {sw(motion,picture_type);return 1;}
    sw(motion,1);
    sw(select,field(0x184)==2);
    return 1;
}

// 0x31A708: a skipped macroblock (no residual; P: zero vectors). 1, or 0 in an I picture.
u32 Decoder::skipped(u32 pmv,u32 motion,u32 select,u32 type) {
    sw(job(0x6DC),1);
    setField(0x1C0,1);
    if(field(0x160)==2)for(const u32 i:{0u,0x14u,0x10u,4u})sw(pmv+i,0);
    if(field(0x184)==3)sw(motion,2);
    else {sw(motion,1);const u32 bottom=field(0x184)==2;sw(select,bottom);sw(select+4,bottom);}
    u32 result=1;
    if(field(0x160)==1) {call(report,0x31A79C,{o_,0x382250});result=0;}
    sw(type,lw(type)&~1u);
    return result;
}

// 0x31B7E8: points fromIPU at the residual area and starts it.
void Decoder::startOutput(u32 address,u32 bytes) {
    const u32 madr=(address>>28)==7?((address&0x0FFFFFFFu)|0x80000000u):(address&0x0FFFFFFFu);
    setReg(from_madr,madr);
    setReg(from_qwc,u32(asSigned(bytes)>>4));
    setReg(from_chcr,0x100);
}

// 0x318920: one prediction job (a luma and a chroma kernel with their descriptors) for one reference and vector.
void Decoder::buildJob(u32 reference,u32 select,u32 a3,u32 t0,u32 rows,u32 x,u32 y,u32 mvx,u32 mvy,u32 field_flag,
                       u32 average) {
    const u32 buffer=field(0x820),prediction=field(0x830);
    const u32 count_at=o_+0x6CC+buffer*0x140;
    const u32 index=lw(count_at);
    const u32 record=o_+0x5A0+buffer*0x140;
    const u32 luma=record+index*0x1C+0x48,chroma=record+index*0x1C+0xB8;
    const s32 smvx=asSigned(mvx),smvy=asSigned(mvy);
    const u32 lx=u32((smvx>>1)+asSigned(x));
    const u32 ly=(field_flag?u32((smvy>>1)<<1):u32(smvy>>1))+y+t0+select;
    const u32 height=lw(reference+0x10),base=lw(reference);
    const s32 column=asSigned(lx)>>4,line=asSigned(ly)>>4;
    const u32 left=base+(u32(column)*height+u32(line))*0x180,right=base+(u32(column)*height+u32(line)+height)*0x180;
    const u32 y_offset=ly-(u32(line)<<4);
    sw(luma+4,lx-(u32(column)<<4));
    sw(o_+0x5A8+buffer*0x140+index*4,left);
    sw(o_+0x5B8+buffer*0x140+index*4,right);
    sw(luma,prediction+((a3+t0)<<5));
    const auto split=[&](u32 descriptor,u32 total,u32 offset,u32 height_limit,bool half) {
        const s32 end=asSigned(total<<field_flag)+asSigned(offset);
        if(half) {
            if(end<asSigned(height_limit)) {sw(descriptor+8,total);sw(descriptor+0xC,0);return;}
            const u32 first=(height_limit>>field_flag)-(offset>>field_flag)-1;
            sw(descriptor+8,first);sw(descriptor+0xC,total-first);
        } else {
            if(end<asSigned(height_limit)+1) {sw(descriptor+8,total);sw(descriptor+0xC,0);return;}
            const u32 first=(height_limit>>field_flag)-(offset>>field_flag);
            sw(descriptor+8,first);sw(descriptor+0xC,total-first);
        }
    };
    split(luma,rows,y_offset,16,smvy&1);
    u32 copies;
    if(!field(0x87C)) {
        copies=lw(o_+0x5A0+field(0x820)*0x140)+index*0x600;
        sw(luma+0x14,copies+(y_offset<<4));sw(luma+0x18,copies+(y_offset<<4)+0x300);
    } else {
        copies=left;
        sw(luma+0x18,right+(y_offset<<4));sw(luma+0x14,left+(y_offset<<4));
    }
    // Chroma: vectors halved toward zero.
    const u32 cmvx=u32((smvx+s32(u32(smvx)>>31))>>1),cmvy=u32((smvy+s32(u32(smvy)>>31))>>1);
    const s32 cmvx_int=(smvx+s32(u32(smvx)>>31))>>2,cmvy_int=(smvy+s32(u32(smvy)>>31))>>2;
    const u32 luma_index=(average<<2)|((mvx&1)<<1)|(mvy&1);
    sw(luma+0x10,16u<<field_flag);
    const u32 cx=u32(cmvx_int+(asSigned(x)>>1));
    const u32 cy=field_flag?u32((cmvy_int<<1)+(asSigned(y)>>1))+(asSigned(t0)>>1)+select
                           :u32(cmvy_int+(asSigned(y)>>1))+u32(asSigned(t0)>>1)+select;
    const s32 ccolumn=asSigned(cx)>>3,cline=asSigned(cy)>>3;
    const u32 cy_offset=cy-(u32(cline)<<3);
    sw(chroma+4,cx-(u32(ccolumn)<<3));
    sw(chroma,prediction+(((a3+u32(asSigned(t0)>>1))<<4)+0x200));
    split(chroma,u32(asSigned(rows)>>1),cy_offset,8,cmvy&1);
    const u32 move=(u32(((ccolumn-column)<<1)+(cline-line)))*0x180;
    const u32 from=copies+move;
    if(!field(0x87C)) {
        sw(chroma+0x18,from+(cy_offset<<3)+0x400);sw(chroma+0x14,from+(cy_offset<<3)+0x100);
    } else {
        const u32 offset=(cy_offset<<3)+0x100;
        if(move+offset<0x301) {sw(chroma+0x14,left+move+offset);sw(chroma+0x18,right+move+(cy_offset<<3)+0x100);}
        else {const u32 r=right+move;sw(chroma+0x14,r+offset-0x300);sw(chroma+0x18,r+(cy_offset<<3)+0x100);}
    }
    sw(chroma+0x10,8u<<field_flag);
    const u32 chroma_index=(average<<2)|((cmvx&1)<<1)|(cmvy&1);
    sw(o_+0x5C8+field(0x820)*0x140+index*4,lw(luma_kernels+luma_index*4));
    sw(count_at,index+1);
    sw(o_+0x5D8+buffer*0x140+index*4,lw(chroma_kernels+chroma_index*4));
}

// 0x317FC8: the macroblock's prediction jobs. Frame pictures here; field pictures and dual-prime vectors run the
// generated function.
void Decoder::buildJobs(u32 x,u32 y,u32 type,u32 motion,u32 pmv,u32 select,u32 dmv) {
    const bool forward=type&8;
    if(field(0x184)!=3 || (motion==3 && (forward || field(0x160)==2))) {
        call(build_jobs_generated,0x3187BC,{o_,x,y,type,motion,pmv,select,dmv});
        return;
    }
    sw(job(0x6CC),0);
    u32 averaged=0;
    if(forward || field(0x160)==2) {
        if(motion==2 || !forward)
            buildJob(field(0x1C8),0,0,0,16,x,y,lw(pmv),lw(pmv+4),0,0);
        else if(motion==1) {
            buildJob(field(0x1C8),lw(select),0,0,8,x,y,lw(pmv),u32(asSigned(lw(pmv+4))>>1),1,0);
            buildJob(field(0x1C8),lw(select+8),1,0,8,x,y,lw(pmv+0x10),u32(asSigned(lw(pmv+0x14))>>1),1,0);
        } else call(report_value,0x318254,{o_,0x382170,motion});
        averaged=1;
    }
    if(!(type&4))return;
    if(motion==2) buildJob(field(0x1CC),0,0,0,16,x,y,lw(pmv+8),lw(pmv+0xC),0,averaged);
    else {
        buildJob(field(0x1CC),lw(select+4),0,0,8,x,y,lw(pmv+8),u32(asSigned(lw(pmv+0xC))>>1),1,averaged);
        buildJob(field(0x1CC),lw(select+0xC),1,0,8,x,y,lw(pmv+0x18),u32(asSigned(lw(pmv+0x1C))>>1),1,averaged);
    }
}

// 0x31A978: copies the jobs' reference macroblocks into the scratchpad (a toSPR source chain at 0x3A6D80).
void Decoder::copyReferences() {
    if(field(0x87C))return;
    const u32 buffer=field(0x820),count=lw(o_+0x6CC+buffer*0x140);
    u32 tag=(chain&0x0FFFFFFFu)|0x20000000u;
    for(u32 i=0;asSigned(i)<asSigned(count);++i,tag+=0x20) {
        const u64 last_id=(i==count-1)?0u:3u;
        const u64 left=lw(o_+0x5A8+buffer*0x140+i*4)&0x0FFFFFFFu,right=lw(o_+0x5B8+buffer*0x140+i*4)&0x0FFFFFFFu;
        const u64 first=(left<<32)|0x30000000u|0x30u,second=(right<<32)|(last_id<<28)|0x30u;
        std::memcpy(at(tag,8),&first,8);std::memcpy(at(tag+0x10,8),&second,8);
    }
    setReg(spr_sadr,lw(o_+0x5A0+field(0x820)*0x140));
    setReg(spr_tadr,chain);
    setReg(spr_qwc,0);
    setReg(spr_chcr,0x105);
}

// 0x3186D0: the macroblock's prediction jobs and its job record (output address, intra and residual flags).
// 1, or 0 for an unknown motion type.
u32 Decoder::startBlocks(u32 mbaddr,u32 increment,u32 type,u32 motion,u32 pmv,u32 select,u32 dmv) {
    const u32 intra=type&1;
    const u32 width=field(0x13C);
    if(!width)throw std::runtime_error("Sofdec picture: zero picture width");
    const u32 line=u32(asSigned(mbaddr)/asSigned(width)),column=u32(asSigned(mbaddr)%asSigned(width));
    if(intra) {
        while(reg(spr_chcr)&0x100u){}
        sw(job(0x6D8),0);
    } else {
        if(motion-1u>=3u) {call(report_value,0x3187A4,{o_,0x3821D0,motion});setField(0x12C,1);return 0;}
        buildJobs(column*16,line*16,type,motion,pmv,select,dmv);
        while(reg(spr_chcr)&0x100u){}
        copyReferences();
        sw(job(0x6D8),1);
    }
    sw(job(0x6D4),(increment==1 && (type&2))?increment:0u);
    sw(job(0x6D0),intra);
    const u32 structure=field(0x184);
    const u32 descriptor=structure==3?field(0x1D0):structure==2?field(0x1F0):field(0x1E0);
    sw(job(0x6C8),lw(descriptor)+(column*lw(descriptor+0x10)+line)*0x180);
    return 1;
}

// 0x31A8B8: clamps 384 16-bit values to 0..255 and packs them as bytes.
void Decoder::pack(u32 destination,u32 source) {
    std::array<std::int16_t,384> values;std::memcpy(values.data(),at(source&~15u,768),768);
    std::array<u8,384> bytes;
    for(unsigned i=0;i<384;++i)bytes[i]=u8(values[i]<0?0:values[i]>255?255:values[i]);
    std::memcpy(at(destination&~15u,384),bytes.data(),384);
}

// 0x31A7C8: prediction plus residual (16-bit, wrapping), clamped and packed.
void Decoder::packSum(u32 destination,u32 prediction,u32 residual) {
    std::array<std::int16_t,384> p,r;std::memcpy(p.data(),at(prediction&~15u,768),768);std::memcpy(r.data(),at(residual&~15u,768),768);
    std::array<u8,384> bytes;
    for(unsigned i=0;i<384;++i) {
        const auto v=std::int16_t(u16(p[i])+u16(r[i]));
        bytes[i]=u8(v<0?0:v>255?255:v);
    }
    std::memcpy(at(destination&~15u,384),bytes.data(),384);
}

// 16 (or 17) bytes from `shift` on in a luma row: the left reference's 16 bytes, then the right's.
void Decoder::lumaWindow(u32 l,u32 r,u32 shift,u16* out,unsigned count) {
    const u8* left=at(l&~15u,16);const u8* right=at(r&~15u,16);
    shift&=15;
    for(unsigned i=0;i<count;++i)out[i]=shift+i<16?left[shift+i]:right[shift+i-16];
}

// 8 (or 9) bytes of a chroma row: the left reference's 8 bytes then the right's, rotated by `shift`.
void Decoder::chromaWindow(u32 l,u32 r,u32 shift,u16* out,unsigned count) {
    const u8* left=at(l&~7u,8);const u8* right=at(r&~7u,8);
    shift&=15;
    for(unsigned i=0;i<count;++i) {const unsigned k=(shift+i)&15;out[i]=k<8?left[k]:right[k-8];}
}

// The luma kernels (0x31AAF8 and the next seven): mode bit 1 horizontal half, bit 0 vertical half; `average`
// averages with the prediction already there. Rows come in two runs: the second continues in the macroblock below
// (0x80 bytes past the first's luma). As in the game's code, the four-tap average with a prediction rounds the
// first row it writes with +2 and the later ones with +1 (0x31B5B0).
void Decoder::lumaKernel(u32 d,unsigned mode,bool average) {
    u32 dst=lw(d),l=lw(d+0x14),r=lw(d+0x18);
    const u32 stride=lw(d+0x10),shift=lw(d+4);
    s32 rows=asSigned(lw(d+8));
    const bool horizontal=mode&2,vertical=mode&1;
    u16 prev[16]{},cur[16],out[16],line[17];
    const auto sample=[&](u16* values) {
        if(!horizontal) {lumaWindow(l,r,shift,values,16);return;}
        lumaWindow(l,r,shift,line,17);
        for(unsigned i=0;i<16;++i)values[i]=u16(line[i]+line[i+1]);
    };
    u16 round4=2;
    const auto emit=[&](const u16* value) {
        if(average) {
            u16 old[16];loadHalves(dst,old,16);
            const u16 add=(horizontal && vertical)?u16(1):u16(1);
            for(unsigned i=0;i<16;++i) {
                const u16 sum=u16(value[i]+old[i]);
                // The upper eight lanes of the two-tap averages round by sign (pcgth); the same for these values.
                out[i]=u16(u16(sum+((vertical!=horizontal && i>=8)?u16(std::int16_t(sum)>0):add))>>1);
            }
            storeHalves(dst,out,16);
        } else storeHalves(dst,value,16);
        dst+=2*stride;
    };
    if(vertical) {
        sample(prev);
        bool second=true;
        if(rows!=0) for(;;) {
            do {
                l+=stride;r+=stride;sample(cur);--rows;
                u16 value[16];
                if(horizontal) {for(unsigned i=0;i<16;++i)value[i]=u16(u16(prev[i]+cur[i]+round4)>>2);if(average)round4=1;}
                else for(unsigned i=0;i<16;++i)value[i]=u16(u16(prev[i]+cur[i]+1)>>1);
                std::memcpy(prev,cur,sizeof prev);
                emit(value);
            } while(rows>0);
            break;
        }
        l+=0x80;r+=0x80;rows=asSigned(lw(d+0xC));
        if(second && rows) {
            do {
                l+=stride;r+=stride;sample(cur);--rows;
                u16 value[16];
                if(horizontal) {for(unsigned i=0;i<16;++i)value[i]=u16(u16(prev[i]+cur[i]+round4)>>2);if(average)round4=1;}
                else for(unsigned i=0;i<16;++i)value[i]=u16(u16(prev[i]+cur[i]+1)>>1);
                std::memcpy(prev,cur,sizeof prev);
                emit(value);
            } while(rows>0);
        }
    } else {
        for(bool first=true;;first=false) {
            do {
                sample(cur);--rows;l+=stride;r+=stride;
                u16 value[16];
                if(horizontal)for(unsigned i=0;i<16;++i)value[i]=u16(u16(cur[i]+1)>>1);
                else std::memcpy(value,cur,sizeof value);
                emit(value);
            } while(rows>0);
            l+=0x80;r+=0x80;rows=asSigned(lw(d+0xC));
            if(!(first && rows))break;
        }
    }
    ctx_->sa=horizontal?8u:(shift&15)<<3;
}

// The chroma kernels (0x31AB70 and the next seven): Cb, then Cr 0x40 bytes on (0x80 on in the prediction); the
// second run continues in the macroblock below (0x140 bytes past the first's rows). Averages round by sign.
void Decoder::chromaKernel(u32 d,unsigned mode,bool average) {
    const bool horizontal=mode&2,vertical=mode&1;
    const u32 stride=lw(d+0x10),shift=lw(d+4);
    for(unsigned pass=0;pass<2;++pass) {
        u32 dst=lw(d)+pass*0x80,l=lw(d+0x14)+pass*0x40,r=lw(d+0x18)+pass*0x40;
        s32 rows=asSigned(lw(d+8));
        u16 prev[8]{},cur[8],line[9];
        const auto sample=[&](u32 left,u32 right,u16* values) {
            if(!horizontal) {chromaWindow(left,right,shift,values,8);return;}
            chromaWindow(left,right,shift,line,9);
            for(unsigned i=0;i<8;++i)values[i]=u16(line[i]+line[i+1]);
        };
        const auto emit=[&](const u16* value) {
            if(average) {
                u16 old[8],out[8];loadHalves(dst,old,8);
                for(unsigned i=0;i<8;++i) {const u16 sum=u16(value[i]+old[i]);out[i]=u16(u16(sum+u16(std::int16_t(sum)>0))>>1);}
                storeHalves(dst,out,8);
            } else storeHalves(dst,value,8);
            dst+=2*stride;
        };
        if(vertical && horizontal) {
            // 0x31AFF0, 0x31B6D0: the left pointer runs a row ahead of the right one between the loads.
            sample(l,r,prev);l+=stride;
            const auto run=[&]() {
                do {
                    r+=stride;sample(l,r,cur);--rows;l+=stride;
                    u16 value[8];for(unsigned i=0;i<8;++i)value[i]=u16(u16(prev[i]+cur[i]+2)>>2);
                    std::memcpy(prev,cur,sizeof prev);emit(value);
                } while(rows>0);
            };
            if(rows!=0)run();
            l+=0x140;r+=0x140;rows=asSigned(lw(d+0xC));
            if(rows)run();
        } else if(vertical) {
            sample(l,r,prev);
            const auto run=[&]() {
                do {
                    l+=stride;r+=stride;sample(l,r,cur);--rows;
                    u16 value[8];for(unsigned i=0;i<8;++i)value[i]=u16(u16(prev[i]+cur[i]+1)>>1);
                    std::memcpy(prev,cur,sizeof prev);emit(value);
                } while(rows>0);
            };
            if(rows!=0)run();
            l+=0x140;r+=0x140;rows=asSigned(lw(d+0xC));
            if(rows)run();
        } else {
            for(bool first=true;;first=false) {
                do {
                    sample(l,r,cur);--rows;l+=stride;r+=stride;
                    u16 value[8];
                    if(horizontal)for(unsigned i=0;i<8;++i)value[i]=u16(u16(cur[i]+1)>>1);
                    else std::memcpy(value,cur,sizeof value);
                    emit(value);
                } while(rows>0);
                l+=0x140;r+=0x140;rows=asSigned(lw(d+0xC));
                if(!(first && rows))break;
            }
        }
    }
    ctx_->sa=horizontal?8u:(shift&15)<<3;
}

// A job's kernel by its table address; another address runs as guest code.
void Decoder::kernel(u32 address,u32 descriptor,u32 resume) {
    for(unsigned i=0;i<16;++i)if(kernel_addresses[i]==address) {
        if(i<8)lumaKernel(descriptor,i&3,i&4);else chromaKernel(descriptor,i&3,i&4);
        return;
    }
    call(address,resume,{descriptor});
}

// 0x318DA8: runs a buffer's prediction kernels and writes its macroblock (prediction plus residual, prediction
// alone without residual, or the intra residual).
void Decoder::finish(u32 buffer) {
    const u32 record=buffer*0x140;
    if(lw(o_+0x6D8+record)) {
        for(u32 i=0;asSigned(i)<asSigned(lw(o_+0x6CC+record));++i) {
            kernel(lw(o_+0x5C8+record+i*4),o_+record+0x5A0+i*0x1C+0x48,0x318E58);
            kernel(lw(o_+0x5D8+record+i*4),o_+record+0x5A0+i*0x1C+0xB8,0x318E6C);
        }
    }
    if(lw(o_+0x6D0+record)) {
        if(lw(o_+0x6DC+record))call(report,0x318EE0,{o_,0x3821F8});
        if(lw(o_+0x6D0+record)) {pack(lw(o_+0x6C8+record),lw(o_+0x5A4+record));return;}
    }
    if(lw(o_+0x6DC+record))pack(lw(o_+0x6C8+record),field(0x830));
    else packSum(lw(o_+0x6C8+record),field(0x830),lw(o_+0x5A4+record));
}

// 0x319208: one slice; its locals in its own stack frame (macroblock address 0x40, increment 0x44, type 0x48,
// motion type 0x4C, DCT type 0x50, vectors 0x00, field selects 0x20, dual-prime vectors 0x30). 1 (slice done),
// 3 (a start code next), 0 (the picture's macroblocks done), 2 or 4 (errors).
u32 Decoder::row(u32 count) {
    const u32 sp=rowFrame();
    const u32 mbaddr=sp+0x40,increment=sp+0x44,type=sp+0x48,motion=sp+0x4C,dct=sp+0x50,pmv=sp,select=sp+0x20,dmv=sp+0x30;
    sw(mbaddr,0);sw(increment,0);
    if(const u32 status=slice(mbaddr,increment,pmv))return status;
    setField(0x12C,0);
    while(asSigned(lw(mbaddr))<asSigned(count)) {
        sw(job(0x6DC),0);
        u32 ok=1;
        waitIdle();
        if(reg(from_qwc) && !(reg(ipu_ctrl)&0x4000u)) {
            for(;;) {
                if(reg(to_qwc)==0 && !(reg(to_chcr)&0x100u))call(refill_input,0x3192FC,{field(0x868)});
                if(field(0x878)) {call(input_error,0x319370,{static_cast<u32>(ctx_->r[4].low)});ok=0;break;}
                if(!reg(from_qwc) || (reg(ipu_ctrl)&0x4000u))break;
            }
        }
        if(ok) {
            topBitsAfterWait();
            if(reg(ipu_ctrl)&0x4000u) {ok=0;call(decode_error,0x3193A0,{o_});}
        }
        if(!ok)return field(0x878)?4u:2u;
        if(!lw(increment)) {
            if(showBits(23)==0) {setField(0x12C,0);return 3;}
            if(field(0x12C)) {setField(0x12C,0);return 3;}
            sw(increment,u32(addressIncrement()));
            if(field(0x12C)) {setField(0x12C,0);return 1;}
        }
        if(!(asSigned(lw(mbaddr))<asSigned(count))) {call(report,0x319428,{o_,0x382230});return 2;}
        if(lw(increment)==1) {
            if(!macroblockHeader(type,motion,dct,pmv,select,dmv)) {setField(0x12C,0);return 1;}
        } else if(!skipped(pmv,motion,select,type)) {setField(0x12C,0);return 2;}
        if(!startBlocks(lw(mbaddr),lw(increment),lw(type),lw(motion),pmv,select,dmv)) {setField(0x12C,0);return 2;}
        if(lw(mbaddr))finish(field(0x820)^1u);
        sw(mbaddr,lw(mbaddr)+1);
        setField(0x820,field(0x820)^1u);
        sw(increment,lw(increment)-1);
    }
    return 0;
}

// 0x318FC8: the picture: its slices, then the last macroblock. 1 when the picture completed, otherwise 0.
u32 Decoder::picture() {
    setField(0x820,0);
    u32 count=field(0x13C)*field(0x140);
    setField(0x824,0);
    if(field(0x184)!=3)count=u32(asSigned(count)>>1);
    u32 status;
    do status=row(count); while(status==1 || status==3);
    waitIdle();
    waitIdle();
    u32 ok=1;
    if(reg(from_qwc) && !(reg(ipu_ctrl)&0x4000u)) {
        for(;;) {
            if(reg(to_qwc)==0 && !(reg(to_chcr)&0x100u))call(refill_input,0x3190BC,{field(0x868)});
            if(field(0x878)) {call(input_error,0x319130,{static_cast<u32>(ctx_->r[4].low)});ok=0;break;}
            if(!reg(from_qwc) || (reg(ipu_ctrl)&0x4000u))break;
        }
    }
    if(ok) {
        topBitsAfterWait();
        if(reg(ipu_ctrl)&0x4000u) {ok=0;call(decode_error,0x319160,{o_});}
    }
    if(!ok) {
        if(field(0x878))return 4;
        status=2;
    }
    while(reg(spr_chcr)&0x100u){}
    if(!status)finish(field(0x820)==0?1u:0u);
    if(status-1u<2u)call(report,0x3191DC,{o_,0x382210});
    return status==0;
}

// The code the replacement stands for: the picture subtree (0x3164C8's callers to the slice header), the kernel
// tables and the clamp constant, hashed when the image is loaded.
constexpr u32 subtree_start=0x317FC8,subtree_end=0x31BA28,align_start=0x31C7F8,align_end=0x31C9E8;
constexpr u64 subtree_hash=0xD8B28F33000D804Dull,align_hash=0xE0A10A094A6410D6ull,tables_hash=0x2489A95589FB67ADull;
}

bool sofdecPictureCodeMatches(EeRuntime& runtime) {
    const auto ram=runtime.memory();
    if(ram.size()<chroma_kernels+0x20)return false;
    return nativeCodeHash(ram.subspan(subtree_start,subtree_end-subtree_start))==subtree_hash
        && nativeCodeHash(ram.subspan(align_start,align_end-align_start))==align_hash
        && nativeCodeHash(ram.subspan(luma_kernels,0x40))==tables_hash;
}

// at, v1, a0 to a3, t0 to t9 (all but v0 of the caller-saved registers).
const std::uint32_t sofdec_picture_dead_registers=(1u<<1)|(1u<<3)|(0xFu<<4)|(0xFFu<<8)|(3u<<24);

NativeFunction installNativeSofdecPicture(EeRuntime& runtime) {
    generated_picture=runtime.replaceFunction(picture_address,nativeSofdecPicture);
    return generated_picture;
}

void nativeSofdecPicture(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    auto& rt=*static_cast<EeRuntime*>(base);
    if(ctx->pc!=picture_address || rt.current_thread_id==1 || rt.on_watched_quadword || !rt.ipuContext()
            || rdram!=rt.memory().data() || !generated_picture) {
        generated_picture(rdram,ctx,base);return;
    }
    Decoder decoder(rt,rdram,ctx);
    const u32 result=decoder.picture();
    ctx->r[2].low=extend(result);
    ctx->pc=static_cast<u32>(ctx->r[31].low);
}
