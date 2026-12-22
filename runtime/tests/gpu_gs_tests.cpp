// paraLLEl-GS backend on synthetic GIF packets (no game data): drawn pixels checked word by word.
#include "gs/gpu/gpu_gs_backend.h"
#include "gs/cpu/gs_command_sink.h"
#include "gs/gpu/hd_texture_pack.h"
#include "gs/gpu/pipeline_warmup.h"
#include "gs/textures/gs_texture_names.h"
#include "host/display_frame.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <stdexcept>
#include <vector>

namespace {
// A+D-only PACKED packet: one GIF tag, then one register write per qword.
std::vector<std::uint8_t> packet(std::span<const std::pair<std::uint64_t,std::uint64_t>> writes) {
    std::vector<std::uint8_t> bytes;
    auto q=[&](std::uint64_t lo,std::uint64_t hi){std::uint8_t b[16];std::memcpy(b,&lo,8);std::memcpy(b+8,&hi,8);bytes.insert(bytes.end(),b,b+16);};
    q(writes.size()|(1ULL<<15)|(1ULL<<60),0xE); // NLOOP, EOP, PACKED, NREG 1: A+D.
    for(const auto& [reg,value]:writes)q(value,reg);
    return bytes;
}
std::vector<std::uint8_t> packet(std::initializer_list<std::pair<std::uint64_t,std::uint64_t>> writes) {
    return packet(std::span<const std::pair<std::uint64_t,std::uint64_t>>(writes.begin(),writes.size()));
}

// The PSMCT32 word at (x, y) of a frame buffer at page 0, 64 pixels wide.
std::uint32_t pixel(std::span<const std::uint32_t> vram,unsigned x,unsigned y) {return vram[GsCommandSink::ct32Word(0,1,x,y)];}
}

// HD texture packs (hd_texture_pack.h): names as PCSX2 reads them and the DDS files the pack loads.
void hdTexturePackFiles() {
    auto require=[](bool ok,const char* what){if(!ok)throw std::runtime_error(std::string("HD texture pack: ")+what);};
    const auto with=HdTexturePack::key("1a-2B-00005a53"),without=HdTexturePack::key("3c-00001a54");
    require(with && with->texture==0x1a && with->palette==0x2b && with->has_palette && with->format==0x1a53,"three parts, bit 14 cleared");
    require(without && without->texture==0x3c && !without->has_palette && without->palette==0 && without->format==0x1a54,"a name without a palette part");
    require(!HdTexturePack::key("1a") && !HdTexturePack::key("1a-2b-3c-4d") && !HdTexturePack::key("1a--2b") && !HdTexturePack::key("1a-zz")
            && !HdTexturePack::key("1a-100000000") && !HdTexturePack::key("11112222333344445-1a"),"not a name: refused");
    auto dds=[](const char* fourcc,std::uint32_t dxgi,std::uint32_t width,std::uint32_t height,std::uint32_t mips,std::size_t data) {
        std::vector<std::uint8_t> file(std::strcmp(fourcc,"DX10")?128:148);
        std::memcpy(file.data(),"DDS ",4);
        std::memcpy(file.data()+12,&height,4);std::memcpy(file.data()+16,&width,4);std::memcpy(file.data()+28,&mips,4);
        std::memcpy(file.data()+84,fourcc,4);
        if(!std::strcmp(fourcc,"DX10"))std::memcpy(file.data()+128,&dxgi,4);
        for(std::size_t i=0;i<data;++i)file.push_back(std::uint8_t(i));
        return file;
    };
    // BC3 (DXGI 77), 8 x 8 with two levels: 4 blocks, then 1.
    const auto bc3=HdTexturePack::readDds(dds("DX10",77,8,8,2,5*16));
    require(bc3 && bc3->format==137 && bc3->levels.size()==2 && bc3->levels[0].size()==64 && bc3->levels[1].size()==16 && bc3->levels[1][0]==64,"BC3 levels");
    // A mip chain shorter than the header says keeps the levels present.
    require(HdTexturePack::readDds(dds("DX10",77,8,8,4,5*16))->levels.size()==2,"short mip chain");
    // DXT1 (BC1, 8 bytes a block) without the DX10 header.
    const auto bc1=HdTexturePack::readDds(dds("DXT1",0,8,8,1,32));
    require(bc1 && bc1->format==133 && bc1->levels[0].size()==32,"DXT1");
    require(!HdTexturePack::readDds(dds("DX10",28,8,8,1,256)),"an uncompressed format is refused");
    require(!HdTexturePack::readDds(std::vector<std::uint8_t>(16)),"not a DDS file");
}

// The pack's loader (hd_texture_pack.h, streaming): a file asked for is loaded on the loader's thread;
// until then a lookup says it is loading; a file that is not a DDS ends refused; a name not in the pack is none.
void hdTexturePackLoading(GpuGsBackend& gpu) {
    auto require=[](bool ok,const char* what){if(!ok)throw std::runtime_error(std::string("HD texture loading: ")+what);};
    const auto folder=std::filesystem::temp_directory_path()/"bt2-hd-pack-test";
    std::filesystem::remove_all(folder);std::filesystem::create_directories(folder/"replacements");
    std::vector<std::uint8_t> file(148);
    std::memcpy(file.data(),"DDS ",4);
    const std::uint32_t size=8,levels=1,dxgi=77;
    std::memcpy(file.data()+12,&size,4);std::memcpy(file.data()+16,&size,4);std::memcpy(file.data()+28,&levels,4);
    std::memcpy(file.data()+84,"DX10",4);std::memcpy(file.data()+128,&dxgi,4);
    file.resize(file.size()+4*16);
    std::ofstream(folder/"replacements"/"1a-2b-00005a53.dds",std::ios::binary).write(reinterpret_cast<const char*>(file.data()),std::streamsize(file.size()));
    std::ofstream(folder/"replacements"/"3c-00001a54.dds")<<"not a DDS file";
    // Two lit variants of texture 77, opaque red and opaque blue, 16 x 16 BC3.
    for(const auto& [palette,colour]:{std::pair<const char*,std::uint16_t>{"1",0xF800},{"2",0x001F}}) {
        std::vector<std::uint8_t> variant(file.begin(),file.begin()+148);
        const std::uint32_t side=16;std::memcpy(variant.data()+12,&side,4);std::memcpy(variant.data()+16,&side,4);
        for(int block=0;block<16;++block) {
            const std::uint8_t b[16]{255,255,0,0,0,0,0,0,std::uint8_t(colour),std::uint8_t(colour>>8),std::uint8_t(colour),std::uint8_t(colour>>8),0,0,0,0};
            variant.insert(variant.end(),b,b+16);
        }
        std::ofstream(folder/"replacements"/(std::string("77-")+palette+"-00001a53.dds"),std::ios::binary).write(reinterpret_cast<const char*>(variant.data()),std::streamsize(variant.size()));
    }
    GsTextureNames names;
    gpu.enableHdTextures(folder,64<<20,names);
    auto& pack=*gpu.hdTexturePack();
    const HdTexturePack::Key good{0x1a,0x2b,0x1a53,true},bad{0x3c,0,0x1a54,false},absent{0x99,0,0x1a54,false};
    const auto first=pack.find(good);
    require(first.image || first.loading,"a file asked for is loading or loaded");
    pack.find(bad);
    pack.waitLoaded();
    const auto later=pack.find(good);
    require(later.image && !later.loading && pack.loaded==1,"loaded by the loader");
    const auto refused=pack.find(bad);
    require(!refused.image && !refused.loading && pack.refused==1,"not a DDS file: refused");
    const auto none=pack.find(absent);
    require(!none.image && !none.loading,"a name not in the pack");
    // Lit variants: the colours are read by the loader first; then the nearer variant within the limit.
    const auto colours=[](float r,float g,float b){TextureColours c;for(unsigned cell=0;cell<TextureColours::cells;++cell)c.add(cell,r,g,b,1,1);c.finish();return c;};
    require(pack.closest(0x77,0x1a53,colours(240,10,0)).loading,"variants' colours read first");
    pack.waitLoaded();
    const auto reddish=pack.closest(0x77,0x1a53,colours(240,10,0));
    require(reddish.key && reddish.key->palette==1 && pack.variants_chosen==1,"the nearer variant");
    // Its colours are taken to the game's; one whose cells differ in a way no gain and offset give stays original.
    const auto green=pack.closest(0x77,0x1a53,colours(0,200,0));
    require(green.key && std::abs(green.fit.offset[1]-200)<1,"a variant in another lighting, recoloured");
    TextureColours halves;
    for(unsigned cell=0;cell<TextureColours::cells;++cell) {const float v=cell%2?255.0f:0.0f;halves.add(cell,v,v,v,1,1);}
    halves.finish();
    require(!pack.closest(0x77,0x1a53,halves).key && pack.variants_too_far==1,"none near enough");
    require(!pack.closest(0x78,0x1a53,colours(240,10,0)).key,"a texture without variants");
    // Files drawn in an earlier session are there at their first draw, a name the pack lacks stays in the list, and the
    // session's own files come first in it.
    const auto list=folder/"used.txt";
    std::ofstream(list)<<"99-00001a54"<<char(10)<<"not a name"<<char(10)<<"77-2-00001a53"<<char(10);
    std::vector<std::string> names_written;
    {
        GpuGsBackend other;other.initShared(gpu);GsTextureNames other_names;
        other.enableHdTextures(folder,64<<20,other_names);
        auto& next=*other.hdTexturePack();
        next.rememberUsed(list,64<<20);next.waitLoaded();
        const auto before=next.find({0x77,2,0x1a53,true});
        require(before.image && next.used_before==1 && next.late==0,"a file of an earlier session, loaded ahead");
        next.find(good);next.waitLoaded();require(next.find(good).image,"a file new in this session");
    }
    {std::ifstream in(list);std::string name;while(std::getline(in,name))names_written.push_back(name);}
    require(names_written==std::vector<std::string>{"1a-2b-00001a53","77-2-00001a53","99-00001a54"},"the list written anew");
    std::error_code error;std::filesystem::remove_all(folder,error);
}

