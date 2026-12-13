#include "gs/cpu/hud_squeeze.h"
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>

// The fight HUD squeeze (gs/cpu/hud_squeeze.h) on GIF data built here: a depth-tested scene draw names the HUD's
// frame; HUD pieces over it are squeezed by 3/4 about the middle of their half (the frame's middle across it), and an alpha-only mask with the piece before it; draws as wide as the frame, depth-tested draws and draws into
// other buffers are left; a HUD read-back (a 1:1 copy of part of the scene's frame into another buffer) reads where
// the squeezed HUD goes, and a scaled copy is left; the registers and IMAGE data left over
// carry to the next transfer.
namespace {
void check(bool value,const char* what) {if(!value){std::cerr<<"HUD squeeze check failed: "<<what<<'\n';std::exit(1);}}

constexpr std::uint64_t offset=2048*16; // XYOFFSET: screen pixel 0 at 2048.
struct Gif {
    std::vector<std::uint8_t> bytes;
    void qword(std::uint64_t lo,std::uint64_t hi) {
        const std::uint64_t q[2]{lo,hi};const auto* p=reinterpret_cast<const std::uint8_t*>(q);bytes.insert(bytes.end(),p,p+16);
    }
    void ad(unsigned reg,std::uint64_t value) {qword(1|(std::uint64_t(1)<<60),0xE);qword(value,reg);}
    // A primitive with PRIM set by the tag; each vertex UV then XYZ2 (PACKED), in screen pixels and texels.
    void draw(unsigned prim,std::vector<std::array<int,4>> vertices) {
        qword(vertices.size()|(std::uint64_t(1)<<46)|(std::uint64_t(prim)<<47)|(std::uint64_t(2)<<60),0x3|(0x5<<4));
        for(const auto& [x,y,u,v]:vertices) {
            qword(std::uint64_t(u*16)|(std::uint64_t(v*16)<<32),0);
            qword(std::uint64_t(x*16+offset)|(std::uint64_t(y*16+offset)<<32),0);
        }
    }
    void scene(unsigned fbp) {
        ad(0x4C,fbp|(8u<<16));ad(0x47,(1u<<16)|(2u<<17)); // FRAME_1 512 wide, TEST_1 depth GEQUAL.
        draw(3,{{{10,10,0,0}},{{50,10,0,0}},{{10,50,0,0}}});
        ad(0x47,(1u<<16)|(1u<<17)); // Depth test ALWAYS: 2D from here on.
    }
};
std::array<std::uint64_t,0x64> start() {
    std::array<std::uint64_t,0x64> regs{};
    regs[0x1A]=1;regs[0x18]=offset|(offset<<32); // PRMODECONT: PRIM's attributes; XYOFFSET_1.
    return regs;
}
// The X (or U) of vertex `n` of the last draw in a transfer built by Gif::draw.
int xOf(const std::vector<std::uint8_t>& data,std::size_t draw_at,unsigned n) {
    std::uint16_t raw;std::memcpy(&raw,data.data()+draw_at+16+n*32+16,2);return (int(raw)-int(offset))/16;
}
int uOf(const std::vector<std::uint8_t>& data,std::size_t draw_at,unsigned n) {
    std::uint16_t raw;std::memcpy(&raw,data.data()+draw_at+16+n*32,2);return raw/16;
}
constexpr unsigned sprite=6|(1u<<4)|(1u<<8); // A textured sprite, UV.
}

