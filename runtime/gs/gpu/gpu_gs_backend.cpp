#include "gs/gpu/gpu_gs_backend.h"
#include "gs/gpu/pipeline_warmup.h"
#include "gs/gpu/hd_texture_image.h"
#include "gs/gpu/gpu_window_presenter.h"
#include "gs/gpu/gpu_busy_work.h"
#include "gs/gpu/gpu_memory_reserve.h"
#include "gs/gpu/gpu_when_log.h"
#include "gs/gpu/native/native_passes.h"
#include "gs/textures/gs_texture_names.h"
#include "host/display_frame.h"
#include "host/stop_reasons.h"
#include "host/crash_handler.h"
#include "context.hpp"
#include "device.hpp"
#include "gs_interface.hpp"
#include "thread_id.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <span>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace {
// The graphics card stopped answering (VK_ERROR_DEVICE_LOST, reported by the device: granite_device_lost.patch). Nothing
// drawn after it shows and every wait for the GPU fails, so the run ends here with its own code, which the game program
// explains and offers to start again from (docs/plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md, R4).
[[noreturn]] void deviceLost(const char* how) {
    const std::string lines=std::string("GPU GS: the graphics device was lost (")+how+"); the run ends here.\n";
    crash_handler::stopRun(stop_reasons::device_lost_exit_code,"the graphics device was lost",lines);
}
// BT2_TEST_DEVICE_LOST=<flip>: the same stop at that flip, to test the path without a GPU fault (0: off).
unsigned testDeviceLostFlip() {
    const char* flip=std::getenv("BT2_TEST_DEVICE_LOST");
    return flip?unsigned(std::strtoul(flip,nullptr,10)):0;
}
constexpr std::size_t frame_contexts=8; // The device's: how far the GPU may be behind before a frame change waits.
// With super-sampling, the game's buffers are read as textures with their samples (paraLLEl-GS's super-sampled
// textures): its depth of field, the pause's blurred scene and other effects that draw the picture again keep
// the resolution instead of falling back to game pixels (docs/plans/graphics/IMAGE_QUALITY_PLAN.md, step 4).
// BT2_SUPER_SAMPLED_TEXTURES=0 turns it off (for comparisons).
bool superSampledTextures(unsigned super_sampling) {
    const char* setting=std::getenv("BT2_SUPER_SAMPLED_TEXTURES");
    return super_sampling>1 && !(setting && std::string(setting)=="0");
}
}

struct GpuGsBackend::State {
    Vulkan::ContextHandle context=Util::make_handle<Vulkan::Context>();
    Vulkan::DeviceHandle device=Util::make_handle<Vulkan::Device>();
    ParallelGS::GSInterface gs;
    std::unique_ptr<NativePasses> native; // After the GS: unhooked first.
    std::shared_ptr<HdTexturePack> pack; // After the GS: destroyed first. Shared with a second renderer on the device.
    bool high_resolution=false,timestamps=false;unsigned scanouts=0;
    std::atomic<bool> quad_resolution{false};
    Vulkan::ImageHandle picture; // The last scanout.
    std::array<Vulkan::ImageHandle,GpuGsBackend::held_slots> held; // holdPicture.
    int shown_slot=-1; // showHeld: the held picture the window shows (-1: the last scanout).
    const GpuGsBackend* shown_from=nullptr; // The renderer whose picture the window shows (null: this one).
    std::unique_ptr<GpuWindowPresenter> presenter; // Destroyed first: it waits for the device.
    std::unique_ptr<GpuMemoryReserve> reserve; // The main renderer's: GPU memory reserved for fights (gpu_memory_reserve.h).
    // keepState's slots. A second renderer on the compute queue takes one there: `written` (keepState's copy
    // done) is waited for by its takeState, `read` (takeState's copy done) by the next keepState into the slot.
    struct Kept {Vulkan::BufferHandle vram,clut;Vulkan::Semaphore written,read;};
    std::array<Kept,kept_slots> kept;std::mutex kept_lock; // The game's thread and the second renderer's.
    Vulkan::CommandBuffer::Type queue=Vulkan::CommandBuffer::Type::Generic; // The rendering work's (initShared).
    // Drawn palettes (gs/textures/gs_texture_names.h): the pages the names watch, copied back after each
    // frame into host memory in turn; a copy the GPU finished goes to every names object of the pack.
    // before_buffer and before_pages: pages copied during the frame before an upload over a palette the game drew there
    // (GsTextureNames::on_late_upload), in their own buffer (a page may be copied at the frame's end as well).
    struct PaletteCopy {Vulkan::BufferHandle buffer,before_buffer;Vulkan::Fence fence;std::vector<unsigned> pages,before_pages;bool pending=false;};
    std::array<PaletteCopy,3> palette_copies;unsigned next_palette_copy=0;
    // The names that take the copies: this renderer's, and a second renderer's, at once when it draws a
    // frame as this one does, or one flip late when it draws each frame after its flip (with the copies
    // this renderer had when it drew it; gs/gpu/in_between_frames.h).
    struct PaletteTarget {GsTextureNames* names;bool late;};
    GsTextureNames* names=nullptr;std::vector<PaletteTarget> palette_targets;
    GpuGsBackend* shared_from=nullptr; // shareHdTextures' primary: its palette target for these names goes with this renderer.
    struct LatePage {unsigned page;bool before_upload;std::vector<std::uint32_t> words;};
    std::vector<LatePage> late_pages; // For the late ones.
    // The lit variant chosen for each drawn palette (texture and format mixed, palette); none: drawn as the original.
    struct PairHash {std::size_t operator()(const std::pair<std::uint64_t,std::uint64_t>& k) const {return std::size_t(k.first^(k.second*0xC2B2AE3D27D4EB4Full));}};
    std::unordered_map<std::pair<std::uint64_t,std::uint64_t>,HdTexturePack::Choice,PairHash> variants;    Vulkan::ImageHandle missing_marker; // BT2_HD_SHOW_MISSING: drawn for a texture without a replacement.
    std::filesystem::path dump_folder;std::unordered_set<std::string> dumped; // BT2_TEXTURE_DUMP.
    // BT2_GIF_DUMP=<first flip>:<flips>:<file>: the main renderer's input over those flips, as records
    // 'T' size data (a GIF transfer), 'P' index value (a privileged register), 'F' flip (a flip's end);
    // tools/graphics/gpu/gif_dump_draws.py lists the draws.
    std::ofstream gif_dump;unsigned gif_dump_from=0,gif_dump_to=0,gif_dump_transfers=0;
    std::ofstream memory_hashes; // BT2_GS_MEMORY_HASHES (init).
    std::ofstream pass_times; // BT2_GPU_PASS_TIMES (init).
    std::unique_ptr<GpuBusyWork> busy; // BT2_GPU_BUSY (init; the main renderer).
    // BT2_GS_PEEK=<transfer>[,<transfer>...]:<path prefix> with BT2_GS_PEEK_BUFFERS=<block>,<width>,<psm>[;...] (hex
    // block address, width in 64 pixels, psm number): before those transfers of the dump, each buffer is scanned
    // out as the display shows a picture and written to <prefix>-<transfer>-<block>.ppm, its alpha to
    // <prefix>-<transfer>-<block>-alpha.ppm (a diagnostic of passes). With BT2_GS_PEEK_MEMORY=1 also GS memory itself
    // (4 MB, the resolved plane) to <prefix>-<transfer>.gsmem.
    std::vector<unsigned> peek_transfers;std::string peek_prefix;bool peek_memory=false;
    struct PeekBuffer {unsigned block,width,psm;};std::vector<PeekBuffer> peek_buffers;
    bool dumpingGif() const {return gif_dump.is_open() && scanouts>=gif_dump_from && scanouts<gif_dump_to;}
    template<class T> void dumpRecord(char kind,const T& value,std::span<const std::uint8_t> data={}) {
        gif_dump.put(kind);gif_dump.write(reinterpret_cast<const char*>(&value),sizeof value);
        gif_dump.write(reinterpret_cast<const char*>(data.data()),std::streamsize(data.size()));
    }
    // The work before each of the last frame changes (awaitFrameChange, markFrameChange): one fewer than the frame contexts.
    std::array<Vulkan::Fence,frame_contexts-1> frame_changes;unsigned next_frame_change=0;
    std::mutex frame_change_lock; // The game's thread and the presenter's thread.
    ~State() {presenter.reset();reserve.reset();busy.reset();picture.reset();for(auto& h:held)h.reset();}
};