// A second renderer on the device (the in-between pictures), its work on the async compute queue: it takes the
// main renderer's kept state (keepState, takeState), draws on it and scans out on the graphics queue the picture
// the main renderer scans out after the same draw; the main renderer does not see its drawing.
void secondRenderer(GpuGsBackend& gpu) {
    auto require=[](bool ok,const char* what){if(!ok)throw std::runtime_error(std::string("Second renderer: ")+what);};
    const auto frame=[](GpuGsBackend& r) {
        // The 64 x 32 frame at page 0, NTSC without interlace: DX 636, DY 25, MAGH 3 (four clocks a pixel), DW 255, DH 31.
        r.privileged(0,1u|(1u<<5)|(0xFFu<<8));r.privileged(1,(32u<<3)|(2u<<13));r.privileged(2,0);
        r.privileged(7,1u<<9);r.privileged(8,636u|(25u<<12)|(3u<<23)|(255ull<<32)|(31ull<<44));
        r.submit(); // Its drawing so far, as at a flip.
        return r.scanout(0);
    };
    gpu.flush();gpu.keepState(0);
    GpuGsBackend second;second.initShared(gpu);
    second.takeState(gpu,0);
    // A sprite in another colour at x 4..15, y 20..27, on both.
    const auto more=packet({{0x4C,0x0000000000010000ULL},{0x4E,0x0000000101000020ULL},{0x18,0},
        {0x40,0x001F0000003F0000ULL},{0x47,0x30000},{0x00,6},{0x01,0x0000000020C04080ULL},
        {0x05,0x0000000001400040ULL},{0x05,0x0000000001C00100ULL}});
    second.transfer(more);
    const auto drawn=second.readVram();
    require(pixel(drawn,8,8)==0x80402010u && pixel(drawn,40,16)==0x80208040u,"the kept state taken");
    require(pixel(drawn,8,24)==0x20C04080u,"its own drawing");
    require(pixel(gpu.readVram(),8,24)!=0x20C04080u,"the main renderer unchanged");
    gpu.transfer(more);
    const auto main_picture=frame(gpu),second_picture=frame(second);
    require(main_picture.width && main_picture.width==second_picture.width && main_picture.height==second_picture.height,"scanout sizes");
    require(main_picture.bgra==second_picture.bgra,"the same picture");
    require(std::count(main_picture.bgra.begin(),main_picture.bgra.end(),0xFF000000u)<std::ptrdiff_t(main_picture.bgra.size()),"a picture with the drawing");
}

// Native passes (gs/gpu/native/native_passes.h): the alpha fill leaves GS memory as the renderer's drawing does. Two
// renderers take the same kept state, one drawing everything and one with the pass, and draw the same sprites: two
// blended flat strips that write only the alpha byte of x 0..31, y 0..31.
void nativeAlphaFill(GpuGsBackend& gpu) {
    auto require=[](bool ok,const char* what){if(!ok)throw std::runtime_error(std::string("Native alpha fill: ")+what);};
    const auto passes=[](const char* value) {
#ifdef _WIN32
        _putenv_s("BT2_NATIVE_PASSES",value);
#else
        if(*value)setenv("BT2_NATIVE_PASSES",value,1);else unsetenv("BT2_NATIVE_PASSES"); // As _putenv_s: empty removes it.
#endif
    };
    gpu.flush();gpu.keepState(1);
    passes("none");GpuGsBackend emulated;emulated.initShared(gpu);
    passes("alpha-fill");GpuGsBackend native;native.initShared(gpu);
    passes("");
    const auto fill=packet({{0x4C,0x00FFFFFF00010000ULL},{0x4E,0x0000000101000020ULL},{0x18,0},
        {0x40,0x001F0000003F0000ULL},{0x47,0x30000},{0x42,0x44},{0x00,6|(1u<<6)},{0x01,0x0000000040FFFFFFULL},
        {0x05,0},{0x05,0x0000000002000100ULL},{0x05,0x0000000000000100ULL},{0x05,0x0000000002000200ULL}});
    std::vector<std::uint32_t> before;
    for(auto* r:{&emulated,&native}) {
        r->takeState(gpu,1);
        if(before.empty()) {const auto v=r->readVram();before.assign(v.begin(),v.end());}
        r->transfer(fill);
    }
    const auto e=emulated.readVram();
    const std::vector<std::uint32_t> expected(e.begin(),e.end());
    const auto n=native.readVram();
    require(native.nativePassSummary()=="Native passes: alpha-fill 1" && emulated.nativePassSummary().empty(),"the pass ran on its renderer only");
    require(pixel(expected,8,8)==((pixel(before,8,8)&0xFFFFFFu)|0x40000000u) && pixel(expected,40,8)==pixel(before,40,8),"the emulated fill");
    require(std::equal(expected.begin(),expected.end(),n.begin()),"the same GS memory");
}

// Native pass "ink-edges" (gs/gpu/native/ink_edges.cpp): at 1x it leaves GS memory as the renderer's drawing does.
// Material ids in the alpha byte of a PSMCT32 buffer (page 8: sprites and a slanted triangle), a palette with two
// colours (page 10), then the edge pass as BT2 draws it into a PSMCT16 buffer (page 12): a clear, the ids through the
// palette, red minus the same texel half a pixel up, green minus the texel to the right.
void nativeInkEdges(GpuGsBackend& gpu) {
    auto require=[](bool ok,const char* what){if(!ok)throw std::runtime_error(std::string("Native ink edges: ")+what);};
    const auto passes=[](const char* value) {
#ifdef _WIN32
        _putenv_s("BT2_NATIVE_PASSES",value);
#else
        if(*value)setenv("BT2_NATIVE_PASSES",value,1);else unsetenv("BT2_NATIVE_PASSES"); // As _putenv_s: empty removes it.
#endif
    };
    passes("none");GpuGsBackend emulated;emulated.initShared(gpu);
    passes("ink-edges");GpuGsBackend native;native.initShared(gpu);
    passes("");
    // Vertex (x, y) in pixels with the offset of 16 pixels; u, v in texels.
    const auto xy=[](double x,double y){return std::uint64_t((x+16)*16)|(std::uint64_t((y+16)*16)<<16);};
    const auto uv=[](unsigned u,unsigned v){return std::uint64_t(u*16)|(std::uint64_t(v*16)<<16);};
    const std::uint64_t common_frame=1ull<<16,ids_frame=8|common_frame|(0x00FFFFFFull<<32),palette_frame=10|common_frame;
    const auto edge_frame=[](std::uint64_t mask){return 12|(1ull<<16)|(2ull<<24)|(mask<<32);};
    const std::uint64_t tex0=256|(1ull<<14)|(0x1Bull<<20)|(6ull<<26)|(5ull<<30)|(1ull<<34)|(1ull<<35)|(320ull<<37)|(1ull<<61);
    const std::uint64_t subtract=2|(2u<<4)|(1u<<6)|(0x80ull<<32); // (0 - Cs) * FIX / 128 + Cd.
    // PRMODECONT AC: PRIM's attributes apply.
    const auto draw=packet({{0x1A,1},{0x4E,0x0000000101000020ULL},{0x18,0x100|(0x100ull<<32)},{0x40,0x001F0000003F0000ULL},{0x47,0x30000},
        // Ids 0x10 everywhere, 0x90 in a slanted triangle and a sprite.
        {0x4C,ids_frame},{0x00,6},{0x01,0x10000000},{0x05,xy(0,0)},{0x05,xy(64,32)},
        {0x00,3},{0x01,0x90000000},{0x05,xy(10,2)},{0x05,xy(50,6)},{0x05,xy(20,30)},
        {0x00,6},{0x05,xy(40,20)},{0x05,xy(48,32)},
        // The palette in CSM1 order: ids below 0x80 in rows 0 to 7, the others in rows 8 to 15.
        {0x4C,palette_frame},{0x01,0x80002828},{0x05,xy(0,0)},{0x05,xy(16,8)},{0x01,0x80006060},{0x05,xy(0,8)},{0x05,xy(16,16)},
        // The edge pass.
        {0x4C,edge_frame(0)},{0x00,6},{0x01,0},{0x05,xy(0,0)},{0x05,xy(64,32)},
        {0x06,tex0},{0x42,0x44},{0x4C,edge_frame(0xFF000000)},{0x00,0x156},{0x01,0x80808080},
        {0x03,uv(0,0)},{0x05,xy(0,0)},{0x03,uv(64,32)},{0x05,xy(64,32)},
        {0x42,subtract},{0x4C,edge_frame(0xFFFFFF00)},{0x03,uv(0,0)},{0x05,xy(0,-0.5)},{0x03,uv(64,32)},{0x05,xy(64,31.5)},
        {0x4C,edge_frame(0xFFFF00FF)},{0x03,uv(0,0)},{0x05,xy(-1,0)},{0x03,uv(64,32)},{0x05,xy(63,32)},
        {0x00,6},{0x4C,common_frame},{0x01,0},{0x05,xy(0,0)},{0x05,xy(1,1)}}); // Another kind of draw ends the pass.
    for(auto* r:{&emulated,&native})r->transfer(draw);
    const auto e=emulated.readVram();
    const std::vector<std::uint32_t> expected(e.begin(),e.end());
    const auto n=native.readVram();
    require(native.nativePassSummary()=="Native passes: ink-edges 1" && emulated.nativePassSummary().empty(),"the pass ran on its renderer only");
    // The edge buffer: green where the right-hand neighbour's id differs, red nowhere.
    bool green=false,red=false;
    for(std::size_t w=12*2048;w<13*2048;++w)for(const std::uint32_t h:{expected[w]&0xFFFFu,expected[w]>>16}) {green=green || ((h>>5)&31);red=red || (h&31);}
    require(green && !red,"the emulated edges");
    require(std::equal(expected.begin(),expected.end(),n.begin()),"the same GS memory");
}

