#pragma once
#include "gs/textures/texture_colours.h"
#include <array>
#include <bitset>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

// PCSX2-compatible texture names (docs/plans/graphics/HD_TEXTURES_PLAN.md): the name a texture
// replacement pack made with PCSX2 gives each texture the game draws with. Follows the GS register
// writes and image transfers of the GIF stream with its own copy of GS memory and of the CLUT, and
// names a texture the first time it is drawn after its data, palette or registers changed.
//
// A name is "<texture hash>-<palette hash>-<format word>" (no palette part without a palette), in
// lowercase hexadecimal without leading zeros except the eight-digit format word:
// - texture hash: XXH3-64 over the texture's 256-byte GS blocks in block order (rows of blocks, each
//   left to right); a texture smaller than one block, or a format that does not fill all 32 bits of a
//   pixel, is hashed as read out instead: one byte per pixel (the index) for palette formats, four
//   (RGBA, 24-bit with TEXA's alpha) otherwise, row by row;
// - palette hash: XXH3-64 over the palette as 32-bit entries (16 for 4-bit, 256 for 8-bit), as read at
//   CSA; packs made with older PCSX2 versions (pack 2) mostly hash only the entries from the lowest to the
//   highest index the texture uses (found by Tenkaichi3Decomp on its game's pack), so a name has both;
// - format word: PSM, TW << 6, TH << 10, and for non-palette formats below 32 bits TEXA's TA0 << 15,
//   AEM << 23, TA1 << 24.
// Behaviour adapted from PCSX2's texture replacement (pinned GSTextureCache.cpp, GSClut.cpp); GS
// memory layouts from the public GS layout as in gs_command_sink.h.
class GsTextureNames {
public:
    // PRMODECONT starts at 1: PRIM's attributes apply; the scissors at the GS's whole drawing range until the game sets them.
    ~GsTextureNames(); // Prints the palette check (BT2_PALETTE_CHECK).
    GsTextureNames():memory_(1024*1024) {regs_[0x1A]=1;regs_[0x40]=regs_[0x41]=0x07FF000007FF0000ull;}
    // A GS register write as the GIF delivers it (A+D, REGLIST, decoded PACKED).
    void reg(unsigned reg,std::uint64_t value);
    // A run of PACKED vertices (gs_command_sink.cpp): the same as their register writes one by one. `last`: each
    // register's last value (ST, RGBAQ, the XYZ registers written); `kicks`: the drawing XYZ2 or XYZF2 values in order.
    void vertexRun(std::span<const std::pair<unsigned,std::uint64_t>> last,std::span<const std::uint64_t> kicks);
    // IMAGE data of the host->local transfer in progress.
    void image(std::span<const std::uint8_t> data);

    struct Name {
        std::uint64_t texture=0,palette=0,palette_used=0;std::uint32_t format=0;bool has_palette=false;
        bool palette_drawn=false; // The CLUT was loaded from a palette the game drew (the fighters' lit palettes).
        // Drawn, but the copy of its page holds an upload the game made over the drawn palette later in a frame (a
        // second palette in the same place) and no copy taken before that upload has come back yet (takeLatePage): what
        // the game drew is not known, so the texture is drawn as the original.
        bool palette_unknown=false;
        std::string text() const;     // With the whole palette's hash.
        std::string textUsed() const; // With the used entries' hash (the same as text() without a palette).
    };
    // The name of a texture as TEX0 and TEXA describe it, from the current memory and CLUT; none for a
    // format this does not name (counted).
    std::optional<Name> name(std::uint64_t tex0,std::uint64_t texa);
    // A palette texture's colours with the current CLUT (texture_colours.h), to choose among a pack's lit
    // variants of it (docs/plans/graphics/HD_TEXTURES_PLAN.md, step 9); none for other formats. How many
    // pixels of each index lie in each cell is kept by the texture's hash, so a new palette costs only
    // the sum over those counts.
    std::optional<TextureColours> colours(std::uint64_t tex0,std::uint64_t texa);
    // The texture's pixels as RGBA (red in the low byte, alpha 0x80 shown as 255) with the current CLUT, for
    // the texture dump (BT2_TEXTURE_DUMP); empty for a format this does not name.
    std::vector<std::uint32_t> pixels(std::uint64_t tex0);