GpuGsBackend::GpuGsBackend()=default;
GpuGsBackend::~GpuGsBackend() {
    if(state_ && state_->shared_from && state_->names)
        std::erase_if(state_->shared_from->state_->palette_targets,[this](const State::PaletteTarget& t){return t.names==state_->names;});
}

void GpuGsBackend::init(unsigned super_sampling) {
    if(super_sampling!=1 && super_sampling!=2 && super_sampling!=4 && super_sampling!=8 && super_sampling!=16)
        throw std::runtime_error("GPU GS: super-sampling must be 1, 2, 4, 8 or 16");
    if(!Vulkan::Context::init_loader(nullptr))throw std::runtime_error("GPU GS: Vulkan loader unavailable");
    auto state=std::make_unique<State>();
    // 0: the game's thread and the GS thread, one at a time; 1: the second renderer's (gpu_gs_mirror.h); 2: the
    // window presenter's thread (gpu_window_presenter.h); 3: the HD textures' loader (hd_texture_pack.h).
    state->context->set_num_thread_indices(4);
    // The surface extensions let the window presenter make a swapchain on this device.
#ifdef _WIN32
    std::vector<const char*> instance_extensions{"VK_KHR_surface","VK_KHR_win32_surface"};
#else
    // Linux: the window's desktop is Wayland or X11, whichever SDL3 chose (host/linux/viewer_window.h); every one of
    // their surface extensions the system has is asked for.
    std::vector<const char*> instance_extensions{"VK_KHR_surface"};
    {
        std::uint32_t count=0;
        vkEnumerateInstanceExtensionProperties(nullptr,&count,nullptr);
        std::vector<VkExtensionProperties> available(count);
        vkEnumerateInstanceExtensionProperties(nullptr,&count,available.data());
        for(const char* surface:{"VK_KHR_wayland_surface","VK_KHR_xlib_surface","VK_KHR_xcb_surface"})
            if(std::any_of(available.begin(),available.end(),[surface](const VkExtensionProperties& e){return std::strcmp(e.extensionName,surface)==0;}))
                instance_extensions.push_back(surface);
    }
#endif
    const char* device_extensions[]{"VK_KHR_swapchain"};
    if(!state->context->init_instance_and_device(instance_extensions.data(),unsigned(instance_extensions.size()),device_extensions,1,Vulkan::CONTEXT_CREATION_ENABLE_PUSH_DESCRIPTOR_BIT))
        throw std::runtime_error("GPU GS: no usable Vulkan device");
    state->device->set_context(*state->context);
    state->device->init_frame_contexts(frame_contexts);
    state->device->set_device_lost_callback([] {deviceLost("VK_ERROR_DEVICE_LOST");});
    ParallelGS::GSOptions options;options.super_sampling=ParallelGS::SuperSampling(super_sampling);
    options.super_sampled_textures=superSampledTextures(super_sampling);
    // The pipelines BT2 draws with compiled first, with the native passes' programs (pipeline_warmup.h).
    pipeline_warmup::install(*state->device);
    options.before_precompile=[device=state->device.get()] {NativePasses::preparePrograms(*device);pipeline_warmup::compileKnown(*device);};
    state->high_resolution=super_sampling>=4;
    if(!state->gs.init(state->device.get(),options))throw std::runtime_error("GPU GS: paraLLEl-GS initialization failed");
    // Its flushes only submit: the device changes its frame at a flip, a readback or a picture shown
    // (flush, readback, the window presenter), never in the middle of a frame on the GS thread, where it
    // would wait for the second renderer's open work and for the GPU while holding the device.
    state->gs.set_frame_boundaries(false);
    state->native=std::make_unique<NativePasses>(state->gs,*state->device);
    if(const char* reserve=std::getenv("BT2_GPU_MEMORY_RESERVE");!reserve || std::string_view(reserve)!="0")
        state->reserve=std::make_unique<GpuMemoryReserve>(*state->device,super_sampling);
    state->busy=GpuBusyWork::fromEnvironment(*state->device);
    // BT2_GS_MEMORY_HASHES=<file>: after each flip, the flip and a hash of GS memory (its first plane), to compare
    // runs with and without native passes at 1x (docs/plans/graphics/HYBRID_RENDERING_PLAN.md).
    if(const char* hashes=std::getenv("BT2_GS_MEMORY_HASHES")) {
        state->memory_hashes.open(hashes);
        if(!state->memory_hashes)throw std::runtime_error("BT2_GS_MEMORY_HASHES: cannot write the file");
    }
    // BT2_GPU_PASS_TIMES=<file>: the main renderer's GPU time of each render pass's shading and each native pass, one
    // line each: the flips before it, milliseconds, its kind (GSRenderer::on_pass_timestamp). Turns timestamps on.
    if(const char* times=std::getenv("BT2_GPU_PASS_TIMES")) {
        state->pass_times.open(times);
        if(!state->pass_times)throw std::runtime_error("BT2_GPU_PASS_TIMES: cannot write the file");
        ParallelGS::DebugMode mode;mode.timestamps=true;
        state->gs.set_debug_mode(mode);state->timestamps=true;
        state->gs.set_pass_timestamps([out=&state->pass_times](std::uint32_t frame,const std::string& kind,double seconds) {
            char line[48];std::snprintf(line,sizeof line,"%u %.4f ",frame,seconds*1000);*out<<line<<kind<<'\n';
        });
    }
    if(const char* dump=std::getenv("BT2_GIF_DUMP")) {
        unsigned from=0,count=0;int used=0;
        if(std::sscanf(dump,"%u:%u:%n",&from,&count,&used)!=2 || !used)throw std::runtime_error("BT2_GIF_DUMP: expected <first flip>:<flips>:<file>");
        state->gif_dump.open(dump+used,std::ios::binary);
        if(!state->gif_dump)throw std::runtime_error("BT2_GIF_DUMP: cannot write the file");
        state->gif_dump_from=from;state->gif_dump_to=from+count;
        if(const char* peek=std::getenv("BT2_GS_PEEK")) {
            std::string text(peek);const auto colon=text.find(':');
            if(colon==std::string::npos)throw std::runtime_error("BT2_GS_PEEK: expected <transfer>[,...]:<path prefix>");
            for(std::size_t at=0;at<colon;) {state->peek_transfers.push_back(unsigned(std::strtoul(text.c_str()+at,nullptr,10)));at=text.find(',',at);if(at==std::string::npos || at>colon)break;++at;}
            state->peek_prefix=text.substr(colon+1);
            state->peek_memory=std::getenv("BT2_GS_PEEK_MEMORY") && std::string(std::getenv("BT2_GS_PEEK_MEMORY"))=="1";
            std::string buffers=std::getenv("BT2_GS_PEEK_BUFFERS")?std::getenv("BT2_GS_PEEK_BUFFERS"):"";
            for(std::size_t at=0;at<buffers.size();) {
                unsigned block=0,width=0,psm=0;
                if(std::sscanf(buffers.c_str()+at,"%x,%u,%u",&block,&width,&psm)!=3)throw std::runtime_error("BT2_GS_PEEK_BUFFERS: expected <block>,<width>,<psm>[;...]");
                state->peek_buffers.push_back({block,width,psm});
                at=buffers.find(';',at);if(at==std::string::npos)break;++at;
            }
        }
    }
    state_=std::move(state);
}

