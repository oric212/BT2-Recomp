// Native pass "filtered-layers": a render pass that draws one bilinear-filtered picture over most of a PSMCT32 frame from
// a smaller buffer, without depth: how BT2's depth of field and bloom blend their blurred pictures back
// (docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md, "The effect chains native"). paraLLEl-GS bins the sprites' strips and
// runs its ubershader on every sample; here one dispatch filters each sample as the ubershader does, from the same texture
// image, samplers and phase table, and blends it with the arithmetic of "screen-layers" (shaders/filtered_layers.comp).
// GS memory is the same (runtime/tests/gpu_gs_tests.cpp).
//
// The samples of a pixel do not share one texel: an enlarging sprite's coordinates are taken per sample
// (triangle_setup.comp clears STATE_BIT_SNAP_ATTRIBUTE for it), so the filter cannot run once per pixel.
#include "gs/gpu/native/layer_state.h"
#include "gs/gpu/native/shaders/filtered_layers_spv.h"
#include <algorithm>
#include <climits>
#include <cstdlib>

namespace {
using namespace ParallelGS;

struct Push {std::uint32_t area[4],frame[4],state[4];float mapping[4],origin[4],texels[4],region[4];};
static_assert(sizeof(Push)==112);

constexpr std::uint32_t modeResolved=1,modeClampS=2,modeClampT=4;

// One axis of a sprite's mapping: texture coordinate u0 at position p0, u1 at p1 (sixteenths).
struct Axis {
    int p0,p1,u0,u1;
    int length() const {return std::abs(p1-p0);}
    int texels() const {return std::abs(u1-u0);}
    // triangle_setup.comp moves the interpolation of a sprite drawn from its far corner by a 64th of a pixel, unless its
    // size is a power of two.
    bool moved() const {const int d=p1-p0;return d>0 && (d&(d-1))!=0;}
    // The same line through both sprites' corners.
    bool continues(const Axis& o) const {
        const std::int64_t d=p1-p0,u=u1-u0,od=o.p1-o.p0,ou=o.u1-o.u0;
        return u*od==ou*d && std::int64_t(o.u0-u0)*d==std::int64_t(o.p0-p0)*u && moved()==o.moved();
    }
};
}

// Its program (also made when the passes start: gpu/pipeline_warmup.h).
void filteredLayersPrepare(Vulkan::Device& device) {nativeComputeProgram(device,filtered_layers_spv,1,sizeof(Push),0,3,1);}

// A sprite blended into a PSMCT32 frame that leaves the depth buffer alone, with a CT32 texture filtered without mip
// levels, coordinates as U and V, MODULATE or DECAL, no fog, antialiasing or dithering.
bool filteredLayersDraw(const RegisterState& registers) {
    const auto& prim=registers.prim.desc;
    const auto& ctx=registers.ctx[prim.CTXT];
    if(PRIMType(prim.PRIM)!=PRIMType::Sprite || !prim.TME || !prim.FST || prim.FGE || prim.AA1 || registers.dthe.desc.DTHE)return false;
    if(ctx.frame.desc.PSM!=PSMCT32 || !ctx.zbuf.desc.ZMSK || (ctx.test.desc.ZTE && ctx.test.desc.ZTST!=1))return false;
    return ctx.tex1.desc.MMAG && !ctx.tex1.desc.MXL && ctx.tex0.desc.TFX<=1 && ctx.tex0.desc.PSM==PSMCT32;
}

