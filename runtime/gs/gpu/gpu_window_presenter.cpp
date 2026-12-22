#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>
#else
#include <time.h>
#endif
#include "gs/gpu/gpu_window_presenter.h"
#include "gs/gpu/gpu_when_log.h"
#include "host/display_frame.h"
#include "host/drop_log.h"
#include "host/flight_recorder.h"
#include "host/sample_profiler.h"
#include "gs/gpu/native/shaders/edge_filter_spv.h"
#include "gs/gpu/native/shaders/present_scale_spv.h"
#include "thread_id.hpp"
#include "wsi.hpp"
#ifdef _WIN32
#include <vulkan/vulkan_win32.h>
#else
// Linux: the viewer's window is an SDL3 window (host/linux/viewer_window.h), whose surface SDL makes.
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <immintrin.h>
#endif
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
// Granite's WSI asks its platform for the surface and its size; here that is the viewer's window.
#ifdef _WIN32
using NativeWindow=HWND;
#else
using NativeWindow=SDL_Window*;
#endif
class WindowPlatform final : public Vulkan::WSIPlatform {
public:
    explicit WindowPlatform(NativeWindow window):window_(window) {}
#ifdef _WIN32
    VkSurfaceKHR create_surface(VkInstance instance,VkPhysicalDevice) override {
        const auto create=reinterpret_cast<PFN_vkCreateWin32SurfaceKHR>(vkGetInstanceProcAddr(instance,"vkCreateWin32SurfaceKHR"));
        if(!create)return VK_NULL_HANDLE;
        VkWin32SurfaceCreateInfoKHR info{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
        info.hinstance=GetModuleHandleA(nullptr);info.hwnd=window_;
        VkSurfaceKHR surface=VK_NULL_HANDLE;
        return create(instance,&info,nullptr,&surface)==VK_SUCCESS?surface:VK_NULL_HANDLE;
    }
    std::vector<const char*> get_instance_extensions() override {return {"VK_KHR_surface","VK_KHR_win32_surface"};}
#else
    VkSurfaceKHR create_surface(VkInstance instance,VkPhysicalDevice) override {
        VkSurfaceKHR surface=VK_NULL_HANDLE;
        return SDL_Vulkan_CreateSurface(window_,instance,nullptr,&surface)?surface:VK_NULL_HANDLE;
    }
    std::vector<const char*> get_instance_extensions() override {
        Uint32 count=0;
        const char* const* names=SDL_Vulkan_GetInstanceExtensions(&count);
        return names?std::vector<const char*>(names,names+count):std::vector<const char*>{};
    }
#endif
    uint32_t get_surface_width() override {return width_;}
    uint32_t get_surface_height() override {return height_;}
    bool alive(Vulkan::WSI&) override {return true;}
    void poll_input() override {}
    void poll_input_async(Granite::InputTrackerHandler*) override {}
    uintptr_t get_native_window() override {return reinterpret_cast<uintptr_t>(window_);}
    // The client area's size; a change makes the WSI build the swapchain again at the next frame.
    void size(unsigned width,unsigned height) {
        if(width==width_ && height==height_)return;
        width_=width;height_=height;resize=true;
    }
private:
    NativeWindow window_;unsigned width_=1,height_=1;
};

VkOffset3D corner(int x,int y) {return {x,y,0};}
VkOffset3D extent(int width,int height) {return {width,height,1};}

// BT2_PRESENT_PREPARED=0: a DXGI present's GPU part queued at the picture's time as before (for comparisons; run).
bool prepareEarly() {static const bool on=!(std::getenv("BT2_PRESENT_PREPARED") && std::string_view(std::getenv("BT2_PRESENT_PREPARED"))=="0");return on;}

// BT2_VARIABLE_REFRESH=1 (the setting "Variable refresh"): presented at once, tearing allowed (present).
bool variableRefresh() {static const bool on=std::getenv("BT2_VARIABLE_REFRESH") && std::string_view(std::getenv("BT2_VARIABLE_REFRESH"))=="1";return on;}

// BT2_PRESENT_WAIT=1: presents wait for the display's refresh (sync interval 1), as before 2026-12-10 (present).
bool waitForRefresh() {static const bool on=std::getenv("BT2_PRESENT_WAIT") && std::string_view(std::getenv("BT2_PRESENT_WAIT"))=="1";return on;}

// BT2_REFRESH_SLOTS=1 (an experiment, with BT2_PRESENT_WAIT=1, off by default): each picture presented in the middle of a refresh interval
// (host/refresh_slots.h) instead of at its time. Measured on a 144 Hz display (2026-12-10, high frame rate plan): it
// cut dropped presents in a heavy windowed fight (13.3% to 0.5%) but made the light windowed fight (0.5% to 5.5%) and
// directly flipped fullscreen with FreeSync uneven. BT2_REFRESH_PHASE=<0 to 1>: where in the interval (0.5).
bool refreshSlots() {static const bool on=std::getenv("BT2_REFRESH_SLOTS") && std::string_view(std::getenv("BT2_REFRESH_SLOTS"))=="1";return on;}
double phase() {
    static const double value=[] {const char* text=std::getenv("BT2_REFRESH_PHASE");const double v=text?std::atof(text):0.5;return v>=0 && v<1?v:0.5;}();
    return value;
}

// The display's refresh period and the time of a recent refresh, from the desktop compositor; false when it does not
// say. QueryPerformanceCounter's ticks are the steady clock's time base on Windows.
#ifdef _WIN32
bool displayRefresh(std::chrono::steady_clock::time_point& refresh,std::chrono::steady_clock::duration& period) {
    DWM_TIMING_INFO info{};info.cbSize=sizeof info;
    if(FAILED(DwmGetCompositionTimingInfo(nullptr,&info)) || !info.qpcRefreshPeriod || !info.qpcVBlank)return false;
    static const long long frequency=[] {LARGE_INTEGER f;QueryPerformanceFrequency(&f);return f.QuadPart;}();
    const auto ticks=[](unsigned long long count) {
        const long long whole=static_cast<long long>(count)/frequency,part=static_cast<long long>(count)%frequency;
        return std::chrono::nanoseconds(whole*1000000000LL+part*1000000000LL/frequency);
    };
    refresh=std::chrono::steady_clock::time_point(std::chrono::duration_cast<std::chrono::steady_clock::duration>(ticks(info.qpcVBlank)));
    period=std::chrono::duration_cast<std::chrono::steady_clock::duration>(ticks(info.qpcRefreshPeriod));
    return period>std::chrono::milliseconds(2) && period<std::chrono::milliseconds(50);
}
#else // Only the DXGI way asks (run).
bool displayRefresh(std::chrono::steady_clock::time_point&,std::chrono::steady_clock::duration&) {return false;}
#endif

// One step of a spinning wait, keeping the core.
void spinPause() {
#ifdef _WIN32
    YieldProcessor();
#else
    _mm_pause(); // What YieldProcessor is on x64.
#endif
}

// BT2_SHARP_SCALING=0: the bilinear stretch as before (for comparing pictures).
bool sharpScaling() {static const bool on=!(std::getenv("BT2_SHARP_SCALING") && std::string_view(std::getenv("BT2_SHARP_SCALING"))=="0");return on;}

// BT2_EDGE_FILTER=1 (the setting "Edge smoothing"): the picture's edges smoothed before it is scaled (edgeFilter).
bool edgeFiltering() {static const bool on=std::getenv("BT2_EDGE_FILTER") && std::string_view(std::getenv("BT2_EDGE_FILTER"))=="1";return on;}

// BT2_EDGE_FILTER_SAVE=<picture>:<path prefix>: the window's n-th renderer picture (counted from 1) as it comes and
// after the edge filter, written to <prefix>-before.ppm and <prefix>-after.ppm (to compare them; with the filter on).
struct EdgeFilterSave {unsigned picture=0;std::string prefix;};
const EdgeFilterSave& edgeFilterSave() {
    static const EdgeFilterSave save=[] {
        EdgeFilterSave out;const char* text=std::getenv("BT2_EDGE_FILTER_SAVE");if(!text)return out;
        const char* colon=std::strchr(text,':');
        if(!colon)throw std::runtime_error("BT2_EDGE_FILTER_SAVE: expected <picture>:<path prefix>");
        out.picture=unsigned(std::strtoul(text,nullptr,10));out.prefix=colon+1;return out;
    }();
    return save;
}

// An RGBA8 image in TRANSFER_SRC_OPTIMAL copied into a host buffer by `cmd`; readable once the work is done.
Vulkan::BufferHandle copyToHost(Vulkan::Device& device,Vulkan::CommandBuffer& cmd,const Vulkan::Image& image) {
    Vulkan::BufferCreateInfo info{};
    info.domain=Vulkan::BufferDomain::CachedHost;info.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    info.size=VkDeviceSize(image.get_width())*image.get_height()*4;
    auto buffer=device.create_buffer(info);
    cmd.copy_image_to_buffer(*buffer,image,0,{0,0,0},{image.get_width(),image.get_height(),1},0,0,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1});
    cmd.barrier(VK_PIPELINE_STAGE_2_COPY_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_2_HOST_BIT,VK_ACCESS_2_HOST_READ_BIT);
    return buffer;
}