// Native pass "glow" (gs/gpu/native/glow.cpp): with super-sampling, textured quads blended into the frame with a depth
// test draw as the renderer draws them, within one step of the texture filter; at 1x the renderer draws them. An 8 x 8
// texture (a ramp) is uploaded at block 0x100, the frame (page 0, 64 x 32) and the depth buffer (page 2) are filled,
// then a quad added to the frame and 300 layers of it alpha-blended (about a screen of area, so the pass takes them)
// cover x 8..40, y 4..28, half of it behind the depth buffer's value. The quad's depth rises from 200 to 240 across it,
// as a 3D surface's does: the renderer then shades it per sample, as the pass does (a flat quad alone in a render pass,
// equal depths and no perspective, the renderer takes as 2D art and shades once per pixel; the glow's runs sit among
// the scene's 3D, where it shades them per sample).
void nativeGlow(GpuGsBackend& gpu) {
    auto require=[](bool ok,const char* what){if(!ok)throw std::runtime_error(std::string("Native glow: ")+what);};
    const auto passes=[](const char* value) {
#ifdef _WIN32
        _putenv_s("BT2_NATIVE_PASSES",value);
#else
        if(*value)setenv("BT2_NATIVE_PASSES",value,1);else unsetenv("BT2_NATIVE_PASSES"); // As _putenv_s: empty removes it.
#endif
    };
    passes("none");GpuGsBackend emulated;emulated.initShared(gpu,16);
    passes("glow");GpuGsBackend native;native.initShared(gpu,16);GpuGsBackend single;single.initShared(gpu,1);
    passes("");
    // The texture: an IMAGE transfer of 8 x 8 PSMCT32 texels (16 quadwords).
    std::vector<std::uint8_t> upload=packet({{0x50,(0x100ull<<32)|(1ull<<48)},{0x51,0},{0x52,8|(8ull<<32)},{0x53,0}});
    const std::uint64_t image_tag[2]={16|(1ull<<15)|(2ull<<58),0};
    upload.insert(upload.end(),reinterpret_cast<const std::uint8_t*>(image_tag),reinterpret_cast<const std::uint8_t*>(image_tag)+16);
    for(std::uint32_t y=0;y<8;++y)for(std::uint32_t x=0;x<8;++x) {
        const std::uint32_t texel=(x*30)|((y*30)<<8)|(0x40u<<16)|(0x80u<<24);
        upload.insert(upload.end(),reinterpret_cast<const std::uint8_t*>(&texel),reinterpret_cast<const std::uint8_t*>(&texel)+4);
    }
    const auto xyz=[](unsigned x,unsigned y,std::uint64_t z){return std::uint64_t(x*16)|(std::uint64_t(y*16)<<16)|(z<<32);};
    const auto uv=[](unsigned u,unsigned v){return std::uint64_t(u*16)|(std::uint64_t(v*16)<<16);};
    const std::uint64_t zbuf=2|(1ull<<24); // Page 2, PSMZ24.
    std::vector<std::pair<std::uint64_t,std::uint64_t>> writes={{0x1A,1},{0x18,0},{0x40,0x001F0000003F0000ULL},{0x4C,0x0000000000010000ULL},
        // The frame a dark grey; the depth buffer 100 on the left half, 300 on the right (the quad's 200 to 240 passes on the left).
        {0x4E,zbuf},{0x47,(1u<<16)|(1u<<17)},{0x00,6},{0x01,0x80202020},{0x05,xyz(0,0,100)},{0x05,xyz(32,32,100)},
        {0x05,xyz(32,0,300)},{0x05,xyz(64,32,300)},
        // The quad: textured (FST), bilinear, MODULATE, (Cs - 0) x As / 128 + Cd with COLCLAMP, depth greater or equal.
        {0x4E,zbuf|(1ull<<32)},{0x47,(1u<<16)|(2u<<17)},{0x46,1},{0x42,0x48},
        {0x06,0x100|(1ull<<14)|(3ull<<26)|(3ull<<30)|(1ull<<34)},{0x14,0x60},
        {0x00,4|(1u<<4)|(1u<<6)|(1u<<8)},{0x01,0x80808080},
        {0x03,uv(0,0)},{0x05,xyz(8,4,200)},{0x03,uv(8,0)},{0x05,xyz(40,4,240)},
        {0x03,uv(0,8)},{0x05,xyz(8,28,200)},{0x03,uv(8,8)},{0x05,xyz(40,28,240)}};
    // The layers: (Cs - Cd) x As / 128 + Cd, As = 0x10 (the texture's 0x80 modulated by the colour's 0x10).
    writes.insert(writes.end(),{{0x42,0x44},{0x01,0x10808080}});
    for(int layer=0;layer<300;++layer)
        writes.insert(writes.end(),{{0x00,4|(1u<<4)|(1u<<6)|(1u<<8)},{0x03,uv(0,0)},{0x05,xyz(8,4,200)},{0x03,uv(8,0)},{0x05,xyz(40,4,240)},
                                    {0x03,uv(0,8)},{0x05,xyz(8,28,200)},{0x03,uv(8,8)},{0x05,xyz(40,28,240)}});
    writes.insert(writes.end(),{{0x00,6},{0x4E,zbuf|(1ull<<32)},{0x47,0x30000},{0x4C,0x0000000000010000ULL|(10ull)},{0x01,0},{0x05,xyz(0,0,0)},{0x05,xyz(1,1,0)}});
    const auto draw=packet(writes);
    for(auto* r:{&emulated,&native,&single}) {r->transfer(upload);r->transfer(draw);}
    const auto e=emulated.readVram();
    const std::vector<std::uint32_t> expected(e.begin(),e.end());
    const auto n=native.readVram();
    require(native.nativePassSummary()=="Native passes: glow 1" && emulated.nativePassSummary().empty(),"the pass ran with super-sampling only where asked");
    single.readVram();
    require(single.nativePassSummary().empty(),"not at 1x");
    // The frame's resolved pixels: the glow on the left half only, and the same within a few levels.
    unsigned largest=0;
    for(unsigned y=0;y<32;++y)for(unsigned x=0;x<64;++x) {
        const std::uint32_t a=pixel(expected,x,y),b=pixel(n,x,y);
        for(int c=0;c<24;c+=8)largest=std::max<unsigned>(largest,unsigned(std::abs(int((a>>c)&255)-int((b>>c)&255))));
    }
    require(pixel(expected,20,16)!=0x80202020u && (pixel(expected,36,16)&0xFFFFFFu)==0x202020u,"the emulated glow and its depth test");
    // The GS filters with weights in sixteenths, the GPU's sampler finer: one step of the texture's steepest ramp (210 a
    // texel, where it repeats) is about 13 levels.
    require(largest<=16,"the same picture within one filter step");
    // Smoke: 240 layers of the quad facing the camera (its depth 2,000 to 2,004), (Cs - Cd) x As / 128 + Cd, over a scene far
    // behind it on the left half and just behind it (1,995) on the right: drawn on the left, faded out on the right, where
    // the renderer draws it whole.
    auto smoke=std::vector<std::pair<std::uint64_t,std::uint64_t>>(writes.begin(),writes.begin()+4);
    smoke.insert(smoke.end(),{{0x4E,zbuf},{0x47,(1u<<16)|(1u<<17)},{0x00,6},{0x01,0x80202020},{0x05,xyz(0,0,100)},{0x05,xyz(32,32,100)},
        {0x05,xyz(32,0,1995)},{0x05,xyz(64,32,1995)},{0x4E,zbuf|(1ull<<32)},{0x47,(1u<<16)|(2u<<17)},{0x46,1},{0x42,0x44},
        {0x06,0x100|(1ull<<14)|(3ull<<26)|(3ull<<30)|(1ull<<34)},{0x14,0x60},{0x01,0x10808080}});
    for(int layer=0;layer<240;++layer)
        smoke.insert(smoke.end(),{{0x00,4|(1u<<4)|(1u<<6)|(1u<<8)},{0x03,uv(0,0)},{0x05,xyz(8,4,2000)},{0x03,uv(8,0)},{0x05,xyz(56,4,2004)},
                                  {0x03,uv(0,8)},{0x05,xyz(8,28,2000)},{0x03,uv(8,8)},{0x05,xyz(56,28,2004)}});
    smoke.insert(smoke.end(),writes.end()-7,writes.end());
    const auto puffs=packet(smoke);
    for(auto* r:{&emulated,&native})r->transfer(puffs);
    const auto whole_view=emulated.readVram();
    const std::vector<std::uint32_t> whole(whole_view.begin(),whole_view.end());
    const auto soft=native.readVram();
    require(native.nativePassSummary()=="Native passes: glow 2","smoke is drawn by the pass");
    const auto off=[](std::uint32_t a,std::uint32_t b){unsigned most=0;for(int k=0;k<24;k+=8)most=std::max<unsigned>(most,unsigned(std::abs(int((a>>k)&255)-int((b>>k)&255))));return most;};
    require(off(pixel(whole,20,16),0x202020u)>30 && off(pixel(whole,44,16),0x202020u)>30,"the renderer draws the smoke whole");
    require(off(pixel(soft,20,16),0x202020u)>30,"smoke far before the scene is drawn");
    require(off(pixel(soft,44,16),0x202020u)<=4,"smoke fades out where it meets the scene");
}

