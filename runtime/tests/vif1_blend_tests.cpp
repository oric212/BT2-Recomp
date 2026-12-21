// In-between VIF1 lists (runtime/vu/vif1_blend.h) on synthetic lists (no game data).
#include <algorithm>
#include "vu/vif1_blend.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

namespace {
void check(bool value,const char* what) {if(!value){std::cerr<<"VIF1 blend check failed: "<<what<<'\n';std::exit(1);}}
std::uint32_t bits(float f) {std::uint32_t w;std::memcpy(&w,&f,4);return w;}
float value(std::uint32_t w) {float f;std::memcpy(&f,&w,4);return f;}
// STCYCL 1,1; UNPACK V4-32 of two quadwords; MSCAL; DIRECT of one quadword; UNPACK V2-16 of one element.
std::vector<std::uint32_t> list(float a,float b,std::uint32_t tag,std::uint32_t direct) {
    return {0x01000101u,0x6C020000u,bits(a),tag,bits(1.0f),bits(0.0f),bits(b),bits(2.0f),bits(3.0f),bits(4.0f),
            0x14000000u,0x50000001u,direct,0,0,0,0x65010010u,0x00020001u};
}

// The GS packets the game builds itself (vu/gs_packet_blend.h). A flame as an aura draws it: a REGLIST tag of
// PRIM, TEX0 and four RGBAQ, ST, XYZF2 (8 quadwords), its corners 8 pixels apart from (x, y) at depth z.
// stretch: the last corner further right; place: when not 0, the texture coordinates (S, T = place + corner / 2, Q 1).
struct Flame {std::uint32_t tex;unsigned x,y;std::uint32_t z,q;unsigned stretch=0;unsigned place=0;std::uint32_t rgba=0x80808080u;std::uint32_t tex_high=4;unsigned prim=0x5C;};
void flame(std::vector<std::uint32_t>& l,const Flame& f) {
    l.insert(l.end(),{1u,0xE4000000u,0x42142160u,0x00421421u}); // NLOOP 1, REGLIST, 14 registers
    l.insert(l.end(),{f.prim,0u,f.tex,f.tex_high});              // PRIM, TEX0
    for(unsigned c=0;c<4;++c) {
        const std::uint32_t x=(f.x+(c&1)*8+(c==3?f.stretch:0))*16,y=(f.y+(c>>1)*8)*16;
        const std::uint32_t st=f.place?bits(float(f.place)+c*0.5f):c+(c==3?f.stretch:0); // A corner clipped anew: another place
        l.insert(l.end(),{f.rgba,f.place?bits(1.0f):f.q,st,st,x|y<<16,f.z|0x7Fu<<24}); // RGBAQ, ST, XYZF2 (fog 0x7F)
    }
}
// Two DIRECT blocks: one that opens with an A+D of ALPHA, then the flames; one of a single A+D XYZ2.
std::vector<std::uint32_t> flames(const std::vector<Flame>& fs,std::uint32_t xy) {
    std::vector<std::uint32_t> data{0x8001u,0x10000000u,0x0Eu,0u,0x48u,0u,0x42u,0u};
    for(const auto& f:fs)flame(data,f);
    if(!fs.empty())data[8+(fs.size()-1)*32]|=0x8000u; // EOP on the last tag, as the game ends a packet
    std::vector<std::uint32_t> l{0x50000000u|std::uint32_t(data.size()/4)};
    l.insert(l.end(),data.begin(),data.end());
    l.insert(l.end(),{0x50000002u,0x8001u,0x10000000u,0x0Eu,0u,xy,0x1234u,0x05u,0u});
    return l;
}
// Word k (0 to 5: RGBAQ, ST, XYZF2) of corner c of flame f.
std::uint32_t word(const std::vector<std::uint32_t>& l,std::size_t f,unsigned c,unsigned k) {return l[1+8+f*32+8+c*6+k];}
void gsPacketTests() {
    // The newer frame has the flames in another order, one more, one far away, and another Q.
    const std::vector<Flame> older{{0x2B10,100,100,30000,1},{0x2B00,200,100,31000,1},{0x2B10,300,300,32000,1},{0x2B20,400,200,30000,1},{0x2B30,500,100,30000,1},{0x2B30,508,100,30000,1}};
    const std::vector<Flame> newer{{0x2B00,210,120,33000,2},{0x2B10,120,110,34000,2},{0x2B70,50,50,35000,2},{0x2B10,900,300,36000,2},{0x2B20,401,200,30000,2,60},{0x2B30,502,100,30000,2},{0x2B30,510,100,30000,2,60}};
    const auto a=flames(older,0x00400040u),b=flames(newer,0x00800080u);
    std::size_t blended=0;
    const auto mid=blendVif1(a,b,0.5f,&blended);
    check(mid && mid->size()==b.size(),"lists with GS packets blend");
    check((word(*mid,0,0,4)&0xFFFF)==205*16 && (word(*mid,0,0,4)>>16)==110*16,"a flame moves halfway to its partner of its kind");
    check((word(*mid,0,3,5)&0xFFFFFF)==32000 && (word(*mid,0,3,5)>>24)==0x7F,"its depth blended, its fog kept");
    check((word(*mid,1,0,4)&0xFFFF)==110*16 && (word(*mid,1,0,5)&0xFFFFFF)==32000,"a flame takes the nearest of its kind");
    check(word(*mid,0,0,1)==2 && word(*mid,0,0,2)==0,"texture coordinates stay the newer frame's");
    for(unsigned c=0;c<4;++c)check(word(*mid,2,c,4)==word(b,2,c,4) && word(*mid,3,c,4)==word(b,3,c,4),"a flame without a partner, or too far, is the newer one");
    for(unsigned c=0;c<4;++c)check(word(*mid,4,c,4)==word(b,4,c,4),"a polygon whose corners moved unlike each other (clipped anew) is the newer one");
    // Flame 5 (paired by nearness: its Q changed, so its texture place) shares corners with flame 6, clipped anew:
    // effects move only whole, so both stay (no crack).
    for(unsigned c=0;c<4;++c)check(word(*mid,5,c,4)==word(b,5,c,4),"an effect sharing corners with one left as it is stays too (no crack)");
    check((*mid)[b.size()-4]==0x00600060u && (*mid)[b.size()-3]==0x1234u,"an A+D vertex blended");
    check(blended==3*(4+4+1),"blended vertices counted");
    // A blended, textured triangle's colour goes halfway (rounded), each channel; a sprite's, and one with a channel that
    // changes by more than 64 (a flash), is the newer frame's.
    const auto tinted=blendVif1(flames({{0x2B10,100,100,30000,1,0,0,0x80402010u},{0x2B20,300,100,30000,1,0,0,0x80402010u},{0x2B30,500,100,30000,1,0,0,0x80402010u,4,0x5E}},0x00400040u),
                                flames({{0x2B10,104,100,30000,1,0,0,0x60504010u},{0x2B20,304,100,30000,1,0,0,0x20402010u},{0x2B30,504,100,30000,1,0,0,0x60504010u,4,0x5E}},0x00400040u),0.5f);
    check(tinted.has_value(),"flames of changing colours blend");
    for(unsigned c=0;c<4;++c)check(word(*tinted,0,c,0)==0x70483010u && word(*tinted,1,c,0)==0x20402010u && word(*tinted,2,c,0)==0x60504010u,
                                   "a triangle's colour goes halfway; a flash's and a sprite's stay");
    // Debris: ten pieces, each with its own colour, in another order; each moves 40 pixels, further than to its neighbour's
    // old place, and turns (one corner 100 pixels); one is new and one is gone.
    std::vector<Flame> debris_older,debris_newer;
    for(unsigned n=0;n<10;++n)debris_older.push_back({0x2B90,200+n*30,200,30000,1,0,0,0x80303030u+n});
    for(unsigned n=10;n-->1;)debris_newer.push_back({0x2B90,240+n*30,200,30000,2,60,0,0x80303030u+n});
    debris_newer.push_back({0x2B90,205,200,30000,2,0,0,0x80303050u});
    const auto debris=blendVif1(flames(debris_older,0x00400040u),flames(debris_newer,0x00400040u),0.5f);
    check(debris.has_value(),"debris blends");
    bool by_colour=true;
    for(std::size_t f=0;f<9;++f)for(unsigned c=0;c<4;++c)
        by_colour=by_colour && (word(*debris,f,c,4)&0xFFFF)==(debris_newer[f].x-20+(c&1)*8+(c==3?30:0))*16 && word(*debris,f,c,0)==debris_newer[f].rgba;
    check(by_colour,"a piece of debris moves halfway to the one of its colour, however it turned");
    for(unsigned c=0;c<4;++c)check((word(*debris,9,c,4)&0xFFFF)==(205+(c&1)*8)*16,"a new piece takes no other's partner");
    // A layer of ten whose texture and palette lie at another place in GS memory (TBP0, CBP) keeps its partners; with
    // another format (TEX0's other bits) it does not.
    std::vector<Flame> ten_older,ten_moved,ten_other;
    for(unsigned n=0;n<10;++n) {
        ten_older.push_back({0x2BC0,200+n*20,200,30000,1});
        ten_moved.push_back({0x2B00,204+n*20,200,30000,2,0,0,0x80808080u,0x00000084u});
        ten_other.push_back({0x06B00,204+n*20,200,30000,2});
    }
    const auto moved_layer=blendVif1(flames(ten_older,0x00400040u),flames(ten_moved,0x00400040u),0.5f);
    const auto other_layer=blendVif1(flames(ten_older,0x00400040u),flames(ten_other,0x00400040u),0.5f);
    check(moved_layer && other_layer,"layers blend");
    bool kept=true,apart=true;
    for(std::size_t f=0;f<10;++f) {
        kept=kept && (word(*moved_layer,f,0,4)&0xFFFF)==(202+f*20)*16;
        apart=apart && (word(*other_layer,f,0,4)&0xFFFF)==(204+f*20)*16;
    }
    check(kept,"a layer with its texture at another address keeps its partners");
    check(apart,"a layer with another texture format has none");
    const auto end=blendVif1(a,b,1.0f);
    check(end && *end==b,"GS packets exact at t = 1");
    // Geometry paired at its texture place across blocks (each sky polygon comes in a block of its own): the second
    // block's square, clipped anew, moves with the first block's square, which shares its corners.
    auto two=[](unsigned second_x,unsigned stretch) {
        auto l=flames({{0x2B40,600,100,30000,1}},0x00400040u);
        const auto r=flames({{0x2B40,second_x,100,30000,1,stretch}},0x00400040u);
        l.insert(l.end(),r.begin(),r.end());
        return l;
    };
    const auto c=two(608,0),d=two(610,60);
    auto shifted=d;for(unsigned k=0;k<4;++k)shifted[1+8+8+k*6+4]=d[1+8+8+k*6+4]+(2u*16); // first square 2 pixels right
    const auto across=blendVif1(c,shifted,0.5f);
    bool together=across.has_value();
    for(unsigned k=0;k<4 && together;++k)together=(*across)[1+8+8+k*6+4]==shifted[1+8+8+k*6+4]-16 && (*across)[two(608,0).size()/2+1+8+8+k*6+4]==shifted[two(608,0).size()/2+1+8+8+k*6+4]-16;
    check(together,"squares sharing corners across blocks move together");
    // The older block's last flame (with EOP) pairs with a newer one that is no longer last.
    const auto last=flames({{0x2B50,700,100,30000,1}},0x00400040u),more=flames({{0x2B50,702,100,30000,1},{0x2B60,800,100,30000,1}},0x00400040u);
    const auto eop=blendVif1(last,more,0.5f);
    check(eop && (word(*eop,0,0,4)&0xFFFF)==701*16,"the end of packet mark is no part of a flame's kind");
    // A polygon cut at the edge the game clips to (the destroyed Namek's backdrop): its right corners stay on that edge
    // (x 608 in both frames) while the others move 40 pixels; it moves halfway, its corners on the edge staying there.
    const auto cut_older=flames({{0x2B90,600,150,30000,1}},0x00400040u);
    auto cut_newer=flames({{0x2B90,640,150,30000,1}},0x00400040u);
    for(unsigned c:{1u,3u})cut_newer[1+8+8+c*6+4]=(cut_newer[1+8+8+c*6+4]&0xFFFF0000u)|608u*16;
    const auto cut=blendVif1(cut_older,cut_newer,0.5f);
    check(cut && (word(*cut,0,0,4)&0xFFFF)==620*16 && (word(*cut,0,2,4)&0xFFFF)==620*16,"a polygon cut at the clip edge moves halfway");
    check((word(*cut,0,1,4)&0xFFFF)==608*16 && (word(*cut,0,3,4)&0xFFFF)==608*16,"its corners on the edge stay there");
    // Two candidates of its kind equally near (5 pixels left and right): the first in x order is taken.
    const auto tie=blendVif1(flames({{0x2BA0,100,100,30000,1},{0x2BA0,110,100,30000,1}},0x00400040u),
                             flames({{0x2BA0,105,100,30000,1}},0x00400040u),0.5f);
    check(tie && (word(*tie,0,0,4)&0xFFFF)==1640,"of two equally near, the one first across is taken");
    // A glow's layer: hundreds of flames of one kind 9 pixels apart over the screen, all moved 3 pixels right and 2 down,
    // sent in the other order. Each takes its own (the nearest), wherever its neighbours are.
    std::vector<Flame> layer_older,layer_newer;
    for(unsigned row=0;row<20;++row)for(unsigned col=0;col<30;++col)layer_older.push_back({0x2BB0,20+col*9,20+row*9,30000,1});
    for(auto f=layer_older.rbegin();f!=layer_older.rend();++f)layer_newer.push_back({0x2BB0,f->x+3,f->y+2,30000,2});
    const auto layer=blendVif1(flames(layer_older,0x00400040u),flames(layer_newer,0x00400040u),0.5f);
    check(layer.has_value(),"a glow's layer blends");
    bool halfway=true;
    for(std::size_t f=0;f<layer_newer.size();++f)for(unsigned corner=0;corner<4;++corner) {
        const auto xy=word(*layer,f,corner,4);
        halfway=halfway && (xy&0xFFFF)==(layer_newer[f].x+(corner&1)*8)*16-24 && (xy>>16)==(layer_newer[f].y+(corner>>1)*8)*16-16;
    }
    check(halfway,"each flame of a layer moves halfway to its own");
    // Lava decals (the destroyed Namek): a row of one kind 9 pixels apart, each at its own place on the texture, the
    // camera moving them 6 pixels right (more than half their spacing: by place the nearest is a neighbour). Each
    // takes the one at its texture place and moves halfway to it.
    std::vector<Flame> decals_older,decals_newer;
    for(unsigned n=0;n<40;++n)decals_older.push_back({0x2BC0,20+n*9,200,30000,1,0,1+n*4});
    for(auto f=decals_older.rbegin();f!=decals_older.rend();++f) {auto g=*f;g.x+=6;decals_newer.push_back(g);}
    const auto decals=blendVif1(flames(decals_older,0x00400040u),flames(decals_newer,0x00400040u),0.5f);
    check(decals.has_value(),"decals blend");
    bool own=true;
    for(std::size_t f=0;f<decals_newer.size();++f)own=own && (word(*decals,f,0,4)&0xFFFF)==(decals_newer[f].x-3)*16;
    check(own,"each decal moves halfway to the one at its texture place");
    // What stands still in the world goes through the in-between camera. A row of one kind 30 pixels apart, the camera
    // moving it 40 pixels right, sent in the other order, with one more that came into view: nearness alone would pair
    // each with a neighbour (a lava fountain's segments); each moves back 20 pixels, the new one too.
    const std::size_t camera_words=2+48; // STCYCL, UNPACK V4-32 of 12 quadwords
    const auto seen=[&](float tx,const std::vector<std::uint32_t>& packets,float ty=0) {
        std::vector<std::uint32_t> l{0x01000101u,0x6C0C0000u};
        const float m[48]={1000,0,0,0, 0,1000,0,0, 300,200,0,1, tx,ty,3000000,0, 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1, 1000,0,0,0, 0,1000,0,0, 0,0,1000,0, 2048,2048,1000,1};
        for(const float v:m)l.push_back(bits(v));
        l.insert(l.end(),packets.begin(),packets.end());
        return l;
    };
    const auto at=[&](const std::vector<std::uint32_t>& l){return std::vector<std::uint32_t>(l.begin()+std::ptrdiff_t(camera_words),l.end());};
    std::vector<Flame> row_older,row_newer;
    for(unsigned n=0;n<10;++n)row_older.push_back({0x2BD0,200+n*30,200,30000,1});
    for(auto f=row_older.rbegin();f!=row_older.rend();++f)row_newer.push_back({0x2BD0,f->x+40,200,30000,2});
    row_newer.push_back({0x2BD0,210,200,30000,2});
    const auto row=blendVif1(seen(1000,flames(row_older,0x00400040u)),seen(5000,flames(row_newer,0x00400040u)),0.5f);
    check(row.has_value(),"a row in the world blends");
    bool still=true;
    for(std::size_t f=0;f<row_newer.size();++f)for(unsigned corner=0;corner<4;++corner) {
        const auto xy=word(at(*row),f,corner,4);
        still=still && (xy&0xFFFF)==(row_newer[f].x+(corner&1)*8-20)*16 && (xy>>16)==(200+(corner>>1)*8)*16;
    }
    check(still,"what stands still in the world goes through the in-between camera, also what came into view");
    // A backdrop of squares sharing corners, each in a block of its own; one more of them leaves those after it without
    // their partner (the blocks pair in order), and the whole backdrop still moves with the camera.
    const auto backdrop=[&](const std::vector<Flame>& squares) {
        std::vector<std::uint32_t> l;
        for(const auto& q:squares) {const auto one=flames({q},0x00400040u);l.insert(l.end(),one.begin(),one.end());}
        return l;
    };
    const auto sky=blendVif1(seen(1000,backdrop({{0x2BE0,600,100,30000,1},{0x2BE2,616,100,30000,1},{0x2BE3,624,100,30000,1}})),
                             seen(5000,backdrop({{0x2BE0,640,100,30000,1},{0x2BE1,648,100,30000,1},{0x2BE2,656,100,30000,1},{0x2BE3,664,100,30000,1}})),0.5f);
    check(sky.has_value(),"a backdrop blends");
    const auto sky_packets=at(*sky);const std::size_t square=backdrop({{0x2BE0,600,100,30000,1}}).size();
    bool whole=true;
    for(unsigned n=0;n<4;++n)for(unsigned corner=0;corner<4;++corner)whole=whole && (sky_packets[n*square+1+8+8+corner*6+4]&0xFFFF)==(640+n*8+(corner&1)*8-20)*16;
    check(whole,"a backdrop with one more polygon moves whole with the camera");
    // Its corners on the line the game cuts at (y 26 pixels above the frame, 1798) stay on it: moved with the camera the cut
    // came into the frame.
    const auto cut_sky=blendVif1(seen(1000,backdrop({{0x2BE0,600,1758,30000,1},{0x2BE1,608,1758,30000,1}}),1000),
                             seen(1000,backdrop({{0x2BE0,600,1798,30000,1},{0x2BE1,608,1798,30000,1}}),5000),0.5f);
    check(cut_sky.has_value(),"a backdrop cut above the frame blends");
    const auto cut_packets=at(*cut_sky);
    bool held=true;
    for(unsigned n=0;n<2;++n)for(unsigned corner=0;corner<4;++corner)held=held && cut_packets[n*square+1+8+8+corner*6+4]>>16==(corner>>1?1786u:1798u)*16;
    check(held,"a backdrop's corners on the clip line stay there, the others move with the camera");
    // The corner of the frame the game cuts to (x 1762.25, y 1798) joins nothing: a flash over the whole screen, near the
    // camera, has a corner there as the sky does. Joined, it went off the screen with the camera (a picture without the light).
    const auto corner_at=[&](std::vector<std::uint32_t>& l,unsigned n,unsigned corner)->std::uint32_t& {return l[n*square+1+8+8+corner*6+4];};
    auto lit=backdrop({{0x2BE0,1762,1798,30000,1},{0x2BE1,1770,1798,30000,1},{0x2BF0,1762,1798,300000,1}});
    corner_at(lit,0,0)=corner_at(lit,2,0)=28196u|1798u*16<<16;
    for(unsigned corner=1;corner<4;++corner)corner_at(lit,2,corner)+=(corner&1?100u*16:0u)|(corner>>1?100u*16<<16:0u);
    const auto flash=blendVif1(seen(1000,backdrop({{0x2BE0,1722,1798,30000,1},{0x2BE1,1730,1798,30000,1}})),seen(5000,lit),0.5f);
    check(flash.has_value(),"a flash beside the backdrop blends");
    auto flash_packets=at(*flash);
    bool stays=true;
    for(unsigned corner=0;corner<4;++corner)stays=stays && corner_at(flash_packets,2,corner)==corner_at(lit,2,corner);
    check(stays,"a flash sharing only the cut frame's corner with the backdrop does not move with it");
    check((corner_at(flash_packets,1,1)&0xFFFF)==(1778-20)*16,"the backdrop beside it still moves with the camera");
    // Art drawn on the screen (its texture in texels, one depth) is not in the world: a gauge grown by a pixel while the camera
    // moves the world half a pixel right and down goes halfway to its own old place, not with the camera. The same shape with S and T does.
    const auto gauge=[&](unsigned prim) {
        const auto out=blendVif1(seen(1000,flames({{0x2BF0,200,300,30000,1,0,0,0x80808080u,4,prim}},0x00400040u),60),
                                 seen(1060,flames({{0x2BF0,201,300,30000,1,0,0,0x80808080u,4,prim}},0x00400040u),120),0.5f);
        check(out.has_value(),"a gauge blends");
        return word(at(*out),0,0,4);
    };
    check(gauge(0x15C)==(200u*16+8)+(300u*16<<16),"the HUD does not move with the camera");
    check(gauge(0x5C)>>16<300*16,"what is projected from the world does");
}
}

