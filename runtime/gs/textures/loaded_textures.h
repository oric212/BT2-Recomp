#pragma once
#include "gs/textures/gs_texture_names.h"
#include <cstdint>
#include <functional>
#include <set>
#include <span>
#include <unordered_map>
#include <vector>

// The textures in what the game has loaded, before it draws them (docs/plans/graphics/HD_TEXTURES_PLAN.md, "Loaded ahead").
// BT2's files hold every texture as the packet the game later sends unchanged: a GIF tag with TRXPOS, TRXREG and TRXDIR, then the
// IMAGE data, always a 32-bit transfer. Its size gives the texture sizes it can hold; each is named as a drawn texture is
// (gs_texture_names.h), and a 64-bit hash the pack knows is no accident. In the user's first fight every HD texture first drawn in it
// (65) was found before its first frame, in 20 ms for all 32 MB (2026-12-22).
class LoadedTextures {
public:
    struct Texture {std::uint64_t texture=0;std::uint32_t format=0;};
    // `formats`: the format words (gs_texture_names.h) worth looking for; `known`: whether a texture is.
    LoadedTextures(std::set<std::uint32_t> formats,std::function<bool(const Texture&)> known);
    // The known textures in the images that are new or changed since the last scan. The game may be writing `ram` meanwhile: an image
    // half loaded matches nothing and is taken again when it is complete.
    std::vector<Texture> scan(std::span<const std::uint8_t> ram);
    std::size_t images() const {return seen_.size();} // In the last scan.
    // A texture is at least this part of its transfer (several can share one).
    static constexpr std::size_t smallest_part=16;

private:
    std::set<std::uint32_t> formats_;std::function<bool(const Texture&)> known_;
    GsTextureNames names_; // A GS memory of its own.
    std::unordered_map<std::size_t,std::uint64_t> seen_; // By the image's address, the hash of its data.
    std::vector<std::uint8_t> copy_;
};