// The fighters (native pass "fighters", a compute rasterizer): a textured quad drawn as a fighter's piece is, its opaque
// base (FIX 0x80, depth greater or equal, depth written) then its cel shading subtracted (DECAL, (0 - Cs) x FIX / 128
// + Cd, the alpha kept), over a frame whose depth is 100 on the left and 300 on the right, so the piece shows on the
// left only. The same depth buffer as the renderer's, and the frame within one texture step (the pass shades once per
// pixel, the renderer per sample), at 16x and 1x.
void nativeFighters(GpuGsBackend& gpu) {
    auto require=[](bool ok,const std::string& what){if(!ok)throw std::runtime_error("Native fighters: "+what);};
    const auto passes=[](const char* value) {
#ifdef _WIN32
        _putenv_s("BT2_NATIVE_PASSES",value);
#else
        if(*value)setenv("BT2_NATIVE_PASSES",value,1);else unsetenv("BT2_NATIVE_PASSES"); // As _putenv_s: empty removes it.
#endif
    };
    std::vector<std::uint8_t> upload=packet({{0x50,(0x100ull<<32)|(1ull<<48)},{0x51,0},{0x52,8|(8ull<<32)},{0x53,0}});
    const std::uint64_t image_tag[2]={16|(1ull<<15)|(2ull<<58),0};
    upload.insert(upload.end(),reinterpret_cast<const std::uint8_t*>(image_tag),reinterpret_cast<const std::uint8_t*>(image_tag)+16);
    for(std::uint32_t y=0;y<8;++y)for(std::uint32_t x=0;x<8;++x) {
        const std::uint32_t texel=(x*30)|((y*30)<<8)|(0x40u<<16)|(0x80u<<24);
        upload.insert(upload.end(),reinterpret_cast<const std::uint8_t*>(&texel),reinterpret_cast<const std::uint8_t*>(&texel)+4);
    }
    const auto xyz=[](unsigned x,unsigned y,std::uint64_t z){return std::uint64_t(x*16)|(std::uint64_t(y*16)<<16)|(z<<32);};
    const auto uv=[](unsigned u,unsigned v){return std::uint64_t(u*16)|(std::uint64_t(v*16)<<16);};
    const std::uint64_t zbuf=2|(1ull<<24); // Page 2, PSMZ24.
    const auto quad=[&](std::vector<std::pair<std::uint64_t,std::uint64_t>>& w) {
        w.insert(w.end(),{{0x00,4|(1u<<4)|(1u<<6)|(1u<<8)},{0x01,0x80808080},
            {0x03,uv(0,0)},{0x05,xyz(8,4,200)},{0x03,uv(8,0)},{0x05,xyz(40,6,240)},
            {0x03,uv(0,8)},{0x05,xyz(6,28,200)},{0x03,uv(8,8)},{0x05,xyz(42,27,240)}});
    };
    std::vector<std::pair<std::uint64_t,std::uint64_t>> writes={{0x1A,1},{0x18,0},{0x40,0x001F0000003F0000ULL},{0x4C,0x0000000000010000ULL},
        {0x4E,zbuf},{0x47,(1u<<16)|(1u<<17)},{0x00,6},{0x01,0x80202020},{0x05,xyz(0,0,100)},{0x05,xyz(32,32,100)},
        {0x05,xyz(32,0,300)},{0x05,xyz(64,32,300)},
        // The base: MODULATE, nearest, (Cs - Cd) x FIX / 128 + Cd with FIX 0x80, depth greater or equal and written.
        {0x47,(1u<<16)|(2u<<17)},{0x46,1},{0x42,0x64|(0x80ull<<32)},
        {0x06,0x100|(1ull<<14)|(3ull<<26)|(3ull<<30)|(1ull<<34)},{0x14,0}};
    quad(writes);
    // The cel shading: DECAL, (0 - Cs) x FIX / 128 + Cd with FIX 0x40, the frame's alpha masked.
    writes.insert(writes.end(),{{0x4C,0x0000000000010000ULL|(0xFF000000ull<<32)},{0x42,0x62|(0x40ull<<32)},
        {0x06,0x100|(1ull<<14)|(3ull<<26)|(3ull<<30)|(1ull<<34)|(1ull<<35)}});
    quad(writes);
    writes.insert(writes.end(),{{0x00,6},{0x4C,0x0000000000010000ULL},{0x4E,zbuf|(1ull<<32)},{0x47,0x30000},{0x42,0},{0x01,0},
                                {0x05,xyz(0,0,0)},{0x05,xyz(1,1,0)}});
    const auto draw=packet(writes);
    // A PSMZ24 word of the depth buffer (page 2): the PSMCT32 layout with the block index XORed by 0x18.
    const auto depth=[](std::span<const std::uint32_t> vram,unsigned x,unsigned y) {
        const unsigned bx=(x%64)/8,by=(y%32)/8;
        const unsigned block=((bx&1)|((by&1)<<1)|((bx&2)<<1)|((by&2)<<2)|((bx&4)<<2))^0x18u;
        const unsigned px=x%8,py=y%8;
        return vram[2u*2048u+block*64u+((px&1)|((py&1)<<1)|((px&6)<<1)|((py&6)<<3))]&0xFFFFFFu;
    };
    for(const unsigned rate:{16u,1u}) {
        passes("none");GpuGsBackend emulated;emulated.initShared(gpu,rate);
        passes("fighters");GpuGsBackend native;native.initShared(gpu,rate);
        passes("");
        for(auto* r:{&emulated,&native}) {r->transfer(upload);r->transfer(draw);}
        const auto e=emulated.readVram();
        const std::vector<std::uint32_t> expected(e.begin(),e.end());
        const auto n=native.readVram();
        const std::string at=" at "+std::to_string(rate)+"x";
        require(native.nativePassSummary().starts_with("Native passes: fighters"),"the pass ran"+at+": "+native.nativePassSummary());
        unsigned largest=0,depths=0;
        for(unsigned y=0;y<32;++y)for(unsigned x=0;x<64;++x) {
            const std::uint32_t a=pixel(expected,x,y),b=pixel(n,x,y);
            for(int c=0;c<32;c+=8)largest=std::max<unsigned>(largest,unsigned(std::abs(int((a>>c)&255)-int((b>>c)&255))));
            depths+=depth(expected,x,y)!=depth(n,x,y);
        }
        require(pixel(expected,20,16)!=0x80202020u && (pixel(expected,52,16)&0xFFFFFFu)==0x202020u,"the emulated piece and its depth test"+at);
        require(!depths,std::to_string(depths)+" depths differ"+at);
        // At 16x the pass's texels at each pixel's centre (or its passing samples'), the renderer's averaged over 16:
        // measured 8 levels at most where a texel's edge crosses a pixel (one step of the texture's ramp is 30).
        require(largest<=(rate==1?0u:10u),"the frame differs by "+std::to_string(largest)+" levels"+at);
    }
}