void GpuGsBackend::initShared(GpuGsBackend& primary,unsigned super_sampling) {
    auto state=std::make_unique<State>();
    state->context=primary.state_->context;state->device=primary.state_->device;
    ParallelGS::GSOptions options;options.super_sampling=ParallelGS::SuperSampling(super_sampling);
    options.super_sampled_textures=superSampledTextures(super_sampling);
    // Its work on the async compute queue runs beside the main renderer's on the graphics queue instead of after
    // it (docs/plans/ee/PERFORMANCE_PLAN.md, item 4d); its scanouts stay on the graphics queue.
    // BT2_IN_BETWEEN_GRAPHICS_QUEUE=1 keeps it on the graphics queue (for comparisons).
    options.compute_queue=!std::getenv("BT2_IN_BETWEEN_GRAPHICS_QUEUE");
    if(options.compute_queue)state->queue=Vulkan::CommandBuffer::Type::AsyncCompute;
    state->high_resolution=super_sampling>=4;
    if(!state->gs.init(state->device.get(),options))throw std::runtime_error("GPU GS: paraLLEl-GS initialization failed (second renderer)");
    // Its flushes only submit: the primary moves the shared device to its next frame context, so this
    // renderer can flush while the primary's frame is open.
    state->gs.set_frame_boundaries(false);
    // The game's local->host transfers are answered by the primary; this renderer replays them with the rest of the
    // stream, but nothing reads its data back, so it never waits for the GPU to finish the source (that wait, about
    // 60 ms each, stalled its GS thread: an in-between picture lost).
    ParallelGS::Hacks hacks;hacks.unsynced_readbacks=true;
    state->gs.set_hacks(hacks);
    state->native=std::make_unique<NativePasses>(state->gs,*state->device);
    state_=std::move(state);
}

void GpuGsBackend::showPictureOf(const GpuGsBackend* source) {state_->shown_from=source==this?nullptr:source;state_->shown_slot=-1;}
void GpuGsBackend::setQuadResolution(bool on) {state_->quad_resolution=on;}
void GpuGsBackend::holdPicture(unsigned slot) {state_->held.at(slot)=state_->picture;}
void GpuGsBackend::showHeld(const GpuGsBackend* source,int slot) {state_->shown_from=source==this?nullptr:source;state_->shown_slot=slot;}

void GpuGsBackend::transfer(std::span<const std::uint8_t> data) {
    if(data.size()%16)throw std::runtime_error("GPU GS: GIF transfer size is not a multiple of 16");
    if(state_->dumpingGif()) {
        if(std::find(state_->peek_transfers.begin(),state_->peek_transfers.end(),state_->gif_dump_transfers)!=state_->peek_transfers.end())peek();
        ++state_->gif_dump_transfers;
        state_->dumpRecord('T',std::uint32_t(data.size()),data);
    }
    state_->gs.gif_transfer(3,data.data(),data.size());
}