// Mesh pieces (docs/plans/graphics/PER_PIECE_BLEND_PLAN.md) as a fighter's list sends them: optionally an MPG of
// one instruction pair, then a 34-quadword constant block at VU1 address 0 (two rigid transforms at (x, 0, 0)),
// MSCALF, a 5-quadword header and 10 quadwords of vertices of mesh `mesh`, MSCNT.
// `degrees`: the bones turned about z; `new_fighter`: a DIRECT block before the piece (another group of pieces).
struct PieceSpec {float x;unsigned mesh;std::uint32_t program=0;float degrees=0;bool new_fighter=false;};
constexpr std::size_t piece_words=1+136+1+1+20+1+40+1;
std::vector<std::uint32_t> piecesList(const std::vector<PieceSpec>& ps,bool empty_block_first=false) {
    std::vector<std::uint32_t> l{0x01000101u};
    auto constant=[&](float x,float degrees=0) {
        const float c=std::cos(degrees*3.14159265f/180),s=std::sin(degrees*3.14159265f/180);
        const float m[4][4]={{c,s,0,0},{-s,c,0,0},{0,0,1,0},{x,0,0,1}};
        l.push_back(0x6C220000u);
        for(unsigned q=0;q<34;++q)for(unsigned k=0;k<4;++k)l.push_back(bits(q<8?m[q%4][k]:2.0f));
    };
    if(empty_block_first)constant(0);
    for(const auto& p:ps) {
        if(p.new_fighter)l.insert(l.end(),{0x50000001u,0,0,0,0});
        if(p.program)l.insert(l.end(),{0x4A010000u,p.program,p.program});
        constant(p.x,p.degrees);
        l.push_back(0x15000000u);
        l.push_back(0x6C058000u);for(unsigned w=0;w<20;++w)l.push_back(0x1000u+w);
        l.push_back(0x6C0A8005u);for(unsigned w=0;w<40;++w)l.push_back(bits(float(p.mesh*100+w)));
        l.push_back(0x17000000u);
    }
    return l;
}
// The x of the first bone of the newer list's piece n (each piece_words long, plus `extra` words before each).
float pieceX(const std::vector<std::uint32_t>& l,std::size_t n,std::size_t extra=0) {return value(l[1+n*(piece_words+extra)+extra+1+12]);}
void pieceTests() {
    const auto walked=walkVif1(piecesList({{10,1},{100,2}},true));
    check(walked && walked->pieces.size()==2 && walked->pieces[0].count==3 && walked->pieces[0].signature!=walked->pieces[1].signature,
          "pieces found, a constant block without mesh data is none");
    // The game drew the two fighters in the other order: each piece pairs with its own (by codes alone the first
    // newer piece took the older first one, the other fighter's, and was blended between the two).
    std::size_t refused=9,blended=0;
    const auto swapped=blendVif1(piecesList({{10,1},{100,2}}),piecesList({{102,2},{12,1}}),0.5f,&blended,nullptr,vif1_pair_max_edits,&refused);
    check(swapped && pieceX(*swapped,0)==101.0f && pieceX(*swapped,1)==11.0f && refused==0,"pieces drawn in the other order pair with their own");
    {
        // The overlay (what the in-between thread runs): only the changed blocks are copied, and its pieces in order are
        // the whole blended list, split at codes (each piece starts with a code word).
        const auto a=piecesList({{10,1},{100,2}}),b=piecesList({{102,2},{12,1}});
        const auto wa=walkVif1(a),wb=walkVif1(b);
        const auto pairing=wa && wb?pairVif1(*wa,*wb):std::nullopt;
        check(pairing.has_value(),"the pieces' lists pair");
        Vif1Overlay overlay;overlay.reset(b);
        blendVif1(overlay,*pairing,a,b,0.5f);
        // Every split lies at a block's code word or at a block's end (the next code).
        std::vector<std::size_t> edges;
        for(const auto* blocks:{&wb->unpacks,&wb->directs})for(const auto& u:*blocks) {edges.push_back(u.start-1);edges.push_back(u.start+u.words);}
        std::vector<std::uint32_t> joined;std::size_t pieces=0;bool at_edges=true;
        overlay.each([&](std::span<const std::uint32_t> s) {
            if(!joined.empty())at_edges=at_edges && std::find(edges.begin(),edges.end(),joined.size())!=edges.end();
            joined.insert(joined.end(),s.begin(),s.end());++pieces;
        });
        check(at_edges,"the overlay splits the list only at its blocks' edges");
        check(joined==*swapped && pieces>1,"the overlay's pieces join into the blended list");
        check(overlay.copiedWords()>0 && overlay.copiedWords()<b.size(),"only the changed blocks are copied");
        Vif1Overlay plain;plain.reset(b);
        blendVif1(plain,*pairing,a,b,1.0f);
        check(plain.copiedWords()==0,"at t = 1 nothing is copied");
    }
    // The VU1 program is part of a piece: the same mesh drawn by another program pairs with its own program's.
    const auto programs=blendVif1(piecesList({{10,1,7},{100,1,9}}),piecesList({{102,1,9},{12,1,7}}),0.5f);
    check(programs && pieceX(*programs,0,3)==101.0f && pieceX(*programs,1,3)==11.0f,"a piece pairs with the one of its program");
    // Equal pieces pair in list order.
    const auto equal=blendVif1(piecesList({{10,1},{100,1}}),piecesList({{12,1},{102,1}}),0.5f);
    check(equal && pieceX(*equal,0)==11.0f && pieceX(*equal,1)==101.0f,"equal pieces pair in order");
    // A piece whose mesh changed (a hand or face swapped on the same bones) pairs by place among the rest.
    const auto changed=blendVif1(piecesList({{10,1},{100,2}}),piecesList({{12,1},{104,3}}),0.5f);
    check(changed && pieceX(*changed,0)==11.0f && pieceX(*changed,1)==102.0f,"a changed mesh pairs by place among the unpaired");
    {
        // A fighter drawn a second time (an afterimage): its pieces have no partner and are aligned as one unit each, not
        // unpack by unpack; the first drawing still pairs and blends, the second stays the newer frame's.
        const auto once=piecesList({{10,1},{100,2}}),twice=piecesList({{12,1},{102,2},{50,5,0,0,true},{60,6}});
        const auto wa=walkVif1(once),wb=walkVif1(twice);
        const auto pairing=wa && wb?pairVif1(*wa,*wb):std::nullopt;
        check(pairing && pairing->pieces==2 && pairing->edits==6 && pairing->pairs.size()==wa->unpacks.size(),"a fighter drawn again is left unpaired whole");
        const auto again=blendVif1(once,twice,0.5f);
        const auto x=[&](std::size_t n){return value((*again)[wb->unpacks[wb->pieces[n].first].start+12]);};
        check(again && x(0)==11.0f && x(1)==101.0f && x(2)==50.0f && x(3)==60.0f,
              "the first drawing blends, the second stays the newer frame's");
    }
    // A fighter (two pieces) spinning round: one bone turns by 160 degrees. The whole fighter stays the newer frame's
    // (blending the other piece made a body of two poses); the other fighter, a group of its own, is blended.
    auto boneX=[](const std::vector<std::uint32_t>& l,std::size_t n){const auto w=walkVif1(l);return value(l[w->unpacks[w->pieces[n].first].start+12]);};
    const auto older_spin=piecesList({{10,1},{20,2},{100,3,0,0,true}}),newer_spin=piecesList({{12,1},{22,2,0,160},{102,3,0,0,true}});
    const auto groups=walkVif1(newer_spin);
    check(groups && groups->pieces.size()==3 && groups->pieces[0].group==groups->pieces[1].group && groups->pieces[2].group!=groups->pieces[1].group,"pieces grouped by fighter");
    const auto spin=blendVif1(older_spin,newer_spin,0.5f);
    check(spin && boneX(*spin,0)==12.0f && boneX(*spin,1)==22.0f && boneX(*spin,2)==101.0f,"a fighter with a bone turned too far stays whole at the newer pose");
    const auto no_spin=blendVif1(older_spin,piecesList({{12,1},{22,2,0,40},{102,3,0,0,true}}),0.5f);
    check(no_spin && boneX(*no_spin,0)==11.0f && boneX(*no_spin,1)==21.0f && boneX(*no_spin,2)==101.0f,"a fighter turning within the limit is blended");
}

