// Native pass "ink-band": the ink outline's band put into the frame's alpha per sample, for the outline "Fine"
// (docs/plans/graphics/HYBRID_RENDERING_PLAN.md step 2). After the edge buffer (native pass ink-edges), BT2's fights
// clear the frame's alpha over a rectangle and copy the edge buffer into it three times, 2, 0 and 1 game pixels down
// (alpha 0x30, 0x30 and 0x80 where an edge is, by an alpha test that skips the rest); the next draw darkens the frame
// by that alpha. Those whole-pixel copies make the band step at the game's pixels however fine the edges are. With
// the outline "Fine" the edge pass makes a thin edge buffer, and this pass writes the alpha from it per sample instead
// of the clear and the copies, with soft sides (shaders/ink_band.comp). With super-sampling
// only.
#include "gs/gpu/native/native_pass.h"
#include "gs/gpu/native/native_passes.h"
#include "gs/gpu/native/shaders/ink_band_spv.h"
#include <algorithm>
#include <climits>

namespace {
using namespace ParallelGS;

struct Push {std::uint32_t origin[2],size[2],frame,frame_width,edges,edges_width,plane,strength;};
// The alpha where edges are all around a sample: the thin band needs more than the game's 0x80 to darken as much as
// its band three game pixels tall.
constexpr std::uint32_t band_strength=0xFF;

int floorDiv16(int v) {return v>>4;} // Arithmetic: rounds toward minus infinity.
}

void inkBandPrepare(Vulkan::Device& device) {nativeComputeProgram(device,ink_band_spv,1,sizeof(Push),0,0,1);}

// Sprites into a PSMCT32 frame writing only its alpha, without fog, antialiasing or a destination alpha test: flat ones
// (the clear) or ones reading a PSMCT16 texture with an alpha test (the copies).
bool inkBandDraw(const RegisterState& registers) {
    const auto& prim=registers.prim.desc;
    const auto& ctx=registers.ctx[prim.CTXT];
    if(PRIMType(prim.PRIM)!=PRIMType::Sprite || prim.FGE || prim.AA1 || ctx.frame.desc.PSM!=PSMCT32
       || std::uint32_t(ctx.frame.desc.FBMSK)!=0x00FFFFFFu || ctx.test.desc.DATE)return false;
    if(!prim.TME)return !ctx.test.desc.ATE;
    return ctx.tex0.desc.PSM==PSMCT16 && ctx.test.desc.ATE;
}