void GpuGsBackend::peek() {
    auto& s=*state_;
    if(s.peek_memory) {
        const auto words=readVram();
        std::ofstream(s.peek_prefix+"-"+std::to_string(s.gif_dump_transfers)+".gsmem",std::ios::binary)
            .write(reinterpret_cast<const char*>(words.data()),std::streamsize(words.size_bytes()));
    }
    auto& priv=s.gs.get_priv_register_state();
    const auto saved=priv;
    const auto pmode=priv.qwords_lo[0];
    const auto display=priv.qwords_lo[(pmode&2)?20:16];
    for(const auto& b:s.peek_buffers) {
        priv.qwords_lo[14]=std::uint64_t(b.block/32)|(std::uint64_t(b.width)<<9)|(std::uint64_t(b.psm)<<15);
        priv.qwords_lo[16]=display;
        char name[64];std::snprintf(name,sizeof name,"-%u-%x.ppm",s.gif_dump_transfers,b.block);
        priv.qwords_lo[0]=1u|(1u<<5)|(0xFFu<<8); // Circuit 1 alone, opaque.
        vsync(0);
        writePpm(s.peek_prefix+name,readback());
        // The alpha: circuit 1 over a black and a white background, weighted by its own alpha.
        priv.qwords_lo[0]=1u|(1u<<7);
        priv.qwords_lo[28]=0;vsync(0);auto black=readback();
        priv.qwords_lo[28]=0xFFFFFF;vsync(0);auto white=readback();
        for(std::size_t i=0;i<black.bgra.size() && i<white.bgra.size();++i) {
            const unsigned transparent=((white.bgra[i]>>8)&255)-((black.bgra[i]>>8)&255); // (1 - A) * 255, green.
            const unsigned a=255-std::min(255u,transparent);
            black.bgra[i]=0xFF000000u|(a<<16)|(a<<8)|a;
        }
        std::snprintf(name,sizeof name,"-%u-%x-alpha.ppm",s.gif_dump_transfers,b.block);
        writePpm(s.peek_prefix+name,black);
    }
    priv=saved;
}

std::span<const std::uint32_t> GpuGsBackend::readVram() {
    constexpr std::size_t size=4*1024*1024;
    state_->gs.flush();
    const auto* words=static_cast<const std::uint32_t*>(state_->gs.map_vram_read(0,size));
    return {words,size/4};
}

namespace {
// The part of paraLLEl-GS's GS memory buffer a kept state holds: its lower half. The buffer holds GS memory in 4 MB
// slices (single-rate, reference, one per sample) and the same slices again in its upper half, a read-only cache that
// paraLLEl-GS fills from the lower half right before each read of it (the pages a copy reads, a depth's slices before
// shading reads them as a texture: gs_renderer.cpp, "Upper half of VRAM is reserved for read-only caching"). So the
// upper half carries nothing from one batch of work to the next, and a state copy moves half the buffer (72 MB at 16
// samples instead of 144, twice a flip with 60 fps; adapted from the Linux fork's smooth-motion work, 2026-12-06).
VkDeviceSize keptVramSize(const Vulkan::Buffer& vram) {return vram.get_create_info().size/2;}

// Copies between buffers on `queue`, each of `to`'s size (`from` at least as large), ordered after all earlier work on
// it and before all later, and after `wait` (a semaphore of work on another queue; may be empty). Returns a semaphore of
// its end.
Vulkan::Semaphore copyBuffers(Vulkan::Device& device,Vulkan::CommandBuffer::Type queue,Vulkan::Semaphore wait,
                              std::initializer_list<std::pair<const Vulkan::Buffer*,const Vulkan::Buffer*>> copies,
                              VkDeviceSize first_size,const char* timed_as) {
    auto cmd=device.request_command_buffer(queue);
    cmd->barrier(VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT,
        VK_PIPELINE_STAGE_2_COPY_BIT,VK_ACCESS_2_TRANSFER_READ_BIT|VK_ACCESS_2_TRANSFER_WRITE_BIT);
    // `timed_as` (BT2_GPU_TIMESTAMPS): the copies' GPU time, an interval of that name in the device's log (timestampSummary).
    Vulkan::QueryPoolHandle started;
    if(timed_as)started=cmd->write_timestamp(VK_PIPELINE_STAGE_2_COPY_BIT);
    gpu_when_log::mark(device,*cmd,wait && queue==Vulkan::CommandBuffer::Type::AsyncCompute?"take":"keep");
    bool first=true;
    for(const auto& [to,from]:copies) {
        // The first pair is GS memory: `first_size` of it (keptVramSize); the others whole.
        const VkDeviceSize to_size=to->get_create_info().size,from_size=from->get_create_info().size;
        const VkDeviceSize size=first?first_size:to_size;
        if(first?(size>to_size || size>from_size):to_size!=from_size)throw std::runtime_error("GPU GS: state copy between buffers of unfitting sizes");
        first=false;
        cmd->copy_buffer(*to,0,*from,0,size);
    }
    if(started)device.register_time_interval("GPU",std::move(started),cmd->write_timestamp(VK_PIPELINE_STAGE_2_COPY_BIT),timed_as);
    cmd->barrier(VK_PIPELINE_STAGE_2_COPY_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT);
    Vulkan::Semaphore done;
    device.submit_waiting(cmd,1,&wait,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,1,&done);
    return done;
}
}

void GpuGsBackend::keepState(unsigned slot) {
    auto& s=*state_;
    const auto& vram=s.gs.get_vram_buffer();const auto& clut=s.gs.get_clut_buffer();
    std::lock_guard guard(s.kept_lock);
    auto& k=s.kept.at(slot);
    if(!k.vram) {
        Vulkan::BufferCreateInfo info{};info.domain=Vulkan::BufferDomain::Device;
        info.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        info.size=keptVramSize(vram);k.vram=s.device->create_buffer(info);
        info.size=clut.get_create_info().size;k.clut=s.device->create_buffer(info);
    }
    k.written=copyBuffers(*s.device,s.queue,std::move(k.read),{{k.vram.get(),&vram},{k.clut.get(),&clut}},keptVramSize(vram),
                           s.timestamps?"state kept (keepState)":nullptr);
}

void GpuGsBackend::keepOwnState(unsigned slot) {
    auto& s=*state_;
    s.gs.flush(); // The work so far goes first: the copy follows it.
    {
        // A kept state not taken back: the next copy waits for the last one's end, so its semaphore is consumed.
        std::lock_guard guard(s.kept_lock);
        auto& k=s.kept.at(slot);
        if(!k.read)k.read=std::move(k.written);
    }
    keepState(slot);
}

