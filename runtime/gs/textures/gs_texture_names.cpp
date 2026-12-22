#include "gs/textures/gs_texture_names.h"
#include "gs/cpu/gs_command_sink.h"
#include "gs/textures/palette_painter.h"
#define XXH_INLINE_ALL
#include "xxhash.h"
#include <algorithm>
#include <array>
#include <emmintrin.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

namespace {
constexpr unsigned psm_ct32=0x00,psm_ct24=0x01,psm_t8=0x13,psm_t4=0x14,psm_t8h=0x1B,psm_t4hl=0x24,psm_t4hh=0x2C;
constexpr std::size_t memory_words=1024*1024,max_blocks=16384;

// What naming needs of a texture format: block size, palette entries, whether its bits fill a
// 32-bit pixel (else it is hashed as read out), and the page geometry of its blocks.
struct Format {unsigned block_w,block_h,palette;bool full;unsigned page_w,page_h,blocks_w,blocks_h;};
std::optional<Format> format(unsigned psm) {
    switch(psm) {
    case psm_ct32:return Format{8,8,0,true,64,32,8,4};
    case psm_ct24:return Format{8,8,0,false,64,32,8,4};
    case psm_t8:return Format{16,16,256,true,128,64,8,4};
    case psm_t4:return Format{32,16,16,true,128,128,4,8};
    case psm_t8h:return Format{8,8,256,false,64,32,8,4};
    case psm_t4hl:case psm_t4hh:return Format{8,8,16,false,64,32,8,4};
    default:return std::nullopt;
    }
}
// A block's place in its page (public GS layout, as gs_command_sink.h places it): pages of 8 x 4 blocks
// for the 32-bit and 8-bit formats, 4 x 8 for 4-bit.
unsigned blockInPage(unsigned psm,unsigned bx,unsigned by) {
    if(psm==psm_t4)return (by&1)|((bx&1)<<1)|((by&2)<<1)|((bx&2)<<2)|((by&4)<<2);
    return (bx&1)|((by&1)<<1)|((bx&2)<<1)|((by&2)<<2)|((bx&4)<<2);
}
unsigned log2(unsigned v) {unsigned n=0;while(v>1){v>>=1;++n;}return n;}

// Each format's place within one page (word, byte or nibble), from the sink's own layout functions.
// An address is the start block's units, plus whole pages, plus this: the layouts are linear in them.
struct PageLayouts {
    std::array<std::uint16_t,32*64> ct32;std::array<std::uint16_t,64*128> t8;std::array<std::uint16_t,128*128> t4;
    PageLayouts() {
        for(unsigned y=0;y<32;++y)for(unsigned x=0;x<64;++x)ct32[y*64+x]=std::uint16_t(GsCommandSink::ct32Word(0,1,x,y));
        for(unsigned y=0;y<64;++y)for(unsigned x=0;x<128;++x)t8[y*128+x]=std::uint16_t(GsCommandSink::t8Byte(0,2,x,y));
        for(unsigned y=0;y<128;++y)for(unsigned x=0;x<128;++x)t4[y*128+x]=std::uint16_t(GsCommandSink::t4Nibble(0,2,x,y));
    }
};
const PageLayouts page_layouts; // Built at start: no initialization check on each pixel.
const PageLayouts& layouts() {return page_layouts;}
}

std::size_t GsTextureNames::ct32Word(unsigned bp,unsigned bw,unsigned x,unsigned y) {
    return (std::size_t(bp)*64+(std::size_t(y/32)*bw+x/64)*2048+layouts().ct32[(y%32)*64+x%64])%memory_words;
}
std::size_t GsTextureNames::t8Byte(unsigned bp,unsigned bw,unsigned x,unsigned y) {
    return (std::size_t(bp)*256+(std::size_t(y/64)*(bw/2)+x/128)*8192+layouts().t8[(y%64)*128+x%128])%(memory_words*4);
}
std::size_t GsTextureNames::t4Nibble(unsigned bp,unsigned bw,unsigned x,unsigned y) {
    return (std::size_t(bp)*512+(std::size_t(y/128)*(bw/2)+x/128)*16384+layouts().t4[(y%128)*128+x%128])%(memory_words*8);
}

namespace {
std::uint64_t mix(std::uint64_t h,std::uint64_t v) {h=(h^v)*0x9E3779B97F4A7C15ull;return h^(h>>29);}
}

// The shared table: a texture's hash and used palette range by its TEX0 fields, TEXA's part and its
// pages' content identities. Of a fixed size: a key has one of two places, and a new one takes the place used longer ago (a map
// emptied at its limit took 5 ms at once, in the middle of a fight; 2026-12-22).
struct GsTextureNames::SharedHashes {
    struct Key {
        std::uint64_t tex0,texa,content;
        bool operator==(const Key&) const=default;
    };
    struct KeyHash {std::size_t operator()(const Key& k) const {return std::size_t(mix(mix(k.tex0,k.texa),k.content));}};
    struct Value {std::uint64_t hash;unsigned lowest,highest;};
    struct Slot {Key key{};Value value{};std::uint32_t used=0;}; // used 0: empty.
    static constexpr std::size_t slots=1u<<17;
    std::mutex lock;
    const Value* find(const Key& key) {
        auto* at=&table[KeyHash{}(key)%(slots/2)*2];
        for(auto* s=at;s<at+2;++s)if(s->used && s->key==key) {s->used=tick();return &s->value;}
        return nullptr;
    }
    void keep(const Key& key,const Value& value) {
        auto* at=&table[KeyHash{}(key)%(slots/2)*2];
        auto* s=at[0].used && at[0].key==key?at:at[1].used && at[1].key==key?at+1:at[0].used<=at[1].used?at:at+1;
        *s={key,value,tick()};
    }
private:
    std::uint32_t tick() {if(!++now)now=1;return now;}
    std::vector<Slot> table=std::vector<Slot>(slots);
    std::uint32_t now=0;
};

void GsTextureNames::shareHashesWith(GsTextureNames& other) {
    if(!other.shared_)other.shared_=std::make_shared<SharedHashes>();
    shared_=other.shared_;
}

std::string GsTextureNames::Name::textUsed() const {
    Name used=*this;used.palette=palette_used;
    return used.text();
}

std::string GsTextureNames::Name::text() const {
    char buffer[64];
    if(has_palette)std::snprintf(buffer,sizeof(buffer),"%llx-%llx-%08x",static_cast<unsigned long long>(texture),static_cast<unsigned long long>(palette),format);
    else std::snprintf(buffer,sizeof(buffer),"%llx-%08x",static_cast<unsigned long long>(texture),format);
    return buffer;
}

GsTextureNames::~GsTextureNames() {
    if(!palette_truth)return;
    std::string refused;
    for(const auto& [why,n]:paint_refusals)refused+=(refused.empty()?"":", ")+why+' '+std::to_string(n);
    std::fprintf(stderr,"Palette check: %llu sprites painted (refused: %s); CLUT loads checked from uploaded palettes %llu, wrong %llu; from drawn palettes %llu, wrong %llu\n",
                 (unsigned long long)painted_sprites,refused.empty()?"none":refused.c_str(),(unsigned long long)palette_checks[0],
                 (unsigned long long)palette_checks[1],(unsigned long long)palette_checks[2],(unsigned long long)palette_checks[3]);
}

