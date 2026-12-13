#include "hud_squeeze.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace {
std::uint64_t read64(std::span<const std::uint8_t> data,std::size_t at) {std::uint64_t v;std::memcpy(&v,data.data()+at,8);return v;}
constexpr std::size_t none=std::numeric_limits<std::size_t>::max();

// Follows the registers a draw's placement depends on and collects each primitive run's vertices (a run: the
// vertices since PRIM was last written). At its end a run is squeezed when every vertex is a HUD vertex, and a
// HUD read-back has its texture's U squeezed.
class Squeezer {
public:
    Squeezer(std::span<const std::uint8_t> data,std::array<std::uint64_t,0x64>& registers,HudSqueeze& squeeze,std::vector<std::uint8_t>& copy)
        : data_(data),regs_(registers),squeeze_(squeeze),copy_(copy) {}
    void write(unsigned reg,std::uint64_t value) {
        if(reg==0x00)endRun();
        switch(reg) {
        case 0x00:case 0x06:case 0x07:case 0x18:case 0x19:case 0x1A:case 0x1B:case 0x47:case 0x48:case 0x4C:case 0x4D:regs_[reg]=value;break;
        default:break;
        }
    }
    // UV (`packed`: PACKED's layout, V at byte 4; otherwise the register's, V at byte 2).
    void uv(std::size_t at,bool packed) {uv_at_=at;uv_packed_=packed;}
    void vertex(std::size_t at,bool packed) {
        const unsigned ctx=unsigned((((regs_[0x1A]&1)?regs_[0x00]:regs_[0x1B])>>9)&1);
        const auto test=regs_[0x47+ctx],frame=regs_[0x4C+ctx],tex0=regs_[0x06+ctx],prim=(regs_[0x1A]&1)?regs_[0x00]:regs_[0x1B];
        const bool depth_test=(test>>16)&1,always=((test>>17)&3)==1;
        const unsigned fbp=unsigned(frame&0x1FF),width=unsigned((frame>>16)&0x3F)*64;
        if(depth_test && !always) squeeze_.scene_fbp=fbp;
        Vertex v{at,packed,uv_at_,uv_packed_,half(at),half(at+(packed?4:2)),0,0};
        const auto offset=std::uint32_t(regs_[0x18+ctx]);
        v.x-=int(offset&0xFFFF);v.y-=int(offset>>16&0xFFFF);
        if(uv_at_!=none) {v.u=half(uv_at_)&0x3FFF;v.v=half(uv_at_+(uv_packed_?4:2))&0x3FFF;}
        const bool hud=!(depth_test && !always) && fbp==squeeze_.scene_fbp && width;
        const bool alpha_only=((frame>>32)&0xFFFFFF)==0xFFFFFF; // FBMSK keeps the colour: a mask.
        // A read-back: textured in texels (UV) from the scene's frame, drawn into another buffer.
        const bool reads_scene=((prim>>4)&1) && ((prim>>8)&1) && uv_at_!=none
                               && unsigned(tex0&0x3FFF)==squeeze_.scene_fbp*32 && fbp!=squeeze_.scene_fbp;
        if(run_.empty()) {hud_=hud;mask_=alpha_only;reads_=reads_scene;width_=width;offset_=std::uint16_t(offset&0xFFFF);tex_width_=unsigned((tex0>>14)&0x3F)*64;}
        else {
            hud_=hud_ && hud && width==width_ && std::uint16_t(offset&0xFFFF)==offset_;
            mask_=mask_ && alpha_only;
            reads_=reads_ && reads_scene && unsigned((tex0>>14)&0x3F)*64==tex_width_;
        }
        run_.push_back(v);
    }
    bool finish() {endRun();return changed_;}
private:
    struct Vertex {std::size_t at;bool packed;std::size_t uv_at;bool uv_packed;int x,y,u,v;};
    int half(std::size_t at) const {std::uint16_t value;std::memcpy(&value,data_.data()+at,2);return value;}
    void put(std::size_t at,long value) {
        if(!changed_) {copy_.assign(data_.begin(),data_.end());changed_=true;}
        const auto bits=std::uint16_t(value);std::memcpy(copy_.data()+at,&bits,2);
    }
    // 0 for a piece in the frame's left half, 2 in its right half, 1 across the middle (in 1/16 pixels).
    static int side(int left,int right,int width) {return right<=width/2?0:left>=width/2?2:1;}
    // The point a side's pieces are squeezed about, in 1/16 pixels: the middle of the left half, of the frame, of the
    // right half (the user, 2026-12-13: spaced out, but not to the edges). A panel at the frame's edge ends up an eighth
    // of the squeezed width in from it, halfway between the edge and the centred 4:3 place.
    static double anchorOf(int side,unsigned width) {return (1+side)*4.0*width;}
    void endRun() {
        if(!run_.empty()) {
            int left=run_[0].x,right=left,top=run_[0].y,bottom=top,u0=run_[0].u,u1=u0,v0=run_[0].v,v1=v0;
            for(const auto& v:run_) {
                left=std::min(left,v.x);right=std::max(right,v.x);top=std::min(top,v.y);bottom=std::max(bottom,v.y);
                u0=std::min(u0,v.u);u1=std::max(u1,v.u);v0=std::min(v0,v.v);v1=std::max(v1,v.v);
            }
            // A HUD run narrower than nine tenths of the frame: draws as wide (passes, fades) are left as drawn.
            // Each piece is squeezed about the middle of its half of the frame (the middle across it): a mask takes the side of the piece drawn before it (the health
            // bars' masks reach across the middle, their fills do not).
            if(hud_ && double(right-left)<0.9*16.0*width_) {
                if(!mask_)squeeze_.side=side(left,right,16*int(width_));
                const double anchor=anchorOf(squeeze_.side,width_);
                for(const auto& v:run_)put(v.at,std::clamp(std::lround(anchor+(v.x-anchor)*squeeze_.scale)+long(offset_),0L,65535L));
            }
            // A HUD read-back (measured: the fight radar copies the screen behind it into a 128 x 128 buffer, draws
            // on it and pastes it back as a HUD quad): a copy in step with the pixels (texture and position spans
            // equal to a texel) of less than half the frame's width reads where the squeezed paste goes. Effects that
            // copy the frame copy it scaled (the heat shimmer, at half size) or whole, and are left as they are.
            else if(reads_ && tex_width_ && std::abs((u1-u0)-(right-left))<=16 && std::abs((v1-v0)-(bottom-top))<=16
                    && double(u1-u0)<0.5*16.0*tex_width_) {
                const double anchor=anchorOf(side(u0,u1,16*int(tex_width_)),tex_width_);
                for(const auto& v:run_)put(v.uv_at,std::clamp(std::lround(anchor+(v.u-anchor)*squeeze_.scale),0L,0x3FFFL));
            }
        }
        run_.clear();uv_at_=none;
    }
    std::span<const std::uint8_t> data_;std::array<std::uint64_t,0x64>& regs_;HudSqueeze& squeeze_;std::vector<std::uint8_t>& copy_;
    std::vector<Vertex> run_;
    std::size_t uv_at_=none;bool uv_packed_=false;
    unsigned width_=0,tex_width_=0;std::uint16_t offset_=0;bool hud_=false,mask_=false,reads_=false,changed_=false;
};
}

