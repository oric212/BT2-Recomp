#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>

// The fight HUD at its own proportions in widescreen (docs/plans/graphics/IMAGE_QUALITY_PLAN.md, step 12). The widescreen patch widens the fight's 3D view, and the window shows the 512-pixel frame 4/3 wider,
// so the HUD drawn over it in screen pixels is stretched too. Measured on fight frames (2026-12-13): after the scene
// and its full-screen passes, the HUD is drawn into the scene's frame without a depth test, as quads and sprites,
// some pieces through the second context (the health bars' masks, which move with the health). All of it is
// squeezed by one horizontal scale about the frame's centre, so the HUD keeps the original's 4:3 layout in the
// middle of the picture and every piece keeps its place against the others. Draws as wide as the frame (the
// depth of field's passes, fades) are left as they are. The radar copies the screen behind it 1:1 into a small
// buffer and pastes it back: a copy of less than half the frame's width from the scene's frame into another buffer,
// at its own size, reads where the squeezed paste goes (scaled copies, such as the heat shimmer's, are left).
struct HudSqueeze {
    float scale=1.0f;       // The horizontal scale (3/4 with the widescreen patch); 1 leaves every draw as it is.
    unsigned scene_fbp=~0u; // The frame (FBP) the last depth-tested draw went to: the HUD's frame.
};

// `registers`: the GS registers at the start of `data`; PRIM, PRMODECONT, PRMODE, XYOFFSET, TEST and FRAME are
// followed through it and left as they are at its end. `image_left`: the IMAGE quadwords it starts with (left
// from an earlier transfer), left as those it leaves for the next. Returns whether a HUD draw was squeezed; `copy`
// then holds the transfer with those vertices changed. Updates `squeeze.scene_fbp`.
bool squeezeHud(std::span<const std::uint8_t> data,std::array<std::uint64_t,0x64>& registers,unsigned& image_left,
                HudSqueeze& squeeze,std::vector<std::uint8_t>& copy);