void GsTextureNames::reg(unsigned reg,std::uint64_t value) {
    if(reg>=regs_.size())return;
    if(reg==0x16 || reg==0x17) {
        // TEX2: PSM and the CLUT fields of TEX0 (CBP, CPSM, CSM, CSA, CLD).
        constexpr std::uint64_t mask=(std::uint64_t(63)<<20)|(~std::uint64_t(0)<<37);
        const unsigned tex0=reg-0x16+6;
        regs_[reg]=value;reg=tex0;value=(regs_[tex0]&~mask)|(value&mask);
    }
    regs_[reg]=value;
    if(reg==0x53) {startTransfer(value);return;}
    if(reg==0x06 || reg==0x07) {
        // CLD: 1 to 3 load the CLUT (2 and 3 also keep CBP), 4 and 5 load when CBP differs from the kept one.
        const unsigned cld=unsigned((value>>61)&7);const std::uint32_t cbp=std::uint32_t((value>>37)&0x3FFF);
        const bool load=(cld>=1 && cld<=3) || (cld==4 && cbp!=cbp_[0]) || (cld==5 && cbp!=cbp_[1]);
        if(cld==2 || cld==4)cbp_[0]=cbp;
        if(cld==3 || cld==5)cbp_[1]=cbp;
        if(load)loadClut(value);
        return;
    }
    if(reg==0x00)vertex_count_=0; // PRIM starts a new primitive.
    if(reg==0x04 || reg==0x05) {vertex(value);kick();}
}

void GsTextureNames::startTransfer(std::uint64_t dir) {
    writePending(); // An incomplete transfer: what arrived is in memory.
    transfer_=false;partial_=0;partial_bytes_=0;direct_=false;
    const unsigned direction=unsigned(dir&3);
    if(direction==2) {++local_copies;all_written_=++generation_;return;}
    if(direction!=0)return;
    const auto bitblt=regs_[0x50],pos=regs_[0x51],size=regs_[0x52];
    psm_=unsigned((bitblt>>56)&63);bp_=unsigned((bitblt>>32)&0x3FFF);bw_=unsigned((bitblt>>48)&63);
    x0_=unsigned((pos>>32)&0x7FF);y0_=unsigned((pos>>48)&0x7FF);w_=unsigned(size&0xFFF);h_=unsigned((size>>32)&0xFFF);x_=y_=0;
    const bool written=psm_==psm_ct32 || psm_==psm_ct24 || psm_==psm_t8 || psm_==psm_t4 || psm_==psm_t8h || psm_==psm_t4hl || psm_==psm_t4hh;
    if(!written || ((pos>>59)&3) || !w_ || !h_) {++unsupported_uploads;all_written_=++generation_;return;}
    transfer_=true;++generation_;++uploads;
    const unsigned bits=psm_==psm_ct32?32:psm_==psm_ct24?24:(psm_==psm_t8 || psm_==psm_t8h)?8:4;
    transfer_bytes_=(std::size_t(w_)*h_*bits+7)/8;
    upload_key_={bitblt,pos,size};
}

void GsTextureNames::finishUpload() {
    const auto hash=XXH3_64bits(pending_.data(),pending_.size());
    // The same upload as before into blocks nothing wrote since is not written again; a draw over one of them since
    // (a palette the game relit on the GPU) counts as a write: the upload then replaces what was drawn.
    if(const auto found=uploads_.find(upload_key_);found!=uploads_.end() && found->second.hash==hash && found->second.generation>=all_written_
       && std::all_of(found->second.blocks.begin(),found->second.blocks.end(),[&](std::uint16_t block){
              return block_written_[block]==found->second.generation && block_drawn_[block]<=found->second.generation;})) {
        ++repeated_uploads;uploaded_pixels+=std::uint64_t(w_)*h_;
        pending_.clear();transfer_=false;
        return;
    }
    written_blocks_.clear();
    writeBytes(pending_,hash);
    pending_.clear();
    std::sort(written_blocks_.begin(),written_blocks_.end());
    written_blocks_.erase(std::unique(written_blocks_.begin(),written_blocks_.end()),written_blocks_.end());
    uploads_[upload_key_]={hash,generation_,written_blocks_};
}

void GsTextureNames::writePending() {
    if(pending_.empty())return;
    direct_=true;
    writeBytes(pending_);
    pending_.clear();
}

void GsTextureNames::image(std::span<const std::uint8_t> data) {
    if(!transfer_)return;
    if(direct_) {writeBytes(data);return;}
    const std::size_t take=std::min(data.size(),transfer_bytes_-pending_.size());
    pending_.insert(pending_.end(),data.begin(),data.begin()+std::ptrdiff_t(take));
    if(pending_.size()==transfer_bytes_)finishUpload();
}