bool inkBand(const NativeRenderPass& pass,NativeContext& context) {
    if(inkOutline()!=InkOutline::Fine || !context.ink_edges_on || !pass.sampling_rate_x_log2
       || pass.sampling_rate_x_log2!=pass.sampling_rate_y_log2 || pass.sampling_rate_x_log2>2 || !pass.super_sample_reference)return false;
    const auto& rp=pass.rp;
    // The copies read the edge buffer as one or two texture entries (the last copy's TEXA differs).
    if(rp.num_instances!=1 || !rp.num_textures || rp.num_textures>2 || rp.has_aa1 || rp.has_scanmsk
       || rp.feedback_mode!=RenderPass::None || rp.num_primitives<2)return false;
    const auto& inst=rp.instances[0];
    const auto& frame=inst.fb.frame.desc;
    const auto& edges=pass.tex0[0];
    if(frame.PSM!=PSMCT32 || inst.z_write || inst.channel_shuffle || edges.TBP0==frame.FBP*32u
       || inst.sampling_rate_x_log2!=pass.sampling_rate_x_log2 || inst.sampling_rate_y_log2!=pass.sampling_rate_y_log2)return false;
    for(std::uint32_t t=0;t<rp.num_textures;++t)
        if(pass.tex0[t].PSM!=PSMCT16 || pass.tex0[t].TBP0!=edges.TBP0 || pass.tex0[t].TBW!=edges.TBW)return false;

    // First the clear: flat sprites of alpha 0 on whole pixels tiling a rectangle. Then the copies: sprites reading the
    // edge buffer one texel per pixel, 0 to 2 game pixels down, inside that rectangle.
    int lo_x=INT_MAX,lo_y=INT_MAX,hi_x=INT_MIN,hi_y=INT_MIN;
    std::uint64_t area=0;
    std::uint32_t clears=0,copies=0;
    for(std::uint32_t n=0;n<rp.num_primitives;++n) {
        const auto& prim=pass.primitives[n];
        if(!(prim.state&(1u<<STATE_BIT_SPRITE)) || prim.fbmsk!=0x00FFFFFFu)return false;
        const auto& state=rp.states[(prim.state>>STATE_INDEX_BIT_OFFSET)&((1u<<STATE_INDEX_BIT_COUNT)-1u)];
        if(state.combiner&COMBINER_FOG_BIT)return false;
        const auto& p0=pass.positions[3*n].pos;
        const auto& p1=pass.positions[3*n+1].pos;
        const auto& bb=prim.bb;
        if(bb.z<bb.x || bb.w<bb.y)return false;
        if(!(state.combiner&COMBINER_TME_BIT)) {
            if(copies || (state.blend_mode&BLEND_MODE_ATE_BIT) || ((p0.x|p0.y|p1.x|p1.y)&((1<<PGS_SUBPIXEL_BITS)-1)))return false;
            if((pass.attributes[3*n].rgba>>24) || (pass.attributes[3*n+1].rgba>>24))return false;
            for(std::uint32_t m=0;m<n;++m) {
                const auto& o=pass.primitives[m].bb;
                if(bb.x<=o.z && o.x<=bb.z && bb.y<=o.w && o.y<=bb.w)return false;
            }
            lo_x=std::min<int>(lo_x,bb.x);lo_y=std::min<int>(lo_y,bb.y);hi_x=std::max<int>(hi_x,bb.z);hi_y=std::max<int>(hi_y,bb.w);
            area+=std::uint64_t(bb.z-bb.x+1)*std::uint64_t(bb.w-bb.y+1);
            ++clears;
            continue;
        }
        if(!clears || !(state.blend_mode&BLEND_MODE_ATE_BIT) || (prim.state&(1u<<STATE_BIT_PERSPECTIVE)))return false;
        const auto& a0=pass.attributes[3*n];
        const auto& a1=pass.attributes[3*n+1];
        if(int(a1.uv.x)-int(a0.uv.x)!=p1.x-p0.x || int(a1.uv.y)-int(a0.uv.y)!=p1.y-p0.y)return false; // One texel a pixel.
        const int down=floorDiv16(int(a0.uv.y)-p0.y);
        if(floorDiv16(int(a0.uv.x)-p0.x)!=0 || down<0 || down>2)return false;
        if(bb.x<lo_x || bb.y<lo_y || bb.z>hi_x || bb.w>hi_y)return false;
        ++copies;
    }
    if(!copies || area!=std::uint64_t(hi_x-lo_x+1)*std::uint64_t(hi_y-lo_y+1))return false;

    auto& gs=context.gs;
    const Push push{{std::uint32_t(lo_x),std::uint32_t(lo_y)},{std::uint32_t(hi_x-lo_x+1),std::uint32_t(hi_y-lo_y+1)},
                    frame.FBP*32u,frame.FBW,edges.TBP0,edges.TBW,gs.get_vram_size()/4u,band_strength};
    const std::uint32_t samples=1u<<(inst.sampling_rate_x_log2+inst.sampling_rate_y_log2); // A constant of the shader.
    auto* program=nativeComputeProgram(context.device,ink_band_spv,1,sizeof push,0,0,1); // As inkBandPrepare.
    gs.record_native_work([&](Vulkan::CommandBuffer& cmd) {
        cmd.set_program(program);
        cmd.set_specialization_constant_mask(1);
        cmd.set_specialization_constant(0,samples);
        cmd.set_storage_buffer(0,0,gs.get_vram_buffer());
        cmd.push_constants(&push,0,sizeof push);
        cmd.dispatch((push.size[0]+7)/8,(push.size[1]+7)/8,1);
    });
    return true;
}
