// PCSX2-compatible texture names (gs/textures/gs_texture_names.h): which bytes are hashed in which order,
// the palette as read at CSA, the format word, and the names of textures drawn after image transfers.
#include "gs/textures/gs_texture_names.h"
#include "gs/textures/loaded_textures.h"
#include "gs/textures/opaque_alpha.h"
#include "gs/cpu/gs_command_sink.h"
#include "gs/textures/palette_painter.h"
#define XXH_INLINE_ALL
#include "xxhash.h"
#include <set>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <iostream>
#include <source_location>
#include <vector>

namespace {
void require(bool ok,std::source_location at=std::source_location::current()) {
    if(!ok) {std::cerr<<"texture names: check failed at line "<<at.line()<<'\n';std::exit(1);}
}
std::uint64_t tex0(unsigned tbp,unsigned tbw,unsigned psm,unsigned tw,unsigned th,unsigned cbp=0,unsigned csa=0,unsigned cld=0) {
    return std::uint64_t(tbp)|(std::uint64_t(tbw)<<14)|(std::uint64_t(psm)<<20)|(std::uint64_t(tw)<<26)|(std::uint64_t(th)<<30)
        |(std::uint64_t(cbp)<<37)|(std::uint64_t(csa)<<56)|(std::uint64_t(cld)<<61);
}
// A host->local transfer of w x h pixels in format psm to (bp, bw) at 0,0 with the given data.
void upload(GsTextureNames& names,unsigned bp,unsigned bw,unsigned psm,unsigned w,unsigned h,const std::vector<std::uint8_t>& data) {
    names.reg(0x50,(std::uint64_t(bp)<<32)|(std::uint64_t(bw)<<48)|(std::uint64_t(psm)<<56));
    names.reg(0x51,0);
    names.reg(0x52,std::uint64_t(w)|(std::uint64_t(h)<<32));
    names.reg(0x53,0);
    names.image(data);
}
}