    // Names drawn with ("<used entries' name>/<whole palette's name>" for palette textures), and how many
    // times each was named (a texture is named again after a change).
    // Counted only with count_drawn (the naming log); the renderer asks for names itself when it caches
    // a texture, so drawing with HD textures needs no naming per draw.
    std::map<std::string,unsigned> drawn;
    bool count_drawn=true;
    // What the copy does not follow: image transfers in formats it does not write, transfers in other
    // directions or orders, CLUT loads in formats it does not read, textures in formats it does not name.
    unsigned unsupported_uploads=0,local_copies=0,unsupported_cluts=0,unsupported_textures=0;
    std::map<unsigned,unsigned> unsupported_formats; // Draws of textures not named, by PSM.
    std::uint64_t uploaded_pixels=0;
    // Uploads and CLUT loads that repeated the last one into unchanged memory, so nothing changed.
    std::uint64_t uploads=0,clut_loads=0,repeated_uploads=0,repeated_cluts=0;
    // Sprites over palette pages painted here, and those refused by reason (palette_painter.h).
    std::uint64_t painted_sprites=0;std::map<std::string,std::uint64_t> paint_refusals;

    std::vector<std::uint32_t>& memory() {return memory_;}

    // Palettes the game draws on the GPU (the fighters' lit palettes: each frame it draws the whole
    // palette page from base palettes it uploads): only the renderer holds them, and PCSX2 names such a
    // texture with the palette as drawn, read back from its render target. Pages CLUT loads read are
    // watched; a primitive covering one marks it drawn. The renderer copies those pages after each frame
    // without waiting for them (drawnPalettePages, takeDrawnPage); a CLUT load from a drawn page reads the
    // latest copy, a frame or two old. The game relights slowly, so successive frames' pages are almost
    // always the same, and this names as exactly as a read that waits (measured: the same share of draws).
    std::vector<unsigned> drawnPalettePages() const;
    void takeDrawnPage(unsigned page,const std::uint32_t* words); // The page's 2048 words.
    // A palette drawn and then overwritten in the same frame (Frieza's dome: a relit palette for one pass, the sheen's
    // uploaded over it for the next): the end-of-frame copy shows the upload. On such an upload into a page the game drew
    // over, before the upload reaches the renderer, on_late_upload asks for a copy of the page as drawn; the renderer
    // hands it back with takeLatePage, and later CLUT loads of that palette, before the frame's upload, read it.
    std::function<void(unsigned page)> on_late_upload;
    void takeLatePage(unsigned page,const std::uint32_t* words);
    // GS addresses as gs_command_sink.h computes them (word, byte, nibble), from a table of each page's
    // layout: the same results at a fraction of the cost per pixel.
    static std::size_t ct32Word(unsigned bp,unsigned bw,unsigned x,unsigned y);
    static std::size_t t8Byte(unsigned bp,unsigned bw,unsigned x,unsigned y);
    static std::size_t t4Nibble(unsigned bp,unsigned bw,unsigned x,unsigned y);
    std::array<std::uint16_t,512>& clut() {return clut_;}
    // Texture hashes shared with another object that follows the same GS input (the in-between pictures'
    // renderer replays each frame the main renderer took, with the same uploads in the same order). Each
    // 8 KB page of the copy of GS memory has a content identity, chained from every write into it (the
    // data's hash and where the transfer put it); both objects start from zeroed memory, so equal
    // identities mean equal memory, and a texture whose pages have the identities another object hashed
    // it at has that hash. Call on both before the first GS data; the table is thread-safe. A texture not
    // in the table is hashed as before, so names never differ.
    void shareHashesWith(GsTextureNames& other);
    std::uint64_t shared_hits=0,shared_misses=0;
    // BT2_PALETTE_CHECK (diagnostics, docs/guides/TOOLS.md): the renderer's GS memory now. Every 97th CLUT load is
    // compared with it; the counts (checked and wrong from uploaded palettes, then from drawn ones) and the painter's are
    // printed when the names end.
    std::function<std::span<const std::uint32_t>()> palette_truth;
    std::uint64_t palette_check_loads=0;std::array<std::uint64_t,4> palette_checks{};

private:
    std::vector<std::uint32_t> memory_; // GS memory, 4 MB, by word address.
    std::array<std::uint16_t,512> clut_{}; // The CLUT buffer: 32-bit entry i as halves i and i + 256.
    std::array<std::uint64_t,0x64> regs_{};
    std::uint32_t cbp_[2]{};
    // Host->local transfer in progress.
    bool transfer_=false;unsigned psm_=0,bp_=0,bw_=0,x0_=0,y0_=0,w_=0,h_=0,x_=0,y_=0;
    std::uint32_t partial_=0;unsigned partial_bytes_=0;
    // A transfer's data is kept until it is complete: the game sends the same textures to the same place
    // again and again (every frame in fights), and a transfer equal to the last one into its pages, which
    // nothing wrote since, leaves memory as it is, so it is not written and keeps the hashes valid.
    std::vector<std::uint8_t> pending_;std::size_t transfer_bytes_=0;bool direct_=false;
    std::array<std::uint64_t,3> upload_key_{};
    // Checked by the GS's 256-byte blocks, not by pages: the game uploads many small pieces into the same pages every
    // frame (the fighters' base palettes), and by pages each one had changed the others' (84% of the uploads not taken
    // as repeated were the same data to the same place, CPU fight 2026-11-02).
    struct Upload {std::uint64_t hash,generation;std::vector<std::uint16_t> blocks;};
    struct UploadKeyHash {std::size_t operator()(const std::array<std::uint64_t,3>& k) const {return std::size_t((k[0]*0x9E3779B97F4A7C15ull)^(k[1]*0xC2B2AE3D27D4EB4Full)^k[2]);}};
    std::unordered_map<std::array<std::uint64_t,3>,Upload,UploadKeyHash> uploads_;
    std::vector<std::uint16_t> written_blocks_; // Blocks the current transfer wrote.
    std::vector<std::uint64_t> block_written_=std::vector<std::uint64_t>(16384); // The generation of the last transfer into each block.
    // Blocks of a palette page whose last upload came after a draw over that block (blockDrawn): the copy of the page,
    // taken at the frame's end, holds that upload there instead of the palette drawn before it.
    std::vector<bool> late_blocks_=std::vector<bool>(16384);
    // The generation of the last draw over each block of a watched palette page. By blocks, not pages: a draw over one
    // palette of a page (a fighter's relit palette) does not make the page's other palettes, uploaded and never drawn,
    // drawn ones (by pages, a fighter's uploaded palette counted as drawn and overwritten in frames where another
    // palette of its page was drawn, and its HD texture switched to the original for those frames, 2026-11-11).
    std::vector<std::uint64_t> block_drawn_=std::vector<std::uint64_t>(16384);
    // The last CLUT load: its TEX0 fields and the generation it was read at.
    std::uint64_t clut_key_=~0ull,clut_generation_=0;bool clut_drawn_=false,clut_unknown_=false;
    // Changes since a context's texture was last named.
    std::uint64_t generation_=0;
    std::uint64_t named_generation_[2]{~0ull,~0ull},named_tex0_[2]{},named_texa_[2]{};
    // Texture hashes are kept until a transfer writes one of the 8 KB pages the texture lies in (the
    // renderer asks again each time it caches a texture, which in fights is many times per frame).
    std::array<std::uint64_t,512> page_written_{}; // The generation of the last transfer into each page.
    std::uint64_t all_written_=0;                  // A transfer this does not follow: every page.
    struct Hashed {std::uint64_t hash,generation;unsigned lowest,highest;}; // With the indices a palette texture uses.
    struct KeyHash {std::size_t operator()(const std::pair<std::uint64_t,std::uint64_t>& k) const {return std::size_t(k.first*0x9E3779B97F4A7C15ull^k.second);}};
    std::unordered_map<std::pair<std::uint64_t,std::uint64_t>,Hashed,KeyHash> hashed_;
    std::uint64_t textureHash(std::uint64_t tex0,std::uint64_t texa,unsigned* lowest=nullptr,unsigned* highest=nullptr);
    // The palette as the texture reads it at CSA (16 or 256 entries; the rest zero).
    std::array<std::uint32_t,256> paletteEntries(std::uint64_t tex0,unsigned entries) const;
    template<class Each> void forEachIndex(std::uint64_t tex0,Each&& each) const; // each(x, y, index), row by row.
    // The pixels of each index in each colour cell, by texture hash and TEX0's format and size fields.
    struct CellCount {std::uint16_t index;std::uint8_t cell;std::uint32_t pixels;};
    std::unordered_map<std::pair<std::uint64_t,std::uint64_t>,std::vector<CellCount>,KeyHash> cell_counts_;
    struct SharedHashes;
    std::shared_ptr<SharedHashes> shared_;
    std::array<std::uint64_t,512> page_content_{}; // Each page's content identity (with shared_ only).

