// A full-screen layer's GS state as the layer shaders take it (shaders/layer_shading.glsl), shared by the native passes
// "screen-layers" and "filtered-layers": its flags, the sprite's colour, the frame mask and the packed blend and alpha
// test.
#pragma once
#include "gs/gpu/native/native_pass.h"
#include <cstdint>

constexpr std::uint32_t layerTme=1,layerTcc=2,layerModulate=4,layerPalette=8,layerTexelSamples=16,layerAbe=32,layerAte=64,layerDate=128,
    layerDatm=256,layerPabe=512,layerColclamp=1024,layerFba=2048;

inline std::uint32_t layerBits(std::uint32_t value,int offset,int count) {return (value>>offset)&((1u<<count)-1u);}

// Fills `out` from a primitive's state; false when the layer shaders do not cover it (fog, dithering, another texture
// function than MODULATE or DECAL, a reserved blend factor).
inline bool layerState(const NativeRenderPass& pass,std::uint32_t n,std::uint32_t (&out)[4]) {
    using namespace ParallelGS;
    const auto& prim=pass.primitives[n];
    const auto& state=pass.rp.states[layerBits(prim.state,STATE_INDEX_BIT_OFFSET,STATE_INDEX_BIT_COUNT)];
    const auto blend=state.blend_mode;
    if((state.combiner&COMBINER_FOG_BIT) || (blend&BLEND_MODE_DTHE_BIT))return false;
    const auto combiner=layerBits(state.combiner,COMBINER_MODE_OFFSET,COMBINER_MODE_BITS);
    const bool tme=(state.combiner&COMBINER_TME_BIT)!=0;
    if(tme && combiner!=COMBINER_MODULATE && combiner!=COMBINER_DECAL)return false;
    const auto a=layerBits(blend,BLEND_MODE_A_MODE_OFFSET,2),b=layerBits(blend,BLEND_MODE_B_MODE_OFFSET,2);
    const auto c=layerBits(blend,BLEND_MODE_C_MODE_OFFSET,2),d=layerBits(blend,BLEND_MODE_D_MODE_OFFSET,2);
    if((blend&BLEND_MODE_ABE_BIT) && (a==3 || b==3 || c==3 || d==3))return false;
    std::uint32_t flags=0;
    if(tme)flags|=layerTme|(combiner==COMBINER_MODULATE?layerModulate:0u)|((state.combiner&COMBINER_TCC_BIT)?layerTcc:0u);
    if(blend&BLEND_MODE_ABE_BIT)flags|=layerAbe;
    if(blend&BLEND_MODE_ATE_BIT)flags|=layerAte;
    if(blend&BLEND_MODE_DATE_BIT)flags|=layerDate;
    if(blend&BLEND_MODE_DATM_BIT)flags|=layerDatm;
    if(blend&BLEND_MODE_PABE_BIT)flags|=layerPabe;
    if(blend&BLEND_MODE_COLCLAMP_BIT)flags|=layerColclamp;
    if(blend&BLEND_MODE_FB_ALPHA_BIT)flags|=layerFba;
    out[0]=flags;
    out[1]=pass.attributes[3*n].rgba; // A sprite is flat: the renderer takes its first vertex's colour.
    out[2]=prim.fbmsk;
    out[3]=a|(b<<2)|(c<<4)|(d<<6)|(layerBits(prim.alpha,ALPHA_AFIX_OFFSET,8)<<8)|(layerBits(prim.alpha,ALPHA_AREF_OFFSET,8)<<16)
        |(layerBits(blend,BLEND_MODE_ATE_MODE_OFFSET,3)<<24)|(layerBits(blend,BLEND_MODE_AFAIL_MODE_OFFSET,2)<<27);
    return true;
}
