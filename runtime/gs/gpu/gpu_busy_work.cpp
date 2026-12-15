#include "gs/gpu/gpu_busy_work.h"
#include "gs/gpu/native/native_pass.h"
#include "gs/gpu/native/shaders/busy_work_spv.h"
#include "device.hpp"
#include <cstdio>
#include <deque>
#include <cstdlib>
#include <stdexcept>

namespace {
constexpr unsigned meter_loops=50000; // One group: about a third of a millisecond at full clock.
constexpr unsigned load_groups=4096;
struct Push {std::uint32_t loops,never;};
}

struct GpuBusyWork::State {
    struct Pending {unsigned flip;const char* kind;Vulkan::QueryPoolHandle start,end;};
    std::deque<Pending> pending;
    Vulkan::BufferHandle sink;
};

std::unique_ptr<GpuBusyWork> GpuBusyWork::fromEnvironment(Vulkan::Device& device) {
    const char* value=std::getenv("BT2_GPU_BUSY");
    if(!value || !*value)return nullptr;
    std::string text(value);
    // The file may hold a drive's colon: the load's part is the last two colons' when they parse.
    unsigned loops=0;std::vector<std::pair<unsigned,unsigned>> flips;
    std::string file=text;
    if(const auto second=text.rfind(':');second!=std::string::npos && second>0) {
        if(const auto first=text.rfind(':',second-1);first!=std::string::npos && first>1) {
            const std::string ranges=text.substr(second+1);
            char* end=nullptr;const unsigned long parsed=std::strtoul(text.c_str()+first+1,&end,10);
            if(end==text.c_str()+second && parsed) {
                for(std::size_t at=0;at<ranges.size();) {
                    unsigned from=0,to=0;
                    if(std::sscanf(ranges.c_str()+at,"%u-%u",&from,&to)!=2 || to<from)
                        throw std::runtime_error("BT2_GPU_BUSY: expected <file>[:<load loops>:<first flip>-<last flip>[,...]]");
                    flips.emplace_back(from,to);
                    at=ranges.find(',',at);if(at==std::string::npos)break;++at;
                }
                loops=unsigned(parsed);file=text.substr(0,first);
            }
        }
    }
    return std::make_unique<GpuBusyWork>(device,file,loops,std::move(flips));
}

GpuBusyWork::GpuBusyWork(Vulkan::Device& device,std::string file,unsigned load_loops,std::vector<std::pair<unsigned,unsigned>> load_flips)
    : device_(device),out_(file),load_loops_(load_loops),load_flips_(std::move(load_flips)),state_(std::make_unique<State>()) {
    if(!out_)throw std::runtime_error("BT2_GPU_BUSY: cannot write the file");
    Vulkan::BufferCreateInfo info{};info.domain=Vulkan::BufferDomain::Device;
    info.size=64*4;info.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    state_->sink=device_.create_buffer(info);
}

GpuBusyWork::~GpuBusyWork()=default;

void GpuBusyWork::flip(unsigned flip) {
    writeKnown();
    auto* program=nativeComputeProgram(device_,busy_work_spv,1,sizeof(Push));
    auto cmd=device_.request_command_buffer();
    auto timed=[&](const char* kind,unsigned loops,unsigned groups) {
        // Each one alone on the GPU: the stamps come after all earlier work.
        cmd->barrier(VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_WRITE_BIT,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT);
        auto start=cmd->write_timestamp(VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);
        const Push push{loops,0x7FC00001u}; // A NaN's pattern the sum never has.
        cmd->set_program(program);
        cmd->set_storage_buffer(0,0,*state_->sink);
        cmd->push_constants(&push,0,sizeof push);
        cmd->dispatch(groups,1,1);
        cmd->barrier(VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_WRITE_BIT,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT);
        auto end=cmd->write_timestamp(VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);
        state_->pending.push_back({flip,kind,std::move(start),std::move(end)});
    };
    timed("meter",meter_loops,1);
    for(const auto& [from,to]:load_flips_)
        if(flip>=from && flip<=to) {timed("load",load_loops_,load_groups);break;}
    device_.submit(cmd);
    if(flip%300==0)out_.flush(); // A run closed by its window keeps most lines.
}

void GpuBusyWork::writeKnown() {
    while(!state_->pending.empty() && state_->pending.front().start->is_signalled() && state_->pending.front().end->is_signalled()) {
        const auto& p=state_->pending.front();
        const double ms=device_.convert_device_timestamp_delta(p.start->get_timestamp_ticks(),p.end->get_timestamp_ticks())*1000;
        char line[64];std::snprintf(line,sizeof line,"%u %s %.4f\n",p.flip,p.kind,ms);out_<<line;
        state_->pending.pop_front();
    }
}
