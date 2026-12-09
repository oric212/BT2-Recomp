#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>

// Drawn palettes painted on the CPU (docs/plans/graphics/HD_TEXTURES_PLAN.md, "Drawn palettes painted"): the game builds
// the fighters' lit palettes on the GS, a 64 x 64 sprite copying a 32-bit area it uploaded into the palette's page
// (measured 2026-12-09: every draw over the fighters' palette pages in a fight). The texture names follow GS memory
// from the uploads alone, so such a palette was read from a copy of the renderer's memory one to three frames old,
// and a palette the game swapped within a frame was named by the old one (Turles' face without its lines, Frieza's
// dome red). The painter draws those sprites into the names' copy of GS memory with the GS's own rules, so the
// palette is known at the CLUT load; anything outside what it models is refused with its reason and left to the copy.
//
// Modelled: sprites; 32-bit frames (PSMCT32) with FBMSK and FBA; untextured, or textured from a PSMCT32 texture with
// UV coordinates, nearest sampling, any wrap mode and any texture function; alpha blending (any A, B, C, D, FIX) with
// PABE and COLCLAMP; the Z test set to always pass with Z writes masked; no alpha or destination alpha test, fog or
// antialiasing. GS behaviour adapted from the public GS documentation and PCSX2's software renderer (not copied).
namespace palette_painter {

struct Vertex {std::uint64_t xyz,rgbaq,uv;};

// Why the primitive of PRIM `prim` (its attributes as PRMODECONT selects them) and `type` is not painted, with the
// GS registers `regs` (indexed by GS register number); nullptr when it is.
const char* refusal(const std::array<std::uint64_t,0x64>& regs,std::uint64_t prim,unsigned type);

// Whether the primitive's result depends on what the frame holds where it draws: a write mask, or blending that reads
// the destination (A - B) * C + D with Cd or Ad in it, except (Cs - Cd) * 128 + Cd, which is Cs.
bool readsFrame(const std::array<std::uint64_t,0x64>& regs,std::uint64_t prim);

// The pixels a sprite from `a` to `b` covers (window coordinates, inclusive) inside `scissor` (x0, x1, y0, y1); none when
// it covers none. The GS draws a pixel whose top-left corner lies inside the sprite's left and top edges and before its
// right and bottom ones.
struct Area {int x0,y0,x1,y1;};
std::optional<Area> spriteArea(const Vertex& a,const Vertex& b,std::uint64_t offset,const std::array<int,4>& scissor);

// The texture area a textured sprite reads (texels, inclusive, before wrapping is applied: the whole texture when it
// wraps), for the caller's check that its source is known.
Area textureArea(const std::array<std::uint64_t,0x64>& regs,std::uint64_t prim,const Vertex& a,const Vertex& b,const Area& pixels);

// Paints the sprite into `memory` (GS memory as 32-bit words, 4 MB) over `pixels` (from spriteArea). The colour is the
// second vertex's, as the GS takes it.
void paintSprite(std::span<std::uint32_t> memory,const std::array<std::uint64_t,0x64>& regs,std::uint64_t prim,
                 const Vertex& a,const Vertex& b,const Area& pixels);

}
