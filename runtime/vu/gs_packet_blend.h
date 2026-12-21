// In-between frames for 60 fps battles: the GS packets the game builds itself (VIF1 DIRECT blocks: effects
// such as a fighter's aura or dust, the sky, the radar, already projected to the screen) set in between two
// frames, so that they stay with the blended fighters and camera (docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md,
// the user's report of 2026-11-03: an aura left where the newer frame has it covered a body drawn halfway).
// The blocks of the two lists are aligned by their opening GIF tag. In a pair that differs, each GIF tag that
// writes vertices is a unit, known by its tag and the PRIM and TEX0 it draws with; a unit of the newer list takes
// the nearest unused unit of the older one with the same key and vertex count (an aura's flames come and go and
// change order, so the place in the block is no identity), when every vertex moved at most `max_pixels` and all
// alike (within a quarter of that around the first vertex's move: a polygon the game clips anew each frame, as
// the sky's, has its corners on other edges). Units that share a vertex position anywhere in the list (the sky's
// polygons, each in a block of its own) are blended only all together; the corners of the frame the game cuts polygons
// to join nothing (whatever covers one has a vertex there: a flash over the whole screen, the sky). Paired vertices get their screen position
// and depth blended at t, and textured, blended triangles their colours (a glow's brightness, a fading puff), unless one
// changes by more than half of full strength; texture coordinates and fog stay the newer frame's, as does everything else;
// at t = 1 the result is the newer list exactly.
// Debris whose pieces each keep a colour of their own is paired by it; a kind the older frame has with its texture at
// another place in GS memory only is paired with that one (2026-12-21, fight 3's super attack).
// What stands still in the world (2026-12-21, the destroyed Namek's lava fountains and plane): the lists hold both
// frames' cameras, and a drawn vertex has its depth, so where the older frame had a fixed point is known (within 0.1
// pixel). A unit whose older one is there goes through the in-between camera itself, as the stage VU1 draws does; so
// do units without a partner in such a mesh or of a kind that mostly keeps to the world (a segment that came into view, a
// polygon clipped anew). The rest pair by their own motion, over the screen or in the world, whichever is
// less, and a partner much farther than is usual for the kind is refused.
#pragma once
#include "vu/vif1_blend.h"
#include <array>
#include <cstdint>
#include <span>
#include <vector>

// A camera block's matrix from the world to the screen (row vectors, 1/1 pixels and depth after the division by w) in
// both frames and as blended; `at`: the block's place in the newer list. It holds for the packets after it.
struct GsPacketCamera {std::size_t at=0;std::array<float,16> older{},newer{},blend{};};

// Blends `out` (the newer list, its changed DIRECT blocks copied: vu/vif1_blend.h) at t against `older`; returns the
// vertices blended. The lists' DIRECT blocks (walkVif1) when known, else found here.
std::size_t blendGsPackets(Vif1Overlay& out,std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,float t,
                           const std::vector<Vif1Unpack>* older_blocks=nullptr,const std::vector<Vif1Unpack>* newer_blocks=nullptr,
                           const std::vector<GsPacketCamera>* cameras=nullptr,float max_pixels=128.0f);