void GsTextureNames::writeBytes(std::span<const std::uint8_t> data,std::uint64_t data_hash) {
    ++generation_; // A hash taken between two pieces of a transfer is not kept past the next one.
    // The write's identity: its data and where it goes, from where the transfer has got to.
    std::uint64_t token=0;
    if(shared_) {
        if(!data_hash)data_hash=XXH3_64bits(data.data(),data.size());
        const std::uint64_t place[]{data_hash,psm_,bp_,bw_,x0_,y0_,w_,h_,x_,y_,partial_,partial_bytes_};
        token=XXH3_64bits(place,sizeof place);
    }
    const auto& tables=layouts();
    auto* const bytes=reinterpret_cast<std::uint8_t*>(memory_.data()); // GS memory is little-endian words.
    std::size_t at=0,last_page=~std::size_t(0),last_block=~std::size_t(0);
    const auto mark=[&](std::size_t word) {
        const std::size_t block=word/64;
        if(block==last_block)return;
        last_block=block;
        if(block_written_[block]!=generation_) {
            // An upload into a block of a palette page the game has drawn over since the block's last upload: the
            // end-of-frame copy will show this upload in the block, not what was drawn there (Frieza's dome: a relit
            // palette, then the sheen's palette uploaded over it for a second pass).
            late_blocks_[block]=clut_pages_[word/2048] && blockDrawn(unsigned(block));
            // The renderer has had everything before this upload (gs_command_sink.h hands data on before each change of
            // memory): a copy of the page taken now holds the palette as drawn. Once per page and transfer.
            if(late_blocks_[block] && on_late_upload && late_page_asked_!=generation_*512+word/2048) {
                late_page_asked_=generation_*512+word/2048;on_late_upload(unsigned(word/2048));
            }
            block_written_[block]=generation_;written_blocks_.push_back(std::uint16_t(block));
        }
        const std::size_t page=word/2048;
        if(page==last_page)return;
        last_page=page;
        if(page_written_[page]!=generation_) {
            page_written_[page]=generation_;
            if(shared_)page_content_[page]=mix(page_content_[page],token);
        }
    };
    // The next pixel of the stream; a pixel split between two pieces waits in partial_ (for 4-bit
    // formats partial_ holds the second pixel of a byte).
    const auto take=[&](std::uint32_t& value)->bool {
        switch(psm_) {
        case psm_ct32:case psm_ct24: {
            const unsigned need=psm_==psm_ct32?4:3;
            if(!partial_bytes_ && at+need<=data.size()) {value=0;std::memcpy(&value,data.data()+at,need);at+=need;return true;}
            while(partial_bytes_<need) {
                if(at==data.size())return false;
                partial_|=std::uint32_t(data[at++])<<(8*partial_bytes_++);
            }
            value=partial_;partial_=0;partial_bytes_=0;return true;
        }
        case psm_t8:case psm_t8h:
            if(at==data.size())return false;
            value=data[at++];return true;
        default: // Two pixels a byte, the low nibble first.
            if(partial_bytes_) {value=partial_;partial_bytes_=0;return true;}
            if(at==data.size())return false;
            value=data[at]&15u;partial_=data[at++]>>4;partial_bytes_=1;return true;
        }
    };
    while(transfer_) {
        // A row's place: its pages' start and its line of each page's layout (gs_command_sink.h's
        // functions, as ct32Word, t8Byte and t4Nibble above).
        const unsigned y=(y0_+y_)%2048;
        const std::size_t ct32_row=std::size_t(bp_)*64+std::size_t(y/32)*bw_*2048;const auto* ct32_line=&tables.ct32[(y%32)*64];
        const std::size_t t8_row=std::size_t(bp_)*256+std::size_t(y/64)*(bw_/2)*8192;const auto* t8_line=&tables.t8[(y%64)*128];
        const std::size_t t4_row=std::size_t(bp_)*512+std::size_t(y/128)*(bw_/2)*16384;const auto* t4_line=&tables.t4[(y%128)*128];
        if(psm_==psm_ct32 && !partial_bytes_) {
            // Whole 32-bit pixels (the films' pictures): written directly, each 8-pixel block column marked once.
            const unsigned count=unsigned(std::min<std::size_t>(w_-x_,(data.size()-at)/4));
            for(unsigned n=0;n<count;) {
                const unsigned x=(x0_+x_)%2048;
                const std::size_t at_word=(ct32_row+std::size_t(x/64)*2048+ct32_line[x%64])%memory_words;
                if(n==0 || x%8==0)mark(at_word);
                if(x%8==0 && count-n>=8) {
                    // A block's row of 8 pixels: words 0, 1, 4, 5, 8, 9, 12 and 13 from its first, in pairs.
                    for(unsigned k=0;k<4;++k)std::memcpy(&memory_[at_word+k*4],data.data()+at+k*8,8);
                    n+=8;x_+=8;at+=32;continue;
                }
                std::memcpy(&memory_[at_word],data.data()+at,4);
                ++n;++x_;at+=4;
            }
            uploaded_pixels+=count; // A pixel split between two pieces goes through the general path below.
        }
        for(;x_<w_;++x_) {
            std::uint32_t value;
            if(!take(value))return;
            const unsigned x=(x0_+x_)%2048;
            switch(psm_) {
            case psm_t8: {
                const std::size_t byte=(t8_row+std::size_t(x/128)*8192+t8_line[x%128])%(memory_words*4);
                bytes[byte]=std::uint8_t(value);mark(byte/4);
                break;
            }
            case psm_t4: {
                const std::size_t nibble=(t4_row+std::size_t(x/128)*16384+t4_line[x%128])%(memory_words*8);
                auto& byte=bytes[nibble/2];
                byte=std::uint8_t(nibble%2?(byte&0x0Fu)|(value<<4):(byte&0xF0u)|value);mark(nibble/8);
                break;
            }
            default: {
                const std::size_t at_word=(ct32_row+std::size_t(x/64)*2048+ct32_line[x%64])%memory_words;
                auto& word=memory_[at_word];
                switch(psm_) {
                case psm_ct32:word=value;break;
                case psm_ct24:word=(word&0xFF000000u)|(value&0xFFFFFFu);break;
                case psm_t8h:word=(word&0x00FFFFFFu)|(value<<24);break;
                case psm_t4hl:word=(word&0xF0FFFFFFu)|(value<<24);break;
                default:word=(word&0x0FFFFFFFu)|(value<<28);break; // T4HH
                }
                mark(at_word);
            }
            }
            ++uploaded_pixels;
        }
        x_=0;
        if(++y_==h_)transfer_=false;
    }
}

void GsTextureNames::vertex(std::uint64_t xyz) {
    const unsigned slot=vertex_count_++%3;
    vertices_[slot]=xyz;vertex_uv_[slot]=regs_[0x03];vertex_rgbaq_[slot]=regs_[0x01];vertex_in_run_[slot]=in_run_;
    const auto prim=(regs_[0x1A]&1)?regs_[0x00]:regs_[0x1B];
    const unsigned type=unsigned(regs_[0x00]&7),context=unsigned((prim>>9)&1);
    // Whether this vertex completes a primitive (vertices count from the last PRIM write), and how many
    // vertices it has: 1 for points, 2 for lines and sprites, 3 for triangles.
    const unsigned count=type==0?1u:(type==6 || type==1 || type==2)?2u:3u;
    const bool draws=type==0 || ((type==1 || type==6)?vertex_count_%2==0:type==3?vertex_count_%3==0:vertex_count_>=count);
    if(!draws || vertex_count_<count)return;
    const auto frame=regs_[0x4C+context];
    const unsigned fbp=unsigned(frame&0x1FF),fbw=unsigned((frame>>16)&63),fpsm=unsigned((frame>>24)&63);
    unsigned page_w=64,page_h;
    if(fpsm==0x00 || fpsm==0x01 || fpsm==0x30 || fpsm==0x31)page_h=32;
    else if(fpsm==0x02 || fpsm==0x0A || fpsm==0x32 || fpsm==0x3A)page_h=64;
    else return;
    const auto offset=regs_[0x18+context];
    const int ofx=int(offset&0xFFFF),ofy=int((offset>>32)&0xFFFF);
    int x0=INT32_MAX,y0=INT32_MAX,x1=INT32_MIN,y1=INT32_MIN;
    int fx0=INT32_MAX,fy0=INT32_MAX,fx1=INT32_MIN,fy1=INT32_MIN; // The same in 1/16 pixels.
    for(unsigned k=0;k<count;++k) {
        const auto v=vertices_[(vertex_count_-1-k)%3];
        const int fx=int(v&0xFFFF)-ofx,fy=int((v>>16)&0xFFFF)-ofy,x=fx>>4,y=fy>>4;
        x0=std::min(x0,x);y0=std::min(y0,y);x1=std::max(x1,x);y1=std::max(y1,y);
        fx0=std::min(fx0,fx);fy0=std::min(fy0,fy);fx1=std::max(fx1,fx);fy1=std::max(fy1,fy);
    }
    auto scissor=scissorOf(context);
    x0=std::max(x0,scissor[0]);x1=std::min(x1,scissor[1]);y0=std::max(y0,scissor[2]);y1=std::min(y1,scissor[3]);
    if(x0>x1 || y0>y1)return; // All outside the scissor: the GS draws none of it.
    if(x1<0 || y1<0)return;
    x0=std::max(x0,0);y0=std::max(y0,0);
    if(x1-x0>2048 || y1-y0>2048)return;
    // Whether it reaches a palette page: such a sprite may be painted here (palette_painter.h).
    bool watched=false;
    for(int py=y0/int(page_h);py<=y1/int(page_h) && !watched;++py)
        for(int px=x0/int(page_w);px<=x1/int(page_w) && !watched;++px)watched=clut_pages_[(fbp+unsigned(py)*std::max(fbw,1u)+unsigned(px))%512];
    last_refusal_=nullptr;
    if(watched && type==6 && paint(prim,context,offset,scissor))return;
    noteDraw(context,x0,y0,x1,y1);
    if(!watched)return;
    // The pixels it covers, for the blocks: from the first pixel centre at or after its left and top edges to the last
    // before its right and bottom ones (a 64-pixel sprite from 0 covers 0 to 63); a point its own pixel; within the scissor.
    int bx0=std::max((fx0+15)>>4,0),by0=std::max((fy0+15)>>4,0),bx1=((fx1+15)>>4)-1,by1=((fy1+15)>>4)-1;
    if(type==0) {bx0=bx1=fx0>>4;by0=by1=fy0>>4;}
    bx0=std::max(bx0,scissor[0]);bx1=std::min(bx1,scissor[1]);by0=std::max(by0,scissor[2]);by1=std::min(by1,scissor[3]);
    // 32-bit frames by blocks (8 x 8 pixels, the GS's block order in a 64 x 32 page); 16-bit ones whole pages.
    const bool by_blocks=page_h==32;
    // BT2_PALETTE_DRAW_LOG=<file> (diagnostics, docs/plans/graphics/HD_TEXTURES_PLAN.md): each primitive over a watched
    // palette page that is not painted, with the state it is drawn with: SCISSOR, PRIM, FRAME, TEST, ALPHA, FBA, TEX0,
    // TEX1, CLAMP, RGBAQ, TEXA and its vertices (1/16 pixels, without the offset).
    static std::FILE* const draw_log=[] {const char* p=std::getenv("BT2_PALETTE_DRAW_LOG");return p?std::fopen(p,"w"):nullptr;}();
    bool logged=false;
    ++generation_;
    for(int py=y0/int(page_h);py<=y1/int(page_h);++py)
        for(int px=x0/int(page_w);px<=x1/int(page_w);++px) {
            const unsigned page=(fbp+unsigned(py)*std::max(fbw,1u)+unsigned(px))%512;
            if(!clut_pages_[page])continue;
            markDrawn(page,bx0-px*int(page_w),by0-py*int(page_h),bx1-px*int(page_w),by1-py*int(page_h),by_blocks);
            if(draw_log && !logged) {
                logged=true;
                std::fprintf(draw_log,"draw [%s] scissor %llx page %u prim %llx frame %llx test %llx alpha %llx fba %llx tex0 %llx tex1 %llx clamp %llx rgbaq %llx texa %llx v",
                             type==6 && last_refusal_?last_refusal_:"-",(unsigned long long)regs_[0x40+context],page,(unsigned long long)prim,(unsigned long long)frame,(unsigned long long)regs_[0x47+context],(unsigned long long)regs_[0x42+context],
                             (unsigned long long)regs_[0x4A+context],(unsigned long long)regs_[0x06+context],(unsigned long long)regs_[0x14+context],
                             (unsigned long long)regs_[0x08+context],(unsigned long long)regs_[0x01],(unsigned long long)regs_[0x3B]);
                for(unsigned k=0;k<count;++k) {
                    const auto v=vertices_[(vertex_count_-count+k)%3];
                    std::fprintf(draw_log," %d,%d",int(v&0xFFFF)-ofx,int((v>>16)&0xFFFF)-ofy);
                }
                std::fputc('\n',draw_log);
            }
        }
}

