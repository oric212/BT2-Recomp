// How much of a fight frame's GS output is the same as the frame before (BT2_SAME_OUTPUT_LOG; the measurement for
// cheaper in-between pictures, docs/plans/graphics/NATIVE_FIGHT_RENDERING_PLAN.md, "Redraw only what moves").
// A frame's output is its GS transfers in order (each VU1 kick's packet, each DIRECT block, each PATH3 transfer).
// A transfer of the newer frame is unchanged when the older frame has an equal one (matched by content, not order).
// The changed transfers of both frames give the screen area that moves: the box around their vertices (XYZ2/XYZF2 in PACKED, REGLIST and A+D), against the box around all vertices.
#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

struct SameOutput {
    std::size_t transfers=0,same_transfers=0,bytes=0,same_bytes=0;
    std::size_t image_bytes=0,same_image_bytes=0; // Of the bytes, those in IMAGE data (texture uploads).
    double changed_area=0;   // The box around the changed transfers' vertices, as a share of the box around all (0 to 1).
};

// The box around a GS transfer's vertices in the GS's primitive coordinates (pixels; XYOFFSET not removed).
struct GsVertexBox {
    float x0=1e9f,y0=1e9f,x1=-1e9f,y1=-1e9f;
    bool empty() const {return x0>x1;}
    void add(float x,float y) {x0=x<x0?x:x0;y0=y<y0?y:y0;x1=x>x1?x:x1;y1=y>y1?y:y1;}
    void add(const GsVertexBox& b) {if(!b.empty()) {add(b.x0,b.y0);add(b.x1,b.y1);}}
    double area() const {return empty()?0.0:double(x1-x0)*double(y1-y0);}
    std::size_t image_bytes=0; // The transfer's IMAGE data.
};
GsVertexBox gsVertexBox(std::span<const std::uint8_t> transfer);

SameOutput compareOutput(const std::vector<std::span<const std::uint8_t>>& older,const std::vector<std::span<const std::uint8_t>>& newer);
