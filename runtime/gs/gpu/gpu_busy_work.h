// A diagnostic of the graphics card's speed (docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md, "Fight starts: the graphics
// card slow for a while"): at each flip the main renderer's queue runs a meter, one small group of a fixed chain of
// multiply-adds whose GPU time follows the shader clock (about a third of a millisecond at full clock), and, over the
// flips asked for, a load: the same chain in 4,096 groups, to keep the card busy. Each one's GPU time is written as it
// is known, one line each: the flip, "meter" or "load", milliseconds.
// BT2_GPU_BUSY=<file>[:<load loops>:<first flip>-<last flip>[,<first>-<last>...]] (about 10,000 loops a millisecond
// on the user's card at full clock).
#pragma once
#include <fstream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Vulkan {class Device;}

class GpuBusyWork {
public:
    // Null without BT2_GPU_BUSY; throws on a malformed value.
    static std::unique_ptr<GpuBusyWork> fromEnvironment(Vulkan::Device& device);
    GpuBusyWork(Vulkan::Device& device,std::string file,unsigned load_loops,std::vector<std::pair<unsigned,unsigned>> load_flips);
    ~GpuBusyWork();
    // After the main renderer's flip `flip` was submitted (its thread): submits the meter and any load, and writes
    // the times that are known.
    void flip(unsigned flip);

private:
    void writeKnown();
    Vulkan::Device& device_;
    std::ofstream out_;
    unsigned load_loops_;
    std::vector<std::pair<unsigned,unsigned>> load_flips_;
    struct State;std::unique_ptr<State> state_; // The device objects: the sink buffer and the stamps not yet known.
};