void GsTextureNames::noteDraw(unsigned context,int x0,int y0,int x1,int y1) {
    // The pages of the frame (and of the Z buffer when Z is written) in the area: their content is the renderer's alone.
    const auto mark=[&](unsigned base_page,unsigned width,unsigned psm) {
        unsigned page_w=64,page_h;
        if(psm==0x00 || psm==0x01 || psm==0x30 || psm==0x31)page_h=32;
        else if(psm==0x02 || psm==0x0A || psm==0x32 || psm==0x3A)page_h=64;
        else return; // Not a frame format.
        // Stamped with the generation without moving it (that would name every texture again): a write after it moves it.
        for(int py=y0/int(page_h);py<=y1/int(page_h);++py)
            for(int px=x0/int(page_w);px<=x1/int(page_w);++px)
                page_any_drawn_[(base_page+unsigned(py)*std::max(width,1u)+unsigned(px))%512]=generation_;
    };
    const auto frame=regs_[0x4C+context],zbuf=regs_[0x4E + context];
    mark(unsigned(frame&0x1FF),unsigned((frame>>16)&63),unsigned((frame>>24)&63));
    if(!((zbuf>>32)&1))mark(unsigned(zbuf&0x1FF),unsigned((frame>>16)&63),unsigned(((zbuf>>24)&15)|0x30));
}

bool GsTextureNames::blockKnown(unsigned block) const {
    // A palette page follows its blocks; any other page as a whole (its draws are noted by page).
    const unsigned page=block/32;
    if(all_written_>block_written_[block])return false;
    if(clut_pages_[page])return !blockDrawn(block);
    return !page_any_drawn_[page] || page_any_drawn_[page]<page_written_[page];
}

bool GsTextureNames::paint(std::uint64_t prim,unsigned context,std::uint64_t offset,const std::array<int,4>& scissor) {
    const unsigned first=(vertex_count_-2)%3,second=(vertex_count_-1)%3;
    const char* refusal=palette_painter::refusal(regs_,prim,6);
    if(!refusal && (vertex_in_run_[first] || vertex_in_run_[second]))refusal="vertex run";
    const palette_painter::Vertex a{vertices_[first],vertex_rgbaq_[first],vertex_uv_[first]},b{vertices_[second],vertex_rgbaq_[second],vertex_uv_[second]};
    const auto area=palette_painter::spriteArea(a,b,offset,scissor);
    if(!area)return true; // No pixel: nothing drawn.
    const auto frame=regs_[0x4C+context];
    const unsigned fbp=unsigned(frame&0x1FF),fbw=std::max(unsigned((frame>>16)&63),1u);
    static constexpr std::uint8_t order[4][8]{{0,1,4,5,16,17,20,21},{2,3,6,7,18,19,22,23},{8,9,12,13,24,25,28,29},{10,11,14,15,26,27,30,31}};
    // Each page and block the sprite covers: (page, block in the page or -1 for the page as a whole, whether it covers all
    // of it).
    const auto covered=[&](auto&& each) {
        for(int py=area->y0/32;py<=area->y1/32;++py)
            for(int px=area->x0/64;px<=area->x1/64;++px) {
                const unsigned page=(fbp+unsigned(py)*fbw+unsigned(px))%512;
                const int lx0=std::max(area->x0-px*64,0),ly0=std::max(area->y0-py*32,0),lx1=std::min(area->x1-px*64,63),ly1=std::min(area->y1-py*32,31);
                each(page,-1,lx0==0 && ly0==0 && lx1==63 && ly1==31);
                for(int by=ly0/8;by<=ly1/8;++by)
                    for(int bx=lx0/8;bx<=lx1/8;++bx)each(page,int(order[by][bx]),lx0<=bx*8 && lx1>=bx*8+7 && ly0<=by*8 && ly1>=by*8+7);
            }
    };
    // What it draws over must be known here when the draw reads it (blending with it, or a write mask): a block with the
    // renderer's content keeps the copy's way.
    const bool reads=palette_painter::readsFrame(regs_,prim);
    if(!refusal && reads)covered([&](unsigned page,int block,bool) {
        if(!refusal && block>=0 && !blockKnown(page*32+unsigned(block)))refusal="frame drawn by the renderer";
    });
    if(!refusal && ((prim>>4)&1)) {
        // So must the texture it copies: every block of the area it reads (8 x 8 texels each in PSMCT32).
        const auto tex0=regs_[0x06+context];
        const unsigned tbp=unsigned(tex0&0x3FFF),tbw=unsigned((tex0>>14)&63);
        const auto t=palette_painter::textureArea(regs_,prim,a,b,*area);
        for(int v=t.y0;v<=t.y1+7 && !refusal;v+=8)
            for(int u=t.x0;u<=t.x1+7 && !refusal;u+=8)
                if(!blockKnown(unsigned(ct32Word(tbp,tbw,unsigned(std::min(u,t.x1)),unsigned(std::min(v,t.y1)))/64)%16384))
                    refusal="texture drawn by the renderer";
    }
    last_refusal_=refusal;
    if(refusal) {++paint_refusals[refusal];return false;}
    writePending();
    // What is known after it: what it covers whole without reading, and what was known before.
    // In the order `covered` visits them (each page, then its blocks), so the second visit reads them back in step.
    static thread_local std::vector<bool> known;
    known.clear();
    covered([&](unsigned page,int block,bool whole) {
        const bool before=block>=0?blockKnown(page*32+unsigned(block)):(clut_pages_[page] || blockKnown(page*32));
        known.push_back(before || (whole && !reads));
    });
    palette_painter::paintSprite(memory_,regs_,prim,a,b,*area);
    ++painted_sprites;
    // Painted and known is written: read from here at the CLUT load, as an upload is. The rest is the renderer's still.
    ++generation_;
    std::size_t visit=0;
    covered([&](unsigned page,int block,bool) {
        const bool is_known=known[visit++];
        if(block>=0) {
            // Every page's blocks, watched or not: an upload the paint covered is not repeated by sending it again (Namek's
            // clear over a palette page and the HUD's bars and digits; their names came from the clear, 2026-12-21).
            if(is_known) {block_written_[page*32+unsigned(block)]=block_painted_[page*32+unsigned(block)]=generation_;late_blocks_[page*32+unsigned(block)]=false;}
            else block_drawn_[page*32+unsigned(block)]=generation_;
            return;
        }
        if(clut_pages_[page] || is_known) {
            page_written_[page]=generation_;
            if(shared_)page_content_[page]=mix(page_content_[page],XXH3_64bits(memory_.data()+std::size_t(page)*2048,2048*4));
        }
        if(!clut_pages_[page] && !is_known)page_any_drawn_[page]=generation_;
    });
    return true;
}