int main() {
    {
        // A 32-bit upload at an unaligned place, in two pieces split mid-pixel: every pixel at its word.
        GsTextureNames names;
        const unsigned w=133,h=5,x0=3,y0=30;
        std::vector<std::uint8_t> pixels(std::size_t(w)*h*4);
        for(std::size_t i=0;i<pixels.size();++i)pixels[i]=std::uint8_t(i*31+7);
        names.reg(0x50,(std::uint64_t(0x40)<<32)|(std::uint64_t(4)<<48));
        names.reg(0x51,(std::uint64_t(x0)<<32)|(std::uint64_t(y0)<<48));
        names.reg(0x52,std::uint64_t(w)|(std::uint64_t(h)<<32));
        names.reg(0x53,0);
        const std::size_t split=1001;
        names.image(std::span(pixels).first(split));names.image(std::span(pixels).subspan(split));
        const auto& m=names.memory();
        for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x) {
            std::uint32_t v;std::memcpy(&v,&pixels[(std::size_t(y)*w+x)*4],4);
            require(m[GsCommandSink::ct32Word(0x40,4,x0+x,y0+y)]==v);
        }
    }
    {
        // A 4-bit 64 x 32 texture is four 32 x 16 blocks, hashed in block order: blocks 0 and 2 across the
        // first block row (4-bit pages place blocks 0, 2, 8, 10 across), then 1 and 3.
        GsTextureNames names;
        std::vector<std::uint8_t> pixels(64*32/2);
        for(std::size_t i=0;i<pixels.size();++i)pixels[i]=std::uint8_t(i*7+3);
        upload(names,0x100,2,0x14,64,32,pixels);
        require(names.uploaded_pixels==64*32 && !names.unsupported_uploads);
        const auto& m=names.memory();
        std::vector<std::uint8_t> blocks;
        for(const unsigned b:{0u,2u,1u,3u}) {
            const auto* p=reinterpret_cast<const std::uint8_t*>(&m[(0x100+b)*64]);
            blocks.insert(blocks.end(),p,p+256);
        }
        const auto n=names.name(tex0(0x100,2,0x14,6,5),0);
        require(n && n->has_palette);
        require(n->texture==XXH3_64bits(blocks.data(),blocks.size()));
        require(n->format==(0x14u|(6u<<6)|(5u<<10)));
        // The index of pixel (5, 9) is where the 4-bit layout puts it.
        const auto nibble=GsCommandSink::t4Nibble(0x100,2,5,9);
        const unsigned byte=pixels[(9*64+5)/2];
        require(((m[nibble/8]>>(nibble%8*4))&15u)==((9*64+5)%2==0?byte&15u:byte>>4));
    }
    {
        // An 8 x 8 4-bit texture is smaller than a block: hashed as 64 index bytes, row by row.
        GsTextureNames names;
        std::vector<std::uint8_t> pixels(32);
        for(std::size_t i=0;i<pixels.size();++i)pixels[i]=std::uint8_t(i*13+1);
        upload(names,0x200,2,0x14,8,8,pixels);
        std::vector<std::uint8_t> indices;
        for(unsigned i=0;i<64;++i)indices.push_back(std::uint8_t(i%2?pixels[i/2]>>4:pixels[i/2]&15));
        const auto n=names.name(tex0(0x200,2,0x14,3,3),0);
        require(n && n->texture==XXH3_64bits(indices.data(),indices.size()));
    }
    {
        // The palette: a 4-bit texture's 16 entries loaded (CLD 1) from 8 x 2 32-bit pixels into CSA 3's
        // place and hashed as 32-bit entries; the name reads them at CSA 3.
        GsTextureNames names;
        std::vector<std::uint8_t> colors(16*4);
        for(std::size_t i=0;i<colors.size();++i)colors[i]=std::uint8_t(i*5+11);
        upload(names,0x300,1,0x00,8,2,colors);
        names.reg(0x06,tex0(0x100,2,0x14,6,5,0x300,3,1));
        const auto n=names.name(tex0(0x100,2,0x14,6,5,0x300,3),0);
        require(n && n->palette==XXH3_64bits(colors.data(),colors.size()));
        // Another CSA reads other entries.
        require(names.name(tex0(0x100,2,0x14,6,5,0x300,4),0)->palette!=n->palette);
        require(names.clut()[3*16]==std::uint16_t(colors[0]|(colors[1]<<8)) && names.clut()[3*16+256]==std::uint16_t(colors[2]|(colors[3]<<8)));
    }
    {
        // A 24-bit texture is read out with TEXA's alpha, and TEXA is part of its format word; 32-bit
        // ones keep neither. Names print without leading zeros except the format word.
        GsTextureNames names;
        const auto n=names.name(tex0(0,1,0x01,3,3),0x0000003000008040ull);
        require(n && !n->has_palette && n->format==(0x01u|(3u<<6)|(3u<<10)|(0x40u<<15)|(1u<<23)|(0x30u<<24)));
        require(names.name(tex0(0,1,0x00,3,3),0x0000003000008040ull)->format==(3u<<6|3u<<10));
        GsTextureNames::Name text;text.texture=0x1abc;text.palette=0x2f;text.format=0x1a53;text.has_palette=true;
        require(text.text()=="1abc-2f-00001a53");
        text.has_palette=false;require(text.text()=="1abc-00001a53");
    }
    {
        // A draw names its texture once: TME primitives after a TEX0 write; again after an upload.
        GsTextureNames names;
        names.reg(0x06,tex0(0x100,2,0x14,6,5));
        names.reg(0x00,0x16); // Triangle strip with TME.
        names.reg(0x05,0);names.reg(0x05,0);names.reg(0x05,0);
        require(names.drawn.size()==1 && names.drawn.begin()->second==1);
        upload(names,0x100,2,0x14,64,32,std::vector<std::uint8_t>(1024,0x11));
        names.reg(0x05,0);
        require(names.drawn.size()==2);
        names.reg(0x00,0x06); // Without TME: nothing named.
        upload(names,0x100,2,0x14,64,32,std::vector<std::uint8_t>(1024,0x22));
        names.reg(0x05,0);
        require(names.drawn.size()==2);
        // Without count_drawn (HD textures without the naming log) draws are not named.
        names.count_drawn=false;
        names.reg(0x00,0x16);upload(names,0x100,2,0x14,64,32,std::vector<std::uint8_t>(1024,0x33));
        names.reg(0x05,0);
        require(names.drawn.size()==2);
    }
    {
        // A transfer equal to the last one into its pages is not written again; the name stays. Other data,
        // or a write into its pages in between, is written.
        GsTextureNames names;
        const unsigned psm=0x00; // 32-bit, 64 x 32: one page.
        const std::uint64_t tex0=0x400|(std::uint64_t(1)<<14)|(std::uint64_t(6)<<26)|(std::uint64_t(5)<<30);
        std::vector<std::uint8_t> a(64*32*4),b(64*32*4);
        for(std::size_t i=0;i<a.size();++i) {a[i]=std::uint8_t(i*7);b[i]=std::uint8_t(i*13+1);}
        upload(names,0x400,1,psm,64,32,a);
        const auto first=names.name(tex0,0)->texture;
        upload(names,0x400,1,psm,64,32,a);
        require(names.repeated_uploads==1 && names.name(tex0,0)->texture==first);
        upload(names,0x400,1,psm,64,32,b);
        const auto second=names.name(tex0,0)->texture;
        require(names.repeated_uploads==1 && second!=first);
        upload(names,0x400,1,psm,64,32,a); // Equal to an earlier transfer, but the page changed since: written.
        require(names.repeated_uploads==1 && names.name(tex0,0)->texture==first);
        // In two pieces, with a name asked in between: the first piece is written at once.
        names.reg(0x50,(std::uint64_t(0x400)<<32)|(std::uint64_t(1)<<48));names.reg(0x51,0);names.reg(0x52,64|(std::uint64_t(32)<<32));names.reg(0x53,0);
        names.image(std::span(b).first(b.size()/2));
        (void)names.name(tex0,0);
        names.image(std::span(b).subspan(b.size()/2));
        require(names.name(tex0,0)->texture==second);
        // The same CLUT load again from unchanged memory is not read again.
        const std::uint64_t t8=0x2000|(std::uint64_t(2)<<14)|(std::uint64_t(0x13)<<20)|(std::uint64_t(4)<<26)|(std::uint64_t(4)<<30)
            |(std::uint64_t(0x400)<<37)|(std::uint64_t(1)<<61);
        names.reg(0x06,t8);const auto loads=names.repeated_cluts;
        names.reg(0x06,t8);
        require(names.repeated_cluts==loads+1);
        upload(names,0x400,1,psm,64,32,a); // The CLUT's memory changed: read again.
        names.reg(0x06,t8);
        require(names.repeated_cluts==loads+1);
    }
    {
        // Repeats are told by blocks: two 8 x 8 uploads into neighbouring blocks of one page are each not written again
        // when they come again; a write into one of them makes that one written again, the other still repeated.
        GsTextureNames names;
        std::vector<std::uint8_t> a(8*8*4,0x11),b(8*8*4,0x22),c(8*8*4,0x33);
        upload(names,0x400,1,0x00,8,8,a);upload(names,0x401,1,0x00,8,8,b);
        upload(names,0x400,1,0x00,8,8,a);upload(names,0x401,1,0x00,8,8,b);
        require(names.repeated_uploads==2);
        upload(names,0x400,1,0x00,8,8,c);
        upload(names,0x400,1,0x00,8,8,a);upload(names,0x401,1,0x00,8,8,b);
        require(names.repeated_uploads==3 && names.memory()[0x400*64]==0x11111111u);
    }
    {
        // The page-table addresses equal the sink's for any start block, width and position.
        std::uint32_t seed=12345;
        auto next=[&]{seed=seed*1103515245u+12345u;return seed>>8;};
        bool same=true;
        for(int i=0;i<200000 && same;++i) {
            const unsigned bp=next()%16384,bw=1+next()%32,x=next()%2048,y=next()%2048;
            same=GsTextureNames::ct32Word(bp,bw,x,y)==GsCommandSink::ct32Word(bp,bw,x,y)
                && GsTextureNames::t8Byte(bp,bw*2,x,y)==GsCommandSink::t8Byte(bp,bw*2,x,y)
                && GsTextureNames::t4Nibble(bp,bw*2,x,y)==GsCommandSink::t4Nibble(bp,bw*2,x,y)
                && GsTextureNames::t8Byte(bp,bw,x,y)==GsCommandSink::t8Byte(bp,bw,x,y);
        }
        require(same);
    }
    {
        // Shared hashes: an object that gets the same writes as another finds the hashes it took; one whose
        // memory differs hashes itself and names as an object without sharing does.
        GsTextureNames main,second,alone;
        second.shareHashesWith(main);
        std::vector<std::uint8_t> a(64*32/2),b(a.size());
        for(std::size_t i=0;i<a.size();++i) {a[i]=std::uint8_t(i*5+1);b[i]=std::uint8_t(i*3+7);}
        const auto t4=tex0(0x100,2,0x14,6,5);
        upload(main,0x100,2,0x14,64,32,a);
        const auto first=main.name(t4,0);
        upload(second,0x100,2,0x14,64,32,a);
        const auto taken=second.name(t4,0);
        require(first && taken && taken->texture==first->texture && second.shared_hits==1 && main.shared_misses==1);
        // The same in two pieces gives other identities (the place each piece starts), so it is hashed again,
        // with the same result.
        GsTextureNames pieces;pieces.shareHashesWith(main);
        pieces.reg(0x50,(std::uint64_t(0x100)<<32)|(std::uint64_t(2)<<48)|(std::uint64_t(0x14)<<56));
        pieces.reg(0x51,0);pieces.reg(0x52,64ull|(32ull<<32));pieces.reg(0x53,0);
        pieces.image(std::span<const std::uint8_t>(a.data(),400));
        (void)pieces.name(t4,0); // Asked in between: the first piece is written at once.
        pieces.image(std::span<const std::uint8_t>(a.data()+400,a.size()-400));
        const auto split=pieces.name(t4,0);
        require(split && split->texture==first->texture);
        // Other data in the second object: not found, named from its own memory.
        upload(second,0x100,2,0x14,64,32,b);
        upload(alone,0x100,2,0x14,64,32,a);upload(alone,0x100,2,0x14,64,32,b);
        const auto other=second.name(t4,0),expected=alone.name(t4,0);
        require(other && expected && other->texture==expected->texture && other->texture!=first->texture && second.shared_hits==1);
        // The main object meeting that state later finds the second's hash.
        upload(main,0x100,2,0x14,64,32,b);
        const auto later=main.name(t4,0);
        require(later && later->texture==expected->texture && main.shared_hits==1);
    }
    {
        // A texture's colours with its palette (lit variants, texture_colours.h): a 4-bit 64 x 32 texture,
        // index 1 on the left half and 2 on the right; entry 1 opaque red, entry 2 blue at half alpha.
        GsTextureNames names;
        std::vector<std::uint8_t> pixels(64*32/2);
        for(unsigned i=0;i<64*32;++i)if(i%64>=32)pixels[i/2]|=std::uint8_t(2u<<(i%2*4));else pixels[i/2]|=std::uint8_t(1u<<(i%2*4));
        upload(names,0x100,2,0x14,64,32,pixels);
        std::vector<std::uint8_t> palette(16*4);
        const std::uint8_t red[4]{255,0,0,0x80},blue[4]{0,0,255,0x40};
        std::memcpy(&palette[4],red,4);std::memcpy(&palette[8],blue,4);
        upload(names,0x300,1,0x00,8,2,palette);
        names.reg(0x06,tex0(0x100,2,0x14,6,5,0x300,0,1));
        const auto t4=tex0(0x100,2,0x14,6,5,0x300);
        const auto lit=names.colours(t4,0);
        require(lit && lit->rgb[0][0]==255 && lit->rgb[0][2]==0 && lit->cover[0]==1 && lit->rgb[5][0]==255);
        require(lit->rgb[3][2]==255 && lit->rgb[3][0]==0 && lit->cover[3]==0.5f && lit->rgb[14][2]==255);
        require(TextureColours::distance(*lit,*lit)==0.0f);
        // Relit: the entries swapped; the cells follow (the index counts are kept by the texture's hash).
        std::memcpy(&palette[4],blue,4);std::memcpy(&palette[8],red,4);
        upload(names,0x300,1,0x00,8,2,palette);
        names.reg(0x06,tex0(0x100,2,0x14,6,5,0x300,0,1));
        const auto relit=names.colours(t4,0);
        require(relit && relit->rgb[0][2]==255 && relit->rgb[3][0]==255 && *TextureColours::distance(*lit,*relit)>200);
        require(!names.colours(tex0(0x100,2,0x00,6,5),0)); // Not a palette format.
        // A palette drawn by the game is marked on the name; one uploaded is not.
        require(!names.name(t4,0)->palette_drawn);
    }
    {
        // A palette relit on the GPU, then another uploaded into its place for a second pass (Frieza's dome): the copy of
        // the page taken at the frame's end shows the upload there, so the next time the drawn palette is loaded from
        // that block it is not known (the texture is drawn as the original).
        GsTextureNames names;
        std::vector<std::uint8_t> pixels(64*32/2,0x11),palette(16*4,0x40);
        upload(names,0x100,2,0x14,64,32,pixels);
        upload(names,0x300,1,0x00,8,2,palette); // Block 0x300, in page 24.
        const auto load=[&]{names.reg(0x06,tex0(0x100,2,0x14,6,5,0x300,0,1));return names.name(tex0(0x100,2,0x14,6,5,0x300),0);};
        require(!load()->palette_drawn); // Loaded once: page 24 is watched from now on.
        // A sprite over page 24 (FRAME page 24, 64 pixels wide, CT32), as the game's relight draws its palettes.
        const auto draw=[&]{
            names.reg(0x1A,1);names.reg(0x4C,24ull|(1ull<<16));names.reg(0x18,0);
            names.reg(0x00,6);names.reg(0x05,0);names.reg(0x05,(8ull<<4)|((2ull<<4)<<16));
        };
        draw();
        const auto relit=load();
        require(relit->palette_drawn && !relit->palette_unknown);
        upload(names,0x300,1,0x00,8,2,palette); // The same bytes again, over the drawn palette: not skipped as a repeat.
        draw();
        const auto overwritten=load();
        require(overwritten->palette_drawn && overwritten->palette_unknown);
        // A new palette uploaded while the page is not drawn over (after the late one) is the palette's own again.
        upload(names,0x300,1,0x00,8,2,palette);
        upload(names,0x300,1,0x00,8,2,std::vector<std::uint8_t>(16*4,0x20));
        draw();
        require(!load()->palette_unknown);
    }
    {
        // Drawn by blocks: a draw over another palette of the page (x 16 to 23, the page's block 4) leaves the palette
        // in block 0 uploaded, not drawn; a draw over its own block makes it drawn.
        GsTextureNames names;
        std::vector<std::uint8_t> pixels(64*32/2,0x11),palette(16*4,0x40);
        upload(names,0x100,2,0x14,64,32,pixels);
        upload(names,0x300,1,0x00,8,2,palette);
        const auto load=[&]{names.reg(0x06,tex0(0x100,2,0x14,6,5,0x300,0,1));return names.name(tex0(0x100,2,0x14,6,5,0x300),0);};
        require(!load()->palette_drawn);
        const auto sprite=[&](unsigned x0,unsigned x1){
            names.reg(0x1A,1);names.reg(0x4C,24ull|(1ull<<16));names.reg(0x18,0);
            names.reg(0x00,6);names.reg(0x05,(std::uint64_t(x0)<<4));names.reg(0x05,(std::uint64_t(x1)<<4)|((2ull<<4)<<16));
        };
        sprite(16,24);
        require(!load()->palette_drawn);
        sprite(8,16); // Ends at x 16: pixels 8 to 15, block 1 (the next block's first column is not covered).
        require(!load()->palette_drawn);
        sprite(0,8);
        require(load()->palette_drawn);
    }
    {
        // The palette painter (gs/textures/palette_painter.h): the fighters' relight, a 64 x 32 textured sprite copying a
        // 32-bit area 1:1, then a second pass blending into it with the alpha kept by FBMSK.
        std::vector<std::uint32_t> memory(1024*1024);
        std::array<std::uint64_t,0x64> regs{};
        for(unsigned y=0;y<32;++y)for(unsigned x=0;x<64;++x)memory[GsCommandSink::ct32Word(0x340,1,x,y)]=0x11000000u*(x%4)+y*0x010203u+x*7u;
        regs[0x4C]=24ull|(1ull<<16);regs[0x4E]=1ull<<32;regs[0x47]=0x30000;regs[0x42]=0x8000000064ull;regs[0x08]=0x5;
        regs[0x06]=tex0(0x340,1,0x00,6,5)|(1ull<<34);
        const std::uint64_t prim=0x156; // Sprite, textured, blended, UV.
        const palette_painter::Vertex a{0,0x80808080,0},b{(64ull<<4)|((32ull<<4)<<16),0x80808080,(64ull<<4)|((32ull<<4)<<16)};
        require(!palette_painter::refusal(regs,prim,6) && !palette_painter::readsFrame(regs,prim));
        const auto area=palette_painter::spriteArea(a,b,0,{0,2047,0,2047});
        require(area && area->x0==0 && area->y0==0 && area->x1==63 && area->y1==31);
        const auto t=palette_painter::textureArea(regs,prim,a,b,*area);
        require(t.x0==0 && t.y0==0 && t.x1==63 && t.y1==31);
        palette_painter::paintSprite(memory,regs,prim,a,b,*area);
        bool copied=true;
        for(unsigned y=0;y<32;++y)for(unsigned x=0;x<64;++x)
            copied=copied && memory[GsCommandSink::ct32Word(24*32,1,x,y)]==memory[GsCommandSink::ct32Word(0x340,1,x,y)];
        require(copied);
        // Second pass: (Cs - Cd) * 0x40 / 128 + Cd from a uniform texture, alpha kept; it reads the frame.
        for(unsigned y=0;y<32;++y)for(unsigned x=0;x<64;++x)memory[GsCommandSink::ct32Word(0x380,1,x,y)]=0x80C86432u;
        regs[0x06]=tex0(0x380,1,0x00,6,5)|(1ull<<34);regs[0x42]=0x4000000064ull;regs[0x4C]|=0xFF000000ull<<32;
        require(palette_painter::readsFrame(regs,prim));
        const std::uint32_t before=memory[GsCommandSink::ct32Word(24*32,1,5,3)];
        palette_painter::paintSprite(memory,regs,prim,a,b,*area);
        const auto mixed=[&](unsigned shift,int s){const int d=int((before>>shift)&0xFF);return std::uint32_t(((s-d)*0x40>>7)+d)<<shift;};
        require(memory[GsCommandSink::ct32Word(24*32,1,5,3)]==(mixed(0,0x32)|mixed(8,0x64)|mixed(16,0xC8)|(before&0xFF000000u)));
        {   // Untextured fills, as the game clears the palette pages: blended (Cs - Cd) * As + Cd with As 0x80 is the
            // colour itself; unblended with FBMSK keeps the masked bits; blended with As 0x40 still reads the frame.
            const palette_painter::Vertex f0{0,0x80000000,0},f1{(64ull<<4)|((32ull<<4)<<16),0x80000000,0};
            const std::uint64_t fill_prim=0x46; // Sprite, blended, untextured.
            auto fill_regs=regs;fill_regs[0x4C]=24ull|(1ull<<16);fill_regs[0x42]=0x44; // A=Cs, B=Cd, C=As, D=Cd.
            const auto fill_area=palette_painter::spriteArea(f0,f1,0,{0,2047,0,2047});
            palette_painter::paintSprite(memory,fill_regs,fill_prim,f0,f1,*fill_area);
            bool cleared=true;
            for(unsigned y=0;y<32;++y)for(unsigned x=0;x<64;++x)cleared=cleared && memory[GsCommandSink::ct32Word(24*32,1,x,y)]==0x80000000u;
            require(cleared);
            const palette_painter::Vertex g1{f1.xyz,0x40102030,0};
            fill_regs[0x4C]|=0xFF000000ull<<32;
            palette_painter::paintSprite(memory,fill_regs,0x06,f0,g1,*fill_area); // Unblended, alpha masked.
            require(memory[GsCommandSink::ct32Word(24*32,1,9,7)]==0x80102030u);
            fill_regs[0x4C]&=0xFFFFFFFFull;
            palette_painter::paintSprite(memory,fill_regs,fill_prim,f0,g1,*fill_area); // As 0x40: half of 0x102030 over it.
            require(memory[GsCommandSink::ct32Word(24*32,1,9,7)]==0x40102030u);
            const palette_painter::Vertex h1{f1.xyz,0x40000000,0};
            palette_painter::paintSprite(memory,fill_regs,fill_prim,f0,h1,*fill_area);
            require(memory[GsCommandSink::ct32Word(24*32,1,9,7)]==0x40081018u);
        }
        // Coverage: a sprite from x 0.5 to 1.5 covers pixel 1 only; one from 0.5 to 0.75 none.
        const palette_painter::Vertex c{8,0,0},d{24|(16ull<<16),0,0},e{12|(16ull<<16),0,0};
        const auto one=palette_painter::spriteArea(c,d,0,{0,2047,0,2047});
        require(one && one->x0==1 && one->x1==1 && one->y0==0 && one->y1==0 && !palette_painter::spriteArea(c,e,0,{0,2047,0,2047}));
        require(!palette_painter::spriteArea(a,b,0,{100,200,0,10})); // Outside the scissor.
        // Refused: bilinear filtering, Z written, a 16-bit frame, triangles.
        regs[0x14]=0x60;require(palette_painter::refusal(regs,prim,6));regs[0x14]=0;
        regs[0x4E]=0;require(palette_painter::refusal(regs,prim,6));regs[0x4E]=1ull<<32;
        regs[0x4C]|=2ull<<24;require(palette_painter::refusal(regs,prim,6));regs[0x4C]&=~(63ull<<24);
        require(palette_painter::refusal(regs,prim,3));
    }
    {
        // A palette the game draws, swapped within a frame (Turles' face lines shown and hidden by a palette): each load
        // names the palette drawn just before it, with no copy from the renderer.
        const auto source=[](std::uint32_t seed) {
            std::vector<std::uint8_t> bytes(64*32*4);
            for(std::size_t i=0;i<bytes.size();++i)bytes[i]=std::uint8_t(i*13+seed);
            return bytes;
        };
        // The palette the draw leaves: the source's first 8 x 2 pixels (a 16-entry CT32 palette).
        const auto paletteOf=[](const std::vector<std::uint8_t>& bytes) {
            std::vector<std::uint8_t> out;
            for(unsigned y=0;y<2;++y)out.insert(out.end(),bytes.begin()+y*256,bytes.begin()+y*256+32);
            return out;
        };
        std::vector<std::uint8_t> pixels(64*32/2,0x11);
        const auto expected=[&](const std::vector<std::uint8_t>& palette) {
            GsTextureNames plain;
            upload(plain,0x100,2,0x14,64,32,pixels);upload(plain,0x300,1,0x00,8,2,palette);
            plain.reg(0x06,tex0(0x100,2,0x14,6,5,0x300,0,1));
            return plain.name(tex0(0x100,2,0x14,6,5,0x300),0)->palette;
        };
        GsTextureNames names;
        upload(names,0x100,2,0x14,64,32,pixels);
        upload(names,0x300,1,0x00,8,2,std::vector<std::uint8_t>(16*4,0x40));
        const auto load=[&]{names.reg(0x06,tex0(0x100,2,0x14,6,5,0x300,0,1));return names.name(tex0(0x100,2,0x14,6,5,0x300),0);};
        require(!load()->palette_drawn); // Page 24 watched from now on.
        const auto relight=[&]{
            names.reg(0x4C,24ull|(1ull<<16));names.reg(0x4E,1ull<<32);names.reg(0x47,0x30000);names.reg(0x42,0x8000000064ull);
            names.reg(0x08,0x5);names.reg(0x06,tex0(0x340,1,0x00,6,5)|(1ull<<34));names.reg(0x18,0);
            names.reg(0x00,0x156);
            names.reg(0x01,0x80808080);names.reg(0x03,0);names.reg(0x05,0);
            names.reg(0x03,(64ull<<4)|((32ull<<4)<<16));names.reg(0x05,(64ull<<4)|((32ull<<4)<<16));
        };
        const auto lit=source(1),unlit=source(2);
        upload(names,0x340,1,0x00,64,32,lit);relight();
        const auto first=load();
        require(first->palette_drawn && !first->palette_unknown && first->palette==expected(paletteOf(lit)));
        upload(names,0x340,1,0x00,64,32,unlit);relight();
        const auto second=load();
        require(second->palette_drawn && !second->palette_unknown && second->palette==expected(paletteOf(unlit)));
        require(names.painted_sprites==2 && names.paint_refusals.empty());
        // An upload over the painted palette is the palette's own again.
        upload(names,0x300,1,0x00,8,2,paletteOf(lit));
        require(!load()->palette_drawn);
    }
    {
        // A clear painted over a palette page and the next page, where a texture lies (Namek's fights: the HUD's bars and
        // digits), then the same texture sent again: the same data to the same place, but not a repeated upload.
        GsTextureNames names;
        std::vector<std::uint8_t> pixels(64*32/2);
        for(std::size_t i=0;i<pixels.size();++i)pixels[i]=std::uint8_t(i*7+3);
        const auto name=[&]{names.reg(0x06,tex0(0x320,2,0x14,6,5,0x300,0,1));return names.name(tex0(0x320,2,0x14,6,5,0x300),0)->texture;};
        upload(names,0x300,1,0x00,8,2,std::vector<std::uint8_t>(16*4,0x40));
        upload(names,0x320,2,0x14,64,32,pixels);
        const auto original=name(); // Page 24 watched from now on; the texture is in page 25.
        upload(names,0x320,2,0x14,64,32,pixels);
        require(names.repeated_uploads==1 && name()==original);
        names.reg(0x4C,24ull|(2ull<<16));names.reg(0x4E,1ull<<32);names.reg(0x47,0x30000);names.reg(0x18,0);
        names.reg(0x00,6);names.reg(0x01,0x80000000);names.reg(0x05,0);names.reg(0x05,(128ull<<4)|((32ull<<4)<<16));
        require(names.painted_sprites==1 && name()!=original);
        upload(names,0x320,2,0x14,64,32,pixels);
        require(names.repeated_uploads==1 && name()==original);
    }
    {
        // The copy before an upload over a drawn palette: asked for once, at that upload, for the palette's page; once the
        // renderer hands it back, the drawn palette loaded before the next such upload is known, with the copy's entries.
        GsTextureNames names;
        std::vector<unsigned> asked;
        names.on_late_upload=[&](unsigned page){asked.push_back(page);};
        std::vector<std::uint8_t> pixels(64*32/2,0x11),palette(16*4,0x40);
        upload(names,0x100,2,0x14,64,32,pixels);
        upload(names,0x300,1,0x00,8,2,palette);
        const auto load=[&]{names.reg(0x06,tex0(0x100,2,0x14,6,5,0x300,0,1));return names.name(tex0(0x100,2,0x14,6,5,0x300),0);};
        load();
        const auto draw=[&]{
            names.reg(0x1A,1);names.reg(0x4C,24ull|(1ull<<16));names.reg(0x18,0);
            names.reg(0x00,6);names.reg(0x05,0);names.reg(0x05,(8ull<<4)|((2ull<<4)<<16));
        };
        draw();
        load();
        require(asked.empty());
        upload(names,0x300,1,0x00,8,2,palette); // Over the drawn palette.
        require(asked.size()==1 && asked[0]==24);
        draw();
        require(load()->palette_unknown); // No copy back yet.
        // The page as the renderer had it before the upload: the palette relit to another colour.
        std::vector<std::uint32_t> page(2048,0);
        for(unsigned k=0;k<16;++k)page[GsTextureNames::ct32Word(0,1,k%8,k/8)]=0x80102030u;
        names.takeLatePage(24,page.data());
        const auto known=load();
        require(known->palette_drawn && !known->palette_unknown);
        // The same entries uploaded and loaded as a palette of their own name the texture alike.
        GsTextureNames plain;
        std::vector<std::uint8_t> relit;
        for(unsigned k=0;k<16;++k)for(const std::uint8_t b:{std::uint8_t(0x30),std::uint8_t(0x20),std::uint8_t(0x10),std::uint8_t(0x80)})relit.push_back(b);
        upload(plain,0x100,2,0x14,64,32,pixels);
        upload(plain,0x300,1,0x00,8,2,relit);
        plain.reg(0x06,tex0(0x100,2,0x14,6,5,0x300,0,1));
        require(plain.name(tex0(0x100,2,0x14,6,5,0x300),0)->palette==known->palette);
    }
    {
        // Block-compressed levels: BC1 opaque red, then an 8 x 8 level of four blocks, red at the top left
        // and blue elsewhere (each block covers 2 x 2 of the 4 x 4 cells); BC3 fully transparent covers nothing.
        const std::uint8_t red[8]{0x00,0xF8,0x00,0xF8,0,0,0,0},blue[8]{0x1F,0x00,0x1F,0x00,0,0,0,0};
        const auto one=TextureColours::ofBlocks(1,4,4,std::span<const std::uint8_t>(red,8));
        require(one && one->rgb[0][0]==255 && one->rgb[15][0]==255 && one->rgb[15][2]==0 && one->cover[7]==1);
        std::vector<std::uint8_t> four(red,red+8);
        for(int k=0;k<3;++k)four.insert(four.end(),blue,blue+8);
        const auto quad=TextureColours::ofBlocks(1,8,8,four);
        require(quad && quad->rgb[0][0]==255 && quad->rgb[5][0]==255 && quad->rgb[2][2]==255 && quad->rgb[10][2]==255 && quad->rgb[2][0]==0);
        std::uint8_t clear[16]{0,0,0,0,0,0,0,0,0x00,0xF8,0x00,0xF8,0,0,0,0};
        const auto none=TextureColours::ofBlocks(3,4,4,std::span<const std::uint8_t>(clear,16));
        require(none && none->cover[0]==0 && !TextureColours::distance(*none,*one));
        require(!TextureColours::ofBlocks(7,4,4,std::span<const std::uint8_t>(clear,16)) && !TextureColours::ofBlocks(1,4,4,{}));
        require(one->width==4 && quad->width==8 && one->spread[0]==0 && quad->spread[0]==0);
    }
    {
        // A face's lines (Goku's at flip 1200 of the CPU fight lost them): a few dark pixels on skin hardly move a
        // cell's average, so a plain-skin variant whose average is a little nearer lost to a variant with the lines.
        // The cells' spread tells them apart.
        const auto skin=[](float r,float g,float b,unsigned lines) {
            TextureColours c;c.width=64;
            for(unsigned cell=0;cell<TextureColours::cells;++cell) {c.add(cell,r,g,b,1,float(256-lines));c.add(cell,20,10,10,1,float(lines));}
            c.finish();return c;
        };
        const auto drawn=skin(250,210,170,24),lined=skin(240,200,160,24),plain=skin(230,193,157,0);
        require(drawn.spread[0]>50 && plain.spread[0]==0);
        require(std::abs(drawn.rgb[0][0]-plain.rgb[0][0])<2.0f); // The plain variant's average is the nearer one...
        require(*TextureColours::distance(drawn,lined)<*TextureColours::distance(drawn,plain)); // ...but the lined one is chosen.
        require(*TextureColours::distance(drawn,drawn)==0.0f && *TextureColours::distance(lined,plain)>40);
    }
    {
        // Kaio-ken (the user, 2026-12-21): the game blends a body's palette towards red; the fit finds the blend, from the
        // cells' averages, or from the spreads on plain skin with lines (all cells alike).
        const auto body=[](float blend,bool alike) {
            TextureColours c;c.width=64;
            const auto add=[&](unsigned cell,float r,float g,float b,float n) {
                c.add(cell,r+(255-r)*blend,g+(40-g)*blend,b+(40-b)*blend,1,n);
            };
            for(unsigned cell=0;cell<TextureColours::cells;++cell) {
                const float shade=alike?1.0f:0.4f+0.04f*float(cell);
                add(cell,240*shade,200*shade,160*shade,220);add(cell,20,10,10,36);
            }
            c.finish();return c;
        };
        for(const bool alike:{false,true}) {
            const auto normal=body(0,alike),red=body(0.5f,alike);
            const auto fit=*TextureColours::fit(red,normal);
            require(*TextureColours::distance(red,normal)>40 && *TextureColours::distance(red,fit.apply(normal))<4);
            for(unsigned k=0;k<3;++k)require(std::abs(fit.gain[k]-0.5f)<0.06f);
            require(std::abs(fit.offset[0]-127.5f)<14 && std::abs(fit.offset[1]-20)<12);
        }
        const auto same=body(0,false);
        const auto none=*TextureColours::fit(same,same);
        for(unsigned k=0;k<3;++k)require(std::abs(none.gain[k]-1)<0.001f && std::abs(none.offset[k])<0.1f);
    }
    {
        // A body lit anew, or with its lines fading in (Frieza's tail at flip 6,640 of the user's fight): the game's
        // lines are fainter than the lined variant's, and its colour is a little nearer the plain one, so the
        // colour alone chose the plain one. Detail first keeps the lines; a texture the game draws plain still
        // takes the plain variant.
        const auto body=[](float r,float g,float b,float line) {
            TextureColours c;c.width=64;
            for(unsigned cell=0;cell<TextureColours::cells;++cell) {c.add(cell,r,g,b,1,200);c.add(cell,line,line*0.6f,line*0.6f,1,56);}
            c.finish();return c;
        };
        const auto lined=body(230,120,140,40),plain=body(230,120,140,230),drawn=body(250,130,150,140),flat=body(205,105,125,205);
        require(*TextureColours::distance(drawn,plain)<*TextureColours::distance(drawn,lined)); // Colour alone: plain.
        require(*TextureColours::detailDistance(drawn,lined)<*TextureColours::detailDistance(drawn,plain)); // Detail: lined.
        require(*TextureColours::detailDistance(flat,plain)<*TextureColours::detailDistance(flat,lined));
        require(*TextureColours::detailDistance(lined,lined)==0.0f);
        require(*TextureColours::detailDistance(lined,plain)>*TextureColours::detailDistance(plain,lined)); // Missing detail weighs more.
    }
    {
        // A body the game lights dark (Burter's arm, 2026-12-09): its lines are faint against the pack's bright lined
        // variants, far fainter than those, yet a lined variant is still nearer in detail than a plain one.
        const auto body=[](float skin,float line,unsigned lines) {
            TextureColours c;c.width=32;
            for(unsigned cell=0;cell<TextureColours::cells;++cell) {c.add(cell,skin,skin,skin*1.2f,1,float(64-lines));c.add(cell,line,line,line,1,float(lines));}
            c.finish();return c;
        };
        const auto dark=body(60,30,16),bright=body(200,20,16),plain=body(60,60,0);
        require(dark.spread[0]>8 && dark.spread[0]<20 && bright.spread[0]>50);
        require(*TextureColours::detailDistance(dark,bright)<*TextureColours::detailDistance(dark,plain));
        const auto flat=body(60,58,16); // Two levels apart: drawn plain.
        require(*TextureColours::detailDistance(flat,plain)<*TextureColours::detailDistance(flat,bright));
    }
    {
        // A file's texture found in memory before it is drawn (loaded_textures.h): a 64 x 32 transfer holding a 128 x 64 T8 texture and
        // two 64 x 128 T4 ones in halves; named as when drawn, once, and again only when its data changed.
        std::vector<std::uint8_t> ram(65536);
        const std::uint64_t packet[]{0x1000000000008003ull,0xE,0,0x51,64|std::uint64_t(32)<<32,0x52,0,0x53,0x0800000000008000ull|(64*32*4/16),0};
        const std::size_t at=0x1230;std::memcpy(ram.data()+at,packet,sizeof packet);
        for(unsigned i=0;i<64*32*4;++i)ram[at+80+i]=std::uint8_t(i*7+i/256);
        GsTextureNames drawn;drawn.reg(0x50,std::uint64_t(1)<<48);drawn.reg(0x51,0);drawn.reg(0x52,packet[4]);drawn.reg(0x53,0);
        drawn.image({ram.data()+at+80,64*32*4});
        const auto whole=drawn.name(2ull<<14|0x13ull<<20|7ull<<26|6ull<<30,0),half=drawn.name(16|2ull<<14|0x14ull<<20|6ull<<26|7ull<<30,0);
        require(whole && half);
        std::set<std::uint64_t> asked;
        LoadedTextures loaded({whole->format,half->format,0x2213},[&](const LoadedTextures::Texture& t){asked.insert(t.texture);return t.texture==whole->texture;});
        const auto found=loaded.scan(ram);
        require(found.size()==1 && found[0].texture==whole->texture && found[0].format==whole->format && loaded.images()==1);
        require(asked.contains(half->texture) && asked.size()==3); // The part the pack lacks is not returned; no texture larger than the transfer.
        require(loaded.scan(ram).empty());
        ram[at+80]^=1;require(loaded.scan(ram).empty());
        ram[at+80]^=1;require(loaded.scan(ram).size()==1);
    }
    {
        // Nearly opaque alphas of a BC3 block (opaque_alpha.h), for every pair of ends: an opaque one stays opaque, none moves far, and
        // none is left but on an edge without an opaque alpha near.
        for(unsigned a=0;a<256;++a)for(unsigned b=0;b<256;++b) {
            std::uint8_t block[16]{std::uint8_t(a),std::uint8_t(b)};
            std::uint64_t indices=0;for(unsigned t=0;t<16;++t)indices|=std::uint64_t(t%8)<<(3*t);
            for(unsigned i=0;i<6;++i)block[2+i]=std::uint8_t(indices>>(8*i));
            const auto before=opaque_alpha::palette(a,b);
            opaque_alpha::fixBlock(block);
            const auto after=opaque_alpha::palette(block[0],block[1]);
            indices=0;for(unsigned i=0;i<6;++i)indices|=std::uint64_t(block[2+i])<<(8*i);
            for(unsigned t=0;t<16;++t) {
                const unsigned was=before[t%8],now=after[(indices>>(3*t))&7];
                require((now>was?now-was:was-now)<=opaque_alpha::reach+4);
                if(was>=opaque_alpha::opaque)require(now>=opaque_alpha::opaque);
                if(std::max(a,b)-std::min(a,b)<=opaque_alpha::reach && std::max(a,b)<=opaque_alpha::opaque+opaque_alpha::reach && was>=opaque_alpha::nearly && was<255)
                    require(now>=opaque_alpha::opaque); // A solid area.
            }
        }
    }
    std::cout<<"Texture name checks passed."<<std::endl;
}