bool squeezeHud(std::span<const std::uint8_t> data,std::array<std::uint64_t,0x64>& registers,unsigned& image_left,
                HudSqueeze& squeeze,std::vector<std::uint8_t>& copy) {
    if(squeeze.scale>=1.0f)return false;
    Squeezer s(data,registers,squeeze,copy);
    std::size_t at=std::min<std::size_t>(std::size_t(image_left)*16,data.size());
    image_left-=unsigned(at/16);
    while(at+16<=data.size()) {
        const auto tag=read64(data,at),descriptors=read64(data,at+8);at+=16;
        const unsigned loops=unsigned(tag&0x7FFF),form=unsigned((tag>>58)&3),nreg=((tag>>60)&15)?unsigned((tag>>60)&15):16;
        if((tag>>46)&1)s.write(0x00,(tag>>47)&0x7FF);
        if(form==0) {
            for(unsigned l=0;l<loops;++l)for(unsigned r=0;r<nreg && at+16<=data.size();++r,at+=16) {
                const unsigned d=unsigned((descriptors>>(4*r))&15);
                if(d==0x0)s.write(0x00,read64(data,at)&0x7FF);
                else if(d==0x3)s.uv(at,true);
                else if(d==0x4 || d==0x5)s.vertex(at,true); // XYZF2/XYZ2 (or their ADC forms).
                else if(d==0xC || d==0xD)s.vertex(at,false); // XYZF3/XYZ3, register-valued.
                else if(d==0x6 || d==0x7)s.write(d,read64(data,at));
                else if(d==0xE) {
                    const unsigned reg=unsigned(read64(data,at+8)&0xFF);
                    if(reg==0x04 || reg==0x05 || reg==0x0C || reg==0x0D)s.vertex(at,false);
                    else if(reg==0x03)s.uv(at,false);
                    else s.write(reg,read64(data,at));
                }
            }
        } else if(form==1) {
            const std::size_t words=std::size_t(loops)*nreg;
            for(std::size_t w=0;w<words && at+w*8+8<=data.size();++w) {
                const unsigned d=unsigned((descriptors>>(4*(w%nreg)))&15);
                if(d==0x4 || d==0x5 || d==0xC || d==0xD)s.vertex(at+w*8,false);
                else if(d==0x3)s.uv(at+w*8,false);
                else if(d!=0xE && d!=0xF)s.write(d,read64(data,at+w*8));
            }
            at+=((words+1)/2)*16;
        } else {
            const std::size_t take=std::min<std::size_t>(loops,(data.size()-at)/16);
            at+=take*16;image_left=loops-unsigned(take);
        }
    }
    return s.finish();
}