void GpuGsBackend::takeState(const GpuGsBackend& primary,unsigned slot) {
    auto& s=*state_;
    s.gs.flush(); // This renderer's work so far goes first.
    auto& p=*primary.state_;
    {
        std::lock_guard guard(p.kept_lock);
        auto& k=p.kept.at(slot);
        if(!k.vram)throw std::runtime_error("GPU GS: no kept state in that slot");
        // A slot taken again waits for nothing new: the queue waited for its copy the first time.
        // Both renderers' buffers are made alike (the same samples): the kept half fills this one's lower half.
        if(k.vram->get_create_info().size!=keptVramSize(s.gs.get_vram_buffer()))throw std::runtime_error("GPU GS: kept state of another GS memory size");
        k.read=copyBuffers(*s.device,s.queue,std::move(k.written),{{&s.gs.get_vram_buffer(),k.vram.get()},{&s.gs.get_clut_buffer(),k.clut.get()}},
                           k.vram->get_create_info().size,p.timestamps?"state taken (takeState)":nullptr);
    }
    s.gs.invalidate_vram();
}

namespace {
// BT2_READBACK_DUMP=<file> (diagnostics): every byte the GS hands back to the game, in order.
std::ofstream& readbackDump() {
    static std::ofstream dump=[] {const char* p=std::getenv("BT2_READBACK_DUMP");return p?std::ofstream(p,std::ios::binary):std::ofstream();}();
    return dump;
}
}

void GpuGsBackend::readFifo(std::span<std::uint8_t> out) {
    if(out.size()%16)throw std::runtime_error("GPU GS: FIFO read size is not a multiple of 16");
    state_->gs.read_transfer_fifo(out.data(),std::uint32_t(out.size()/16));
    auto& dump=readbackDump();
    if(dump.is_open())dump.write(reinterpret_cast<const char*>(out.data()),std::streamsize(out.size()));
}

void GpuGsBackend::deferReadbacks() {ParallelGS::Hacks hacks;hacks.deferred_readbacks=true;state_->gs.set_hacks(hacks);}

bool GpuGsBackend::takeDeferredReadback(std::span<std::uint8_t> out) {
    const bool taken=state_->gs.take_deferred_readback(out.data(),out.size());
    auto& dump=readbackDump();
    if(taken && dump.is_open())dump.write(reinterpret_cast<const char*>(out.data()),std::streamsize(out.size()));
    return taken;
}

void GpuGsBackend::flush() {endFrame();changeFrame();}

void GpuGsBackend::endFrame() {
    if(state_->dumpingGif())state_->dumpRecord('F',std::uint32_t(state_->scanouts));
    state_->gs.flush();++state_->scanouts;
    if(state_->busy)state_->busy->flip(state_->scanouts);
    static const unsigned test_lost=testDeviceLostFlip();
    if(test_lost && state_->scanouts==test_lost)deviceLost("BT2_TEST_DEVICE_LOST");
    if(state_->pass_times.is_open())state_->gs.set_timestamp_frame(state_->scanouts);
    if(state_->memory_hashes.is_open()) {
        std::uint64_t hash=0xCBF29CE484222325ull; // FNV-1a over the words.
        for(const std::uint32_t word:readVram())hash=(hash^word)*0x100000001B3ull;
        state_->memory_hashes<<state_->scanouts<<' '<<std::hex<<hash<<std::dec<<'\n';
    }
    if(state_->pack) {
        copyDrawnPalettes();
        if(!state_->shared_from)state_->pack->startFrame(); // The main renderer's flip starts the pack's frame.
    }
}

void GpuGsBackend::changeFrame() {markFrameChange();state_->device->next_frame_context();}

namespace {void copyPages(Vulkan::Device& device,const Vulkan::Buffer& vram,Vulkan::CommandBuffer& cmd,Vulkan::BufferHandle& buffer,const std::vector<unsigned>& pages);}

void GpuGsBackend::copyDrawnPalettes() {
    auto& s=*state_;
    if(!s.names)return;
    auto& device=*s.device;
    for(const auto& late:s.late_pages)for(const auto& target:s.palette_targets)if(target.late) {
        if(late.before_upload)target.names->takeLatePage(late.page,late.words.data());else target.names->takeDrawnPage(late.page,late.words.data());
    }
    s.late_pages.clear();
    // Finished copies, oldest first, so the newest is what the names keep.
    for(unsigned k=1;k<=s.palette_copies.size();++k) {
        auto& copy=s.palette_copies[(s.next_palette_copy+k)%s.palette_copies.size()];
        if(!copy.pending || !copy.fence->wait_timeout(0))continue;
        const auto hand=[&](const Vulkan::BufferHandle& buffer,const std::vector<unsigned>& pages,bool before_upload) {
            if(pages.empty())return;
            const auto* words=static_cast<const std::uint32_t*>(device.map_host_buffer(*buffer,Vulkan::MEMORY_ACCESS_READ_BIT));
            for(const auto page:pages) {
                const auto* page_words=words+std::size_t(page)*2048;
                bool late=false;
                for(const auto& target:s.palette_targets) {
                    if(target.late)late=true;
                    else if(before_upload)target.names->takeLatePage(page,page_words);
                    else target.names->takeDrawnPage(page,page_words);
                }
                if(late)s.late_pages.push_back({page,before_upload,std::vector<std::uint32_t>(page_words,page_words+2048)});
            }
            device.unmap_host_buffer(*buffer,Vulkan::MEMORY_ACCESS_READ_BIT);
        };
        hand(copy.buffer,copy.pages,false);hand(copy.before_buffer,copy.before_pages,true);
        copy.pages.clear();copy.before_pages.clear();
        copy.pending=false;copy.fence.reset();
    }
    auto pages=s.names->drawnPalettePages();
    auto& copy=s.palette_copies[s.next_palette_copy];
    if(copy.pending)return; // The GPU is three frames behind: this frame's palettes are skipped.
    if(pages.empty() && copy.before_pages.empty())return;
    s.next_palette_copy=(s.next_palette_copy+1)%unsigned(s.palette_copies.size());
    auto cmd=device.request_command_buffer();
    if(!pages.empty())copyPages(device,s.gs.get_vram_buffer(),*cmd,copy.buffer,pages);
    device.submit(cmd,&copy.fence); // Also the fence of the copies made during the frame (submitted before it).
    copy.pages=std::move(pages);copy.pending=true;
}

