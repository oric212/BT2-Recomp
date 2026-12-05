#include "gs/textures/palette_painter.h"
#include "gs/cpu/gs_command_sink.h"
#include <algorithm>
#include <vector>

namespace palette_painter {
namespace {
constexpr std::size_t memory_words=1024*1024;
unsigned field(std::uint64_t value,unsigned shift,unsigned bits) {return unsigned((value>>shift)&((std::uint64_t(1)<<bits)-1));}
int floorDiv(std::int64_t num,std::int64_t den) {
    if(den<0) {num=-num;den=-den;}
    return int(num>=0?num/den:-((-num+den-1)/den));
}
// The texel coordinate after the wrap mode (CLAMP's WMS or WMT with its MIN and MAX).
int wrap(int t,unsigned mode,unsigned size,unsigned min,unsigned max) {
    switch(mode) {
    case 0:return t&int(size-1);                                   // REPEAT
    case 1:return std::clamp(t,0,int(size)-1);                     // CLAMP
    case 2:return std::clamp(t,int(min),int(std::max(min,max)));   // REGION_CLAMP
    default:return (t&int(min))|int(max);                          // REGION_REPEAT
    }
}
// The texture coordinate (1/16 texel) at the top-left corner of pixel `p` along one axis of a sprite from (p0, t0) to
// (p1, t1), positions in 1/16 pixel.
int coordinate(int p,int p0,int p1,int t0,int t1) {
    if(p1==p0)return t0;
    return t0+floorDiv(std::int64_t(t1-t0)*(std::int64_t(p)*16-p0),p1-p0);
}
}

const char* refusal(const std::array<std::uint64_t,0x64>& regs,std::uint64_t prim,unsigned type) {
    if(type!=6)return "not a sprite";
    const unsigned context=field(prim,9,1);
    if(field(prim,5,1))return "fog";
    if(field(prim,7,1))return "antialiasing";
    const auto frame=regs[0x4C+context];
    if(field(frame,24,6)!=0)return "frame not 32-bit";
    const auto test=regs[0x47+context];
    if(field(test,0,1) && field(test,1,3)!=1)return "alpha test";
    if(field(test,14,1))return "destination alpha test";
    if(field(test,16,1) && field(test,17,2)!=1)return "Z test";
    if(!field(regs[0x4E + context],32,1))return "Z written";
    if(field(prim,4,1)) {
        if(!field(prim,8,1))return "ST coordinates";
        const auto tex0=regs[0x06+context];
        if(field(tex0,20,6)!=0)return "texture not 32-bit";
        const auto tex1=regs[0x14+context];
        if(field(tex1,2,3)!=0 || field(tex1,5,1)!=0 || field(tex1,6,3)!=0)return "filtered or mipmapped texture";
    }
    return nullptr;
}

bool readsFrame(const std::array<std::uint64_t,0x64>& regs,std::uint64_t prim) {
    const unsigned context=field(prim,9,1);
    if(std::uint32_t(regs[0x4C+context]>>32))return true;
    if(!field(prim,6,1))return false;
    const auto alpha=regs[0x42+context];
    const unsigned a=field(alpha,0,2),b=field(alpha,2,2),c=field(alpha,4,2),d=field(alpha,6,2);
    if(a==0 && b==1 && c==2 && d==1 && field(alpha,32,8)==0x80)return false;
    return a==1 || b==1 || c==1 || d==1;
}

std::optional<Area> spriteArea(const Vertex& a,const Vertex& b,std::uint64_t offset,const std::array<int,4>& scissor) {
    const int ofx=int(offset&0xFFFF),ofy=int((offset>>32)&0xFFFF);
    const int ax=int(a.xyz&0xFFFF)-ofx,ay=int((a.xyz>>16)&0xFFFF)-ofy,bx=int(b.xyz&0xFFFF)-ofx,by=int((b.xyz>>16)&0xFFFF)-ofy;
    Area area{(std::min(ax,bx)+15)>>4,(std::min(ay,by)+15)>>4,((std::max(ax,bx)+15)>>4)-1,((std::max(ay,by)+15)>>4)-1};
    area.x0=std::max({area.x0,scissor[0],0});area.x1=std::min(area.x1,scissor[1]);
    area.y0=std::max({area.y0,scissor[2],0});area.y1=std::min(area.y1,scissor[3]);
    if(area.x0>area.x1 || area.y0>area.y1)return std::nullopt;
    return area;
}

Area textureArea(const std::array<std::uint64_t,0x64>& regs,std::uint64_t prim,const Vertex& a,const Vertex& b,const Area& pixels) {
    const unsigned context=field(prim,9,1);
    const auto tex0=regs[0x06+context],clamp=regs[0x08+context],offset=regs[0x18+context];
    const unsigned tw=1u<<std::min(field(tex0,26,4),10u),th=1u<<std::min(field(tex0,30,4),10u);
    const int ofx=int(offset&0xFFFF),ofy=int((offset>>32)&0xFFFF);
    const int ax=int(a.xyz&0xFFFF)-ofx,ay=int((a.xyz>>16)&0xFFFF)-ofy,bx=int(b.xyz&0xFFFF)-ofx,by=int((b.xyz>>16)&0xFFFF)-ofy;
    const int au=int(field(a.uv,0,14)),av=int(field(a.uv,16,14)),bu=int(field(b.uv,0,14)),bv=int(field(b.uv,16,14));
    const auto range=[&](int p0,int p1,int c0,int c1,int t0,int t1,unsigned mode,unsigned size,unsigned min,unsigned max)->std::pair<int,int> {
        const int e0=coordinate(p0,c0,c1,t0,t1)>>4,e1=coordinate(p1,c0,c1,t0,t1)>>4;
        const int lo=std::min(e0,e1),hi=std::max(e0,e1);
        // Wrapped modes reach anywhere in the texture (or the region) once the range passes its edges.
        if(mode==0 && (lo<0 || hi>=int(size)))return {0,int(size)-1};
        if(mode==3)return {0,int(size)-1};
        return {wrap(lo,mode,size,min,max),wrap(hi,mode,size,min,max)};
    };
    const auto [u0,u1]=range(pixels.x0,pixels.x1,ax,bx,au,bu,field(clamp,0,2),tw,field(clamp,4,10),field(clamp,14,10));
    const auto [v0,v1]=range(pixels.y0,pixels.y1,ay,by,av,bv,field(clamp,2,2),th,field(clamp,24,10),field(clamp,34,10));
    return {u0,v0,u1,v1};
}

void paintSprite(std::span<std::uint32_t> memory,const std::array<std::uint64_t,0x64>& regs,std::uint64_t prim,
                 const Vertex& a,const Vertex& b,const Area& pixels) {
    const unsigned context=field(prim,9,1);
    const auto frame=regs[0x4C+context];
    const unsigned fbp=field(frame,0,9),fbw=field(frame,16,6);
    const std::uint32_t fbmsk=std::uint32_t(frame>>32);
    const bool textured=field(prim,4,1),blended=field(prim,6,1);
    const auto alpha=regs[0x42+context];
    const unsigned sel_a=field(alpha,0,2),sel_b=field(alpha,2,2),sel_c=field(alpha,4,2),sel_d=field(alpha,6,2);
    const int fix=int(field(alpha,32,8));
    const bool pabe=field(regs[0x49],0,1),colclamp=field(regs[0x46],0,1),fba=field(regs[0x4A+context],0,1);
    const auto rgbaq=b.rgbaq;
    const int cf[3]{int(field(rgbaq,0,8)),int(field(rgbaq,8,8)),int(field(rgbaq,16,8))},af=int(field(rgbaq,24,8));
    const auto tex0=regs[0x06+context],clamp=regs[0x08+context],offset=regs[0x18+context];
    const unsigned tbp=field(tex0,0,14),tbw=field(tex0,14,6),tw=1u<<std::min(field(tex0,26,4),10u),th=1u<<std::min(field(tex0,30,4),10u);
    const bool tcc=field(tex0,34,1);const unsigned tfx=field(tex0,35,2);
    const int ofx=int(offset&0xFFFF),ofy=int((offset>>32)&0xFFFF);
    const int ax=int(a.xyz&0xFFFF)-ofx,ay=int((a.xyz>>16)&0xFFFF)-ofy,bx=int(b.xyz&0xFFFF)-ofx,by=int((b.xyz>>16)&0xFFFF)-ofy;
    const int au=int(field(a.uv,0,14)),av=int(field(a.uv,16,14)),bu=int(field(b.uv,0,14)),bv=int(field(b.uv,16,14));
    // A PSMCT32 word address is a part from x plus a part from y (their bits interleave without overlapping, then the
    // page's), so each is found once per column and once per row: the texel's from its wrapped coordinate.
    static thread_local std::vector<std::size_t> frame_x,frame_y,texel_x,texel_y;
    frame_x.clear();texel_x.clear();frame_y.clear();texel_y.clear();
    for(int x=pixels.x0;x<=pixels.x1;++x) {
        frame_x.push_back(GsCommandSink::ct32Word(fbp*32,fbw,unsigned(x),0));
        if(textured)texel_x.push_back(GsCommandSink::ct32Word(tbp,tbw,unsigned(wrap(coordinate(x,ax,bx,au,bu)>>4,field(clamp,0,2),tw,field(clamp,4,10),field(clamp,14,10))),0));
    }
    for(int y=pixels.y0;y<=pixels.y1;++y) {
        frame_y.push_back(GsCommandSink::ct32Word(0,fbw,0,unsigned(y)));
        if(textured)texel_y.push_back(GsCommandSink::ct32Word(0,tbw,0,unsigned(wrap(coordinate(y,ay,by,av,bv)>>4,field(clamp,2,2),th,field(clamp,24,10),field(clamp,34,10)))));
    }
    // One colour for the whole sprite: untextured, and not blended, or blended so that the result is the source colour
    // ((Cs - Cd) * 128 >> 7 + Cd). Most painted pixels are such fills (measured 2026-12-14, a CPU fight: 256 x 256 and
    // 32 x 256 sprites clearing the palette pages, 95% of the pixels), so they skip the per-pixel blend.
    const int c_value=sel_c==0?af:sel_c==2?fix:-1;
    if(!textured && (!blended || (pabe && !(af&0x80)) || (sel_a==0 && sel_b==1 && sel_d==1 && c_value==128))) {
        const std::uint32_t written=std::uint32_t(cf[0])|(std::uint32_t(cf[1])<<8)|(std::uint32_t(cf[2])<<16)|(std::uint32_t(af|(fba?0x80:0))<<24);
        for(const std::size_t row:frame_y)
            for(const std::size_t column:frame_x) {
                std::uint32_t& word=memory[(column+row)%memory_words];
                word=(word&fbmsk)|(written&~fbmsk);
            }
        return;
    }
    for(int y=pixels.y0;y<=pixels.y1;++y) {
        const std::size_t row=frame_y[std::size_t(y-pixels.y0)],texel_row=textured?texel_y[std::size_t(y-pixels.y0)]:0;
        for(int x=pixels.x0;x<=pixels.x1;++x) {
            const std::size_t column=std::size_t(x-pixels.x0);
            int cs[3]{cf[0],cf[1],cf[2]},as=af;
            if(textured) {
                const std::uint32_t t=memory[(texel_x[column]+texel_row)%memory_words];
                const int ct[3]{int(t&0xFF),int((t>>8)&0xFF),int((t>>16)&0xFF)},at=int(t>>24);
                for(int c=0;c<3;++c)cs[c]=tfx==1?ct[c]:std::min(255,((ct[c]*cf[c])>>7)+(tfx>=2?af:0));
                if(tcc)as=tfx==0?std::min(255,(at*af)>>7):tfx==2?std::min(255,at+af):at;
            }
            std::uint32_t& word=memory[(frame_x[column]+row)%memory_words];
            const std::uint32_t old=word;
            int out[3]{cs[0],cs[1],cs[2]};
            if(blended && !(pabe && !(as&0x80))) {
                const int cd[3]{int(old&0xFF),int((old>>8)&0xFF),int((old>>16)&0xFF)},ad=int(old>>24);
                const int c=sel_c==0?as:sel_c==1?ad:fix;
                for(int k=0;k<3;++k) {
                    const int va=sel_a==0?cs[k]:sel_a==1?cd[k]:0,vb=sel_b==0?cs[k]:sel_b==1?cd[k]:0,vd=sel_d==0?cs[k]:sel_d==1?cd[k]:0;
                    const int v=(((va-vb)*c)>>7)+vd;
                    out[k]=colclamp?std::clamp(v,0,255):(v&0xFF);
                }
            }
            const std::uint32_t written=std::uint32_t(out[0])|(std::uint32_t(out[1])<<8)|(std::uint32_t(out[2])<<16)|(std::uint32_t(as|(fba?0x80:0))<<24);
            word=(old&fbmsk)|(written&~fbmsk);
        }
    }
}

}