void GsTextureNames::markDrawn(unsigned page,int x0,int y0,int x1,int y1,bool by_blocks) {
    static constexpr std::uint8_t order[4][8]{{0,1,4,5,16,17,20,21},{2,3,6,7,18,19,22,23},{8,9,12,13,24,25,28,29},{10,11,14,15,26,27,30,31}};
    if(!by_blocks) {for(unsigned b=0;b<32;++b)block_drawn_[page*32+b]=generation_;return;}
    x0=std::max(x0,0);y0=std::max(y0,0);x1=std::min(x1,63);y1=std::min(y1,31);
    if(x0>x1 || y0>y1)return;
    for(int by=y0/8;by<=y1/8;++by)
        for(int bx=x0/8;bx<=x1/8;++bx)block_drawn_[page*32+order[by][bx]]=generation_;
}

void GsTextureNames::vertexRun(std::span<const std::pair<unsigned,std::uint64_t>> last,std::span<const std::uint64_t> kicks) {
    for(const auto& [reg,value]:last)regs_[reg]=value; // None of them is read by vertex or kick.
    if(runReachesPalettes(kicks)) {in_run_=true;for(const auto xyz:kicks) {vertex(xyz);kick();}in_run_=false;return;}
    noteRun(kicks);
    // No page is marked: vertex only keeps the last vertices. Of the run's kicks only the first two can name the draw
    // (the registers are set before them; naming may write a pending upload, which moves the generation once, so the
    // second names it again; from the third on nothing has changed).
    for(const auto xyz:kicks)vertices_[vertex_count_++%3]=xyz;
    if(!kicks.empty())kick();
    if(kicks.size()>1)kick();
}

bool GsTextureNames::runReachesPalettes(std::span<const std::uint64_t> kicks) const {
    if(clut_pages_.none() || kicks.empty())return false;
    const auto prim=(regs_[0x1A]&1)?regs_[0x00]:regs_[0x1B];
    const unsigned context=unsigned((prim>>9)&1);
    const auto frame=regs_[0x4C+context];
    const unsigned fbp=unsigned(frame&0x1FF),fbw=unsigned((frame>>16)&63),fpsm=unsigned((frame>>24)&63);
    unsigned page_w=64,page_h;
    if(fpsm==0x00 || fpsm==0x01 || fpsm==0x30 || fpsm==0x31)page_h=32;
    else if(fpsm==0x02 || fpsm==0x0A || fpsm==0x32 || fpsm==0x3A)page_h=64;
    else return false; // vertex marks nothing in other formats.
    const auto offset=regs_[0x18+context];
    const int ofx=int(offset&0xFFFF),ofy=int((offset>>32)&0xFFFF);
    int x0=INT32_MAX,y0=INT32_MAX,x1=INT32_MIN,y1=INT32_MIN;
    const auto take=[&](std::uint64_t v) {
        const int x=(int(v&0xFFFF)-ofx)>>4,y=(int((v>>16)&0xFFFF)-ofy)>>4;
        x0=std::min(x0,x);y0=std::min(y0,y);x1=std::max(x1,x);y1=std::max(y1,y);
    };
    for(const auto v:kicks)take(v);
    for(const auto v:vertices_)take(v); // Earlier vertices a primitive of the run may take (all three: a superset).
    const auto scissor=scissorOf(context);
    x0=std::max(x0,scissor[0]);x1=std::min(x1,scissor[1]);y0=std::max(y0,scissor[2]);y1=std::min(y1,scissor[3]);
    if(x0>x1 || y0>y1)return false;
    if(x1<0 || y1<0)return false;
    x0=std::max(x0,0);y0=std::max(y0,0);
    if(x1-x0>2048 || y1-y0>2048)return true; // Left to vertex.
    for(int py=y0/int(page_h);py<=y1/int(page_h);++py)
        for(int px=x0/int(page_w);px<=x1/int(page_w);++px)
            if(clut_pages_[(fbp+unsigned(py)*std::max(fbw,1u)+unsigned(px))%512])return true;
    return false;
}

void GsTextureNames::noteRun(std::span<const std::uint64_t> kicks) {
    if(kicks.empty())return;
    const auto prim=(regs_[0x1A]&1)?regs_[0x00]:regs_[0x1B];
    const unsigned context=unsigned((prim>>9)&1);
    const auto offset=regs_[0x18+context];
    const int ofx=int(offset&0xFFFF),ofy=int((offset>>32)&0xFFFF);
    int x0=INT32_MAX,y0=INT32_MAX,x1=INT32_MIN,y1=INT32_MIN;
    const auto take=[&](std::uint64_t v) {
        const int x=(int(v&0xFFFF)-ofx)>>4,y=(int((v>>16)&0xFFFF)-ofy)>>4;
        x0=std::min(x0,x);y0=std::min(y0,y);x1=std::max(x1,x);y1=std::max(y1,y);
    };
    for(const auto v:kicks)take(v);
    for(const auto v:vertices_)take(v);
    const auto scissor=scissorOf(context);
    x0=std::max({x0,scissor[0],0});x1=std::min(x1,scissor[1]);y0=std::max({y0,scissor[2],0});y1=std::min(y1,scissor[3]);
    if(x0>x1 || y0>y1 || x1-x0>2048 || y1-y0>2048)return;
    noteDraw(context,x0,y0,x1,y1);
}

std::vector<unsigned> GsTextureNames::drawnPalettePages() const {
    std::vector<unsigned> pages;
    for(unsigned page=0;page<512;++page)if(clut_pages_[page] && pageDrawn(page))pages.push_back(page);
    return pages;
}

void GsTextureNames::takeDrawnPage(unsigned page,const std::uint32_t* words) {
    if(drawn_copy_.empty())drawn_copy_.resize(memory_.size());
    std::copy_n(words,2048,drawn_copy_.begin()+std::ptrdiff_t(std::size_t(page%512)*2048));
    copied_.set(page%512);++generation_;
}

void GsTextureNames::takeLatePage(unsigned page,const std::uint32_t* words) {
    if(late_copy_.empty())late_copy_.resize(memory_.size());
    std::copy_n(words,2048,late_copy_.begin()+std::ptrdiff_t(std::size_t(page%512)*2048));
    late_copied_.set(page%512);++generation_;
}

