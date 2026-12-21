// One native pass (native_passes.h): its name for BT2_NATIVE_PASSES, whether it runs by default, whether a draw may
// belong to its sequence (by the GS registers as the draw starts: paraLLEl-GS then keeps such draws in render passes
// of their own), and the function that checks a render pass and, when it recognises it, records its work
// (GSInterface::record_native_work).
#pragma once
#include "gs_interface.hpp"
#include <cstdint>
#include <span>

using NativeRenderPass=ParallelGS::GSInterface::NativeRenderPass;

// What a pass's work may use besides GS memory: the renderer's device, a scratch buffer and an upload buffer of its own
// (one each per renderer, reused: the renderer's work is ordered on its queue).
struct NativeContext {
    ParallelGS::GSInterface& gs;
    Vulkan::Device& device;
    Vulkan::BufferHandle scratch_buffer;
    const Vulkan::Buffer& scratch(VkDeviceSize bytes);
    // A buffer the pass's processor-made data is copied into on the GPU (with cmd.update_buffer), kept the same.
    Vulkan::BufferHandle upload_buffer;
    const Vulkan::Buffer* upload(VkDeviceSize bytes);
    // The settings, read once as the renderer's passes start (the passes run per render pass: reading the environment
    // there cost each GS thread about 2% of its time): the passes on (nativePassEnabled) and dofStrength.
    bool ink_edges_on=false,ink_band_on=false;
    std::uint32_t dof_strength=256;
};

struct NativePass {
    const char* name;
    // WithLighterDof: on when the depth of field is set lighter (BT2_DOF_STRENGTH below 100).
    enum Default {Off,On,WithLighterDof} on_by_default;
    bool (*draws)(const ParallelGS::RegisterState& registers);
    bool (*run)(const NativeRenderPass& pass,NativeContext& context);
    // Makes its compute programs, so the pipelines known to be needed can be compiled before the first frame.
    void (*prepare)(Vulkan::Device& device);
};

// A compute program of one of the passes' shaders: `buffers` storage buffers at set 0, bindings 0 on, then
// `uniforms` uniform buffers, then `textures` combined image samplers, `push_bytes` of push constants and
// `spec_constants` specialization constants from id 0 (the build has no shader reflection).
Vulkan::Program* nativeComputeProgram(Vulkan::Device& device,std::span<const std::uint32_t> spirv,unsigned buffers,unsigned push_bytes,unsigned uniforms=0,unsigned textures=0,unsigned spec_constants=0);

// The passes (one file each).
bool alphaFillDraw(const ParallelGS::RegisterState& registers); // alpha_fill.cpp
bool alphaFill(const NativeRenderPass& pass,NativeContext& context);
void alphaFillPrepare(Vulkan::Device& device);
bool inkEdgesDraw(const ParallelGS::RegisterState& registers); // ink_edges.cpp
bool inkEdges(const NativeRenderPass& pass,NativeContext& context);
void inkEdgesPrepare(Vulkan::Device& device);
// The outline's look above 1x (BT2_INK_OUTLINE, ink_edges.cpp): Fine (the default: thin edges, the band per sample by
// ink-band), Continuous (the game's band, edges up and down too), Game (the game's edges across only).
enum class InkOutline {Fine,Continuous,Game};
InkOutline inkOutline();
bool inkBandDraw(const ParallelGS::RegisterState& registers); // ink_band.cpp
bool inkBand(const NativeRenderPass& pass,NativeContext& context);
void inkBandPrepare(Vulkan::Device& device);
bool glowDraw(const ParallelGS::RegisterState& registers); // glow.cpp
bool glow(const NativeRenderPass& pass,NativeContext& context);
void glowPrepare(Vulkan::Device& device);
bool fightersDraw(const ParallelGS::RegisterState& registers); // fighters.cpp
bool fighters(const NativeRenderPass& pass,NativeContext& context);
void fightersPrepare(Vulkan::Device& device);
bool screenLayersDraw(const ParallelGS::RegisterState& registers); // screen_layers.cpp
bool screenLayers(const NativeRenderPass& pass,NativeContext& context);
void screenLayersPrepare(Vulkan::Device& device);
bool filteredLayersDraw(const ParallelGS::RegisterState& registers); // filtered_layers.cpp
bool filteredLayers(const NativeRenderPass& pass,NativeContext& context);
void filteredLayersPrepare(Vulkan::Device& device);
bool dofWeightDraw(const ParallelGS::RegisterState& registers); // dof_weight.cpp
bool dofWeight(const NativeRenderPass& pass,NativeContext& context);
void dofWeightPrepare(Vulkan::Device& device);
std::uint32_t dofStrength(); // In 256ths of the game's weights (dof_weight.cpp).
bool underwaterDraw(const ParallelGS::RegisterState& registers); // underwater.cpp
bool underwater(const NativeRenderPass& pass,NativeContext& context);
void underwaterPrepare(Vulkan::Device& device);