// Full-screen layers (native pass "screen-layers"): a 512 x 448 frame with triangles whose slanted edges leave pixels
// with samples of their own, then a full-screen sprite in 32 strips blended over it, (Cs - Cd) x As / 128 + Cd, as a
// fight's first frames draw it. GS memory the same as the renderer's at 16x and at 1x.
void nativeScreenLayers(GpuGsBackend& gpu) {
    auto require=[](bool ok,const std::string& what){if(!ok)throw std::runtime_error("Native screen layers: "+what);};
    const auto passes=[](const char* value) {
#ifdef _WIN32
        _putenv_s("BT2_NATIVE_PASSES",value);
#else
        if(*value)setenv("BT2_NATIVE_PASSES",value,1);else unsetenv("BT2_NATIVE_PASSES"); // As _putenv_s: empty removes it.
#endif
    };
    const auto xyz=[](unsigned x,unsigned y){return std::uint64_t(x*16)|(std::uint64_t(y*16)<<16);};
    std::vector<std::pair<std::uint64_t,std::uint64_t>> writes={{0x1A,1},{0x18,0},{0x40,0x01BF000001FF0000ULL},
        {0x4C,0x0000000000080000ULL},{0x4E,0x70|(1ull<<24)|(1ull<<32)},{0x47,0x30000},{0x45,0},
        // The background, then triangles with slanted edges.
        {0x00,6},{0x01,0x80302010},{0x05,xyz(0,0)},{0x05,xyz(512,448)},
        {0x00,3},{0x01,0x40C08020},{0x05,xyz(10,5)},{0x05,xyz(300,40)},{0x05,xyz(60,400)},
        {0x01,0x80FF40A0},{0x05,xyz(200,100)},{0x05,xyz(500,300)},{0x05,xyz(150,440)}};
    // The layer: (Cs - Cd) x As / 128 + Cd with As 0x50, in 16-pixel strips.
    writes.insert(writes.end(),{{0x42,0x44},{0x01,0x50604020}});
    for(unsigned x=0;x<512;x+=16)writes.insert(writes.end(),{{0x00,6|(1u<<6)},{0x05,xyz(x,0)},{0x05,xyz(x+16,448)}});
    writes.insert(writes.end(),{{0x00,3},{0x01,0},{0x05,xyz(0,0)},{0x05,xyz(1,0)},{0x05,xyz(0,1)}}); // Ends the render pass.
    const auto draw=packet(writes);
    for(const unsigned rate:{16u,1u}) {
        passes("none");GpuGsBackend emulated;emulated.initShared(gpu,rate);
        passes("screen-layers");GpuGsBackend native;native.initShared(gpu,rate);
        passes("");
        emulated.transfer(draw);native.transfer(draw);
        const auto e=emulated.readVram();
        const std::vector<std::uint32_t> expected(e.begin(),e.end());
        const auto n=native.readVram();
        require(native.nativePassSummary().starts_with("Native passes: screen-layers"),"the pass ran at "+std::to_string(rate)+"x: "+native.nativePassSummary());
        unsigned differ=0,first=0;
        for(unsigned i=0;i<expected.size();++i)if(expected[i]!=n[i]) {if(!differ)first=i;++differ;}
        require(!differ,std::to_string(differ)+" words differ at "+std::to_string(rate)+"x, the first at "+std::to_string(first)
                +": "+std::to_string(expected[first])+" against "+std::to_string(n[first]));
    }
}

// Draws `draw` on a renderer with the native pass `name` alone and on one without native passes: GS memory the same, and
// the pass run `runs` times on the first only.
void sameWithNativePass(GpuGsBackend& gpu,const char* name,unsigned rate,unsigned runs,std::span<const std::uint8_t> draw) {
    const auto passes=[](const char* value) {
#ifdef _WIN32
        _putenv_s("BT2_NATIVE_PASSES",value);
#else
        if(*value)setenv("BT2_NATIVE_PASSES",value,1);else unsetenv("BT2_NATIVE_PASSES"); // As _putenv_s: empty removes it.
#endif
    };
    const std::string what="Native "+std::string(name)+" at "+std::to_string(rate)+"x: ";
    passes("none");GpuGsBackend emulated;emulated.initShared(gpu,rate);
    passes(name);GpuGsBackend native;native.initShared(gpu,rate);
    passes("");
    emulated.transfer(draw);native.transfer(draw);
    const auto e=emulated.readVram();
    const std::vector<std::uint32_t> expected(e.begin(),e.end());
    const auto n=native.readVram();
    if(native.nativePassSummary()!="Native passes: "+std::string(name)+" "+std::to_string(runs))
        throw std::runtime_error(what+"expected "+std::to_string(runs)+" runs: "+native.nativePassSummary());
    unsigned differ=0,first=0,largest=0;
    for(unsigned i=0;i<expected.size();++i)if(expected[i]!=n[i]) {
        if(!differ)first=i;
        ++differ;
        for(int b=0;b<32;b+=8)largest=std::max<unsigned>(largest,unsigned(std::abs(int((expected[i]>>b)&255)-int((n[i]>>b)&255))));
    }
    if(differ)throw std::runtime_error(what+std::to_string(differ)+" words differ by up to "+std::to_string(largest)+", the first at "
        +std::to_string(first)+": "+std::to_string(expected[first])+" against "+std::to_string(n[first]));
}

// A 512 x 448 frame at page 0 and a buffer at block 0x2a00, `width` pixels wide, both with slanted edges, so pixels have
// samples of their own; the frame is the target afterwards.
std::vector<std::pair<std::uint64_t,std::uint64_t>> slantedBuffers(unsigned width) {
    const auto xyz=[](unsigned x,unsigned y){return std::uint64_t(x*16)|(std::uint64_t(y*16)<<16);};
    return {{0x1A,1},{0x18,0},{0x4E,0x70|(1ull<<24)|(1ull<<32)},{0x47,0x30000},{0x45,0},{0x46,1},
        {0x4C,0x150|(std::uint64_t(width/64)<<16)},{0x40,0x01BF000001FF0000ULL},
        {0x00,6},{0x01,0x60103050},{0x05,xyz(0,0)},{0x05,xyz(width,448)},
        {0x00,3|(1u<<3)},{0x01,0x20F08010},{0x05,xyz(5,3)},{0x01,0x90208070},{0x05,xyz(250,60)},{0x01,0x703010F0},{0x05,xyz(30,210)},
        {0x01,0x80FF40A0},{0x05,xyz(200,20)},{0x01,0x10104080},{0x05,xyz(240,250)},{0x01,0xF0A0F020},{0x05,xyz(90,170)},
        {0x4C,8ull<<16},
        {0x00,6},{0x01,0x80302010},{0x05,xyz(0,0)},{0x05,xyz(512,448)},
        {0x00,3},{0x01,0x40C08020},{0x05,xyz(10,5)},{0x05,xyz(300,40)},{0x05,xyz(60,400)},
        {0x01,0x80FF40A0},{0x05,xyz(200,100)},{0x05,xyz(500,300)},{0x05,xyz(150,440)}};
}

