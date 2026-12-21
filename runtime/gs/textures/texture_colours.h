#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>

// A texture's colours in brief, to tell lit variants of one texture apart (docs/plans/graphics/HD_TEXTURES_PLAN.md,
// step 9): the colour averaged over each of 4 x 4 equal cells of the texture, weighted by alpha, and how much
// of each cell alpha covers. The game's texture with its current palette and a pack's HD image of it give
// the same summary when they hold the same colours, whatever their sizes. Each cell also keeps how far its colours
// spread around their average: a fighter's face or muscle lines are a few dark pixels on skin, which hardly move
// the average, and some of the pack's variants of those textures are plain skin (lines hidden by their palette).
struct TextureColours {
    static constexpr unsigned side=4,cells=side*side;
    std::array<std::array<float,3>,cells> rgb{}; // 0 to 255.
    std::array<float,cells> cover{};             // 0 to 1.
    std::array<float,cells> spread{};            // The colours' standard deviation, averaged over R, G and B; 0 to 255.
    unsigned width=0;                            // The width of the image summed up (the spread depends on it).

    // Adds `count` pixels of one colour (alpha 0 to 1) to a cell; finish() makes the sums averages.
    void add(unsigned cell,float r,float g,float b,float alpha,float count);
    void finish();
    // The difference of the cells both cover: the root mean square difference of their colours (0 to 255) and that
    // of their spreads, added in quadrature (so equal spreads leave the colour's alone); none when no cell is
    // covered in both.
    // Spreads compare only at the same width: take `b` at `a`'s width.
    static std::optional<float> distance(const TextureColours& a,const TextureColours& b);
    // How far a variant's amount of detail (its spread over the cells both cover, averaged) is from the game's
    // texture's, as the logarithm of their ratio (each plus a small noise offset): as is when the variant has more,
    // twice when it has less (lines the game draws missing from the variant show more than lines too strong); none
    // when no cell is covered in both. Spreads compare only at the same width, as for distance().
    static std::optional<float> detailDistance(const TextureColours& game,const TextureColours& variant);
    // The gain and offset per channel that take `variant`'s colours to `game`'s (colour * gain + offset): the game lights a
    // fighter by scaling its palette and blending it towards one colour (Kaio-ken: red), which is just that. Least
    // squares over the cells both cover; where the cells' averages hardly differ from each other they say
    // nothing about the gain, and it is held near the ratio of the spreads. None when no cell is covered in both.
    struct Fit {
        std::array<float,3> gain{1,1,1},offset{};
        TextureColours apply(const TextureColours& variant) const; // Its colours and spreads so changed.
    };
    static std::optional<Fit> fit(const TextureColours& game,const TextureColours& variant);
    // The summary of a block-compressed image level (BC1, BC2 or BC3 by `bc`; others are not read): its
    // 4 x 4 pixel blocks decoded, alpha 255 as 1. None for another format or a level smaller than 4 x 4.
    static std::optional<TextureColours> ofBlocks(unsigned bc,unsigned width,unsigned height,std::span<const std::uint8_t> blocks);

private:
    std::array<float,cells> pixels_{};
    std::array<std::array<float,3>,cells> squares_{};
};
