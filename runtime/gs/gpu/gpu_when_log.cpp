#include "gs/gpu/gpu_when_log.h"
#include <chrono>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <mutex>

namespace gpu_when_log {
namespace {
struct Point {const char* name;long long submitted_us;Vulkan::QueryPoolHandle reached;};
std::mutex lock;
std::deque<Point>& points() {static auto& kept=*new std::deque<Point>;return kept;} // Never freed: the device may go first.
std::ofstream& log() {
    static std::ofstream file=[] {const char* p=std::getenv("BT2_GPU_WHEN_LOG");return p?std::ofstream(p):std::ofstream();}();
    return file;
}
}

bool on() {static const bool is=log().is_open();return is;}

void mark(Vulkan::Device& device,Vulkan::CommandBuffer& cmd,const char* point) {
    if(!on())return;
    auto reached=cmd.write_timestamp(VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);
    const auto now=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    std::lock_guard hold(lock);
    points().push_back({point,now,std::move(reached)});
    while(!points().empty() && points().front().reached->is_signalled()) {
        const auto& p=points().front();
        log()<<p.name<<','<<p.submitted_us<<','<<device.convert_timestamp_to_absolute_nsec(*p.reached)/1000<<'\n';
        points().pop_front();
    }
}

void mark(Vulkan::Device& device,Vulkan::CommandBuffer::Type queue,const char* point) {
    if(!on())return;
    auto cmd=device.request_command_buffer(queue);
    cmd->barrier(VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_WRITE_BIT,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_READ_BIT);
    mark(device,*cmd,point);
    device.submit(cmd);
}
}