namespace {
// Pages of GS memory (`vram`'s first 4 MB, laid out as the host lays it) into `buffer` at the same places, for the host.
void copyPages(Vulkan::Device& device,const Vulkan::Buffer& vram,Vulkan::CommandBuffer& cmd,Vulkan::BufferHandle& buffer,const std::vector<unsigned>& pages) {
    if(!buffer) {
        Vulkan::BufferCreateInfo info{};info.domain=Vulkan::BufferDomain::CachedHost;
        info.size=4*1024*1024;info.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        buffer=device.create_buffer(info);
    }
    std::vector<VkBufferCopy> regions;regions.reserve(pages.size());
    for(const auto page:pages)regions.push_back({VkDeviceSize(page)*8192,VkDeviceSize(page)*8192,8192});
    cmd.barrier(VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_WRITE_BIT,VK_PIPELINE_STAGE_2_COPY_BIT,VK_ACCESS_2_TRANSFER_READ_BIT);
    cmd.copy_buffer(*buffer,vram,regions.data(),regions.size());
    // For the host's read, and before later copies: the next upload into GS memory must not overwrite these pages while
    // this copy still reads them (found by the synchronization validation, 2026-11-09).
    cmd.barrier(VK_PIPELINE_STAGE_2_COPY_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_2_HOST_BIT|VK_PIPELINE_STAGE_2_COPY_BIT,VK_ACCESS_2_HOST_READ_BIT);
}
}

void GpuGsBackend::copyPageBeforeUpload(unsigned page) {
    auto& s=*state_;
    auto& copy=s.palette_copies[s.next_palette_copy];
    // The slot the frame's end submits; while the GPU is three frames behind it is still busy, and the page is not copied.
    if(copy.pending || std::find(copy.before_pages.begin(),copy.before_pages.end(),page)!=copy.before_pages.end())return;
    s.gs.flush(); // The draws so far, the palette's among them, go to the GPU before the copy.
    auto cmd=s.device->request_command_buffer();
    copyPages(*s.device,s.gs.get_vram_buffer(),*cmd,copy.before_buffer,{page});
    s.device->submit(cmd);
    copy.before_pages.push_back(page);
}

void GpuGsBackend::privileged(unsigned index,std::uint64_t value) {
    if(index>14)throw std::runtime_error("GPU GS: privileged register index out of range");
    if(state_->dumpingGif()) {state_->dumpRecord('P',std::uint32_t(index));state_->gif_dump.write(reinterpret_cast<const char*>(&value),8);}
    state_->gs.get_priv_register_state().qwords_lo[index*2]=value; // Same order as the PS2 register block.
}

void GpuGsBackend::submit() {state_->gs.flush();}

void GpuGsBackend::followLoads(std::span<const std::uint8_t> ram) {if(state_->pack)state_->pack->followLoads(ram);}
void GpuGsBackend::noteLoads(std::uint64_t count,bool fight) {if(state_->pack)state_->pack->noteLoads(count,fight);}
void GpuGsBackend::stopFollowingLoads() {if(state_ && state_->pack)state_->pack->stopFollowing();}
void GpuGsBackend::noteFight(bool fight,bool loading) {if(state_->reserve)state_->reserve->flip(fight,loading);}

void GpuGsBackend::awaitFrameChange() {
    auto& s=*state_;
    std::lock_guard guard(s.frame_change_lock);
    if(auto& fence=s.frame_changes[s.next_frame_change])fence->wait();
}

void GpuGsBackend::markFrameChange() {
    auto& s=*state_;
    std::lock_guard guard(s.frame_change_lock);
    auto& fence=s.frame_changes[s.next_frame_change];
    fence.reset();s.device->submit_empty(Vulkan::CommandBuffer::Type::Generic,&fence);
    s.next_frame_change=(s.next_frame_change+1)%unsigned(s.frame_changes.size());
}

void GpuGsBackend::registerRenderThread(unsigned index) {Util::register_thread_index(index);}

DisplayFrame GpuGsBackend::scanout(unsigned field) {
    vsync(field);
    return readback();
}

std::pair<unsigned,unsigned> GpuGsBackend::vsync(unsigned field) {
    ParallelGS::VSyncInfo info{};
    info.phase=field&1;
    // Read by a copy (readback) or a blit (the window presenter).
    info.dst_layout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    info.dst_stage=VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
    info.dst_access=VK_ACCESS_2_TRANSFER_READ_BIT;
    info.force_progressive=true;info.anti_blur=true;info.high_resolution_scanout=state_->high_resolution;
    info.quad_resolution_scanout=state_->quad_resolution;
    const bool second=state_->queue==Vulkan::CommandBuffer::Type::AsyncCompute;
    if(gpu_when_log::on()) {
        state_->gs.flush();
        gpu_when_log::mark(*state_->device,state_->queue,second?"second drawn":"main drawn");
        gpu_when_log::mark(*state_->device,Vulkan::CommandBuffer::Type::Generic,second?"second scanout begins":"main scanout begins");
    }
    const auto result=state_->gs.vsync(info);
    gpu_when_log::mark(*state_->device,Vulkan::CommandBuffer::Type::Generic,second?"second scanned out":"main scanned out");
    state_->picture=result.image;
    if(!result.image)return {0,0};
    return {result.image->get_width(),result.image->get_height()};
}

