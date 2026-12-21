// Native pass "fighters": the fighters' render passes rasterized in compute (docs/plans/graphics/
// NATIVE_FIGHT_RENDERING_PLAN.md, "Revision of 2026-12-15", step 6), in both renderers. A fighter's piece is two layers
// at the same positions: an opaque base ((Cs - Cd) x FIX / 128 + Cd with FIX 0x80, depth written) and the cel shading
// subtracted from it ((0 - Cs) x FIX / 128 + Cd, RGB only). The triangles go to the GPU with a list per 8 x 8 pixel
// tile made here; shaders/fighters.comp takes each tile's triangles in order into paraLLEl-GS's samples: coverage, the
// depth test and depth writes per sample, both layers' colour once per pixel. Not exact against the renderer (it
// shades per sample); checked by pictures and by GS memory within limits.
#include "gs/gpu/native/native_pass.h"
#include "gs/gpu/native/shaders/fighters_spv.h"
#include "device.hpp"
#include <algorithm>
#include <climits>
#include <cstring>
#include <memory>
#include <vector>

namespace {
using namespace ParallelGS;

constexpr std::uint32_t flagPerspective=1,flagTcc=2,flagDecal=4,flagSubtract=8; // A batch's.
// shaders/fighters.comp
constexpr std::uint32_t shaderGouraud=1,shaderPerspective=2,shaderTcc=4,shaderDecal=8,shaderSubtract=16,shaderLayered=32,
    shaderZgreater=64,shaderZwrite=128,shaderKeepAlpha=256,shaderPerspective2=512;
constexpr std::uint32_t slotCount=16;

struct Vertex {std::int32_t x,y;std::uint32_t z,rgba;float s,t,q,s2,t2,q2;}; // s2, t2, q2: the cel-shading layer's (Draw).
struct Triangle {
    std::int32_t x[4],y[4];
    std::uint32_t z[4],rgba[4];
    float s[4],t[4],q[4],s2[4],t2[4],q2[4];
    std::uint32_t info[4];
};
struct Slot {float scale[4],size[4],region[4],gain[4],offset[4];};
struct Uniforms {std::uint32_t area[4],buffers[4],memory[4];Slot slots[slotCount];};
struct SlotKey {
    std::uint32_t texture;bool clamp_s,clamp_t,linear;
    bool operator==(const SlotKey&) const=default;
};

// Consecutive triangles drawn with the same texture and state.
struct Batch {
    std::uint32_t first,count,texture,flags,fix,write_mask;
    bool clamp_s,clamp_t,linear,depth_write,greater;
    bool same(const Batch& o) const {
        return texture==o.texture && flags==o.flags && fix==o.fix && write_mask==o.write_mask && clamp_s==o.clamp_s
            && clamp_t==o.clamp_t && linear==o.linear && depth_write==o.depth_write && greater==o.greater;
    }
};

std::uint32_t mode(std::uint32_t blend_mode,int offset,int bits) {return (blend_mode>>offset)&((1u<<bits)-1u);}

// Whether a run of draws (fighters()) has no room for `more` textures.
template<class Run> bool run_full(const Run& run,int more) {return run.keys.size()+std::size_t(more)>slotCount;}
}

// A triangle, strip or fan with a texture, depth-tested (greater or equal, or greater) into a PSMCT32 frame over a
// 24-bit depth buffer: MODULATE or DECAL, one mip level, no fog, antialiasing, alpha or destination alpha test, the
// frame written whole or without its alpha; blended as the fighters' two layers are.
// Its program (also made when the passes start: gpu/pipeline_warmup.h).
void fightersPrepare(Vulkan::Device& device) {nativeComputeProgram(device,fighters_spv,3,0,1,slotCount,1);}

bool fightersDraw(const RegisterState& registers) {
    const auto& prim=registers.prim.desc;
    const auto& ctx=registers.ctx[prim.CTXT];
    const auto type=PRIMType(prim.PRIM);
    if((type!=PRIMType::TriangleList && type!=PRIMType::TriangleStrip && type!=PRIMType::TriangleFan) || !prim.TME || !prim.ABE
       || prim.FGE || prim.AA1)return false;
    const auto& alpha=ctx.alpha.desc;
    const bool opaque=alpha.A==0 && alpha.B==1 && alpha.C==2 && alpha.D==1 && alpha.FIX==0x80;
    const bool subtract=alpha.A==2 && alpha.B==0 && alpha.C==2 && alpha.D==1;
    const std::uint32_t mask=std::uint32_t(ctx.frame.desc.FBMSK);
    return (opaque || subtract) && (mask==0 || mask==0xFF000000u) && ctx.frame.desc.PSM==PSMCT32 && (ctx.zbuf.desc.PSM|0x30u)==PSMZ24
        && ctx.test.desc.ZTE && ctx.test.desc.ZTST>=2 && !ctx.test.desc.ATE && !ctx.test.desc.DATE && ctx.tex0.desc.TFX<=1
        && ctx.tex1.desc.MXL==0 && !ctx.fba.desc.FBA && !registers.dthe.desc.DTHE && !registers.pabe.desc.PABE;
}