// Copies at scale 1 as BT2 draws them, in 32-pixel strips with texture coordinates at the texels' middles: a CT32 buffer's
// alpha into the frame's (its colours masked), then the frame's own alpha byte through a palette over its colours, added
// to them (native pass "screen-layers").
void nativeScreenCopies(GpuGsBackend& gpu) {
    const auto xyz=[](unsigned x,unsigned y){return std::uint64_t(x*16)|(std::uint64_t(y*16)<<16);};
    const auto uv=[](unsigned x,unsigned y){return std::uint64_t(x*16+8)|(std::uint64_t(y*16+8)<<16);};
    auto writes=slantedBuffers(512);
    // The palette at block 0x3e80.
    writes.insert(writes.end(),{{0x4C,0x1F4|(1ull<<16)},{0x00,6}});
    for(unsigned i=0;i<256;++i)writes.insert(writes.end(),{{0x01,(i*0x00010203u)^0x50000000u},{0x05,xyz(i%16,i/16)},{0x05,xyz(i%16+1,i/16+1)}});
    const auto strips=[&](std::uint64_t frame,std::uint64_t tex0,std::uint64_t alpha) {
        writes.insert(writes.end(),{{0x3F,0},{0x4C,frame},{0x06,tex0},{0x14,0},{0x08,0},{0x42,alpha},{0x01,0x80808080},{0x00,6|(1u<<4)|(1u<<6)|(1u<<8)}});
        for(unsigned x=0;x<512;x+=32)writes.insert(writes.end(),{{0x03,uv(x,0)},{0x05,xyz(x,0)},{0x03,uv(x+32,448)},{0x05,xyz(x+32,448)}});
    };
    const std::uint64_t size=(8ull<<14)|(9ull<<26)|(9ull<<30)|(1ull<<34)|(1ull<<35);
    strips((8ull<<16)|(0x00FFFFFFull<<32),0x2a00|size,0x44);
    strips(0x150|(8ull<<16),size|(0x1Bull<<20)|(0x3e80ull<<37)|(1ull<<61),0x48); // Cs x As / 128 + Cd.
    writes.insert(writes.end(),{{0x4C,8ull<<16},{0x00,3},{0x01,0},{0x05,xyz(0,0)},{0x05,xyz(1,0)},{0x05,xyz(0,1)}});
    const auto draw=packet(writes);
    for(const unsigned rate:{16u,4u,1u})sameWithNativePass(gpu,"screen-layers",rate,3,draw); // With the background.
}

// A blurred picture blended back over the frame as BT2 draws it (native pass "filtered-layers"), in both ways the renderer
// samples it: 256 x 256 to 512 x 448, less than twice as tall (its own samples through the phase table), and 256 x 224 to
// 512 x 448 and 128 x 128 to 512 x 448 (the resolved texels), held to the picture or to the whole texture.
void nativeFilteredLayers(GpuGsBackend& gpu) {
    const auto xyz=[](unsigned x,unsigned y){return std::uint64_t(x*16)|(std::uint64_t(y*16)<<16);};
    struct Case {unsigned width,height,strips;std::uint64_t clamp,alpha,mask,colour;bool backwards;};
    for(const auto& k:{Case{256,256,8,0x3FC003FC00AULL,0x68|(0x80ull<<32),0,0x80808080,false},
                       Case{256,256,8,0x3FC003FC00AULL,0x44,0,0x50808080,true},
                       Case{256,224,1,5,0x54|(0x40ull<<32),0xFF000000u,0x80808080,false},
                       Case{128,128,16,0x3FC003FC00AULL,0x44,0xFF000000u,0x80808080,false}}) {
        auto writes=slantedBuffers(256);
        writes.insert(writes.end(),{{0x3F,0},{0x4C,(8ull<<16)|(k.mask<<32)},{0x06,0x2a00|(4ull<<14)|(8ull<<26)|(8ull<<30)|(1ull<<34)},
            {0x14,0x60},{0x08,k.clamp},{0x42,k.alpha},{0x01,k.colour},{0x00,6|(1u<<4)|(1u<<6)|(1u<<8)}});
        for(unsigned i=0;i<k.strips;++i) {
            const unsigned x0=512*i/k.strips,x1=512*(i+1)/k.strips,u0=k.width*i/k.strips*16+8,u1=k.width*(i+1)/k.strips*16+8,v1=k.height*16+8;
            const std::pair<std::uint64_t,std::uint64_t> from[]={{0x03,u0|(8u<<16)},{0x05,xyz(x0,0)}},to[]={{0x03,u1|(std::uint64_t(v1)<<16)},{0x05,xyz(x1,448)}};
            writes.insert(writes.end(),std::begin(k.backwards?to:from),std::end(k.backwards?to:from));
            writes.insert(writes.end(),std::begin(k.backwards?from:to),std::end(k.backwards?from:to));
        }
        writes.insert(writes.end(),{{0x00,3},{0x01,0},{0x05,xyz(0,0)},{0x05,xyz(1,0)},{0x05,xyz(0,1)}});
        const auto draw=packet(writes);
        for(const unsigned rate:{16u,4u})sameWithNativePass(gpu,"filtered-layers",rate,1,draw);
    }
}

// The picture under water (native pass "underwater"): the frame (512 x 448) copied into a buffer half as tall by a
// bilinear sprite and drawn back by a triangle strip, as BT2 does on Namek, here without the game's wave or tint. The
// frame's rows alternate white and black: through the copy each pair of rows becomes grey (the renderer); the pass reads
// the frame's own samples, so the strip gives the rows back exactly. Not at 1x.
void nativeUnderwater(GpuGsBackend& gpu) {
    auto require=[](bool ok,const char* what){if(!ok)throw std::runtime_error(std::string("Native underwater: ")+what);};
    const auto passes=[](const char* value) {
#ifdef _WIN32
        _putenv_s("BT2_NATIVE_PASSES",value);
#else
        if(*value)setenv("BT2_NATIVE_PASSES",value,1);else unsetenv("BT2_NATIVE_PASSES"); // As _putenv_s: empty removes it.
#endif
    };
    passes("none");GpuGsBackend emulated;emulated.initShared(gpu,16);
    passes("underwater");GpuGsBackend native;native.initShared(gpu,16);GpuGsBackend single;single.initShared(gpu,1);
    passes("");
    const auto xy=[](unsigned x,unsigned y){return std::uint64_t(x*16)|(std::uint64_t(y*16)<<16);};
    const std::uint64_t frame=0|(8ull<<16),copy=0x150|(8ull<<16); // Page 0 and block 0x2a00, both 512 wide, PSMCT32.
    const std::uint64_t tex0_frame=0|(8ull<<14)|(9ull<<26)|(9ull<<30),tex0_copy=0x2a00|(8ull<<14)|(9ull<<26)|(9ull<<30);
    std::vector<std::pair<std::uint64_t,std::uint64_t>> writes={{0x1A,1},{0x18,0},{0x40,0x01BF000001FF0000ULL},{0x4C,frame},
        {0x4E,2|(1ull<<32)},{0x47,0x30000},{0x46,1},{0x00,6},{0x01,0x80000000},{0x05,xy(0,0)},{0x05,xy(512,448)},{0x01,0x80FFFFFF}};
    for(unsigned y=0;y<448;y+=2)writes.insert(writes.end(),{{0x05,xy(0,y)},{0x05,xy(512,y+1)}});
    // The copy: one bilinear sprite of the whole frame into 512 x 224, held to the frame (REGION_CLAMP to 512 and 448).
    writes.insert(writes.end(),{{0x4C,copy},{0x40,0x00DF000001FF0000ULL},{0x06,tex0_frame},{0x14,0x60},{0x08,0x7000080000aULL},
        {0x00,6|(1u<<4)|(1u<<8)},{0x01,0x80808080},{0x03,xy(0,0)},{0x05,xy(0,0)},{0x03,xy(512,448)},{0x05,xy(512,224)}});
    // Drawn back over the frame by one strip, the copy held to 512 and 224 as the game holds it.
    writes.insert(writes.end(),{{0x4C,frame},{0x40,0x01BF000001FF0000ULL},{0x06,tex0_copy},{0x08,0x3800080000aULL},
        {0x00,4|(1u<<4)|(1u<<8)},{0x01,0x80808080},{0x03,xy(0,0)},{0x05,xy(0,0)},{0x03,xy(512,0)},{0x05,xy(512,0)},
        {0x03,xy(0,224)},{0x05,xy(0,448)},{0x03,xy(512,224)},{0x05,xy(512,448)},
        {0x00,6},{0x4C,0x10|(1ull<<16)},{0x40,0x003F0000003F0000ULL},{0x01,0},{0x05,xy(0,0)},{0x05,xy(1,1)}});
    const auto draw=packet(writes);
    for(auto* r:{&emulated,&native,&single})r->transfer(draw);
    const auto e=emulated.readVram();
    const std::vector<std::uint32_t> expected(e.begin(),e.end());
    const auto n=native.readVram();
    require(native.nativePassSummary()=="Native passes: underwater 1" && emulated.nativePassSummary().empty(),"the pass ran with super-sampling only where asked");
    single.readVram();
    require(single.nativePassSummary().empty(),"not at 1x");
    const auto at=[](std::span<const std::uint32_t> vram,unsigned x,unsigned y){return vram[GsCommandSink::ct32Word(0,8,x,y)];};
    const std::uint32_t grey=at(expected,100,100)&0xFFu;
    require(grey>0x60 && grey<0xA0 && (at(expected,100,101)&0xFFu)>0x60,"the renderer's copy greys the rows");
    for(unsigned y=2;y<440;y+=37)for(unsigned x=3;x<512;x+=61) {
        const std::uint32_t want=(y%2?0x000000u:0xFFFFFFu)|0x80000000u;
        if(at(n,x,y)!=want)throw std::runtime_error("Native underwater: the frame's rows drawn back as they were");
    }
}