DisplayFrame GpuGsBackend::readback() {
    DisplayFrame frame;
    if(!state_->picture)return frame;
    submit(); // Between flips (the in-game menu opens there); the next frame context below waits for it.
    auto& device=*state_->device;
    const auto& image=*state_->picture;
    frame.width=image.get_width();frame.height=image.get_height();
    Vulkan::BufferCreateInfo buffer_info{};
    buffer_info.domain=Vulkan::BufferDomain::CachedHost;
    buffer_info.size=VkDeviceSize(frame.width)*frame.height*4;
    buffer_info.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    const auto buffer=device.create_buffer(buffer_info);
    auto cmd=device.request_command_buffer();
    cmd->copy_image_to_buffer(*buffer,image,0,{0,0,0},{frame.width,frame.height,1},0,0,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1});
    cmd->barrier(VK_PIPELINE_STAGE_2_COPY_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_2_HOST_BIT,VK_ACCESS_2_HOST_READ_BIT);
    Vulkan::Fence fence;
    device.submit(cmd,&fence);
    fence->wait();
    const auto* rgba=static_cast<const std::uint32_t*>(device.map_host_buffer(*buffer,Vulkan::MEMORY_ACCESS_READ_BIT));
    frame.bgra.resize(std::size_t(frame.width)*frame.height);
    for(std::size_t i=0;i<frame.bgra.size();++i) { // RGBA8 to the window's BGRA, opaque.
        const auto p=rgba[i];
        frame.bgra[i]=0xFF000000u|((p&0xFF)<<16)|(p&0xFF00)|((p>>16)&0xFF);
    }
    device.unmap_host_buffer(*buffer,Vulkan::MEMORY_ACCESS_READ_BIT);
    markFrameChange();
    device.next_frame_context();
    return frame;
}

WindowPresenter& GpuGsBackend::windowPresenter(std::function<void(const std::function<void()>&)> around_frame) {
    if(!state_->presenter)
        state_->presenter=std::make_unique<GpuWindowPresenter>(state_->context,state_->device,[this]{
            const auto& from=state_->shown_from?*state_->shown_from->state_:*state_;
            return state_->shown_slot>=0?from.held[unsigned(state_->shown_slot)]:from.picture;
        },std::move(around_frame),[this]{markFrameChange();});
    return *state_->presenter;
}

void GpuGsBackend::closeWindowPresenter() {state_->presenter.reset();}

bool GpuGsBackend::presentPictureOf(const GpuGsBackend& source,std::chrono::steady_clock::duration after,char kind) {
    return state_->presenter && source.state_->picture && state_->presenter->showPicture(source.state_->picture,after,kind);
}

bool GpuGsBackend::presentPictureAt(const GpuGsBackend& source,std::chrono::steady_clock::time_point at,char kind,std::function<void()> handed) {
    return state_->presenter && source.state_->picture && state_->presenter->showPictureAt(source.state_->picture,at,kind,std::move(handed));
}

bool GpuGsBackend::presentHeldAt(unsigned slot,std::chrono::steady_clock::time_point at,char kind) {
    const auto& picture=state_->held.at(slot);
    return state_->presenter && picture && state_->presenter->showPictureAt(picture,at,kind);
}