int main() {
    HudSqueeze squeeze;squeeze.scale=0.75f;
    {   // The pieces of the fight HUD: a panel in the left half to the left edge, one in the right half to the right
        // edge, the timer across the middle about it; a health bar's mask reaching across the middle (alpha only) with
        // the fill before it.
        Gif g;g.scene(0x70);const auto left=g.bytes.size();g.draw(sprite,{{{0,8,0,0}},{{256,72,256,64}}});
        const auto right=g.bytes.size();g.draw(sprite,{{{256,8,0,0}},{{512,72,256,64}}});
        const auto timer=g.bytes.size();g.draw(sprite,{{{224,8,0,0}},{{288,72,64,64}}});
        const auto fill=g.bytes.size();g.draw(sprite,{{{294,18,0,0}},{{448,30,154,12}}});
        g.ad(0x4C,0x70|(8u<<16)|(std::uint64_t(0xFFFFFF)<<32));const auto mask=g.bytes.size();g.draw(sprite,{{{151,18,0,0}},{{305,30,154,12}}});
        auto regs=start();unsigned image=0;std::vector<std::uint8_t> copy;
        check(squeezeHud(g.bytes,regs,image,squeeze,copy),"the HUD pieces are squeezed");
        check(xOf(copy,left,0)==32 && xOf(copy,left,1)==224,"a left-half piece about the left half's middle");
        check(xOf(copy,right,0)==288 && xOf(copy,right,1)==480,"a right-half piece about the right half's middle");
        check(xOf(copy,timer,0)==232 && xOf(copy,timer,1)==280,"a piece across the middle stays in the middle");
        check(xOf(copy,fill,0)==316 && xOf(copy,fill,1)==432,"the right bar's fill");
        // 384+(151-384)*3/4=209.25, 384+(305-384)*3/4=324.75: the mask's end stays at the same place in the fill.
        check(std::abs(xOf(copy,mask,0)-209)<=1 && std::abs(xOf(copy,mask,1)-324)<=1,"the mask goes with its fill, across the middle");
    }
    {   // A HUD quad at 384..512 (the radar) goes to 384..480; a full-width pass stays.
        Gif g;g.scene(0x70);const auto hud=g.bytes.size();g.draw(sprite,{{{384,332,0,0}},{{512,460,128,128}}});
        const auto pass=g.bytes.size();g.draw(sprite,{{{0,0,0,0}},{{512,448,512,448}}});
        auto regs=start();unsigned image=0;std::vector<std::uint8_t> copy;
        check(squeezeHud(g.bytes,regs,image,squeeze,copy),"a HUD quad is squeezed");
        check(squeeze.scene_fbp==0x70,"the depth-tested draw names the scene's frame");
        check(xOf(copy,hud,0)==384 && xOf(copy,hud,1)==480,"the radar about the right half's middle");
        check(uOf(copy,hud,1)==128,"the HUD quad's texture is read whole");
        check(xOf(copy,pass,0)==0 && xOf(copy,pass,1)==512,"a pass as wide as the frame stays");
        check(regs[0x4C]==(0x70|(8u<<16)),"the frame register carries to the next transfer");
    }
    {   // Not HUD: a depth-tested quad, a quad into another buffer; no change, no copy.
        Gif g;g.scene(0x70);g.ad(0x47,(1u<<16)|(2u<<17));g.draw(sprite,{{{384,332,0,0}},{{512,460,128,128}}});
        g.ad(0x47,(1u<<16)|(1u<<17));g.ad(0x4C,0xE0|(2u<<16));g.draw(sprite,{{{0,0,0,0}},{{128,128,128,128}}});
        auto regs=start();unsigned image=0;std::vector<std::uint8_t> copy;
        check(!squeezeHud(g.bytes,regs,image,squeeze,copy),"depth-tested draws and other buffers are left");
    }
    {   // A read-back: the screen at 384..512 copied 1:1 into a 128-pixel buffer reads at 384..480 instead; a copy at
        // half size is left.
        Gif g;g.scene(0x70);g.ad(0x4C,0xE0|(2u<<16));g.ad(0x06,(0x70u*32)|(8u<<14)); // TEX0_1: the scene's frame, 512 wide.
        const auto copy_at=g.bytes.size();g.draw(sprite,{{{0,0,384,332}},{{128,128,512,460}}});
        const auto half_at=g.bytes.size();g.draw(sprite,{{{0,0,0,0}},{{128,224,256,448}}});
        auto regs=start();unsigned image=0;std::vector<std::uint8_t> copy;
        check(squeezeHud(g.bytes,regs,image,squeeze,copy),"a HUD read-back is changed");
        check(uOf(copy,copy_at,0)==384 && uOf(copy,copy_at,1)==480,"the read-back reads where the squeezed HUD goes");
        check(xOf(copy,copy_at,1)==128,"the read-back's own position stays");
        check(uOf(copy,half_at,1)==256 && xOf(copy,half_at,1)==128,"a scaled copy of the frame stays");
    }
    {   // IMAGE data runs into the next transfer: its first quadwords are not taken for a tag.
        Gif g;g.qword(4|(std::uint64_t(2)<<58),0); // IMAGE, 4 quadwords, of which the transfer holds 1.
        g.qword(0,0);
        auto regs=start();unsigned image=0;std::vector<std::uint8_t> copy;
        squeezeHud(g.bytes,regs,image,squeeze,copy);
        check(image==3,"the IMAGE quadwords left carry to the next transfer");
        Gif next;for(int i=0;i<3;++i)next.qword(0xFFFFFFFFFFFFFFFFull,0xFFFFFFFFFFFFFFFFull);
        next.scene(0x70);const auto hud=next.bytes.size();next.draw(sprite,{{{384,332,0,0}},{{512,460,128,128}}});
        check(squeezeHud(next.bytes,regs,image,squeeze,copy) && image==0 && xOf(copy,hud,0)==384,"after the IMAGE data the tags are read");
    }
    {   // Scale 1 (the HUD stretched with the picture): nothing changes.
        HudSqueeze off;Gif g;g.scene(0x70);g.draw(sprite,{{{384,332,0,0}},{{512,460,128,128}}});
        auto regs=start();unsigned image=0;std::vector<std::uint8_t> copy;
        check(!squeezeHud(g.bytes,regs,image,off,copy),"scale 1 leaves the HUD");
    }
    std::cout<<"HUD squeeze tests passed\n";
    return 0;
}