void GsTextureNames::loadClut(std::uint64_t tex0) {
    const unsigned psm=unsigned((tex0>>20)&63),cbp=unsigned((tex0>>37)&0x3FFF),cpsm=unsigned((tex0>>51)&15);
    const unsigned csm=unsigned((tex0>>55)&1),csa=unsigned((tex0>>56)&31);
    const auto f=format(psm);
    if(!f || !f->palette)return;
    ++clut_loads;
    writePending();
    const unsigned first_page=(cbp/32)%512,last_page=((cbp+3)/32)%512;
    for(const unsigned page:{first_page,last_page}) {
        if(clut_pages_[page])continue;
        clut_pages_.set(page);
        // Drawn by the renderer before it was watched: its blocks keep that until written.
        if(page_any_drawn_[page] && page_any_drawn_[page]>=page_written_[page]) {++generation_;for(unsigned b=0;b<32;++b)block_drawn_[page*32+b]=generation_;}
    }
    // Drawn: a draw since the last upload covered one of the palette's own blocks (16 entries one block, 256 four).
    const unsigned blocks=f->palette==16?1u:4u;
    bool from_drawn=false;
    for(unsigned b=0;b<blocks;++b)from_drawn=from_drawn || blockDrawn((cbp+b)%16384);
    // The same load as the last one from memory nothing wrote since: the CLUT already holds it.
    const std::uint64_t key=std::uint64_t(f->palette)|(std::uint64_t(cbp)<<9)|(std::uint64_t(cpsm)<<23)|(std::uint64_t(csm)<<27)|(std::uint64_t(csa)<<28);
    if(!from_drawn && key==clut_key_ && all_written_<=clut_generation_ && page_written_[first_page]<=clut_generation_ && page_written_[last_page]<=clut_generation_) {
        ++repeated_cluts;return;
    }
    ++generation_;
    bool painted=false; // Painted here since its last upload (palette_painter.h): drawn by the game, and known.
    for(unsigned b=0;b<blocks;++b)painted=painted || (block_painted_[(cbp+b)%16384] && block_painted_[(cbp+b)%16384]==block_written_[(cbp+b)%16384]);
    clut_key_=key;clut_generation_=generation_;clut_drawn_=from_drawn || painted;
    // A drawn palette in a block the game overwrites after drawing it: the end-of-frame copy does not show it; the copy
    // taken before that upload does (takeLatePage), and until one has come back it is not known.
    bool late=false;
    if(from_drawn)for(unsigned b=0;b<blocks;++b)late=late || late_blocks_[(cbp+b)%16384];
    const bool from_late=late && late_copied_[first_page] && late_copied_[last_page];
    clut_unknown_=late && !from_late;
    if(from_drawn)if(static std::FILE* const log=[] {const char* p=std::getenv("BT2_PALETTE_DRAW_LOG");return p?std::fopen((std::string(p)+".loads").c_str(),"w"):nullptr;}();log)
        std::fprintf(log,"load cbp %x psm %x csa %u late %d copied %d\n",cbp,psm,csa,late?1:0,copied_[first_page]?1:0);
    // CSM1 with 32-bit entries: 16 entries as 8 x 2 pixels at CSA's 16; 256 as 16 x 16 pixels with index
    // bits 3 and 4 swapped in the layout, groups of 16 from CSA's on.
    if(csm || (cpsm!=0 && cpsm!=1)) {++unsupported_cluts;return;}
    auto put=[&](unsigned entry,std::uint32_t value){clut_[entry]=std::uint16_t(value);clut_[entry+256]=std::uint16_t(value>>16);};
    // A drawn page is read from its latest copy (or the copy before an upload over it); the palette lies in at most two
    // pages, decided once each.
    const auto source=[&](unsigned page)->const std::uint32_t* {
        if(from_late)return late_copy_.data();
        return from_drawn && pageDrawn(page) && copied_[page]?drawn_copy_.data():memory_.data();
    };
    const std::uint32_t* const first_source=source(first_page);const std::uint32_t* const last_source=source(last_page);
    auto word=[&](std::size_t w)->std::uint32_t {return (unsigned(w/2048)==first_page?first_source:last_source)[w];};
    // The entries' words: CBP's first word plus each entry's place in the 16 x 16 (or 8 x 2) pixels of a PSMCT32 page
    // one page wide (ct32Word with x and y below 32), in entry order (for 256 entries with index bits 3 and 4 swapped).
    struct Offsets {std::array<std::uint32_t,16> small;std::array<std::uint32_t,256> large;};
    static const Offsets offsets=[] {
        Offsets o{};
        for(unsigned k=0;k<16;++k)o.small[k]=std::uint32_t(ct32Word(0,1,k%8,k/8));
        for(unsigned i=0;i<256;++i) {
            const unsigned s=(i&~0x18u)|((i&0x08u)<<1)|((i&0x10u)>>1);
            o.large[i]=std::uint32_t(ct32Word(0,1,s%16,s/16));
        }
        return o;
    }();
    const std::size_t base=std::size_t(cbp)*64;
    if(f->palette==16) {
        for(unsigned k=0;k<16;++k)put((csa&15)*16+k,word((base+offsets.small[k])%memory_words));
    } else if(first_source==last_source && base+offsets.large[255]<memory_words) {
        // Both pages from one source and no wrap at the end of memory (the 16 x 16 pixels' last word is the
        // largest): read in place.
        const std::uint32_t* from=first_source+base;
        for(unsigned i=(csa&15)*16;i<256;++i)put(i,from[offsets.large[i]]);
    } else {
        for(unsigned i=(csa&15)*16;i<256;++i)put(i,word((base+offsets.large[i])%memory_words));
    }
    // BT2_PALETTE_CHECK: every 97th load compared with the renderer's GS memory read at once.
    if(palette_truth && (++palette_check_loads%97)==0) {
        const auto truth=palette_truth();
        if(truth.size()>=memory_words) {
            bool right=true;
            const unsigned n=f->palette==16?16u:256u;
            for(unsigned i=(f->palette==16?0u:(csa&15)*16);i<n;++i) {
                const std::size_t w=(base+(f->palette==16?offsets.small[i]:offsets.large[i]))%memory_words;
                const unsigned entry=f->palette==16?(csa&15)*16+i:i;
                right=right && (std::uint32_t(clut_[entry])|(std::uint32_t(clut_[entry+256])<<16))==truth[w];
            }
            ++palette_checks[clut_drawn_?2:0];if(!right)++palette_checks[clut_drawn_?3:1];
        }
    }
}

void GsTextureNames::kick() {
    if(!count_drawn)return;
    const auto prim=(regs_[0x1A]&1)?regs_[0x00]:regs_[0x1B];
    if(!((prim>>4)&1))return; // TME
    const unsigned context=unsigned((prim>>9)&1);
    const auto tex0=regs_[6+context]&~(std::uint64_t(7)<<61),texa=regs_[0x3B];
    if(named_generation_[context]==generation_ && named_tex0_[context]==tex0 && named_texa_[context]==texa)return;
    named_generation_[context]=generation_;named_tex0_[context]=tex0;named_texa_[context]=texa;
    if(const auto n=name(tex0,texa))++drawn[n->has_palette?n->textUsed()+"/"+n->text():n->text()];
}