int main() {
    pieceTests();
    // The CPU fight's spare transfers after a list (an image upload's GIF tags, MSKPATH3) pair with nothing; a list does.
    check(vif1SpareTransfer(28) && vif1SpareTransfer(4) && !vif1SpareTransfer(694044),"small transfers past the other frame's last are spare");
    const auto older=list(1.0f,10.0f,0x00000005u,0x1111u),newer=list(3.0f,20.0f,0x00000007u,0x2222u);
    const auto unpacks=vif1Unpacks(newer);
    check(unpacks && unpacks->size()==2 && (*unpacks)[0].start==2 && (*unpacks)[0].words==8 && (*unpacks)[1].words==1,"unpacks found and sized");
    std::size_t blended=0;
    const auto mid=blendVif1(older,newer,0.5f,&blended);
    // Only matrices are blended (a bone or camera block): this small unpack is the newer frame's.
    check(mid.has_value() && blended==0 && value((*mid)[2])==3.0f && value((*mid)[6])==20.0f,"data outside matrices not blended");
    check((*mid)[3]==0x00000007u,"a word that is not a normal float is the newer one");
    check((*mid)[12]==0x2222u,"DIRECT data is the newer frame's");
    check((*mid)[4]==bits(1.0f) && (*mid)[17]==0x00020001u,"equal words and other formats unchanged");
    // Lists that differ in places: unpacks are aligned by their codes; the rest pairs and is blended.
    auto shorter=newer;shorter.resize(16);
    std::size_t unmatched=9;
    const auto without_last=blendVif1(older,shorter,0.5f,&blended,&unmatched);
    check(without_last && blended==0 && unmatched==0 && value((*without_last)[2])==3.0f,"a missing unpack leaves the others paired");
    auto resized=newer;resized[1]=0x6C010000u;resized.erase(resized.begin()+6,resized.begin()+10);
    const auto other_size=blendVif1(older,resized,0.5f,&blended,&unmatched);
    check(other_size && blended==0 && unmatched==1 && value((*other_size)[2])==3.0f,"an unpack of another code is the newer one");
    // An unpack inserted in front: the ones after it still pair.
    std::vector<std::uint32_t> inserted{0x6C010040u,bits(9.0f),bits(9.0f),bits(9.0f),bits(9.0f)};
    inserted.insert(inserted.end(),newer.begin(),newer.end());
    const auto with_insert=blendVif1(older,inserted,0.5f,&blended,&unmatched);
    check(with_insert && blended==0 && unmatched==1 && value((*with_insert)[1])==9.0f && value((*with_insert)[7])==3.0f,"an inserted unpack keeps the rest paired");
    // Alignment itself: a shortest edit script's equal elements.
    const std::vector<std::uint64_t> sa{1,2,3,4,5,6},sb{1,3,4,7,5,6,8};
    const auto aligned=alignSequences(sa,sb,16);
    check(aligned && aligned->size()==5 && (*aligned)[1]==std::pair<std::size_t,std::size_t>(2,1) && (*aligned)[3]==std::pair<std::size_t,std::size_t>(4,4),"sequences aligned");
    check(!alignSequences(sa,std::vector<std::uint64_t>{9,9,9,9,9,9},3),"too many edits refused");
    // STCYCL with WL > CL: the data covers CL of every WL elements.
    const std::vector<std::uint32_t> skipping{0x01000201u,0x6C040000u,1,2,3,4,5,6,7,8};
    const auto u=vif1Unpacks(skipping);
    check(u && u->size()==1 && (*u)[0].words==8,"WL > CL sizes the data by CL");
    check(!vif1Unpacks(std::vector<std::uint32_t>{0x6C020000u,1,2}),"data past the end is refused");
    // A block of `quadwords` constants (2.0) with a rigid transform at quadword `at`: turned by `degrees`
    // about z, at (x, 0, 0); the same block shifted by `shift` quadwords is other data in the same chunk.
    auto block=[&](unsigned quadwords,unsigned at,float degrees,float x,unsigned shift=0) {
        std::vector<std::uint32_t> l{0x01000101u,0x6C000000u|(quadwords<<16)};
        const float c=std::cos(degrees*3.14159265f/180),s=std::sin(degrees*3.14159265f/180);
        const float m[4][4]={{c,s,0,0},{-s,c,0,0},{0,0,1,0},{x,0,0,1}};
        for(unsigned q=0;q<quadwords;++q)for(unsigned k=0;k<4;++k) {
            const unsigned r=(q+shift)%quadwords;
            l.push_back(bits(r>=at && r<at+4?m[r-at][k]:2.0f+float(r)));
        }
        return l;
    };
    auto near=[](float a,float b){return std::abs(a-b)<1e-5f*std::max(1.0f,std::abs(b));};
    const std::size_t m0=2+5*4; // The matrix's first word (quadword 5).
    // A transform turning by 40 degrees: halfway it has turned by 20 with its axes' length kept (not shrunk
    // to cos 20); the position moves halfway. It is found wherever it stands in the block.
    std::size_t refused=9;
    const auto turned=blendVif1(block(20,5,0,10),block(20,5,40,20),0.5f,&blended,nullptr,1024,&refused);
    check(turned && refused==0 && blended==12,"a rigid transform blended");
    check(near(std::hypot(value((*turned)[m0]),value((*turned)[m0+1])),1.0f) && near(std::atan2(value((*turned)[m0+1]),value((*turned)[m0]))*180/3.14159265f,20.0f),"an axis turns halfway and keeps its length");
    check(near(value((*turned)[m0+12]),15.0f) && value((*turned)[m0+15])==1.0f && value((*turned)[2])==2.0f,"the position moves halfway, the rest is the newer frame's");
    // A fast turn (90 degrees in a frame) is blended halfway; a turn of more than 150 degrees or a jump of the
    // position is not (another bone, a cut).
    const auto fast=blendVif1(block(20,5,0,10),block(20,5,90,10),0.5f,&blended);
    check(fast && blended==12 && near(std::atan2(value((*fast)[m0+1]),value((*fast)[m0]))*180/3.14159265f,45.0f)
          && near(std::hypot(value((*fast)[m0]),value((*fast)[m0+1])),1.0f),"a fast turn blended halfway");
    const auto spun=blendVif1(block(20,5,0,10),block(20,5,160,10),0.5f,&blended);
    check(spun && blended==0 && *spun==block(20,5,160,10),"a turn past 150 degrees stays the newer frame's");
    const auto jumped=blendVif1(block(20,5,0,10),block(20,5,0,900),0.5f,&blended);
    check(jumped && blended==0 && *jumped==block(20,5,0,900),"a jump stays the newer frame's");
    {
        // A fight frame whose list gained 3,000 unpacks (a fighter's pieces drawn again, an effect) still pairs; 5,000 do not.
        std::vector<std::uint64_t> older(8000),more,most;
        for(std::size_t n=0;n<older.size();++n)older[n]=n%97;
        more=older;more.insert(more.begin()+4000,3000,1000);
        most=older;most.insert(most.begin()+4000,5000,1000);
        const auto paired=alignSequences(older,more,vif1_pair_max_edits);
        check(paired && paired->size()==older.size(),"lists 3,000 unpacks apart pair");
        check(!alignSequences(older,most,vif1_pair_max_edits),"lists 5,000 unpacks apart do not");
        // Insertions scattered through the list (a second drawing's own unpacks between the stage's): the older list is
        // contained in the newer one and pairs whole, in order, equal with equal.
        std::vector<std::uint64_t> scattered;
        for(std::size_t n=0;n<older.size();++n) {scattered.push_back(older[n]);if(n%4==0)scattered.push_back(2000+n%7);}
        const auto spread=alignSequences(older,scattered,vif1_pair_max_edits);
        bool equal_pairs=spread && spread->size()==older.size();
        for(std::size_t n=0;equal_pairs && n<spread->size();++n)
            equal_pairs=older[(*spread)[n].first]==scattered[(*spread)[n].second] && (n==0 || ((*spread)[n].first>(*spread)[n-1].first && (*spread)[n].second>(*spread)[n-1].second));
        check(equal_pairs,"a list contained in the other pairs whole, in order");
        check(!alignSequences(older,scattered,1000),"a list contained in the other still needs its edits within the limit");
    }
    // Data shifted in its chunk (here by 3 quadwords) is not searched for: it stays the newer frame's (a pairing
    // found by a shift could take another bone).
    const auto shifted=blendVif1(block(20,5,0,10),block(20,5,10,12,3),0.5f,&blended,nullptr,1024,&refused);
    check(shifted && blended==0 && *shifted==block(20,5,10,12,3),"shifted data stays the newer frame's");
    // A shadow map's camera (19 quadwords, the light's matrix twice at the end): both positions halfway, as the fighter's bones
    // and the matrix that lays the shadow on the ground; with another scale, or moved too far, it stays the newer frame's.
    const auto light=[](float x,float scale=5000) {
        std::vector<std::uint32_t> l{0x01000101u,0x6C130000u};
        for(unsigned w=0;w<44;++w)l.push_back(bits(x+float(w))); // Whatever was there.
        const float m[16]={0,scale,0,0, -455,-3000,0,0, -scale,0,0,0, x*scale,-4000000,-12582912,-750};
        for(unsigned copy=0;copy<2;++copy)for(const float v:m)l.push_back(bits(v));
        return l;
    };
    const auto shadow=blendVif1(light(300),light(310),0.5f,&blended);
    check(shadow && value((*shadow)[2+56])==305.0f*5000 && value((*shadow)[2+72])==305.0f*5000 && blended==6,"a shadow's camera moves halfway");
    check((*shadow)[2]==light(310)[2] && value((*shadow)[2+45])==5000.0f && value((*shadow)[2+59])==-750.0f,"the rest of its block is the newer frame's");
    // The matrix worked out anew each frame: its last bits may differ.
    auto rounded=light(300);for(const std::size_t w:{48u,52u,59u,64u,68u,75u})++rounded[2+w];
    const auto still=blendVif1(rounded,light(310),0.5f,&blended);
    check(still && value((*still)[2+56])==305.0f*5000 && value((*still)[2+72])==305.0f*5000 && (*still)[2+48]==light(310)[2+48] && blended==6,
          "a shadow's camera moves halfway when only the rounding of its matrix changed");
    const auto lit_anew=blendVif1(light(300,4000),light(310),0.5f),far_light=blendVif1(light(300),light(900),0.5f);
    check(lit_anew && *lit_anew==light(310) && far_light && *far_light==light(900),"another light, or one far away, stays the newer frame's");
    // Other data around a transform at the same place: the transform is blended, the rest is the newer frame's.
    auto unrelated=block(20,5,10,12);for(std::size_t w=2;w<unrelated.size();++w)if((w-2)/4<5 || (w-2)/4>8)unrelated[w]=bits(-7.0f-float(w));
    const auto other=blendVif1(block(20,5,0,10),unrelated,0.5f,&blended,nullptr,1024,&refused);
    check(other && blended==12 && near(value((*other)[m0+12]),11.0f) && (*other)[2]==unrelated[2],"a transform in other data blended alone");
    // A camera block (12 quadwords, the viewport in the last four the same): its first eight blended linearly.
    const auto camera=blendVif1(block(12,0,0,100),block(12,0,0,300),0.5f,&blended);
    check(camera && value((*camera)[2+12])==200.0f && value((*camera)[2+8*4])==2.0f+8,"a camera block blended linearly");
    // A copy of the camera's screen matrix elsewhere (an object's data) becomes the blended one too.
    auto with_copy=[&](float x) {
        auto l=block(12,0,0,x);const auto copy=std::vector<std::uint32_t>(l.begin()+2,l.begin()+2+16);
        l.push_back(0x6C060000u);for(unsigned q=0;q<6;++q)for(unsigned k=0;k<4;++k)l.push_back(q>=1 && q<5?copy[(q-1)*4+k]:bits(5.0f));
        return l;
    };
    const auto copied=blendVif1(with_copy(100),with_copy(300),0.5f,&blended);
    check(copied && value((*copied)[2+48+1+4+12])==200.0f && value((*copied)[2+48+1])==5.0f,"a camera's copy follows the blended camera");
    // Two cameras (words (base + w) x scale in their first eight quadwords) and an unpack holding a copy of the
    // first camera's second half, then of the second camera's first half: each copy follows its own camera.
    auto two_cameras=[&](float scale) {
        std::vector<std::uint32_t> l{0x01000101u};
        std::vector<std::uint32_t> halves[2][2];
        for(unsigned c=0;c<2;++c) {
            l.push_back(0x6C0C0000u);
            for(unsigned w=0;w<48;++w) {
                const std::uint32_t v=bits(w<32?(100.0f+200.0f*float(c)+float(w))*scale*float(c+1):2.0f);
                l.push_back(v);if(w<32)halves[c][w/16].push_back(v);
            }
        }
        l.push_back(0x6C0A0000u);
        for(unsigned w=0;w<4;++w)l.push_back(bits(5.0f));
        l.insert(l.end(),halves[0][1].begin(),halves[0][1].end());
        l.insert(l.end(),halves[1][0].begin(),halves[1][0].end());
        for(unsigned w=0;w<4;++w)l.push_back(bits(5.0f));
        return l;
    };
    const auto both=blendVif1(two_cameras(1.0f),two_cameras(3.0f),0.5f,&blended);
    const std::size_t copies_at=1+2*49+1+4;
    check(both && value((*both)[copies_at])==(100.0f+16)*2 && value((*both)[copies_at+16])==(300.0f)*4 && value((*both)[copies_at+32])==5.0f
          && value((*both)[copies_at-1])==5.0f && blended==2*32+2*16,"copies of two cameras' halves follow their cameras");
    // At t = 1 the result is the newer list exactly.
    const auto end=blendVif1(block(20,5,0,10),block(20,5,40,20),1.0f);
    check(end && *end==block(20,5,40,20),"exact at t = 1");
    // A camera block (12 quadwords) whose view axis turns by 90 degrees is a cut; a small turn is not.
    // (Its view axes are quadwords 4 to 6: a transform there turned by 90 degrees about z, or by 5.)
    check(cameraTurn(block(12,4,0,0),block(12,4,90,0))<0.01f && cameraTurn(block(12,4,0,0),block(12,4,5,0))>0.99f,"camera cuts found");
    // The same from the first camera block alone, before any pairing.
    const auto first_turn=[](const std::vector<std::uint32_t>& a,const std::vector<std::uint32_t>& b){return firstCameraTurn(*walkVif1(a),a,*walkVif1(b),b);};
    check(first_turn(block(12,4,0,0),block(12,4,90,0))<0.01f && first_turn(block(12,4,0,0),block(12,4,5,0))>0.99f
          && first_turn(block(20,4,0,0),block(20,4,90,0))==1.0f,"camera cuts found from the first camera block");
    gsPacketTests();
    std::cout<<"VIF1 blend tests passed\n";
    return 0;
}
