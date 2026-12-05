// Text on Linux for the menus (host/linux/gdi_drawing.h) and the window's status line (host/linux/viewer_window.h):
// a system font found by fontconfig, drawn by FreeType with grey antialiasing, as Windows draws the menus' Segoe UI.
// The face is the one fontconfig gives for "Segoe UI" (installed fonts of that name are used; otherwise the system's
// sans-serif, usually Noto Sans or DejaVu Sans). A character the face lacks is drawn as the face's missing-glyph box.
#pragma once
#include <ft2build.h>
#include FT_FREETYPE_H
#include <fontconfig/fontconfig.h>
#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace font_rasterizer {
// Characters of UTF-8 text; bytes that are not UTF-8 become replacement characters.
inline std::u32string decodeUtf8(std::string_view text) {
    std::u32string out;
    for(std::size_t i=0;i<text.size();) {
        const unsigned char lead=static_cast<unsigned char>(text[i]);
        const int length=lead<0x80?1:(lead>>5)==6?2:(lead>>4)==14?3:(lead>>3)==30?4:0;
        char32_t c=length==1?lead:length==2?lead&0x1Fu:length==3?lead&0x0Fu:lead&0x07u;
        bool valid=length && i+std::size_t(length)<=text.size();
        for(int k=1;valid && k<length;++k) {
            const unsigned char next=static_cast<unsigned char>(text[i+std::size_t(k)]);
            valid=(next&0xC0)==0x80;c=c<<6|(next&0x3Fu);
        }
        out+=valid?c:char32_t(0xFFFD);
        i+=valid?std::size_t(length):1;
    }
    return out;
}

// The process's one FreeType library and face; FreeType is not used from two threads at once (`lock`).
struct Library {
    std::mutex lock;
    FT_Library library=nullptr;
    FT_Face face=nullptr;
    std::string file;
    static Library& get() {
        static Library shared;
        return shared;
    }
private:
    Library() {
        if(FT_Init_FreeType(&library))throw std::runtime_error("FreeType did not start");
        FcInit();
        FcPattern* pattern=FcPatternCreate();
        for(const char* family:{"Segoe UI","Noto Sans","DejaVu Sans","Liberation Sans","sans-serif"})
            FcPatternAddString(pattern,FC_FAMILY,reinterpret_cast<const FcChar8*>(family));
        FcPatternAddInteger(pattern,FC_WEIGHT,FC_WEIGHT_REGULAR);
        FcPatternAddInteger(pattern,FC_SLANT,FC_SLANT_ROMAN);
        FcConfigSubstitute(nullptr,pattern,FcMatchPattern);
        FcDefaultSubstitute(pattern);
        FcResult result=FcResultNoMatch;
        FcPattern* match=FcFontMatch(nullptr,pattern,&result);
        FcChar8* path=nullptr;int index=0;
        if(match && FcPatternGetString(match,FC_FILE,0,&path)==FcResultMatch) {
            FcPatternGetInteger(match,FC_INDEX,0,&index);
            file=reinterpret_cast<const char*>(path);
        }
        if(match)FcPatternDestroy(match);
        FcPatternDestroy(pattern);
        if(file.empty() || FT_New_Face(library,file.c_str(),index,&face))
            throw std::runtime_error("No font for the menus: fontconfig found no sans-serif font (install Noto Sans or DejaVu Sans)");
    }
};

// The face at one size: `pixels` is the characters' height (a GDI font's negative height). Rendered characters are
// kept for the font's lifetime.
class Font {
public:
    explicit Font(int pixels):pixels_(std::max(pixels,1)) {
        auto& shared=Library::get();
        std::lock_guard guard(shared.lock);
        select(shared);
        ascent_=int((shared.face->size->metrics.ascender+63)>>6);
        height_=int((shared.face->size->metrics.height+63)>>6);
    }
    int pixels() const {return pixels_;}
    int ascent() const {return ascent_;}   // From the top of a line to its baseline.
    int height() const {return height_;}   // A line's height.
    // The width of `text` in pixels: the sum of its characters' advances.
    int width(std::u32string_view text) {
        int total=0;
        for(const char32_t c:text)total+=glyph(c).advance;
        return total;
    }
    // Draws `text` with its line's top left corner at (x, y) into `bits` (width x height pixels, 0x00RRGGBB):
    // `rgb` blended over each pixel by the character's coverage.
    void draw(std::uint32_t* bits,unsigned width,unsigned height,int x,int y,std::u32string_view text,std::uint32_t rgb) {
        const int baseline=y+ascent_;
        for(const char32_t c:text) {
            const Glyph& g=glyph(c);
            for(int row=0;row<g.rows;++row) {
                const int py=baseline-g.top+row;
                if(py<0 || py>=int(height))continue;
                for(int column=0;column<g.columns;++column) {
                    const int px=x+g.left+column;
                    if(px<0 || px>=int(width))continue;
                    const unsigned coverage=g.coverage[std::size_t(row)*std::size_t(g.columns)+std::size_t(column)];
                    if(!coverage)continue;
                    auto& p=bits[std::size_t(py)*width+std::size_t(px)];
                    const auto channel=[&](unsigned shift) {
                        const int under=int((p>>shift)&255),over=int((rgb>>shift)&255);
                        return std::uint32_t(under+(over-under)*int(coverage)/255)<<shift;
                    };
                    p=(p&0xFF000000u)|channel(16)|channel(8)|channel(0);
                }
            }
            x+=g.advance;
        }
    }

private:
    struct Glyph {int left=0,top=0,columns=0,rows=0,advance=0;std::vector<std::uint8_t> coverage;};
    int pixels_,ascent_=0,height_=0;
    std::map<char32_t,Glyph> glyphs_;
    void select(Library& shared) {
        if(FT_Set_Pixel_Sizes(shared.face,0,FT_UInt(pixels_)))throw std::runtime_error("The menus' font has no size "+std::to_string(pixels_));
    }
    const Glyph& glyph(char32_t c) {
        if(const auto found=glyphs_.find(c);found!=glyphs_.end())return found->second;
        auto& shared=Library::get();
        std::lock_guard guard(shared.lock);
        select(shared); // Another font may have changed the face's size.
        Glyph g;
        const FT_UInt index=FT_Get_Char_Index(shared.face,FT_ULong(c));
        if(!FT_Load_Glyph(shared.face,index,FT_LOAD_DEFAULT) && !FT_Render_Glyph(shared.face->glyph,FT_RENDER_MODE_NORMAL)) {
            const FT_GlyphSlot slot=shared.face->glyph;
            const FT_Bitmap& bitmap=slot->bitmap;
            g.left=slot->bitmap_left;g.top=slot->bitmap_top;g.columns=int(bitmap.width);g.rows=int(bitmap.rows);
            g.advance=int((slot->advance.x+32)>>6);
            g.coverage.resize(std::size_t(g.columns)*std::size_t(g.rows));
            for(int row=0;row<g.rows;++row)
                for(int column=0;column<g.columns;++column)
                    g.coverage[std::size_t(row)*std::size_t(g.columns)+std::size_t(column)]=bitmap.buffer[row*bitmap.pitch+column];
        }
        return glyphs_.emplace(c,std::move(g)).first->second;
    }
};
}