    void startTransfer(std::uint64_t dir);
    void finishUpload();
    void writePending(); // Writes the data kept so far; the rest of the transfer is written as it comes.
    // `data_hash`: the data's XXH3 when the caller has it (0: computed here when the identities are kept).
    void writeBytes(std::span<const std::uint8_t> data,std::uint64_t data_hash=0);
    void loadClut(std::uint64_t tex0);
    void kick();
    // Drawn palettes: the pages CLUT loads read and those the renderer's copies hold, the generation of the
    // last draw over each page, the last vertices (a primitive's area), the copies.
    std::bitset<512> clut_pages_,copied_,late_copied_;
    std::vector<std::uint32_t> late_copy_; // Pages as drawn before an upload over them (takeLatePage).
    std::uint64_t late_page_asked_=~0ull;   // The transfer and page last asked for (on_late_upload).
    // Each vertex's UV and RGBAQ as they were when it came, and whether it came in a vertex run (whose registers are its
    // last values only), for the painter.
    std::array<std::uint64_t,3> vertex_uv_{},vertex_rgbaq_{};std::array<bool,3> vertex_in_run_{};bool in_run_=false;
    // The generation of the last draw over each page the painter did not paint (any frame or Z buffer, by its area).
    std::array<std::uint64_t,512> page_any_drawn_{};
    std::vector<std::uint64_t> block_painted_=std::vector<std::uint64_t>(16384); // The generation of the last paint per block.
    const char* last_refusal_=nullptr; // Why the last sprite over a palette page was not painted, for the draw log.
    std::array<std::uint64_t,3> vertices_{};unsigned vertex_count_=0;
    std::vector<std::uint32_t> drawn_copy_;
    void vertex(std::uint64_t xyz);
    // Whether a primitive of `kicks`, or of them with the last vertices before them, may cover a watched palette page:
    // checked over all of them at once (a primitive's area lies in theirs), so a run that cannot is not taken apart.
    bool runReachesPalettes(std::span<const std::uint64_t> kicks) const;
    // A context's SCISSOR as x0, x1, y0, y1 in window pixels (inclusive): a draw over a palette page outside it leaves the
    // palette as it is (the scene's triangles far off screen, 2026-12-09: counted as drawn over the fighters' uploaded
    // palettes, which were then read from a copy frames old, and Turles' face drew its hidden lines' variant).
    std::array<int,4> scissorOf(unsigned context) const {
        const auto s=regs_[0x40+context];
        return {int(s&0x7FF),int((s>>16)&0x7FF),int((s>>32)&0x7FF),int((s>>48)&0x7FF)};
    }
    bool pageDrawn(unsigned page) const {for(unsigned b=0;b<32;++b)if(blockDrawn(page*32+b))return true;return false;}
    // Drawn palettes painted here (palette_painter.h): a sprite over a palette page whose state, texture and frame
    // area are known is drawn into the copy of GS memory and counts as written; otherwise it is left to the
    // renderer's copies. Whether it was painted.
    bool paint(std::uint64_t prim,unsigned context,std::uint64_t offset,const std::array<int,4>& scissor);
    void noteDraw(unsigned context,int x0,int y0,int x1,int y1); // A draw not painted: its pages hold the renderer's content.
    void noteRun(std::span<const std::uint64_t> kicks);           // The same for a vertex run, by its area.
    bool blockKnown(unsigned block) const;                         // Whether the copy of memory holds what the GS does there.
    bool blockDrawn(unsigned block) const {return block_drawn_[block]>block_written_[block] && block_drawn_[block]>all_written_;}
    void markDrawn(unsigned page,int x0,int y0,int x1,int y1,bool by_blocks); // A draw over a watched palette page (inclusive, in the page).
};