// Native pass "ink-band" (gs/gpu/native/ink_band.cpp), the outline "Fine": an edge buffer (PSMCT16, page 12) with a
// vertical edge two pixels wide at x 20 and 21, then the game's band as BT2 draws it into the frame's alpha (page 0): a
// flat clear and copies of the edge buffer 2, 0 and 1 pixels down through an alpha test. At 16x the pass writes the
// alpha per sample: full on the edge, none away from it, a soft side beside it, the colours kept. Not at 1x.
void nativeInkBand(GpuGsBackend& gpu) {
    auto require=[](bool ok,const char* what){if(!ok)throw std::runtime_error(std::string("Native ink band: ")+what);};
    const auto passes=[](const char* value) {
#ifdef _WIN32
        _putenv_s("BT2_NATIVE_PASSES",value);
#else
        if(*value)setenv("BT2_NATIVE_PASSES",value,1);else unsetenv("BT2_NATIVE_PASSES"); // As _putenv_s: empty removes it.
#endif
    };
    // With ink-edges, as in a run (the band follows the outline "Fine" only with it); the passes read once at the start.
    passes("ink-band,ink-edges");GpuGsBackend native;native.initShared(gpu,16);GpuGsBackend single;single.initShared(gpu,1);
    passes("");
    const auto xy=[](unsigned x,unsigned y){return std::uint64_t(x*16)|(std::uint64_t(y*16)<<16);};
    const std::uint64_t frame=1ull<<16,alpha_only=frame|(0x00FFFFFFull<<32),edges=12|(1ull<<16)|(2ull<<24);
    const std::uint64_t tex0=384|(1ull<<14)|(2ull<<20)|(6ull<<26)|(5ull<<30)|(1ull<<34)|(1ull<<35); // The edge buffer, CT16.
    std::vector<std::pair<std::uint64_t,std::uint64_t>> writes={{0x1A,1},{0x18,0},{0x40,0x001F0000003F0000ULL},
        {0x4E,2|(1ull<<32)},{0x47,0x30000},{0x00,6},
        {0x4C,frame},{0x01,0x80406080},{0x05,xy(0,0)},{0x05,xy(64,32)},
        {0x4C,edges},{0x01,0},{0x05,xy(0,0)},{0x05,xy(64,32)},{0x01,0x80FFFFFF},{0x05,xy(20,0)},{0x05,xy(22,32)},
        // The band: the clear, then the copies.
        {0x4C,alpha_only},{0x01,0},{0x05,xy(0,0)},{0x05,xy(64,32)},
        {0x06,tex0},{0x47,0x3000D},{0x00,0x116},{0x01,0x80808080}};
    for(const unsigned down:{2u,0u,1u})
        writes.insert(writes.end(),{{0x03,xy(0,down)},{0x05,xy(0,0)},{0x03,xy(64,32+down)},{0x05,xy(64,32)}});
    writes.insert(writes.end(),{{0x47,0x30000},{0x00,6},{0x4C,0x10|(1ull<<16)},{0x01,0},{0x05,xy(0,0)},{0x05,xy(1,1)}});
    const auto draw=packet(writes);
    for(auto* r:{&native,&single})r->transfer(draw);
    const auto n=native.readVram();
    require(native.nativePassSummary()=="Native passes: ink-band 1","the pass ran at 16x");
    single.readVram();
    require(single.nativePassSummary().empty(),"not at 1x");
    const auto alpha=[&](unsigned x){return pixel(n,x,10)>>24;};
    // On the edge's pixels the samples beside the side are softer (0xEF resolved); beside it one sample column of four.
    require(alpha(20)==alpha(21) && alpha(21)>=0xE0 && alpha(40)==0 && alpha(19)==alpha(22) && alpha(19)>0 && alpha(19)<0x40,
            "the band on the edge with a soft side");
    require((pixel(n,40,10)&0xFFFFFFu)==0x406080u && (pixel(n,21,10)&0xFFFFFFu)==0x406080u,"the colours kept");
}

// A 24-bit host-to-local upload (PSMCT24) as BT2 fades into a fight: 512 x 224 at block 0x1c00, 3 bytes a pixel. On the
// GS each pixel's colour goes into the low three bytes of its 32-bit word and the top byte is kept. paraLLEl-GS
// unpacks it on the GPU (vram_copy.comp); its 3-byte vector loads and stores came out striped on an RX 9070 XT
// (docs/plans/graphics/GPU_COMPATIBILITY.md).
void ct24Upload(GpuGsBackend& gpu) {
    constexpr unsigned base=0x1c00,width=512,height=224,bw=width/64;
    const auto image=[&](unsigned psm,std::span<const std::uint8_t> data) {
        // BITBLTBUF, TRXPOS, TRXREG, TRXDIR host to local; then the data in an IMAGE loop.
        auto bytes=packet({{0x50,(std::uint64_t(base)<<32)|(std::uint64_t(bw)<<48)|(std::uint64_t(psm)<<56)},{0x51,0},
                           {0x52,width|(std::uint64_t(height)<<32)},{0x53,0}});
        const std::uint64_t tag[2]={(data.size()/16)|(1ULL<<15)|(2ULL<<58),0};
        bytes.insert(bytes.end(),reinterpret_cast<const std::uint8_t*>(tag),reinterpret_cast<const std::uint8_t*>(tag)+16);
        bytes.insert(bytes.end(),data.begin(),data.end());
        gpu.transfer(bytes);
    };
    const auto colour=[](unsigned x,unsigned y) {std::uint32_t h=x*0x9E3779B1u^y*0x85EBCA77u;h^=h>>15;h*=0x2C1B3C6Du;return (h^(h>>12))&0xFFFFFFu;};
    // First every word with a top byte of its own (PSMCT32), then the 24-bit picture over them.
    std::vector<std::uint8_t> words(std::size_t(width)*height*4),packed(std::size_t(width)*height*3);
    for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x) {
        const std::uint32_t old=((x+y*7u)&0xFFu)<<24|0x00ABCDEFu,rgb=colour(x,y);
        std::memcpy(&words[(std::size_t(y)*width+x)*4],&old,4);
        std::memcpy(&packed[(std::size_t(y)*width+x)*3],&rgb,3);
    }
    image(0x00,words);
    image(0x01,packed);
    const auto vram=gpu.readVram();
    std::size_t wrong=0;
    std::string shown;
    for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x) {
        const std::uint32_t want=((x+y*7u)&0xFFu)<<24|colour(x,y),got=vram[GsCommandSink::ct32Word(base,bw,x,y)];
        if(got!=want && ++wrong<=4) {
            char line[96];std::snprintf(line,sizeof line,"\n  x %u, y %u: 0x%08x, not 0x%08x",x,y,got,want);shown+=line;
        }
    }
    if(wrong)throw std::runtime_error("24-bit upload: "+std::to_string(wrong)+" of "+std::to_string(width*height)+" words wrong:"+shown);
}