void writeHostCopy(Vulkan::Device& device,const Vulkan::Buffer& buffer,unsigned width,unsigned height,const std::string& path) {
    DisplayFrame frame;frame.width=width;frame.height=height;frame.bgra.resize(std::size_t(width)*height);
    const auto* rgba=static_cast<const std::uint32_t*>(device.map_host_buffer(buffer,Vulkan::MEMORY_ACCESS_READ_BIT));
    for(std::size_t i=0;i<frame.bgra.size();++i)frame.bgra[i]=0xFF000000u|((rgba[i]&0xFF)<<16)|(rgba[i]&0xFF00)|((rgba[i]>>16)&0xFF);
    device.unmap_host_buffer(buffer,Vulkan::MEMORY_ACCESS_READ_BIT);
    writePpm(path,frame);
}

// A picture of the processor's (the status line, a picture shown from memory) as an image, copied in by `cmd` itself and
// left ready to be copied from. Not by Device::create_image with initial data: that copies on the transfer queue and
// hands the wait for it to the next submission on the graphics queue, which can be a renderer's, so the presenter's
// copy could read the image before it was written: the frame rate display's black box flickered (the user,
// 2026-12-14).
Vulkan::ImageHandle uploadInCommand(Vulkan::Device& device,Vulkan::CommandBuffer& cmd,const DisplayFrame& picture) {
    auto info=Vulkan::ImageCreateInfo::immutable_2d_image(picture.width,picture.height,VK_FORMAT_B8G8R8A8_UNORM);
    info.usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;info.initial_layout=VK_IMAGE_LAYOUT_UNDEFINED;
    auto image=device.create_image(info);
    cmd.image_barrier(*image,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_PIPELINE_STAGE_2_NONE,0,VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT);
    std::memcpy(cmd.update_image(*image),picture.bgra.data(),picture.bgra.size()*sizeof picture.bgra[0]);
    cmd.image_barrier(*image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_READ_BIT);
    return image;
}

