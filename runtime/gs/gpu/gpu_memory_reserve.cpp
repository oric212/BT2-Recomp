#include "gs/gpu/gpu_memory_reserve.h"
#include "host/thread_priority.h"
#include "device.hpp"
#include <algorithm>
#include <cstdint>
#include <chrono>
#include <iostream>

namespace {
// The most blocks in use during the user's 7 recorded fights (work/perf/bench60-20261215-115121, 16x with HD textures and
// 60 fps; 2026-12-15): Granite's block size, allocation mode and memory properties (1: device local; 7: also host visible
// and coherent; e: host visible, coherent and cached), and the blocks.
struct Seed {std::uint32_t size;Vulkan::AllocationMode mode;VkMemoryPropertyFlags properties;std::uint32_t blocks;bool scales;};
constexpr std::uint32_t mb=1u<<20;
constexpr Seed seeds[]{
    {64*mb,Vulkan::AllocationMode::LinearDeviceHighPriority,0x1,18,true},
    {64*mb,Vulkan::AllocationMode::OptimalRenderTarget,0x1,21,true},
    {68*mb,Vulkan::AllocationMode::OptimalRenderTarget,0x1,2,false},
    {64*mb,Vulkan::AllocationMode::LinearHostMappable,0x1,6,true},
    {64*mb,Vulkan::AllocationMode::LinearHostMappable,0xe,7,false},
    {64*mb,Vulkan::AllocationMode::LinearDevice,0x7,2,false},
};
}

GpuMemoryReserve::GpuMemoryReserve(Vulkan::Device& device,unsigned super_sampling):device_(device) {
    // Super-sampled memory scales with the samples (16x recorded); at least one block of each kind.
    for(const auto& s:seeds)device_.seed_memory_reserve(s.size,s.mode,s.properties,s.scales?std::max(1u,(s.blocks*super_sampling+15)/16):s.blocks);
    device_.set_memory_reserve_wanted([this] {
        // Under the device's memory lock: only noted.
        {std::lock_guard hold(lock_);wanted_=true;}
        changed_.notify_all();
    });
    thread_=std::thread([this]{run();});
}

void GpuMemoryReserve::expectTextures(std::uint64_t budget_bytes) {
    // 12 blocks at most in the same fights; not super-sampled.
    device_.seed_memory_reserve(64*mb,Vulkan::AllocationMode::OptimalResource,0x1,std::uint32_t(std::min<std::uint64_t>(12,budget_bytes/(64*mb))));
}

GpuMemoryReserve::~GpuMemoryReserve() {
    device_.set_memory_reserve_wanted({});
    {std::lock_guard hold(lock_);stop_=true;}
    changed_.notify_all();
    thread_.join();
    const auto stats=device_.memory_reserve_stats();
    if(stats.reserved || stats.grown_in_fights || stats.failed)
        std::cerr<<std::dec<<"GPU memory for fights: "<<stats.reserved<<" blocks made ahead, "<<stats.grown_in_fights
                 <<" still grown during fights, "<<stats.released<<" free blocks given back at fights' ends, "<<stats.capped
                 <<" not made at the memory aim, "<<stats.failed<<" refused by the driver (the last: VkResult "<<stats.last_failure<<")"<<std::endl;
    // The kinds' most in use during the fights (the seed table's form: size in MB, mode, memory properties, blocks).
    for(const auto& k:device_.memory_reserve_report())
        if(k.learnt || k.grown)std::cerr<<std::dec<<"GPU memory for fights, the most in use: "<<(k.size>>20)<<" MB, mode "<<unsigned(k.mode)<<", properties 0x"
                             <<std::hex<<k.properties<<std::dec<<": "<<k.learnt<<" blocks ("<<k.live<<" now, "<<k.grown<<" grown during fights)"<<std::endl;
}

void GpuMemoryReserve::reserve(bool wait) {
    reserved_=true;
    device_.set_memory_fight(true); // Asks for the blocks (wanted).
    if(!wait)return;
    std::unique_lock hold(lock_);
    changed_.wait_for(hold,std::chrono::duration<double>(load_wait_seconds),[this]{return !wanted_ && !busy_;});
}

void GpuMemoryReserve::flip(bool fight,bool loading) {
    if(fight || loading) {
        since_fight_=0;
        fought_=fought_ || fight;
        if(!reserved_)reserve(loading);
        return;
    }
    // Held through the menus' loads until a fight has been and gone.
    if(!reserved_ || !fought_ || ++since_fight_<end_flips)return;
    reserved_=false;fought_=false;
    device_.set_memory_fight(false); // The fight's peak is learnt.
    {std::lock_guard hold(lock_);release_=true;}
    changed_.notify_all();
}

void GpuMemoryReserve::run() {
    giveWayToTheGameIfSharing();
    std::unique_lock hold(lock_);
    for(;;) {
        changed_.wait(hold,[this]{return wanted_ || release_ || stop_;});
        if(stop_)return;
        const bool release=release_,wanted=wanted_;
        release_=wanted_=false;busy_=true;
        hold.unlock();
        try {
            if(release)device_.release_free_memory();
            if(wanted)while(device_.reserve_memory_block()) {}
        } catch(const std::exception& e) {std::cerr<<"GPU memory for fights: "<<e.what()<<std::endl;}
        hold.lock();
        busy_=false;
        changed_.notify_all();
    }
}