// A picture the game drew, laid over the scene by 3D triangles (paraLLEl-GS patch "projected picture"), as a fighter's
// shadow map on the ground: a slanted edge in a small buffer (page 12, PSMCT24 read point-sampled and clamped), drawn
// four times as large. At 16x the edge moves from row to row, from the buffer's samples; at 1x each texel is a 4 x 4 block.
void projectedPicture(GpuGsBackend& gpu) {
    auto require=[](bool ok,const char* what){if(!ok)throw std::runtime_error(std::string("Projected picture: ")+what);};
    GpuGsBackend sampled;sampled.initShared(gpu,16);GpuGsBackend single;single.initShared(gpu,1);
    const auto xy=[](unsigned x,unsigned y){return std::uint64_t(x*16)|(std::uint64_t(y*16)<<16);};
    const auto st=[](float s,float t){std::uint32_t a,b;std::memcpy(&a,&s,4);std::memcpy(&b,&t,4);return std::uint64_t(a)|(std::uint64_t(b)<<32);};
    const std::uint64_t one=0x3F800000ull<<32; // RGBAQ's Q: 1.
    const auto draw=packet({{0x1A,1},{0x18,0},{0x40,0x001F0000003F0000ULL},{0x4E,2|(1ull<<32)},{0x47,0x30000},{0x3B,0x8000008080ULL},
        // The buffer: black, then white left of a line from (8, 0) to (16, 32): a texel further right every four rows.
        {0x4C,12|(1ull<<16)},{0x00,6},{0x01,0},{0x05,xy(0,0)},{0x05,xy(64,32)},
        {0x00,4},{0x01,0x80FFFFFF},{0x05,xy(0,0)},{0x05,xy(8,0)},{0x05,xy(0,32)},{0x05,xy(16,32)},
        // The frame (page 0): black, then the buffer's first 16 x 8 texels over 64 x 32 pixels.
        {0x4C,1ull<<16},{0x00,6},{0x01,0},{0x05,xy(0,0)},{0x05,xy(64,32)},
        {0x06,384|(1ull<<14)|(1ull<<20)|(6ull<<26)|(5ull<<30)|(1ull<<34)},{0x14,0},{0x08,5},{0x3F,0},
        {0x00,4|(1u<<4)},{0x01,0x80808080|one},
        {0x02,st(0,0)},{0x05,xy(0,0)},{0x02,st(0.25f,0)},{0x05,xy(64,0)},{0x02,st(0,0.25f)},{0x05,xy(0,32)},{0x02,st(0.25f,0.25f)},{0x05,xy(64,32)}});
    const auto edge=[&](GpuGsBackend& r) { // Per row, the white in it (in pixels): where the edge lies.
        r.transfer(draw);
        const auto vram=r.readVram();std::vector<float> rows;
        for(unsigned y=0;y<32;++y) {float sum=0;for(unsigned x=0;x<64;++x)sum+=float(pixel(vram,x,y)&0xFFu)/255.0f;rows.push_back(sum);}
        return rows;
    };
    const auto fine=edge(sampled),coarse=edge(single);
    for(unsigned y=5;y<32;++y)if(std::abs(fine[y]-(33.0f+float(y)/4.0f))>0.8f)throw std::runtime_error("Projected picture: row "+std::to_string(y)+"'s edge at "+std::to_string(fine[y]));
    for(unsigned y=0;y<32;y+=4)for(unsigned k=1;k<4;++k)require(coarse[y+k]==coarse[y],"at 1x a texel is a block, as the GS draws it");
    // Two pictures that meet, as two fighters' shadows: each draws where its alpha is not 0 (black texels are transparent) and
    // no picture is yet (FBA marks it, the destination alpha test skips the marks). No seam along the first one's edge.
    const auto lay=[&](std::uint64_t left,std::uint64_t right) { // The buffer, white from one x to another (top; 8 more at the bottom).
        return packet({{0x4C,12|(1ull<<16)},{0x47,0x30000},{0x4A,0},{0x00,6},{0x01,0},{0x05,xy(0,0)},{0x05,xy(64,32)},
            {0x00,4},{0x01,0x80FFFFFF},{0x05,xy(unsigned(left),0)},{0x05,xy(unsigned(right),0)},{0x05,xy(unsigned(left?left+8:0),32)},{0x05,xy(unsigned(right<16?right+8:right),32)},
            {0x4C,1ull<<16},{0x47,0x3400F},{0x4A,1},{0x3B,0x8000008080ULL},{0x3F,0},{0x00,4|(1u<<4)},{0x01,0x80808080|one},
            {0x02,st(0,0)},{0x05,xy(0,0)},{0x02,st(0.25f,0)},{0x05,xy(64,0)},{0x02,st(0,0.25f)},{0x05,xy(0,32)},{0x02,st(0.25f,0.25f)},{0x05,xy(64,32)}});
    };
    for(GpuGsBackend* r:{&sampled,&single}) {
        r->transfer(packet({{0x4C,1ull<<16},{0x47,0x30000},{0x4A,0},{0x00,6},{0x01,0},{0x05,xy(0,0)},{0x05,xy(64,32)}}));
        r->transfer(lay(0,8));r->transfer(lay(0,32));
        const auto vram=r->readVram();unsigned darkest=255;
        for(unsigned y=0;y<32;++y)for(unsigned x=0;x<64;++x)darkest=std::min(darkest,pixel(vram,x,y)&0xFFu);
        r->transfer(packet({{0x4A,0},{0x47,0x30000}}));
        if(darkest<224)throw std::runtime_error("Projected picture: a seam of "+std::to_string(darkest)+" where two meet");
    }
}

int main() try {
    hdTexturePackFiles();
    GpuGsBackend gpu;
    try {gpu.init();}
    catch(const std::exception& e) {std::cout<<"skipped: "<<e.what()<<'\n';return 77;}
    // Flat sprite into a 64-pixel-wide PSMCT32 frame at page 0; depth writes masked.
    const auto sprite=packet({{0x4C,0x0000000000010000ULL},{0x4E,0x0000000101000020ULL},{0x18,0},
        {0x40,0x001F0000003F0000ULL},{0x47,0x30000},{0x00,6},{0x01,0x0000000080402010ULL},
        {0x05,0x0000000000400040ULL},{0x05,0x0000000001000100ULL}});
    gpu.transfer(sprite);
    {
        // Pixels (4,4) to (15,15) take the colour; the right and bottom edges and beyond do not.
        const auto vram=gpu.readVram();
        for(unsigned y=4;y<16;++y)for(unsigned x=4;x<16;++x)if(pixel(vram,x,y)!=0x80402010u)throw std::runtime_error("Sprite pixel missing");
        if(pixel(vram,16,8)==0x80402010u || pixel(vram,8,16)==0x80402010u || pixel(vram,3,3)==0x80402010u)throw std::runtime_error("Sprite drew past its edges");
    }
    {
        // A draw packet that reaches the renderer in pieces ending inside the packet (as the texture names'
        // lockstep sends it) draws as the whole packet does: a PACKED UV/RGBAQ/XYZ2 triangle strip (the layout
        // the renderer runs a whole loop at a time; no texture), 4 vertices.
        std::vector<std::uint8_t> strip;
        auto q=[&](std::uint64_t lo,std::uint64_t hi){std::uint8_t b[16];std::memcpy(b,&lo,8);std::memcpy(b+8,&hi,8);strip.insert(strip.end(),b,b+16);};
        q(4|(1ULL<<15)|(1ULL<<46)|(4ULL<<47)|(3ULL<<60),0x513); // NLOOP 4, EOP, PRE triangle strip, NREG 3: UV, RGBAQ, XYZ2.
        const std::uint64_t xy[4][2]={{0x200,0x80},{0x300,0x80},{0x200,0x180},{0x300,0x180}}; // 12.4: x 32..48, y 8..24.
        for(const auto& v:xy) {q(0,0);q(0x40ULL|(0x80ULL<<32),0x20ULL|(0x80ULL<<32));q(v[0]|(v[1]<<32),0);}
        // Each piece in its own buffer followed by poison (a vertex over the whole scissor area), so reading
        // past a piece's end draws pixels outside the square.
        for(std::size_t at=0;at<strip.size();at+=48) {
            const std::size_t size=std::min<std::size_t>(48,strip.size()-at);
            std::vector<std::uint8_t> piece(strip.begin()+std::ptrdiff_t(at),strip.begin()+std::ptrdiff_t(at+size));
            for(int k=0;k<8;++k) {const std::uint64_t poison[2]={0x0FF000000FF0ULL,0};piece.insert(piece.end(),reinterpret_cast<const std::uint8_t*>(poison),reinterpret_cast<const std::uint8_t*>(poison)+16);}
            gpu.transfer(std::span<const std::uint8_t>(piece).first(size));
        }
        // The square x 32..47, y 8..23 in R 0x40, G 0x80, B 0x20, A 0x80; nothing outside it.
        const auto vram=gpu.readVram();
        for(unsigned y=8;y<24;++y)for(unsigned x=32;x<48;++x)if(pixel(vram,x,y)!=0x80208040u)throw std::runtime_error("Strip pixel missing");
        if(pixel(vram,48,16) || pixel(vram,40,24) || pixel(vram,60,28))throw std::runtime_error("The strip drew outside its square (read past a piece)");
    }
    // The sink checks the packet's framing and passes it on; it draws nothing.
    GsCommandSink validator;validator.transfer(sprite);
    if(validator.transfers!=1)throw std::runtime_error("The sink lost the transfer");
    secondRenderer(gpu);
    nativeAlphaFill(gpu);
    nativeInkEdges(gpu);
    nativeGlow(gpu);
    nativeFighters(gpu);
    nativeScreenLayers(gpu);
    nativeScreenCopies(gpu);
    nativeFilteredLayers(gpu);
    nativeUnderwater(gpu);
    nativeInkBand(gpu);
    projectedPicture(gpu);
    ct24Upload(gpu);
    hdTexturePackLoading(gpu); // Last: the pack stays on the renderer.
    // The pipelines BT2 draws with were compiled when the renderer started, each found in this build (the list matches the
    // build's shaders; another card leaves out only the ones recorded for its subgroup sizes).
    const auto pipelines=pipeline_warmup::summary();
    unsigned ahead=0,listed=0;
    if(std::sscanf(pipelines.c_str(),"Pipelines: %u of %u listed",&ahead,&listed)!=2 || listed==0 || ahead==0)
        throw std::runtime_error("The listed pipelines were not compiled ahead: "+pipelines);
    std::cout<<"GPU GS draws the sprite and the strip as expected; a second renderer on the compute queue takes the kept state and scans out the same picture; the native alpha fill and ink edges leave the same GS memory and the glow the same picture; the underwater pass draws the frame back from its own samples; the ink band is written per sample at 16x; a 24-bit upload keeps each word's top byte; HD textures load on their thread\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
