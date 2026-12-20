// Native pass "screen-layers": render passes of whole-pixel sprites into a PSMCT32 frame without depth, each untextured
// or reading a CT32 or T8H texture one texel per pixel without filtering (docs/plans/graphics/
// NATIVE_FIGHT_RENDERING_PLAN.md, "Revision of 2026-12-15", step B). A fight frame draws about twenty such full-screen
// layers into the frame and the depth buffer's memory (the depth's tint, alpha clears and copies); paraLLEl-GS's
// ubershader shades all samples of every pixel for each, about 0.2 ms a layer at 16x. Here each pixel runs the render
// pass's layers in order on its own samples with the ubershader's arithmetic, and is stored as its tiles are
// (shaders/screen_layers.comp): the same GS memory at 1x and 16x (runtime/tests/gpu_gs_tests.cpp; a fight's 1,300
// flips). Only the fade at a fight's start differs, by one level, where paraLLEl-GS's own result changes with where
// its render passes break (the draw kinds split them).
#include "gs/gpu/native/native_pass.h"
#include "gs/gpu/native/shaders/screen_layers_spv.h"
#include <algorithm>
#include <climits>
#include <vector>

namespace {
using namespace ParallelGS;

struct Layer {std::uint32_t rect[4],texture[4],state[4];};
struct Push {std::uint32_t area[4],frame[4],memory[4];};

constexpr std::uint32_t flagTme=1,flagTcc=2,flagModulate=4,flagPalette=8,flagTexelSamples=16,flagAbe=32,flagAte=64,flagDate=128,
    flagDatm=256,flagPabe=512,flagColclamp=1024,flagFba=2048;
constexpr std::uint32_t maxLayers=64;

std::uint32_t bits(std::uint32_t value,int offset,int count) {return (value>>offset)&((1u<<count)-1u);}
int floorDiv16(int v) {return v>>4;}
}

// Its program (also made when the passes start: gpu/pipeline_warmup.h).
void screenLayersPrepare(Vulkan::Device& device) {nativeComputeProgram(device,screen_layers_spv,2,sizeof(Push),0,0,1);}

// A sprite into a PSMCT32 frame that leaves the depth buffer alone, untextured or with a CT32 or T8H (CT32 palette, CSM1)
// texture read without filtering or mip levels, MODULATE or DECAL, no fog, antialiasing or dithering.
bool screenLayersDraw(const RegisterState& registers) {
    const auto& prim=registers.prim.desc;
    const auto& ctx=registers.ctx[prim.CTXT];
    if(PRIMType(prim.PRIM)!=PRIMType::Sprite || prim.FGE || prim.AA1 || registers.dthe.desc.DTHE)return false;
    if(ctx.frame.desc.PSM!=PSMCT32 || !ctx.zbuf.desc.ZMSK || (ctx.test.desc.ZTE && ctx.test.desc.ZTST!=1))return false;
    if(!prim.TME)return true;
    const auto& tex0=ctx.tex0.desc;
    if(ctx.tex1.desc.MMAG || ctx.tex1.desc.MXL || tex0.TFX>1)return false;
    return tex0.PSM==PSMCT32 || (tex0.PSM==PSMT8H && tex0.CPSM==PSMCT32 && tex0.CSM==0 && tex0.CSA==0);
}