std::optional<GsTextureNames::Name> GsTextureNames::name(std::uint64_t tex0,std::uint64_t texa) {
    writePending();
    const unsigned psm=unsigned((tex0>>20)&63);
    const unsigned tw=unsigned((tex0>>26)&15),th=unsigned((tex0>>30)&15);
    const unsigned cpsm=unsigned((tex0>>51)&15);
    const auto f=format(psm);
    if(!f || tw>10 || th>10 || (f->palette && cpsm!=0 && cpsm!=1)) {++unsupported_textures;++unsupported_formats[psm];return std::nullopt;}
    const unsigned ta0=unsigned(texa&0xFF),aem=unsigned((texa>>15)&1),ta1=unsigned((texa>>32)&0xFF);
    Name n;unsigned lowest=0,highest=255;
    n.texture=textureHash(tex0,texa,&lowest,&highest);
    n.format=psm|(tw<<6)|(th<<10);
    if(!f->palette && psm!=psm_ct32)n.format|=(ta0<<15)|(aem<<23)|(ta1<<24);
    if(f->palette) {
        const auto entries=paletteEntries(tex0,f->palette);
        n.palette=XXH3_64bits(entries.data(),std::size_t(f->palette)*4);n.has_palette=true;n.palette_drawn=clut_drawn_;n.palette_unknown=clut_unknown_;
        highest=std::min(highest,f->palette-1);lowest=std::min(lowest,highest);
        n.palette_used=XXH3_64bits(entries.data()+lowest,std::size_t(highest-lowest+1)*4);
    }
    return n;
}

std::array<std::uint32_t,256> GsTextureNames::paletteEntries(std::uint64_t tex0,unsigned count) const {
    const unsigned csa=unsigned((tex0>>56)&31);
    std::array<std::uint32_t,256> entries{};
    auto entry=[&](unsigned i){return std::uint32_t(clut_[i])|(std::uint32_t(clut_[i+256])<<16);};
    if(count==16)for(unsigned k=0;k<16;++k)entries[k]=entry((csa&15)*16+k);
    else for(unsigned i=0;i<256;i+=16) {
        // Groups past the last one clamp to it instead of wrapping.
        const unsigned from=std::min(i+(csa&15)*16,240u);
        for(unsigned k=0;k<16;++k)entries[i+k]=entry(from+k);
    }
    return entries;
}

template<class Each> void GsTextureNames::forEachIndex(std::uint64_t tex0,Each&& each) const {
    const unsigned psm=unsigned((tex0>>20)&63),tbp=unsigned(tex0&0x3FFF),tbw=unsigned((tex0>>14)&63);
    const unsigned width=1u<<((tex0>>26)&15),height=1u<<((tex0>>30)&15);
    const auto& tables=layouts();
    const auto* const bytes=reinterpret_cast<const std::uint8_t*>(memory_.data());
    for(unsigned y=0;y<height;++y) {
        const std::size_t ct32_row=std::size_t(tbp)*64+std::size_t(y/32)*tbw*2048;const auto* ct32_line=&tables.ct32[(y%32)*64];
        const auto word=[&](unsigned x){return memory_[(ct32_row+std::size_t(x/64)*2048+ct32_line[x%64])%memory_words];};
        const std::size_t t8_row=std::size_t(tbp)*256+std::size_t(y/64)*(tbw/2)*8192;const auto* t8_line=&tables.t8[(y%64)*128];
        const std::size_t t4_row=std::size_t(tbp)*512+std::size_t(y/128)*(tbw/2)*16384;const auto* t4_line=&tables.t4[(y%128)*128];
        for(unsigned x=0;x<width;++x) {
            unsigned index;
            switch(psm) {
            case psm_t8:index=bytes[(t8_row+std::size_t(x/128)*8192+t8_line[x%128])%(memory_words*4)];break;
            case psm_t4: {
                const std::size_t nibble=(t4_row+std::size_t(x/128)*16384+t4_line[x%128])%(memory_words*8);
                index=(bytes[nibble/2]>>(nibble%2*4))&15;break;
            }
            case psm_t8h:index=word(x)>>24;break;
            case psm_t4hl:index=(word(x)>>24)&15;break;
            default:index=word(x)>>28;break; // T4HH
            }
            each(x,y,index);
        }
    }
}

std::optional<TextureColours> GsTextureNames::colours(std::uint64_t tex0,std::uint64_t texa) {
    writePending();
    const unsigned psm=unsigned((tex0>>20)&63),tw=unsigned((tex0>>26)&15),th=unsigned((tex0>>30)&15),cpsm=unsigned((tex0>>51)&15);
    const auto f=format(psm);
    if(!f || !f->palette || tw>10 || th>10 || (cpsm!=0 && cpsm!=1))return std::nullopt;
    const auto key=std::make_pair(textureHash(tex0,texa),tex0&(0x3FFFull<<20)); // PSM, TW, TH.
    auto counts=cell_counts_.find(key);
    if(counts==cell_counts_.end()) {
        if(cell_counts_.size()>=4096)cell_counts_.clear(); // Bounded; kept again as textures are drawn.
        const unsigned width=1u<<tw,height=1u<<th,side=TextureColours::side;
        std::vector<std::uint32_t> pixels(std::size_t(TextureColours::cells)*f->palette);
        forEachIndex(tex0,[&](unsigned x,unsigned y,unsigned index){++pixels[((y*side/height)*side+x*side/width)*f->palette+index];});
        std::vector<CellCount> made;
        for(unsigned cell=0;cell<TextureColours::cells;++cell)
            for(unsigned index=0;index<f->palette;++index)
                if(const auto n=pixels[std::size_t(cell)*f->palette+index])made.push_back({std::uint16_t(index),std::uint8_t(cell),n});
        counts=cell_counts_.emplace(key,std::move(made)).first;
    }
    // CT32 entries: alpha 0x80 is opaque; CT24 ones are opaque.
    const auto entries=paletteEntries(tex0,f->palette);
    TextureColours colours;colours.width=1u<<tw;
    for(const auto& c:counts->second) {
        const std::uint32_t e=entries[c.index];
        const float alpha=cpsm==1?1.0f:std::min(1.0f,float(e>>24)/128.0f);
        colours.add(c.cell,float(e&0xFF),float((e>>8)&0xFF),float((e>>16)&0xFF),alpha,float(c.pixels));
    }
    colours.finish();
    return colours;
}

std::vector<std::uint32_t> GsTextureNames::pixels(std::uint64_t tex0) {
    writePending();
    const unsigned psm=unsigned((tex0>>20)&63),tw=unsigned((tex0>>26)&15),th=unsigned((tex0>>30)&15);
    const unsigned tbp=unsigned(tex0&0x3FFF),tbw=unsigned((tex0>>14)&63);
    const auto f=format(psm);
    if(!f || tw>10 || th>10)return {};
    const unsigned width=1u<<tw,height=1u<<th;
    std::vector<std::uint32_t> out(std::size_t(width)*height);
    const auto alpha=[](std::uint32_t c){return (c&0xFFFFFFu)|(std::min(255u,(c>>24)*2)<<24);}; // 0x80 is opaque.
    if(f->palette) {
        const auto entries=paletteEntries(tex0,f->palette);
        forEachIndex(tex0,[&](unsigned x,unsigned y,unsigned index){out[std::size_t(y)*width+x]=alpha(entries[index]);});
    } else if(psm==psm_ct32 || psm==psm_ct24) {
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x) {
            const std::uint32_t word=memory_[ct32Word(tbp,tbw,x,y)%memory_words];
            out[std::size_t(y)*width+x]=psm==psm_ct24?word|0xFF000000u:alpha(word);
        }
    } else return {};
    return out;
}