bool filteredLayers(const NativeRenderPass& pass,NativeContext& context) {
    const auto& rp=pass.rp;
    // With super-sampling on a regular grid only (4x and 16x): at 1x the renderer's pass costs little.
    const auto rate=pass.sampling_rate_x_log2;
    if(rate!=pass.sampling_rate_y_log2 || rate<1 || rate>2 || !pass.super_sample_reference)return false;
    if(rp.num_instances!=1 || rp.has_aa1 || rp.has_scanmsk || rp.feedback_mode!=RenderPass::None || !rp.num_primitives || rp.num_textures!=1)return false;
    const auto& inst=rp.instances[0];
    const auto& frame=inst.fb.frame.desc;
    if(frame.PSM!=PSMCT32 || inst.channel_shuffle || inst.sampling_rate_x_log2!=rate || inst.sampling_rate_y_log2!=rate)return false;
    // Single samples only in the texture: the renderer keeps the sprites' coordinates on whole pixels.
    const auto& texture=rp.textures[0];
    if(!texture.info.arrayed)return false;

    Push push{};
    Axis x{},y{};
    std::uint32_t tex=0;
    std::uint64_t covered=0;
    int lo_x=INT_MAX,lo_y=INT_MAX,hi_x=INT_MIN,hi_y=INT_MIN;
    for(std::uint32_t n=0;n<rp.num_primitives;++n) {
        const auto& prim=pass.primitives[n];
        constexpr std::uint32_t refused=(1u<<STATE_BIT_LINE)|(1u<<STATE_BIT_MULTISAMPLE)|(1u<<STATE_BIT_SCANMSK_EVEN)
            |(1u<<STATE_BIT_SCANMSK_ODD)|(1u<<STATE_BIT_Z_TEST)|(1u<<STATE_BIT_Z_WRITE)|(1u<<STATE_BIT_PERSPECTIVE);
        constexpr std::uint32_t needed=(1u<<STATE_BIT_SPRITE)|(1u<<STATE_BIT_SNAP_RASTER);
        if((prim.state&needed)!=needed || (prim.state&refused))return false;
        std::uint32_t state[4];
        if(!layerState(pass,n,state) || !(state[0]&layerTme))return false;
        constexpr std::uint32_t refused_tex=TEX_SAMPLER_MIPMAP_LINEAR_BIT|TEX_SAMPLE_MAPPING_BIT|TEX_SAMPLE_RESOLVED_BIT|TEX_REPLACEMENT_BIT
            |(((1u<<TEX_MAX_MIP_LEVEL_BITS)-1u)<<TEX_MAX_MIP_LEVEL_OFFSET);
        constexpr std::uint32_t needed_tex=TEX_SAMPLER_MAG_LINEAR_BIT|TEX_PER_SAMPLE_BIT;
        if((prim.tex&needed_tex)!=needed_tex || (prim.tex&refused_tex))return false;

        const auto& p0=pass.positions[3*n].pos;const auto& p1=pass.positions[3*n+1].pos;
        const auto& a0=pass.attributes[3*n];const auto& a1=pass.attributes[3*n+1];
        // Whole pixels: every sample of a pixel is covered alike.
        if(((p0.x|p0.y|p1.x|p1.y)&15)!=0)return false;
        const int rx0=std::max(std::min(p0.x,p1.x)>>4,int(prim.bb.x)),ry0=std::max(std::min(p0.y,p1.y)>>4,int(prim.bb.y));
        const int rx1=std::min((std::max(p0.x,p1.x)>>4)-1,int(prim.bb.z)),ry1=std::min((std::max(p0.y,p1.y)>>4)-1,int(prim.bb.w));
        if(rx1<rx0 || ry1<ry0)continue; // Covers nothing.
        const Axis sx{p0.x,p1.x,int(a0.uv.x),int(a1.uv.x)},sy{p0.y,p1.y,int(a0.uv.y),int(a1.uv.y)};
        // Enlarged on both axes. A shrinking sprite reads the resolved texels at whole pixels (triangle_setup.comp,
        // is_downsample); BT2's are small and stay the renderer's. At scale 1 it may turn the filter off.
        if(sx.length()<=sx.texels()+16 || sy.length()<=sy.texels()+16)return false;
        const bool resolved=sx.length()>=2*sx.texels() && sy.length()>=2*sy.texels(); // Its is_upsample.
        const std::uint32_t mode=(resolved?modeResolved:0u)|((prim.tex&TEX_SAMPLER_CLAMP_S_BIT)?modeClampS:0u)|((prim.tex&TEX_SAMPLER_CLAMP_T_BIT)?modeClampT:0u);

        // The strips are one picture: the same state, the same mapping, side by side.
        if(!covered) {
            x=sx;y=sy;tex=prim.tex;push.frame[3]=mode;
            std::copy(std::begin(state),std::end(state),std::begin(push.state));
        }
        else if(prim.tex!=tex || mode!=push.frame[3] || !std::equal(std::begin(state),std::end(state),std::begin(push.state))
                || !x.continues(sx) || !y.continues(sy) || ry0!=lo_y || ry1!=hi_y || (rx0!=hi_x+1 && rx1!=lo_x-1))return false;
        covered+=std::uint64_t(rx1-rx0+1)*std::uint64_t(ry1-ry0+1);
        lo_x=std::min(lo_x,rx0);lo_y=std::min(lo_y,ry0);hi_x=std::max(hi_x,rx1);hi_y=std::max(hi_y,ry1);
    }
    // Enough work for a dispatch (screen_layers.cpp).
    if(covered<448u*448u)return false;

    auto& gs=context.gs;
    push.area[0]=std::uint32_t(lo_x);push.area[1]=std::uint32_t(lo_y);
    push.area[2]=std::uint32_t(hi_x-lo_x+1);push.area[3]=std::uint32_t(hi_y-lo_y+1);
    push.frame[0]=frame.FBP*32u;push.frame[1]=frame.FBW;push.frame[2]=gs.get_vram_size()/4u;
    push.mapping[0]=float(x.u0)/16.0f;push.mapping[1]=float(y.u0)/16.0f;
    push.mapping[2]=float(x.u1-x.u0)/float(x.p1-x.p0);push.mapping[3]=float(y.u1-y.u0)/float(y.p1-y.p0);
    push.origin[0]=float(x.p0)/16.0f-(x.moved()?1.0f/64.0f:0.0f);push.origin[1]=float(y.p0)/16.0f-(y.moved()?1.0f/64.0f:0.0f);
    push.texels[0]=texture.info.sizes.z;push.texels[1]=texture.info.sizes.w;push.texels[2]=texture.info.bias.x;push.texels[3]=texture.info.bias.y;
    push.region[0]=texture.info.region.x;push.region[1]=texture.info.region.y;push.region[2]=texture.info.region.z;push.region[3]=texture.info.region.w;
    auto* program=nativeComputeProgram(context.device,filtered_layers_spv,1,sizeof push,0,3,1); // As filteredLayersPrepare.
    gs.record_native_work([&](Vulkan::CommandBuffer& cmd) {
        cmd.set_program(program);
        cmd.set_specialization_constant_mask(1);
        cmd.set_specialization_constant(0,1u<<(2*rate));
        cmd.set_storage_buffer(0,0,gs.get_vram_buffer());
        cmd.set_texture(0,1,*texture.view,Vulkan::StockSampler::LinearWrap);
        cmd.set_texture(0,2,*texture.view,Vulkan::StockSampler::NearestWrap);
        cmd.set_texture(0,3,gs.get_phase_lut(),Vulkan::StockSampler::NearestClamp);
        cmd.push_constants(&push,0,sizeof push);
        cmd.dispatch((push.area[2]+7)/8,(push.area[3]+7)/8,1);
    });
    return true;
}
