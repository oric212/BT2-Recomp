// The fight HUD at its own proportions in widescreen (docs/plans/graphics/IMAGE_QUALITY_PLAN.md, step 12). The
// widescreen patch widens the fight's 3D view, and the window shows the 512-pixel frame 4/3 wider, so the HUD drawn
// over it in screen pixels is stretched too. The HUD is placed where the game computes it (measured 2026-12-13, the
// CPU fight): every piece is a record of 0x60 bytes, its flags at +0, its box at +4 (four halfwords: left, top,
// right, bottom) and its four vertices at +0x20 (32-bit integers x, y, z, w, one every 16 bytes). One loop
// (0x1137C8) hands each record to 0x113620, which turns the box into the vertices (through 0x112818 and the HUD's
// matrix); VU1 then draws them. The flags say whose a piece is: 0x20 the right player's, 0x80 a health bar's
// alpha-only mask (which reaches across the middle as the bar empties). The radar also copies the screen behind it
// into its own buffer and pastes it back; the copy's rectangle comes from 0x113510 (four halfwords).
//
// After 0x113620 each record's vertices are squeezed by one horizontal scale about the middle of its half of the
// frame: the left player's pieces about 128, the right player's and anything in the right half (the radar) about
// 384, a piece across the middle (the timer) about 256. A mask goes with its owner. So every piece keeps its shape and
// the two players' pieces sit halfway between the screen's edges and the centred 4:3 places (the user, 2026-12-13).
// The radar's copy rectangle after 0x113510 is squeezed the same way, so it reads where its paste goes. Only while a
// fight frame runs (EeRuntime::fight_step); menus and the story map stay stretched. The game's logic never reads the
// vertices back; with the setting off nothing changes.
#pragma once
#include <cstdint>
#include <span>

class EeRuntime;

namespace hud_widescreen {
constexpr unsigned frame_width=512;
constexpr std::uint32_t flag_right=0x20,flag_mask=0x80;

// The side of a piece (0 left, 1 middle, 2 right) from its flags and its vertices' left and right ends (pixels); a
// piece may reach 8 pixels past the middle and stay its half's (the HUD's shake on a hit).
int side(std::uint32_t flags,int left,int right);
// `x` squeezed by `scale` about the middle of `side`'s half of the frame (of the frame for the middle).
int squeeze(int x,int side,float scale);
// Squeezes one record's four vertices in place (`record`: 0x60 bytes as above). Pieces as wide as nine tenths of the
// frame are left as they are.
void placeRecord(std::span<std::uint8_t> record,float scale);
// Squeezes the radar copy's rectangle (four halfwords) in place.
void placeCopy(std::span<std::uint8_t> rectangle,float scale);

// Wraps 0x113620 and 0x113510 when their code is the expected one, with `scale` (3/4 for 16:9); whether it did.
bool install(EeRuntime& runtime,float scale);
// Counts for the end of the run: records placed, copy rectangles placed.
struct Counts {unsigned long long records=0,copies=0;};
Counts counts();
}