void GpuGsBackend::enableHdTextures(const std::filesystem::path& folder,std::uint64_t budget_bytes,GsTextureNames& names,bool playstation_buttons,
                                    const std::filesystem::path& overrides) {
    if(!budget_bytes) {
        // The largest device-local heap's room left (VK_EXT_memory_budget), halved: the rest for the renderer and others.
        auto& device=*state_->device;
        Vulkan::HeapBudget heaps[VK_MAX_MEMORY_HEAPS]{};device.get_memory_budget(heaps);
        const auto& properties=device.get_memory_properties();
        std::uint64_t room=0;
        for(std::uint32_t h=0;h<properties.memoryHeapCount;++h)
            if((properties.memoryHeaps[h].flags&VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && heaps[h].budget_size>heaps[h].device_usage)
                room=std::max<std::uint64_t>(room,heaps[h].budget_size-heaps[h].device_usage);
        budget_bytes=std::clamp<std::uint64_t>(room/2,256ull<<20,8ull<<30);
    }
    state_->pack=std::make_shared<HdTexturePack>(*state_->device,folder,budget_bytes,playstation_buttons,overrides);
    if(state_->reserve)state_->reserve->expectTextures(budget_bytes);
    replaceTextures(names);
    if(std::getenv("BT2_PALETTE_CHECK"))names.palette_truth=[this]{return readVram();}; // Diagnostics: the painted palettes checked.
}

void GpuGsBackend::shareHdTextures(const GpuGsBackend& primary,GsTextureNames& names,bool late_palettes) {
    if(!primary.state_->pack)return;
    state_->pack=primary.state_->pack;
    primary.state_->palette_targets.push_back({&names,late_palettes}); // Drawn palettes from the primary's copies.
    state_->shared_from=const_cast<GpuGsBackend*>(&primary);
    if(primary.state_->names)names.shareHashesWith(*primary.state_->names); // It names the same textures.
    replaceTextures(names);
}

void GpuGsBackend::dumpTexture(GsTextureNames& names,std::uint64_t tex0,const std::string& name) {
    if(!state_->dumped.insert(name).second)return;
    const auto pixels=names.pixels(tex0);
    if(pixels.empty())return;
    const unsigned width=1u<<((tex0>>26)&15),height=1u<<((tex0>>30)&15);
    // Uncompressed 32-bit TGA, rows from the top.
    std::uint8_t header[18]{};
    header[2]=2;header[12]=std::uint8_t(width);header[13]=std::uint8_t(width>>8);
    header[14]=std::uint8_t(height);header[15]=std::uint8_t(height>>8);header[16]=32;header[17]=0x28;
    std::ofstream out(state_->dump_folder/(name+".tga"),std::ios::binary);
    out.write(reinterpret_cast<const char*>(header),sizeof header);
    for(const std::uint32_t p:pixels) {
        const char bgra[4]{char((p>>16)&0xFF),char((p>>8)&0xFF),char(p&0xFF),char(p>>24)};
        out.write(bgra,4);
    }
}

void GpuGsBackend::replaceTextures(GsTextureNames& names) {
    if(!state_->names) {state_->names=&names;state_->palette_targets.push_back({&names,false});}
    names.on_late_upload=[this](unsigned page){copyPageBeforeUpload(page);};
    state_->gs.texture_replacement=[this,&names](const ParallelGS::TextureDescriptor& desc)->Vulkan::ImageHandle {
        const auto name=names.name(desc.tex0.bits,desc.texa.bits);
        if(!name)return {};
        // A drawn palette overwritten later in the frame, before a copy of it as drawn came back (gs_texture_names.h): the
        // original is drawn.
        if(name->palette_unknown) {++state_->pack->palettes_unknown;return {};}
        // As older PCSX2 versions named it (the used palette entries), then as newer ones do (the whole palette).
        const auto key=[&](std::uint64_t palette){return HdTexturePack::Key{name->texture,palette,name->format,name->has_palette};};
        bool loading=false;
        const auto look=[&](std::uint64_t palette){const auto found=state_->pack->find(key(palette));loading=loading || found.loading;return found.image;};
        const auto* image=name->has_palette?look(name->palette_used):nullptr;
        if(!image)image=look(name->palette);
        // A palette the game drew (the fighters' lit bodies) without a file of its own: the closest lit
        // variant (step 9), chosen once per palette.
        if(!image && !loading && name->has_palette && name->palette_drawn) {
            const auto at=std::make_pair(name->texture^(std::uint64_t(name->format)*0x9E3779B97F4A7C15ull),name->palette);
            auto chosen=state_->variants.find(at);
            if(chosen==state_->variants.end()) {
                if(const auto colours=names.colours(desc.tex0.bits,desc.texa.bits)) {
                    const auto choice=state_->pack->closest(name->texture,name->format,*colours);
                    if(choice.loading)loading=true;
                    else {
                        if(state_->variants.size()>=4096)state_->variants.clear();
                        chosen=state_->variants.emplace(at,choice).first;
                    }
                }
            }
            if(chosen!=state_->variants.end() && chosen->second.key) {
                image=look(chosen->second.key->palette);
                auto& recolour=state_->gs.texture_replacement_recolour;
                const auto& fit=chosen->second.fit;
                recolour.enabled=image!=nullptr;
                std::copy(fit.gain.begin(),fit.gain.end(),recolour.gain);std::copy(fit.offset.begin(),fit.offset.end(),recolour.offset);
            }
        }
        if(!image && loading)state_->gs.texture_replacement_pending=true; // The original is not kept meanwhile.
        if(!image && !loading && !state_->dump_folder.empty())dumpTexture(names,desc.tex0.bits,name->has_palette?name->textUsed():name->text());
        if(!image && !loading && state_->missing_marker)return state_->missing_marker;
        return image?image->handle:Vulkan::ImageHandle{};
    };
    // BT2_TEXTURE_DUMP=<folder> (a diagnostic): each texture the pack has no replacement for is written once, by its
    // name, as a TGA (the main renderer's only), to see which pieces of a screen are still the original's.
    if(const char* folder=std::getenv("BT2_TEXTURE_DUMP"); folder && !state_->shared_from) {
        state_->dump_folder=folder;std::filesystem::create_directories(state_->dump_folder);
    }
    // BT2_HD_SHOW_MISSING=1 (a diagnostic): a texture the pack has no replacement for is drawn magenta, so a
    // picture shows which areas are still the original's.
    if(std::getenv("BT2_HD_SHOW_MISSING") && !state_->missing_marker) {
        const std::uint8_t magenta[8]{0x1F,0xF8,0x1F,0xF8,0,0,0,0}; // One BC1 block, both colours 0xF81F.
        const Vulkan::ImageInitialData initial{magenta,0,0};
        state_->missing_marker=state_->device->create_image(Vulkan::ImageCreateInfo::immutable_2d_image(4,4,VK_FORMAT_BC1_RGBA_UNORM_BLOCK),&initial);
    }
}

void GpuGsBackend::enableTimestamps() {
    ParallelGS::DebugMode mode;mode.timestamps=true;
    state_->gs.set_debug_mode(mode);state_->timestamps=true;
}

std::string GpuGsBackend::timestampSummary() const {
    if(!state_ || !state_->timestamps || !state_->scanouts)return {};
    static constexpr const char* names[]{"host to VRAM","VRAM copies","palettes","texture uploads","triangle setup","binning","shading","readback","scanout","native passes"};
    double total=0;std::string parts;
    for(int n=0;n<int(ParallelGS::TimestampType::Count);++n) {
        const double ms=state_->gs.get_accumulated_timestamps(ParallelGS::TimestampType(n))*1000/state_->scanouts;total+=ms;
        char text[64];std::snprintf(text,sizeof text,"%s%s %.3f",parts.empty()?"":", ",names[n],ms);parts+=text;
    }
    char head[96];std::snprintf(head,sizeof head,"GPU time per frame (%u frames): %.3f ms: ",state_->scanouts,total);
    std::string text=head+parts;
    // The state copies for the second renderers (copyBuffers), timed with these timestamps.
    state_->device->timestamp_log([&](const std::string& tag,const Vulkan::TimestampIntervalReport& report) {
        if(!tag.starts_with("state "))return; // paraLLEl-GS's own intervals are in the parts above.
        char line[160];std::snprintf(line,sizeof line,"\nGPU time of %s: %.3f ms each, %.2f per frame context",tag.c_str(),report.time_per_accumulation*1000,report.accumulations_per_frame_context);
        text+=line;
    });
    return text;
}

std::string GpuGsBackend::nativePassSummary() const {return state_ && state_->native?state_->native->summary():std::string();}

HdTexturePack* GpuGsBackend::hdTexturePack() {return state_?state_->pack.get():nullptr;}

std::string GpuGsBackend::hdTextureSummary() const {
    if(!state_ || !state_->pack)return {};
    const auto& p=*state_->pack;
    return "HD textures: "+std::to_string(p.names())+" in the pack ("+std::to_string(p.duplicates)+" duplicate names), "
        +std::to_string(p.found)+" draws replaced, "+std::to_string(p.missing)+" without a replacement; "+std::to_string(p.variants_chosen)+" drawn palettes by a lit variant, "
        +std::to_string(p.variants_too_far)+" with none near enough, "+std::to_string(p.palettes_unknown)+" draws of a palette drawn and overwritten left original, "+std::to_string(p.read_ahead)+" variants read ahead; "+std::to_string(p.loaded)+" loaded, "
        +std::to_string(p.expected)+" ahead from the game's loads ("+std::to_string(p.scans)+" scans, "+std::to_string(int(p.scan_seconds*1000))+" ms), "+std::to_string(p.late)+" not ready at their first draw, "+std::to_string(p.evicted)+" dropped for the budget, "+std::to_string(p.refused)+" files refused; peak "+std::to_string(p.peak_bytes>>20)+" MB of a budget of "+std::to_string(p.budget()>>20)+" MB; reading "+std::to_string(int(p.read_seconds*1000))+" ms (all readers), making images "+std::to_string(int(p.image_seconds*1000))+" ms";
}