// The picture copied into `copy` (an image of the presenter's own, so the renderer's picture keeps its layout), left
// ready to be sampled by a compute pass.
void copyForSampling(Vulkan::Device& device,Vulkan::CommandBuffer& cmd,const Vulkan::Image& picture,Vulkan::ImageHandle& copy) {
    const unsigned w=picture.get_width(),h=picture.get_height();
    if(!copy || copy->get_width()!=w || copy->get_height()!=h) {
        auto info=Vulkan::ImageCreateInfo::immutable_2d_image(w,h,VK_FORMAT_R8G8B8A8_UNORM);
        info.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;info.initial_layout=VK_IMAGE_LAYOUT_UNDEFINED;
        copy=device.create_image(info);
    }
    cmd.image_barrier(*copy,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,0,VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT);
    cmd.blit_image(*copy,picture,corner(0,0),extent(int(w),int(h)),corner(0,0),extent(int(w),int(h)),0,0,0,0,1,VK_FILTER_NEAREST);
    cmd.image_barrier(*copy,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

// A storage image of `width` x `height` for a compute pass's result, made when the size changes, ready to be written.
void prepareResult(Vulkan::Device& device,Vulkan::CommandBuffer& cmd,unsigned width,unsigned height,Vulkan::ImageHandle& result) {
    if(!result || result->get_width()!=width || result->get_height()!=height) {
        auto info=Vulkan::ImageCreateInfo::immutable_2d_image(width,height,VK_FORMAT_R8G8B8A8_UNORM);
        info.usage=VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;info.initial_layout=VK_IMAGE_LAYOUT_UNDEFINED;
        result=device.create_image(info);
    }
    cmd.image_barrier(*result,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,
        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,0,VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
}

void finishResult(Vulkan::CommandBuffer& cmd,const Vulkan::Image& result) {
    cmd.image_barrier(result,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_READ_BIT);
}

Vulkan::ResourceLayout samplerToStorage(unsigned push_size) {
    Vulkan::ResourceLayout layout;
    layout.sets[0].sampled_image_mask=1u;layout.sets[0].storage_image_mask=2u;layout.sets[0].fp_mask=3u;
    layout.sets[0].meta[0].array_size=1;layout.sets[0].meta[1].array_size=1;
    layout.push_constant_size=push_size;
    return layout;
}

// The picture with its edges smoothed (shaders/edge_filter.comp) into `filtered`, at its own size, left in
// TRANSFER_SRC_OPTIMAL.
void edgeFilter(Vulkan::Device& device,Vulkan::CommandBuffer& cmd,const Vulkan::Image& picture,Vulkan::ImageHandle& copy,Vulkan::ImageHandle& filtered) {
    const unsigned w=picture.get_width(),h=picture.get_height();
    copyForSampling(device,cmd,picture,copy);
    prepareResult(device,cmd,w,h,filtered);
    struct {std::int32_t size[2];float texel[2];} push{{int(w),int(h)},{1.0f/float(w),1.0f/float(h)}};
    auto layout=samplerToStorage(sizeof push);
    cmd.set_program(device.request_program(edge_filter_spv,sizeof edge_filter_spv,&layout));
    cmd.set_texture(0,0,copy->get_view(),Vulkan::StockSampler::LinearClamp);
    cmd.set_storage_texture(0,1,filtered->get_view());
    cmd.push_constants(&push,0,sizeof push);
    cmd.dispatch((w+7)/8,(h+7)/8,1);
    finishResult(cmd,*filtered);
}

// The picture scaled to `width` x `height` by Lanczos-2 (shaders/present_scale.comp) into `scaled`, left in
// TRANSFER_SRC_OPTIMAL. The picture is first copied into `copy`, an image of the presenter's own, so the renderer's
// picture keeps its layout.
void scaleSharp(Vulkan::Device& device,Vulkan::CommandBuffer& cmd,const Vulkan::Image& picture,unsigned width,unsigned height,
                Vulkan::ImageHandle& copy,Vulkan::ImageHandle& scaled) {
    const unsigned w=picture.get_width(),h=picture.get_height();
    copyForSampling(device,cmd,picture,copy);
    prepareResult(device,cmd,width,height,scaled);
    struct {std::int32_t size[2],source_size[2];float step[2];} push{{int(width),int(height)},{int(w),int(h)},{float(w)/float(width),float(h)/float(height)}};
    auto layout=samplerToStorage(sizeof push);
    cmd.set_program(device.request_program(present_scale_spv,sizeof present_scale_spv,&layout));
    cmd.set_texture(0,0,copy->get_view(),Vulkan::StockSampler::NearestClamp);
    cmd.set_storage_texture(0,1,scaled->get_view());
    cmd.push_constants(&push,0,sizeof push);
    cmd.dispatch((width+7)/8,(height+7)/8,1);
    finishResult(cmd,*scaled);
}
}

struct GpuWindowPresenter::State {
    NativeWindow window=nullptr;
    std::unique_ptr<WindowPlatform> platform;
    std::unique_ptr<Vulkan::WSI> wsi;
    Vulkan::ImageHandle enlarged; // The picture at whole multiples of its size, kept while the size stays.
    Vulkan::ImageHandle copy,scaled; // scaleSharp: the picture copied to be sampled, and scaled; kept while the sizes stay.
    Vulkan::ImageHandle edge_copy,filtered; // edgeFilter's, the same way.
    unsigned filtered_pictures=0; // BT2_EDGE_FILTER_SAVE's count.
    Vulkan::ImageHandle status;DisplayFrame status_shown; // The status line's image, kept while its pixels stay.
    ~State() {status.reset();enlarged.reset();copy.reset();scaled.reset();edge_copy.reset();filtered.reset();wsi.reset();} // The swapchain goes before its platform.
};

struct GpuWindowPresenter::PresentDump {
    unsigned first=0,count=0,seen=0;std::string folder;
    struct Taken {unsigned n=0;char kind='?';long long at_us=0;unsigned width=0,height=0;Vulkan::BufferHandle buffer;std::vector<std::uint8_t> rgb;};
    std::vector<Taken> taken;bool capturing=false,written=false;
    Vulkan::ImageHandle reduced;
    PresentDump() {
        const char* text=std::getenv("BT2_PRESENT_DUMP");if(!text)return;
        const std::string value=text;const auto a=value.find(':'),b=value.find(':',a==std::string::npos?a:a+1);
        if(a==std::string::npos || b==std::string::npos)throw std::runtime_error("BT2_PRESENT_DUMP: expected <first>:<count>:<folder>");
        first=unsigned(std::stoul(value.substr(0,a)));count=unsigned(std::stoul(value.substr(a+1,b-a-1)));folder=value.substr(b+1);
    }
    // In the picture's command buffer: the source made 480 pixels wide and copied to the host.
    void capture(Vulkan::Device& device,Vulkan::CommandBuffer& cmd,const Vulkan::Image& source) {
        capturing=false;
        if(!count || written)return;
        ++seen;
        if(seen<first || seen>=first+count)return;
        const unsigned w=480,h=std::max(1u,unsigned(std::uint64_t(source.get_height())*w/std::max(1u,source.get_width())));
        if(!reduced || reduced->get_width()!=w || reduced->get_height()!=h) {
            auto info=Vulkan::ImageCreateInfo::render_target(w,h,VK_FORMAT_R8G8B8A8_UNORM);
            info.usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;info.initial_layout=VK_IMAGE_LAYOUT_UNDEFINED;
            reduced=device.create_image(info);
        }
        cmd.image_barrier(*reduced,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,0,VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT);
        cmd.blit_image(*reduced,source,corner(0,0),extent(int(w),int(h)),corner(0,0),extent(int(source.get_width()),int(source.get_height())),0,0,0,0,1,VK_FILTER_LINEAR);
        cmd.image_barrier(*reduced,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_READ_BIT);
        Taken t;t.n=seen;t.width=w;t.height=h;t.buffer=copyToHost(device,cmd,*reduced);
        taken.push_back(std::move(t));capturing=true;
    }
    // After the present (its copy done): the picture kept, and all written once the last is taken.
    void presented(Vulkan::Device& device,char kind,std::chrono::steady_clock::time_point at) {
        if(!capturing)return;
        capturing=false;
        auto& t=taken.back();t.kind=kind;t.at_us=std::chrono::duration_cast<std::chrono::microseconds>(at.time_since_epoch()).count();
        const auto* rgba=static_cast<const std::uint8_t*>(device.map_host_buffer(*t.buffer,Vulkan::MEMORY_ACCESS_READ_BIT));
        t.rgb.resize(std::size_t(t.width)*t.height*3);
        for(std::size_t i=0;i<std::size_t(t.width)*t.height;++i) {t.rgb[i*3]=rgba[i*4];t.rgb[i*3+1]=rgba[i*4+1];t.rgb[i*3+2]=rgba[i*4+2];}
        device.unmap_host_buffer(*t.buffer,Vulkan::MEMORY_ACCESS_READ_BIT);
        t.buffer.reset();
        if(taken.size()<count)return;
        written=true;
        std::ofstream index(folder+"/index.txt");
        for(const auto& p:taken) {
            index<<p.n<<' '<<p.kind<<' '<<p.at_us<<'\n';
            std::ofstream out(folder+"/"+std::to_string(p.n)+".ppm",std::ios::binary);
            out<<"P6\n"<<p.width<<' '<<p.height<<"\n255\n";
            out.write(reinterpret_cast<const char*>(p.rgb.data()),std::streamsize(p.rgb.size()));
        }
        taken.clear();
    }
};

double GpuWindowPresenter::refreshPhase() {return phase();}

GpuWindowPresenter::GpuWindowPresenter(Vulkan::ContextHandle context,Vulkan::DeviceHandle device,std::function<Vulkan::ImageHandle()> renderer_picture,
                                       std::function<void(const std::function<void()>&)> around_frame,std::function<void()> before_change)
    :dump_(std::make_unique<PresentDump>()),state_(std::make_unique<State>()),context_(std::move(context)),device_(std::move(device)),
     renderer_picture_(std::move(renderer_picture)),around_frame_(std::move(around_frame)),before_change_(std::move(before_change)),thread_([this]{run();}) {}

GpuWindowPresenter::~GpuWindowPresenter() {
    {std::lock_guard guard(lock_);stop_=true;}
    changed_.notify_all();
    thread_.join();
    if(device_)device_->wait_idle();
    dump_.reset();
    state_.reset();
}

void GpuWindowPresenter::show(void* window,const DisplayFrame* frame,Rect at,unsigned client_width,unsigned client_height,bool smooth,
                              const DisplayFrame& status,Rect status_at) {
    Request request;
    request.window=window;request.at=at;request.client_width=client_width;request.client_height=client_height;request.smooth=smooth;
    request.status=status;request.status_at=status_at;
    if(frame)request.frame=*frame;else request.picture=renderer_picture_();
    {
        std::lock_guard guard(lock_);
        if(failure_) {auto failure=failure_;failure_=nullptr;std::rethrow_exception(failure);}
        layout_.emplace();layout_->window=window;layout_->at=at;layout_->client_width=client_width;layout_->client_height=client_height;layout_->smooth=smooth;
        layout_->status=status;layout_->status_at=status_at; // The status line (frame rate, fast forward) on every picture.
        if(next_at_) {request.present_at=*next_at_;next_at_.reset();}
        request.due=std::max(std::chrono::steady_clock::now(),request.present_at);request.free_run=free_run_;
        request.queued_us=std::chrono::duration_cast<std::chrono::microseconds>(request.due.time_since_epoch()).count();
        queue(std::move(request));
    }
    changed_.notify_all();
}

// Two pictures wait behind the one being presented, three when the new one is scheduled (a time or a field after the
// last); a further one replaces the newest. In a 60 fps fight the game's frame can be ready a frame early, so the
// in-between and main pictures of the next frame wait behind those of this one: with two allowed, the next in-between
// picture was replaced by its main picture, presented a field after the last one, and a field went without a new
// picture (45 times in a 3,000-frame fight at 16x, 2026-12-10).
void GpuWindowPresenter::queue(Request request) {
    const bool scheduled=request.after_last || request.present_at!=std::chrono::steady_clock::time_point{};
    if(pending_.size()>=(scheduled?3u:2u)) {
        static std::ofstream log=[] {const char* p=std::getenv("BT2_LATENCY_LOG");return p?std::ofstream(std::string(p)+".replaced"):std::ofstream();}();
        if(log.is_open())log<<"replaced,"<<pending_.back().kind<<','<<request.kind<<','<<request.queued_us<<'\n';
        pending_.back()=std::move(request);
    }
    else pending_.push_back(std::move(request));
}

void GpuWindowPresenter::layout(void* window,Rect at,unsigned client_width,unsigned client_height,bool smooth,const DisplayFrame& status,Rect status_at) {
    std::lock_guard guard(lock_);
    if(failure_) {auto failure=failure_;failure_=nullptr;std::rethrow_exception(failure);}
    layout_.emplace();layout_->window=window;layout_->at=at;layout_->client_width=client_width;layout_->client_height=client_height;layout_->smooth=smooth;
    layout_->status=status;layout_->status_at=status_at;
}

bool GpuWindowPresenter::showPicture(Vulkan::ImageHandle picture,std::chrono::steady_clock::duration after,char kind) {
    {
        std::lock_guard guard(lock_);
        if(!layout_ || failure_)return false;
        Request request=*layout_;
        request.picture=std::move(picture);request.after_last=after;request.kind=kind;
        request.due=std::chrono::steady_clock::now();
        request.queued_us=std::chrono::duration_cast<std::chrono::microseconds>(request.due.time_since_epoch()).count();
        queue(std::move(request));
    }
    changed_.notify_all();
    return true;
}

bool GpuWindowPresenter::showPictureAt(Vulkan::ImageHandle picture,std::chrono::steady_clock::time_point at,char kind,std::function<void()> handed) {
    {
        std::lock_guard guard(lock_);
        if(!layout_ || failure_)return false;
        Request request=*layout_;
        request.picture=std::move(picture);request.after_last.reset();request.present_at=at;request.kind=kind;request.handed=std::move(handed);
        request.due=std::max(std::chrono::steady_clock::now(),at);
        request.queued_us=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        queue(std::move(request));
    }
    changed_.notify_all();
    return true;
}

bool GpuWindowPresenter::showAgain(const DisplayFrame& status) {
    {
        std::lock_guard guard(lock_);
        if(!last_shown_ || failure_ || !pending_.empty())return false;
        Request request=*last_shown_;
        request.status=status;request.status_at={request.at.x+6,request.at.y+4,int(status.width),int(status.height)};
        request.due=std::chrono::steady_clock::now();request.present_at={};request.after_last.reset();request.free_run=true;request.kind='R';
        request.queued_us=std::chrono::duration_cast<std::chrono::microseconds>(request.due.time_since_epoch()).count();
        pending_.push_back(std::move(request));
    }
    changed_.notify_all();
    return true;
}

void GpuWindowPresenter::run() {
    Util::register_thread_index(thread_index);
    SampleProfiler::sampleThisThreadIfNamed("presenter");
    // The precise part of the wait for a picture's time (below): a high resolution waitable timer, as the frame pacer's.
    // On Linux clock_nanosleep on the steady clock's own clock, whose high-resolution timers wake as precisely.
    struct Timer {
#ifdef _WIN32
        HANDLE handle=CreateWaitableTimerExW(nullptr,nullptr,0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */,TIMER_ALL_ACCESS);
        ~Timer() {if(handle)CloseHandle(handle);}
        void waitUntil(std::chrono::steady_clock::time_point at) {
            const auto left=at-std::chrono::steady_clock::now();
            if(!handle || left<=std::chrono::microseconds(0))return;
            LARGE_INTEGER due;due.QuadPart=-std::chrono::duration_cast<std::chrono::nanoseconds>(left).count()/100; // Relative, in 100 ns.
            if(SetWaitableTimer(handle,&due,0,nullptr,nullptr,FALSE))WaitForSingleObject(handle,INFINITE);
        }
#else
        void waitUntil(std::chrono::steady_clock::time_point at) {
            const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(at.time_since_epoch()).count();
            const timespec until{time_t(ns/1000000000),long(ns%1000000000)};
            while(clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&until,nullptr)==EINTR) {}
        }
#endif
    } timer;
    for(;;) {
        Request request;
        {
            std::unique_lock guard(lock_);
            changed_.wait(guard,[this]{return !pending_.empty() || stop_;});
            if(pending_.empty())return;
            request=std::move(pending_.front());pending_.pop_front();
        }
        try {
            bool presenting=false;Vulkan::Fence copied;
            const auto started=std::max(std::chrono::steady_clock::now(),request.due);
            around_frame_([&]{presenting=present(request,copied);});
            if(!presenting)continue;
            // Through DXGI the present's GPU part (the release of the swapchain image on the Vulkan graphics queue and
            // DXGI's copy into its backbuffer, which waits for it) is queued now, right behind the picture's copy, and
            // only the flip waits for the picture's time. Queued at that time, it waited behind the frame the main
            // renderer had submitted meanwhile: in a 60 fps fight at 16x the in-between pictures, presented while the
            // next frame is drawn, reached the display about 3.5 ms later than presented, unevenly (up to 9 ms; DXGI's
            // statistics), the frames' own pictures, presented when the GPU is idle, on time (2026-12-10).
            const bool prepared=state_->wsi->uses_dxgi() && prepareEarly();
            if(prepared && !state_->wsi->end_frame())throw std::runtime_error("GPU presenter: presenting failed");
            if(request.handed) {request.handed();request.handed={};}
            // A picture scheduled ahead is ready now (copied, its frame ended) and waits for its time, so only its
            // present comes then (a newer picture handed over meanwhile queues behind it). Its time: a field after
            // the last picture, or a steady time after it was handed over that covers its GPU work (header). The GPU
            // work is timed from when this thread took the picture: a picture that waited behind another would
            // otherwise count its wait, and hold the pictures after it longer, and they would keep waiting.
            if(copied)copied->wait();
            if(prepared)state_->wsi->wait_prepared(); // And DXGI's copy: the picture is ready when both are done.
            const auto done=std::chrono::steady_clock::now();
            const double gpu_ms=std::chrono::duration<double,std::milli>(done-started).count();
            if(!request.free_run)drop_log.picture(gpu_ms); // host/drop_log.h
            flight_recorder.picture(gpu_ms); // host/flight_recorder.h
            // A free run's pictures (fast loading saturates the GPU: about 60 ms each) would hold the paced ones after
            // it for 120 pictures; they are presented when done.
            const auto at=request.after_last?last_present_+*request.after_last:request.free_run?done:request.due+usualCompletion(done-started);
            // With BT2_REFRESH_SLOTS=1 and BT2_PRESENT_WAIT=1 at the display's refreshes (no variable refresh): presented in the middle of the first refresh interval at
            // or after its time, never two in one interval (host/refresh_slots.h). The next picture scheduled a field
            // after this one counts from its time, not its slot, so the slots' rounding does not add up.
            auto present_at=at;
            std::chrono::steady_clock::time_point refresh;std::chrono::steady_clock::duration period;
            if(prepared && waitForRefresh() && !variableRefresh() && refreshSlots() && displayRefresh(refresh,period))
                present_at=slots_.take(std::max(at,std::chrono::steady_clock::now()),refresh,period);
            {
                // A condition variable's wake-up on Windows is late by up to the system's timer tick, sometimes past a
                // millisecond: waking 1 ms early, 5% of the in-between pictures still went out 0.5 to 1.2 ms late, and the
                // flip's picture after each came that much less than a field later (the user's display at their
                // settings, 2026-12-09). So the stoppable wait ends 3 ms early, a high resolution timer waits to 0.2 ms
                // before the time, and the rest is waited for by yielding, as the frame pacer does.
                std::unique_lock guard(lock_);
                const auto early=present_at-std::chrono::milliseconds(3);
                while(!stop_ && std::chrono::steady_clock::now()<early)changed_.wait_until(guard,early);
                if(stop_)return;
            }
            timer.waitUntil(present_at-std::chrono::microseconds(200));
            while(std::chrono::steady_clock::now()<present_at)spinPause();
            const auto flipped=std::chrono::steady_clock::now();
            {
                // Between two pictures of a 60 fps fight (host/drop_log.h).
                const auto between=[](char kind){return kind=='B' || kind=='E' || kind=='C';};
                if(!request.free_run && last_flipped_.time_since_epoch().count() && (between(request.kind) || between(last_kind_)))
                    drop_log.gap(std::chrono::duration<double,std::milli>(flipped-last_flipped_).count());
                last_flipped_=flipped;last_kind_=request.kind;
            }
            last_present_=present_at==at?flipped:at;
            if(!(prepared?state_->wsi->flip():state_->wsi->end_frame()))throw std::runtime_error("GPU presenter: presenting failed");
            logPresent(request.queued_us,done,request.kind,flipped,present_at,request.due,started);
            if(request.kind!='R') {std::lock_guard counted(presents_lock_);++presents_.count;presents_.last=flipped;}
            dump_->presented(*device_,request.kind,flipped);
            std::lock_guard guard(lock_);last_shown_=std::move(request);
        }
        catch(...) {std::lock_guard guard(lock_);if(!failure_)failure_=std::current_exception();}
    }
}

std::chrono::steady_clock::duration GpuWindowPresenter::usualCompletion(std::chrono::steady_clock::duration took) {
    return completion_.note(std::max(took,std::chrono::steady_clock::duration::zero()));
}

void GpuWindowPresenter::logPresent(long long queued_us,std::chrono::steady_clock::time_point done,char kind,std::chrono::steady_clock::time_point flipped,
                                    std::chrono::steady_clock::time_point planned,std::chrono::steady_clock::time_point due,std::chrono::steady_clock::time_point started) {
    static std::ofstream log=[] {const char* p=std::getenv("BT2_LATENCY_LOG");return p?std::ofstream(std::string(p)+".presents"):std::ofstream();}();
    if(!log.is_open())return;
    const auto now_us=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const auto us=[](std::chrono::steady_clock::time_point t){return std::chrono::duration_cast<std::chrono::microseconds>(t.time_since_epoch()).count();};
    // Then the time it was presented for (its due time plus the usual GPU completion), its due time (the time asked for, or
    // when handed over), when this thread took it, and when its GPU work and copy were done.
    log<<"picture,"<<now_us<<','<<kind<<','<<us(flipped)<<','<<us(planned)<<','<<us(due)<<','<<us(started)<<','<<us(done)<<'\n';
    std::uint64_t last=0,shown=0;std::int64_t shown_qpc=0;
    if(!state_->wsi->get_dxgi_frame_statistics(last,shown,shown_qpc))return;
    log<<"present,"<<last<<','<<queued_us<<','<<now_us<<','<<std::chrono::duration_cast<std::chrono::microseconds>(done.time_since_epoch()).count()<<'\n';
#ifdef _WIN32 // Other systems have no DXGI statistics: the return above.
    static std::uint64_t logged_shown=0;
    if(shown!=logged_shown) {
        // The steady clock counts QueryPerformanceCounter's ticks on Windows: the same time base.
        static const long long frequency=[] {LARGE_INTEGER f;QueryPerformanceFrequency(&f);return f.QuadPart;}();
        log<<"shown,"<<shown<<','<<static_cast<long long>(static_cast<double>(shown_qpc)*1e6/static_cast<double>(frequency))<<'\n';
        logged_shown=shown;
    }
#else
    (void)shown;(void)shown_qpc;
#endif
}

bool GpuWindowPresenter::present(const Request& request,Vulkan::Fence& done) {
    void* window=request.window;const Rect at=request.at;const bool smooth=request.smooth;
    const unsigned client_width=request.client_width,client_height=request.client_height;
    const DisplayFrame* frame=request.frame?&*request.frame:nullptr;
    const DisplayFrame& status=request.status;const Rect status_at=request.status_at;
    auto& s=*state_;
    // A minimized window has no area to present to (its swapchain cannot be made at its size): the picture is skipped,
    // and the game goes on; the next picture after the window is restored is shown. The "waiting for the other player"
    // line of an online battle repeats the last picture at its old size, which once stalled a minimized game.
#ifdef _WIN32
    if(IsIconic(static_cast<HWND>(window)))return false;
#else
    if(SDL_GetWindowFlags(static_cast<SDL_Window*>(window))&SDL_WINDOW_MINIMIZED)return false;
#endif
    if(s.window!=static_cast<NativeWindow>(window)) { // The first picture (or a new window): its swapchain.
        s.wsi.reset();
        s.window=static_cast<NativeWindow>(window);
        s.platform=std::make_unique<WindowPlatform>(s.window);
        s.platform->size(client_width,client_height);
        s.wsi=std::make_unique<Vulkan::WSI>();
        s.wsi->set_platform(s.platform.get());
        // Our pacer decides when a picture appears. A Vulkan swapchain must not wait for the display's refresh:
        // its present holds the device, so every renderer would wait with it.
        s.wsi->set_present_mode(Vulkan::PresentMode::UnlockedMaybeTear);
        s.wsi->set_backbuffer_format(Vulkan::BackbufferFormat::UNORM); // The picture's values as they are.
        s.wsi->set_extra_usage_flags(VK_IMAGE_USAGE_TRANSFER_DST_BIT);   // Pictures are copied in.
        s.wsi->set_end_frame_context_by_caller(true); // Ended in around_frame, presented after it (run).
        s.wsi->set_flip_by_caller(prepareEarly()); // Through DXGI: prepared at once, flipped at its time (run).
        if(!s.wsi->init_from_existing_context(context_) || !s.wsi->init_device(device_) || !s.wsi->init_surface_swapchain())
            throw std::runtime_error("GPU presenter: no swapchain for the window");
        // On Windows the picture goes out through a DXGI flip-model swapchain (granite_dxgi_copy_target.patch),
        // presented on D3D12's queue without holding the Vulkan device. Our pacer decides when it is presented, and the
        // present does not wait for the display's refresh: the newest picture is shown at the next refresh, without
        // tearing (as Vulkan's MAILBOX; granite_dxgi_no_tearing.patch), as the BT3 port presents. Waiting for the
        // refresh (sync interval 1) was composed by Windows in most fullscreen runs on a 144 Hz display and a quarter
        // of the pictures were never shown; without the wait the same runs were flipped directly, nothing dropped,
        // and the user saw it smoother (2026-12-10, docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md). With the setting
        // "Variable refresh" (BT2_VARIABLE_REFRESH=1) tearing is allowed too: a VRR display then refreshes when
        // the picture comes. BT2_PRESENT_WAIT=1: the wait for the refresh as before (for comparisons).
        if(s.wsi->uses_dxgi())
            s.wsi->set_present_mode(variableRefresh()?Vulkan::PresentMode::UnlockedMaybeTear
                                    :waitForRefresh()?Vulkan::PresentMode::SyncToVBlank:Vulkan::PresentMode::UnlockedNoTearing);
#ifndef _WIN32
        // Linux: the compositor shows the newest picture at its next refresh (MAILBOX), which neither tears nor holds
        // the device, as Windows' flip model does; with "Variable refresh rate" a picture may go out at once (IMMEDIATE
        // where the driver has it), the display following the pictures.
        s.wsi->set_present_mode(variableRefresh()?Vulkan::PresentMode::UnlockedMaybeTear:Vulkan::PresentMode::UnlockedNoTearing);
#endif
    }
    s.platform->size(client_width,client_height);
    auto& device=*device_;
    if(!s.wsi->begin_frame())throw std::runtime_error("GPU presenter: the swapchain was lost");
    // The source: a picture of the processor's uploaded for this frame, or the renderer's scanout.
    auto cmd=device.request_command_buffer();
    Vulkan::ImageHandle uploaded;
    const Vulkan::Image* source=nullptr;
    if(frame) {if(frame->width)uploaded=uploadInCommand(device,*cmd,*frame);source=uploaded.get();}
    else source=request.picture.get();
    if(!status.width)s.status.reset();
    else if(!s.status || status.width!=s.status_shown.width || status.height!=s.status_shown.height || status.bgra!=s.status_shown.bgra) {
        s.status=uploadInCommand(device,*cmd,status);s.status_shown=status;
    }
    const Vulkan::Image* status_image=s.status.get();
    auto& target=device.get_swapchain_view().get_image();
    const int width=int(target.get_width()),height=int(target.get_height());
    if(!frame && source)dump_->capture(device,*cmd,*source);
    gpu_when_log::mark(device,*cmd,request.kind=='E'?"second copy begins":"main copy begins");
    cmd->image_barrier(target,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_PIPELINE_STAGE_2_NONE,0,VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkClearValue black{};
    cmd->clear_image(target,black);
    cmd->barrier(VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT);
    // A rectangle of the source copied into one of the target, both cut to the target's area.
    const auto blit=[&](const Vulkan::Image& from,Rect to,VkFilter filter) {
        const int x0=std::max(to.x,0),y0=std::max(to.y,0),x1=std::min(to.x+to.width,width),y1=std::min(to.y+to.height,height);
        if(x0>=x1 || y0>=y1 || to.width<=0 || to.height<=0)return;
        const double sx=double(from.get_width())/to.width,sy=double(from.get_height())/to.height;
        const int u0=int((x0-to.x)*sx+0.5),v0=int((y0-to.y)*sy+0.5),u1=int((x1-to.x)*sx+0.5),v1=int((y1-to.y)*sy+0.5);
        if(u0>=u1 || v0>=v1)return;
        cmd->blit_image(target,from,corner(x0,y0),extent(x1-x0,y1-y0),corner(u0,v0),extent(u1-u0,v1-v0),0,0,0,0,1,filter);
    };
    // The edge filter works on the picture at its own size, before any scaling, so it smooths the game's pixel steps.
    // The status line is drawn after it.
    Vulkan::BufferHandle saved_before,saved_after;
    if(source && edgeFiltering()) {
        const bool save=!frame && edgeFilterSave().picture && ++s.filtered_pictures==edgeFilterSave().picture;
        if(save)saved_before=copyToHost(device,*cmd,*source);
        edgeFilter(device,*cmd,*source,s.edge_copy,s.filtered);
        source=s.filtered.get();
        if(save)saved_after=copyToHost(device,*cmd,*source);
    }
    // An enlargement by less than twice in both directions (the 4x picture on a 4K screen: 1.5 x 1.2) is resampled by
    // Lanczos-2 (scaleSharp): bilinear made every edge soft (the user, 2026-11-10). A picture made smaller stays
    // bilinear (the filter's fixed 4 x 4 footprint is for enlarging).
    const bool sharp=source && smooth && sharpScaling() && at.width>0 && at.height>0
                     && unsigned(at.width)>=source->get_width() && unsigned(at.height)>=source->get_height()
                     && unsigned(at.width)<2*source->get_width() && unsigned(at.height)<2*source->get_height()
                     && (unsigned(at.width)!=source->get_width() || unsigned(at.height)!=source->get_height());
    if(sharp) {
        scaleSharp(device,*cmd,*source,unsigned(at.width),unsigned(at.height),s.copy,s.scaled);
        source=s.scaled.get();
    }
    // A larger stretch that is not a whole multiple (widescreen, scaling off) is done in two steps: first the
    // largest whole multiple that fits, pixels copied, then the rest filtered. A plain filtered stretch
    // makes one-pixel lines thinner or thicker with where they fall, so thin edges pulse as the
    // picture moves; this way only the lines' edges are smoothed.
    else if(source && smooth && at.width>0 && at.height>0) {
        const unsigned kx=std::max(1u,unsigned(at.width)/source->get_width()),ky=std::max(1u,unsigned(at.height)/source->get_height());
        if(kx>1 || ky>1) {
            const unsigned w=source->get_width()*kx,h=source->get_height()*ky;
            if(!s.enlarged || s.enlarged->get_width()!=w || s.enlarged->get_height()!=h) {
                auto info=Vulkan::ImageCreateInfo::render_target(w,h,VK_FORMAT_R8G8B8A8_UNORM);
                info.usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;info.initial_layout=VK_IMAGE_LAYOUT_UNDEFINED;
                s.enlarged=device.create_image(info);
            }
            auto& enlarged=*s.enlarged;
            cmd->image_barrier(enlarged,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,0,VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT);
            cmd->blit_image(enlarged,*source,corner(0,0),extent(int(w),int(h)),corner(0,0),
                extent(int(source->get_width()),int(source->get_height())),0,0,0,0,1,VK_FILTER_NEAREST);
            cmd->image_barrier(enlarged,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_READ_BIT);
            source=&enlarged;
        }
    }
    if(source)blit(*source,at,smooth?VK_FILTER_LINEAR:VK_FILTER_NEAREST);
    // The status line after the picture is written: two blits into the same pixels without a barrier between them may
    // land in either order, tile by tile, and the picture showed through the frame rate display's black box in blocks
    // (the user, 2026-12-14).
    if(status_image) {
        if(source)cmd->barrier(VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT);
        blit(*status_image,status_at,VK_FILTER_NEAREST);
    }
    cmd->image_barrier(target,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_2_NONE,0);
    cmd->swapchain_touch_in_stages(VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT);
    gpu_when_log::mark(device,*cmd,request.kind=='E'?"second copied":"main copied");
    device.submit(cmd,&done);
    if(saved_after) {
        done->wait();
        const unsigned w=s.filtered->get_width(),h=s.filtered->get_height();
        writeHostCopy(device,*saved_before,w,h,edgeFilterSave().prefix+"-before.ppm");
        writeHostCopy(device,*saved_after,w,h,edgeFilterSave().prefix+"-after.ppm");
    }
    if(before_change_)before_change_();
    device.end_frame_context();
    return true;
}