bool screenLayers(const NativeRenderPass& pass,NativeContext& context) {
    const auto& rp=pass.rp;
    if(pass.sampling_rate_x_log2!=pass.sampling_rate_y_log2 || pass.sampling_rate_x_log2>2
       || (pass.sampling_rate_x_log2 && !pass.super_sample_reference))return false;
    if(rp.num_instances!=1 || rp.has_aa1 || rp.has_scanmsk || rp.feedback_mode!=RenderPass::None || !rp.num_primitives)return false;
    const auto& inst=rp.instances[0];
    const auto& frame=inst.fb.frame.desc;
    if(frame.PSM!=PSMCT32)return false;
    // inst.z_write may stay set from the frame's earlier draws; each primitive's depth writes are refused below.
    if(inst.channel_shuffle)return false;
    if(inst.sampling_rate_x_log2!=pass.sampling_rate_x_log2 || inst.sampling_rate_y_log2!=pass.sampling_rate_y_log2)return false;
    // The renderer's shading variant has texture arrays when any texture of the pass is super-sampled; its sprites'
    // coordinates are then taken per sample even where the raster is snapped (gs_renderer.cpp, ubershader.comp).
    bool array_variant=false;
    for(std::uint32_t t=0;t<rp.num_textures;++t)array_variant=array_variant || rp.textures[t].info.arrayed;

    std::vector<Layer> layers;
    std::uint64_t covered=0;
    int lo_x=INT_MAX,lo_y=INT_MAX,hi_x=INT_MIN,hi_y=INT_MIN;
    for(std::uint32_t n=0;n<rp.num_primitives;++n) {
        const auto& prim=pass.primitives[n];
        // Sprites only, without depth test or writes (a layer's depth test ALWAYS is no test: the renderer marks only
        // the others).
        constexpr std::uint32_t refused=(1u<<STATE_BIT_LINE)|(1u<<STATE_BIT_MULTISAMPLE)|(1u<<STATE_BIT_SCANMSK_EVEN)
            |(1u<<STATE_BIT_SCANMSK_ODD)|(1u<<STATE_BIT_Z_TEST)|(1u<<STATE_BIT_Z_WRITE);
        if(!(prim.state&(1u<<STATE_BIT_SPRITE)) || (prim.state&refused))return false;
        const auto& state=rp.states[(prim.state>>STATE_INDEX_BIT_OFFSET)&((1u<<STATE_INDEX_BIT_COUNT)-1u)];
        const auto blend=state.blend_mode;
        if((state.combiner&COMBINER_FOG_BIT) || (blend&BLEND_MODE_DTHE_BIT))return false;
        const auto combiner=bits(state.combiner,COMBINER_MODE_OFFSET,COMBINER_MODE_BITS);
        const bool tme=(state.combiner&COMBINER_TME_BIT)!=0;
        if(tme && combiner!=COMBINER_MODULATE && combiner!=COMBINER_DECAL)return false;
        const auto a=bits(blend,BLEND_MODE_A_MODE_OFFSET,2),b=bits(blend,BLEND_MODE_B_MODE_OFFSET,2);
        const auto c=bits(blend,BLEND_MODE_C_MODE_OFFSET,2),d=bits(blend,BLEND_MODE_D_MODE_OFFSET,2);
        if((blend&BLEND_MODE_ABE_BIT) && (a==3 || b==3 || c==3 || d==3))return false;

        // Whole pixels: every sample of a pixel is covered alike.
        const auto& p0=pass.positions[3*n].pos;const auto& p1=pass.positions[3*n+1].pos;
        if(((p0.x|p0.y|p1.x|p1.y)&15)!=0)return false;
        const int rx0=std::max(std::min(p0.x,p1.x)>>4,int(prim.bb.x)),ry0=std::max(std::min(p0.y,p1.y)>>4,int(prim.bb.y));
        const int rx1=std::min((std::max(p0.x,p1.x)>>4)-1,int(prim.bb.z)),ry1=std::min((std::max(p0.y,p1.y)>>4)-1,int(prim.bb.w));
        if(rx1<rx0 || ry1<ry0)continue; // Covers nothing.

        Layer layer{{std::uint32_t(rx0),std::uint32_t(ry0),std::uint32_t(rx1),std::uint32_t(ry1)},{},{}};
        std::uint32_t flags=0;
        if(tme) {
            // Texture coordinates as U and V (an untextured sprite's ST and Q change nothing: its colour is flat).
            if(prim.state&(1u<<STATE_BIT_PERSPECTIVE))return false;
            // One texel per pixel at the texels' middles: each sample reads its own sample of its pixel's texel, as the
            // renderer's phase table gives a copy at scale 1 (ubershader.comp, sample_texture).
            if(prim.tex&(TEX_SAMPLER_MAG_LINEAR_BIT|TEX_SAMPLER_MIN_LINEAR_BIT|TEX_SAMPLER_MIPMAP_LINEAR_BIT|TEX_SAMPLE_MAPPING_BIT
                         |TEX_REPLACEMENT_BIT|(((1u<<TEX_MAX_MIP_LEVEL_BITS)-1u)<<TEX_MAX_MIP_LEVEL_OFFSET)))return false;
            const std::uint32_t texture=bits(prim.tex,TEX_TEXTURE_INDEX_OFFSET,TEX_TEXTURE_INDEX_BITS);
            if(texture>=rp.num_textures)return false;
            const auto& tex0=pass.tex0[texture];
            const auto& info=rp.textures[texture].info;
            const bool palette=tex0.PSM==PSMT8H;
            if(!(tex0.PSM==PSMCT32 || (palette && tex0.CPSM==PSMCT32 && tex0.CSM==0 && tex0.CSA==0)))return false;
            const auto& a0=pass.attributes[3*n];const auto& a1=pass.attributes[3*n+1];
            if(int(a1.uv.x)-int(a0.uv.x)!=p1.x-p0.x || int(a1.uv.y)-int(a0.uv.y)!=p1.y-p0.y)return false;
            if(((int(a0.uv.x)-p0.x)&15)!=8 || ((int(a0.uv.y)-p0.y)&15)!=8)return false;
            const int ox=floorDiv16(int(a0.uv.x)-p0.x),oy=floorDiv16(int(a0.uv.y)-p0.y);
            // The texels read lie inside the texture (and inside a clamp's region): no wrap or clamp to follow.
            const int u0=rx0+ox,u1=rx1+ox,v0=ry0+oy,v1=ry1+oy;
            if(u0<0 || v0<0 || u1>=(1<<tex0.TW) || v1>=(1<<tex0.TH))return false;
            if((prim.tex&TEX_SAMPLER_CLAMP_S_BIT) && (float(u0)<info.region.x || float(u1)>info.region.z))return false;
            if((prim.tex&TEX_SAMPLER_CLAMP_T_BIT) && (float(v0)<info.region.y || float(v1)>info.region.w))return false;
            if(ox<-32768 || ox>32767 || oy<-32768 || oy>32767)return false;
            // Which texel each sample reads (ubershader.comp: the snap states, then sample_texture). A super-sampled
            // texture through the phase table: each sample at its own coordinates reads its own sample of the texel.
            // A texture of single samples: the pixel's texel only where the coordinates are snapped to the pixel; at
            // each sample's own coordinates half the samples would read the next texel.
            const bool snap_raster=(prim.state&(1u<<STATE_BIT_SNAP_RASTER))!=0,snap_attribute=(prim.state&(1u<<STATE_BIT_SNAP_ATTRIBUTE))!=0;
            const bool super_sampled=pass.sampling_rate_x_log2!=0;
            if(super_sampled && info.arrayed) {
                if(!(prim.tex&TEX_PER_SAMPLE_BIT) || (prim.tex&TEX_SAMPLE_RESOLVED_BIT) || snap_attribute)return false;
                flags|=flagTexelSamples;
            }
            else if(super_sampled && !(snap_attribute || (snap_raster && !array_variant)))return false;
            layer.texture[0]=tex0.TBP0;layer.texture[1]=tex0.TBW;
            layer.texture[2]=(std::uint32_t(ox)&0xFFFFu)|(std::uint32_t(oy)<<16);layer.texture[3]=tex0.CBP;
            flags|=flagTme|(combiner==COMBINER_MODULATE?flagModulate:0u)|((state.combiner&COMBINER_TCC_BIT)?flagTcc:0u)|(palette?flagPalette:0u);
        }
        if(blend&BLEND_MODE_ABE_BIT)flags|=flagAbe;
        if(blend&BLEND_MODE_ATE_BIT)flags|=flagAte;
        if(blend&BLEND_MODE_DATE_BIT)flags|=flagDate;
        if(blend&BLEND_MODE_DATM_BIT)flags|=flagDatm;
        if(blend&BLEND_MODE_PABE_BIT)flags|=flagPabe;
        if(blend&BLEND_MODE_COLCLAMP_BIT)flags|=flagColclamp;
        if(blend&BLEND_MODE_FB_ALPHA_BIT)flags|=flagFba;
        layer.state[0]=flags;
        layer.state[1]=pass.attributes[3*n].rgba; // A sprite is flat: the renderer takes its first vertex's colour.
        layer.state[2]=prim.fbmsk;
        layer.state[3]=a|(b<<2)|(c<<4)|(d<<6)|(bits(prim.alpha,ALPHA_AFIX_OFFSET,8)<<8)|(bits(prim.alpha,ALPHA_AREF_OFFSET,8)<<16)
            |(bits(blend,BLEND_MODE_ATE_MODE_OFFSET,3)<<24)|(bits(blend,BLEND_MODE_AFAIL_MODE_OFFSET,2)<<27);

        // A strip beside the last one with the same state and texel offset joins it.
        covered+=std::uint64_t(rx1-rx0+1)*std::uint64_t(ry1-ry0+1);
        lo_x=std::min(lo_x,rx0);lo_y=std::min(lo_y,ry0);hi_x=std::max(hi_x,rx1);hi_y=std::max(hi_y,ry1);
        if(!layers.empty()) {
            auto& last=layers.back();
            const bool same=std::equal(std::begin(last.texture),std::end(last.texture),std::begin(layer.texture))
                && std::equal(std::begin(last.state),std::end(last.state),std::begin(layer.state));
            if(same && last.rect[1]==layer.rect[1] && last.rect[3]==layer.rect[3] && last.rect[2]+1==layer.rect[0]) {last.rect[2]=layer.rect[2];continue;}
            if(same && last.rect[0]==layer.rect[0] && last.rect[2]==layer.rect[2] && last.rect[3]+1==layer.rect[1]) {last.rect[3]=layer.rect[3];continue;}
        }
        if(layers.size()==maxLayers)return false;
        layers.push_back(layer);
    }
    if(layers.empty())return false;
    // Enough work for a dispatch: its fixed cost is more than the renderer takes for a little area (glow.cpp measured
    // about 0.07 ms); a screen of layers is where it pays.
    if(covered<512u*448u)return false;

    auto& gs=context.gs;
    auto& device=context.device;
    Vulkan::BufferCreateInfo info{};info.domain=Vulkan::BufferDomain::LinkedDeviceHost;
    info.size=layers.size()*sizeof(Layer);info.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    const auto buffer=device.create_buffer(info,layers.data());
    const std::uint32_t width=std::uint32_t(hi_x-lo_x+1),height=std::uint32_t(hi_y-lo_y+1);
    const std::uint32_t samples=1u<<(pass.sampling_rate_x_log2+pass.sampling_rate_y_log2);
    const Push push{{std::uint32_t(lo_x),std::uint32_t(lo_y),width,height},
                    {frame.FBP*32u,frame.FBW,std::uint32_t(layers.size()),pass.super_sample_reference?1u:0u},
                    {gs.get_vram_size()/4u,0,0,0}};
    auto* program=nativeComputeProgram(device,screen_layers_spv,2,sizeof push,0,0,1); // As screenLayersPrepare.
    gs.record_native_work([&](Vulkan::CommandBuffer& cmd) {
        cmd.set_program(program);
        cmd.set_specialization_constant_mask(1);
        cmd.set_specialization_constant(0,samples);
        cmd.set_storage_buffer(0,0,gs.get_vram_buffer());
        cmd.set_storage_buffer(0,1,*buffer);
        cmd.push_constants(&push,0,sizeof push);
        cmd.dispatch((width+7)/8,(height+7)/8,1);
    });
    return true;
}