bool fighters(const NativeRenderPass& pass,NativeContext& context) {
    const auto& rp=pass.rp;
    const std::uint32_t rate=pass.sampling_rate_x_log2;
    if(rate!=pass.sampling_rate_y_log2 || rate>2 || (rate && !pass.super_sample_reference))return false;
    if(rp.num_instances!=1 || !rp.num_textures || rp.has_aa1 || rp.has_scanmsk || rp.feedback_mode!=RenderPass::None || !rp.num_primitives)
        return false;
    const auto& inst=rp.instances[0];
    const auto& frame=inst.fb.frame.desc;
    const auto& zbuf=inst.fb.z.desc;
    if(frame.PSM!=PSMCT32 || (zbuf.PSM|0x30u)!=PSMZ24 || zbuf.ZBP==frame.FBP || inst.sampling_rate_x_log2!=rate || inst.sampling_rate_y_log2!=rate)
        return false;

    // Kept per renderer's thread from pass to pass (the pass runs once per piece group, many times a frame): no
    // allocation, and the vertices written in place (at most two triangles a primitive).
    struct Vertices {
        std::unique_ptr<Vertex[]> items;std::size_t capacity=0,count=0;
        Vertex* data() {return items.get();}
        std::size_t size() const {return count;}
        Vertex& operator[](std::size_t i) {return items[i];}
        Vertex* add(std::size_t n) {Vertex* at=items.get()+count;count+=n;return at;}
    };
    thread_local Vertices vertices;
    thread_local std::vector<Batch> batches;
    vertices.count=0;batches.clear();
    if(vertices.capacity<std::size_t(rp.num_primitives)*6) {
        vertices.capacity=std::size_t(rp.num_primitives)*6;vertices.items=std::make_unique_for_overwrite<Vertex[]>(vertices.capacity);
    }
    int lo_x=INT_MAX,lo_y=INT_MAX,hi_x=INT_MIN,hi_y=INT_MIN;
    for(std::uint32_t n=0;n<rp.num_primitives;++n) {
        const auto& prim=pass.primitives[n];
        constexpr std::uint32_t refused=(1u<<STATE_BIT_SPRITE)|(1u<<STATE_BIT_LINE)|(1u<<STATE_BIT_MULTISAMPLE)
            |(1u<<STATE_BIT_SCANMSK_EVEN)|(1u<<STATE_BIT_SCANMSK_ODD);
        if(prim.state&refused)return false;
        if(!(prim.state&(1u<<STATE_BIT_Z_TEST)))return false;
        const auto& state=rp.states[(prim.state>>STATE_INDEX_BIT_OFFSET)&((1u<<STATE_INDEX_BIT_COUNT)-1u)];
        const auto combiner=mode(state.combiner,COMBINER_MODE_OFFSET,COMBINER_MODE_BITS);
        if(!(state.combiner&COMBINER_TME_BIT) || (state.combiner&COMBINER_FOG_BIT) || (combiner!=COMBINER_MODULATE && combiner!=COMBINER_DECAL))return false;
        const auto blend=state.blend_mode;
        if(!(blend&BLEND_MODE_ABE_BIT) || (blend&(BLEND_MODE_ATE_BIT|BLEND_MODE_DATE_BIT|BLEND_MODE_PABE_BIT|BLEND_MODE_FB_ALPHA_BIT|BLEND_MODE_DTHE_BIT)))
            return false;
        const auto a=mode(blend,BLEND_MODE_A_MODE_OFFSET,BLEND_MODE_A_MODE_BITS),b=mode(blend,BLEND_MODE_B_MODE_OFFSET,BLEND_MODE_B_MODE_BITS);
        const auto c=mode(blend,BLEND_MODE_C_MODE_OFFSET,BLEND_MODE_C_MODE_BITS),d=mode(blend,BLEND_MODE_D_MODE_OFFSET,BLEND_MODE_D_MODE_BITS);
        const std::uint32_t fix=(prim.alpha>>ALPHA_AFIX_OFFSET)&0xFFu;
        const bool opaque=a==BLEND_RGB_SOURCE && b==BLEND_RGB_DEST && c==BLEND_ALPHA_FIX && d==BLEND_RGB_DEST && fix==0x80;
        const bool subtract=a==BLEND_RGB_ZERO && b==BLEND_RGB_SOURCE && c==BLEND_ALPHA_FIX && d==BLEND_RGB_DEST && (blend&BLEND_MODE_COLCLAMP_BIT);
        if(!opaque && !subtract)return false;
        if(prim.fbmsk!=0 && prim.fbmsk!=0xFF000000u)return false;
        if(prim.tex&(TEX_SAMPLE_MAPPING_BIT|TEX_SAMPLE_RESOLVED_BIT|TEX_SAMPLER_MIPMAP_LINEAR_BIT
                     |(((1u<<TEX_MAX_MIP_LEVEL_BITS)-1u)<<TEX_MAX_MIP_LEVEL_OFFSET)))return false;
        if((prim.tex&TEX_PER_SAMPLE_BIT) && !(prim.tex&TEX_REPLACEMENT_BIT))return false;
        const std::uint32_t texture=(prim.tex>>TEX_TEXTURE_INDEX_OFFSET)&((1u<<TEX_TEXTURE_INDEX_BITS)-1u);
        if(texture>=rp.num_textures || rp.textures[texture].info.arrayed)return false;
        const bool clamp_s=(prim.tex&TEX_SAMPLER_CLAMP_S_BIT)!=0,clamp_t=(prim.tex&TEX_SAMPLER_CLAMP_T_BIT)!=0;
        const auto& info=rp.textures[texture].info;
        const auto& tex0=pass.tex0[texture];
        // A coordinate that repeats needs the image to be the whole texture along it (as in glow.cpp).
        if((!clamp_s && (info.bias.x!=0.0f || info.sizes.z*float(1u<<tex0.TW)!=1.0f))
           || (!clamp_t && (info.bias.y!=0.0f || info.sizes.w*float(1u<<tex0.TH)!=1.0f)))return false;

        const bool perspective=(prim.state&(1u<<STATE_BIT_PERSPECTIVE))!=0;
        Batch batch{std::uint32_t(vertices.size()/3),0,texture,
                    (perspective?flagPerspective:0u)|((state.combiner&COMBINER_TCC_BIT)?flagTcc:0u)|(combiner==COMBINER_DECAL?flagDecal:0u)|(subtract?flagSubtract:0u),
                    fix,prim.fbmsk?0x7u:0xFu,clamp_s,clamp_t,(prim.tex&TEX_SAMPLER_MAG_LINEAR_BIT)!=0,
                    (prim.state&(1u<<STATE_BIT_Z_WRITE))!=0,(prim.state&(1u<<STATE_BIT_Z_TEST_GREATER))!=0};

        // The triangle's vertices from the provoking one; a parallelogram (two triangles the renderer joined) adds the
        // fourth corner opposite vertex 0, its attributes on the same plane.
        int first=0;
        const bool parallelogram=(prim.state&(1u<<STATE_BIT_PARALLELOGRAM))!=0;
        if(parallelogram) {
            first=int((prim.state>>STATE_PARALLELOGRAM_PROVOKING_OFFSET)&((1u<<STATE_PARALLELOGRAM_PROVOKING_COUNT)-1u));
            if(first>2)return false;
        }
        const bool gouraud=(prim.state&(1u<<STATE_BIT_IIP))!=0;
        Vertex v[4];
        for(int k=0;k<3;++k) {
            const auto& position=pass.positions[3*n+(k+first)%3];
            const auto& attribute=pass.attributes[3*n+(k+first)%3];
            v[k]={position.pos.x,position.pos.y,std::min(position.z,0xFFFFFFu),gouraud?attribute.rgba:pass.attributes[3*n].rgba,0,0,1,0,0,1};
            if(perspective) {v[k].s=attribute.st.x;v[k].t=attribute.st.y;v[k].q=attribute.q;}
            else {v[k].s=float(attribute.uv.x)/16.0f;v[k].t=float(attribute.uv.y)/16.0f;}
        }
        std::copy(v,v+3,vertices.add(3));
        if(parallelogram) {
            v[3]={v[1].x+v[2].x-v[0].x,v[1].y+v[2].y-v[0].y,
                  std::uint32_t(std::clamp<std::int64_t>(std::int64_t(v[1].z)+v[2].z-v[0].z,0,0xFFFFFF)),v[0].rgba,
                  v[1].s+v[2].s-v[0].s,v[1].t+v[2].t-v[0].t,v[1].q+v[2].q-v[0].q,0,0,1};
            if(gouraud) {
                std::uint32_t rgba=0;
                for(int k=0;k<4;++k) {
                    const auto ch=[&](const Vertex& x){return int((x.rgba>>(8*k))&0xFF);};
                    rgba|=std::uint32_t(std::clamp(ch(v[1])+ch(v[2])-ch(v[0]),0,255))<<(8*k);
                }
                v[3].rgba=rgba;
            }
            auto* at=vertices.add(3);at[0]=v[1];at[1]=v[3];at[2]=v[2];
        }
        const std::uint32_t triangles=parallelogram?2u:1u;
        if(!batches.empty() && batches.back().same(batch))batches.back().count+=triangles;
        else {batch.count=triangles;batches.push_back(batch);}
        const auto& bb=prim.bb;
        if(bb.z<bb.x || bb.w<bb.y)return false;
        lo_x=std::min<int>(lo_x,bb.x);lo_y=std::min<int>(lo_y,bb.y);hi_x=std::max<int>(hi_x,bb.z);hi_y=std::max<int>(hi_y,bb.w);
    }
    if(lo_x<0 || lo_y<0)return false;

    // A piece's base followed by its cel-shading layer at the same positions (paraLLEl-GS takes both alike: in the CPU
    // fight every such pair matched, 2026-11-02) is one draw: where the base's triangle passes the depth test the
    // layer's passes too (the same depth, greater or equal), and the layer only subtracts from what the base wrote.
    // Half the draws, and none of them changes the pipeline. Differs from two draws only where two triangles of one
    // piece overlap at exactly equal depth.
    struct Draw {const Batch* base;const Batch* cel;};
    thread_local std::vector<Draw> draws;draws.clear();
    for(std::size_t b=0;b<batches.size();++b) {
        const auto& x=batches[b];
        if(b+1<batches.size()) {
            const auto& y=batches[b+1];
            bool layered=!(x.flags&flagSubtract) && (y.flags&flagSubtract) && (y.flags&flagDecal) && y.write_mask==0x7u && !x.greater && !y.greater
                && x.count==y.count;
            for(std::uint32_t k=0;layered && k<x.count*3;++k) {
                const auto& u=vertices[x.first*3+k];const auto& v=vertices[y.first*3+k];
                layered=u.x==v.x && u.y==v.y && u.z==v.z;
            }
            if(layered) {
                for(std::uint32_t k=0;k<x.count*3;++k) {
                    auto& u=vertices[x.first*3+k];const auto& v=vertices[y.first*3+k];
                    u.s2=v.s;u.t2=v.t;u.q2=v.q;
                }
                draws.push_back({&x,&y});++b;continue;
            }
        }
        draws.push_back({&x,nullptr});
    }

    // The triangles as the shader takes them, in runs of consecutive draws that use at most slotCount textures (a
    // fighter's render pass uses more): one dispatch each, in order, with each triangle's slots in its run.
    struct Run {std::uint32_t first,count,lists;std::vector<SlotKey> keys;};
    thread_local std::vector<Run> runs;runs.clear();
    thread_local std::vector<Triangle> triangles;triangles.clear();
    for(const auto& draw:draws) {
        const auto& batch=*draw.base;
        const SlotKey base_key{batch.texture,batch.clamp_s,batch.clamp_t,batch.linear};
        const SlotKey cel_key=draw.cel?SlotKey{draw.cel->texture,draw.cel->clamp_s,draw.cel->clamp_t,draw.cel->linear}:base_key;
        const auto missing=[](const Run& run,const SlotKey& key){return std::find(run.keys.begin(),run.keys.end(),key)==run.keys.end();};
        if(runs.empty() || run_full(runs.back(),missing(runs.back(),base_key)+(cel_key==base_key?0:missing(runs.back(),cel_key))))
            runs.push_back({std::uint32_t(triangles.size()),0,0,{}});
        auto& run=runs.back();
        const auto slot=[&](const SlotKey& key)->std::uint32_t {
            auto at=std::find(run.keys.begin(),run.keys.end(),key);
            if(at==run.keys.end()) {run.keys.push_back(key);at=run.keys.end()-1;}
            return std::uint32_t(at-run.keys.begin());
        };
        std::uint32_t flags=shaderGouraud|((batch.flags&flagPerspective)?shaderPerspective:0u)|((batch.flags&flagTcc)?shaderTcc:0u)
            |((batch.flags&flagDecal)?shaderDecal:0u)|((batch.flags&flagSubtract)?shaderSubtract:0u)
            |(batch.greater?shaderZgreater:0u)|(batch.depth_write?shaderZwrite:0u)|(batch.write_mask==0x7u?shaderKeepAlpha:0u);
        std::uint32_t slots=slot(base_key),fixes=batch.fix;
        if(draw.cel) {
            flags|=shaderLayered|((draw.cel->flags&flagPerspective)?shaderPerspective2:0u);
            slots|=slot(cel_key)<<8;fixes|=draw.cel->fix<<8;
        }
        for(std::uint32_t n=0;n<batch.count;++n) {
            const Vertex* v=&vertices[(batch.first+n)*3];
            Triangle tri{};
            int bx0=INT_MAX,by0=INT_MAX,bx1=INT_MIN,by1=INT_MIN;
            for(int k=0;k<3;++k) {
                tri.x[k]=v[k].x;tri.y[k]=v[k].y;tri.z[k]=v[k].z;tri.rgba[k]=v[k].rgba;
                tri.s[k]=v[k].s;tri.t[k]=v[k].t;tri.q[k]=v[k].q;tri.s2[k]=v[k].s2;tri.t2[k]=v[k].t2;tri.q2[k]=v[k].q2;
                bx0=std::min(bx0,v[k].x);by0=std::min(by0,v[k].y);bx1=std::max(bx1,v[k].x);by1=std::max(by1,v[k].y);
            }
            // The pixels whose samples it may cover (a sample is at most 12/16 of a pixel right of or below the pixel's
            // corner), within the pass's area.
            bx0=std::max(lo_x,(bx0-15)>>4);by0=std::max(lo_y,(by0-15)>>4);bx1=std::min(hi_x,bx1>>4);by1=std::min(hi_y,by1>>4);
            if(bx1<bx0 || by1<by0)continue;
            tri.x[3]=bx0;tri.y[3]=by0;tri.z[3]=std::uint32_t(bx1)|(std::uint32_t(by1)<<16);
            tri.info[0]=flags;tri.info[1]=fixes;tri.info[3]=slots;
            triangles.push_back(tri);++run.count;
        }
    }
    if(triangles.empty())return false;

    // Per run, a list per 8 x 8 pixel tile of its triangles whose box reaches the tile, in order: per tile its first
    // entry and length, then the entries.
    const std::uint32_t width=std::uint32_t(hi_x-lo_x+1),height=std::uint32_t(hi_y-lo_y+1);
    const std::uint32_t tiles_x=(width+7)/8,tiles_y=(height+7)/8,tiles=tiles_x*tiles_y;
    thread_local std::vector<std::uint32_t> lists;lists.clear();
    const auto tile_range=[&](const Triangle& tri,std::uint32_t& x0,std::uint32_t& y0,std::uint32_t& x1,std::uint32_t& y1) {
        x0=std::uint32_t(tri.x[3]-lo_x)/8;y0=std::uint32_t(tri.y[3]-lo_y)/8;
        x1=std::uint32_t(int(tri.z[3]&0xFFFFu)-lo_x)/8;y1=std::uint32_t(int(tri.z[3]>>16)-lo_y)/8;
    };
    for(auto& run:runs) {
        if(!run.count)continue;
        const std::size_t head=lists.size();
        run.lists=std::uint32_t(head);
        lists.resize(head+2u*tiles,0u);
        std::uint64_t entries=0;
        for(std::uint32_t n=run.first;n<run.first+run.count;++n) {
            std::uint32_t x0,y0,x1,y1;tile_range(triangles[n],x0,y0,x1,y1);
            for(std::uint32_t y=y0;y<=y1;++y)for(std::uint32_t x=x0;x<=x1;++x)++lists[head+2*(y*tiles_x+x)+1];
            entries+=std::uint64_t(x1-x0+1)*(y1-y0+1);
        }
        std::uint32_t next=std::uint32_t(head+2u*tiles);
        for(std::uint32_t k=0;k<tiles;++k) {lists[head+2*k]=next;next+=lists[head+2*k+1];lists[head+2*k+1]=0;}
        lists.resize(std::size_t(next));
        for(std::uint32_t n=run.first;n<run.first+run.count;++n) {
            std::uint32_t x0,y0,x1,y1;tile_range(triangles[n],x0,y0,x1,y1);
            for(std::uint32_t y=y0;y<=y1;++y)for(std::uint32_t x=x0;x<=x1;++x) {
                const std::size_t k=head+2*(y*tiles_x+x);
                lists[lists[k]+lists[k+1]++]=n;
            }
        }
    }

    auto& device=context.device;
    auto& gs=context.gs;
    const VkDeviceSize triangle_bytes=(VkDeviceSize(triangles.size())*sizeof(Triangle)+255)&~VkDeviceSize(255);
    const VkDeviceSize list_bytes=VkDeviceSize(lists.size())*4u;
    const auto* upload=context.upload(triangle_bytes+list_bytes);
    if(!upload)return false;
    Uniforms uniforms{};
    uniforms.area[0]=std::uint32_t(lo_x);uniforms.area[1]=std::uint32_t(lo_y);uniforms.area[2]=width;uniforms.area[3]=height;
    uniforms.buffers[0]=frame.FBP*32u;uniforms.buffers[1]=frame.FBW;uniforms.buffers[2]=zbuf.ZBP*32u;uniforms.buffers[3]=frame.FBW;
    uniforms.memory[0]=gs.get_vram_size()/4u;uniforms.memory[1]=pass.super_sample_reference?1u:0u;uniforms.memory[2]=tiles_x;
    auto* program=nativeComputeProgram(device,fighters_spv,3,0,1,slotCount,1); // As fightersPrepare.
    const auto& buffer=*upload;
    gs.record_native_work([&](Vulkan::CommandBuffer& cmd) {
        // The buffer's earlier contents read by an earlier pass before they are replaced.
        cmd.barrier(VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_READ_BIT,VK_PIPELINE_STAGE_2_COPY_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT);
        std::memcpy(cmd.update_buffer(buffer,0,triangles.size()*sizeof(Triangle)),triangles.data(),triangles.size()*sizeof(Triangle));
        std::memcpy(cmd.update_buffer(buffer,triangle_bytes,list_bytes),lists.data(),list_bytes);
        cmd.barrier(VK_PIPELINE_STAGE_2_COPY_BIT|VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_READ_BIT|VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
        cmd.set_program(program);
        cmd.set_specialization_constant_mask(1);
        cmd.set_specialization_constant(0,1u<<(2*rate));
        cmd.set_storage_buffer(0,0,gs.get_vram_buffer());
        cmd.set_storage_buffer(0,1,buffer,0,triangle_bytes);
        cmd.set_storage_buffer(0,2,buffer,triangle_bytes,list_bytes);
        bool first=true;
        for(const auto& run:runs) {
            if(!run.count)continue;
            if(!first)cmd.barrier(VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                                  VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_READ_BIT|VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
            first=false;
            Uniforms u=uniforms;
            u.memory[3]=run.lists;
            for(std::uint32_t s=0;s<slotCount;++s) {
                const auto& key=run.keys[std::min<std::size_t>(s,run.keys.size()-1)];
                const auto& texture=rp.textures[key.texture];
                const auto& region=texture.info.region;
                u.slots[s]={{texture.info.sizes.z,texture.info.sizes.w,texture.info.bias.x,texture.info.bias.y},
                            {texture.info.sizes.x,texture.info.sizes.y,key.clamp_s?1.0f:0.0f,key.clamp_t?1.0f:0.0f},
                            {region.x,region.y,region.z,region.w},
                            {texture.recolour.gain[0],texture.recolour.gain[1],texture.recolour.gain[2],1.0f},
                            {texture.recolour.offset[0],texture.recolour.offset[1],texture.recolour.offset[2],0.0f}};
                const bool clamp=key.clamp_s || key.clamp_t;
                const auto sampler=key.linear?(clamp?Vulkan::StockSampler::LinearClamp:Vulkan::StockSampler::LinearWrap)
                                             :(clamp?Vulkan::StockSampler::NearestClamp:Vulkan::StockSampler::NearestWrap);
                cmd.set_texture(0,4+s,*texture.view,sampler);
            }
            *static_cast<Uniforms*>(cmd.allocate_constant_data(0,3,sizeof u))=u;
            cmd.dispatch(tiles_x,tiles_y,1);
        }
    });
    return true;
}