std::uint64_t GsTextureNames::textureHash(std::uint64_t tex0,std::uint64_t texa,unsigned* lowest,unsigned* highest) {
    const unsigned psm=unsigned((tex0>>20)&63),tbp=unsigned(tex0&0x3FFF),tbw=unsigned((tex0>>14)&63);
    const unsigned tw=unsigned((tex0>>26)&15),th=unsigned((tex0>>30)&15);
    const auto f=*format(psm);
    const unsigned width=1u<<tw,height=1u<<th;
    const unsigned ta0=unsigned(texa&0xFF),aem=unsigned((texa>>15)&1);
    // The pages the texture lies in: rows of pages TBW apart (half for 8-bit and 4-bit), each as many
    // pages across as the width needs plus one when TBP is not at a page's start.
    const unsigned pages_across=tbw>>(log2(f.page_w)-6);
    auto pages=[&](auto&& each) {
        const unsigned rows=(height+f.page_h-1)/f.page_h,across=(width+f.page_w-1)/f.page_w+(tbp%32?1:0);
        for(unsigned r=0;r<rows;++r)for(unsigned c=0;c<across;++c)each((tbp/32+r*std::max(pages_across,1u)+c)%512);
    };
    const auto key=std::make_pair(tex0&0x3FFFFFFFFull,psm==psm_ct24?texa&0x80FFull:0ull);
    if(auto found=hashed_.find(key);found!=hashed_.end() && found->second.generation>=all_written_) {
        bool clean=true;
        pages([&](unsigned page){if(page_written_[page]>found->second.generation)clean=false;});
        if(clean) {
            if(lowest)*lowest=found->second.lowest;
            if(highest)*highest=found->second.highest;
            return found->second.hash;
        }
    }
    // Hashed by the other object at these pages' contents.
    std::uint64_t content=0;
    if(shared_) {
        pages([&](unsigned page){content=mix(content,mix(page,page_content_[page]));});
        std::lock_guard<std::mutex> hold(shared_->lock);
        if(const auto* found=shared_->find({key.first,key.second,content})) {
            ++shared_hits;
            const auto& v=*found;
            if(lowest)*lowest=v.lowest;
            if(highest)*highest=v.highest;
            hashed_[key]={v.hash,generation_,v.lowest,v.highest};
            return v.hash;
        }
        ++shared_misses;
    }
    // The palette indices the texture uses (for the used entries' palette hash): a texture hashed by whole
    // blocks holds exactly its pixels' indices in them (taken while hashing); others are read pixel by pixel.
    unsigned low=0,high=255;
    const bool whole_blocks=width>=f.block_w && height>=f.block_h && f.full;
    if(f.palette && whole_blocks) {low=255;high=0;}
    if(f.palette && !whole_blocks) {
        low=255;high=0;
        forEachIndex(tex0,[&](unsigned,unsigned,unsigned index){low=std::min(low,index);high=std::max(high,index);});
    }
    if(lowest)*lowest=low;
    if(highest)*highest=high;
    XXH3_state_t state;XXH3_64bits_reset(&state);
    if(width<f.block_w || height<f.block_h || !f.full) {
        // Read out row by row: the index for palette formats, RGBA otherwise (rows placed as in writeBytes).
        const auto& tables=layouts();
        const auto* const bytes=reinterpret_cast<const std::uint8_t*>(memory_.data());
        std::vector<std::uint8_t> row(std::size_t(width)*(f.palette?1:4));
        for(unsigned y=0;y<height;++y) {
            const std::size_t ct32_row=std::size_t(tbp)*64+std::size_t(y/32)*tbw*2048;const auto* ct32_line=&tables.ct32[(y%32)*64];
            const auto word=[&](unsigned x){return memory_[(ct32_row+std::size_t(x/64)*2048+ct32_line[x%64])%memory_words];};
            switch(psm) {
            case psm_t8: {
                const std::size_t t8_row=std::size_t(tbp)*256+std::size_t(y/64)*(tbw/2)*8192;const auto* t8_line=&tables.t8[(y%64)*128];
                for(unsigned x=0;x<width;++x)row[x]=bytes[(t8_row+std::size_t(x/128)*8192+t8_line[x%128])%(memory_words*4)];
                break;
            }
            case psm_t4: {
                const std::size_t t4_row=std::size_t(tbp)*512+std::size_t(y/128)*(tbw/2)*16384;const auto* t4_line=&tables.t4[(y%128)*128];
                for(unsigned x=0;x<width;++x) {
                    const std::size_t nibble=(t4_row+std::size_t(x/128)*16384+t4_line[x%128])%(memory_words*8);
                    row[x]=std::uint8_t((bytes[nibble/2]>>(nibble%2*4))&15);
                }
                break;
            }
            case psm_t8h:for(unsigned x=0;x<width;++x)row[x]=std::uint8_t(word(x)>>24);break;
            case psm_t4hl:for(unsigned x=0;x<width;++x)row[x]=std::uint8_t((word(x)>>24)&15);break;
            case psm_t4hh:for(unsigned x=0;x<width;++x)row[x]=std::uint8_t(word(x)>>28);break;
            default:
                for(unsigned x=0;x<width;++x) {
                    std::uint32_t pixel=word(x);
                    if(psm==psm_ct24) {const std::uint32_t rgb=pixel&0xFFFFFFu;pixel=rgb|((aem && !rgb)?0u:std::uint32_t(ta0)<<24);}
                    std::memcpy(&row[std::size_t(x)*4],&pixel,4);
                }
            }
            XXH3_64bits_update(&state,row.data(),row.size());
        }
    } else {
        // Whole blocks in block order: rows of blocks, each left to right; pages follow each other across
        // and TBW pages (half of it for the 8-bit and 4-bit formats) down.
        for(unsigned by=0;by<height/f.block_h;++by)
            for(unsigned bx=0;bx<width/f.block_w;++bx) {
                const std::size_t block=(tbp+(by/f.blocks_h)*32*pages_across+(bx/f.blocks_w)*32
                    +blockInPage(psm,bx%f.blocks_w,by%f.blocks_h))%max_blocks;
                XXH3_64bits_update(&state,&memory_[block*64],256);
                if(f.palette) {
                    // The block's lowest and highest index, 16 bytes at a time (4-bit: both nibbles of each byte).
                    const auto* b=reinterpret_cast<const __m128i*>(&memory_[block*64]);
                    __m128i lo=_mm_set1_epi8(-1),hi=_mm_setzero_si128();
                    const __m128i nibble=_mm_set1_epi8(15);
                    for(unsigned k=0;k<16;++k) {
                        const __m128i v=_mm_loadu_si128(b+k);
                        if(psm==psm_t8) {lo=_mm_min_epu8(lo,v);hi=_mm_max_epu8(hi,v);}
                        else {
                            const __m128i l=_mm_and_si128(v,nibble),h=_mm_and_si128(_mm_srli_epi16(v,4),nibble);
                            lo=_mm_min_epu8(lo,_mm_min_epu8(l,h));hi=_mm_max_epu8(hi,_mm_max_epu8(l,h));
                        }
                    }
                    alignas(16) std::uint8_t los[16],his[16];
                    _mm_store_si128(reinterpret_cast<__m128i*>(los),lo);_mm_store_si128(reinterpret_cast<__m128i*>(his),hi);
                    for(unsigned k=0;k<16;++k) {low=std::min(low,unsigned(los[k]));high=std::max(high,unsigned(his[k]));}
                }
            }
    }
    const auto hash=XXH3_64bits_digest(&state);
    hashed_[key]={hash,generation_,low,high};
    if(shared_) {
        std::lock_guard<std::mutex> hold(shared_->lock);
        shared_->keep({key.first,key.second,content},{hash,low,high});
    }
    return hash;
}
