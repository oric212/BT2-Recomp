// The compute pipelines BT2 draws with, compiled before the game's first frame (pipeline_warmup.h).
#include "gs/gpu/pipeline_warmup.h"
#include "device.hpp"
#include "thread_id.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace pipeline_warmup {
namespace {
// One pipeline a line: the compute shader's hash, the specialization constants in use (user ids 0-7, then Granite's
// internal ones), the static state that enters the pipeline's hash, and the constants' values in id order.
static const char known[] =
#include "gs/gpu/pipeline_list.inc"
;

struct Entry {
    unsigned long long shader=0;
    unsigned user_mask=0,internal_mask=0,robustness=0,subgroup_control=0,subgroup_full=0,subgroup_min=0,subgroup_max=0,tag=0;
    std::vector<unsigned> values;
};

std::string line(const Vulkan::DeferredPipelineCompile& compile) {
    const auto* shader=compile.program->get_shader(Vulkan::ShaderStage::Compute);
    const auto& state=compile.potential_static_state;
    const unsigned in_use=compile.layout->get_resource_layout().combined_spec_constant_mask
                          & (state.spec_constant_mask | (unsigned(state.internal_spec_constant_mask)<<Vulkan::VULKAN_NUM_USER_SPEC_CONSTANTS));
    const auto& s=compile.static_state.state;
    char text[512];
    int length=std::snprintf(text,sizeof text,"%016llx %x %x %u %u %u %u %u %u",static_cast<unsigned long long>(shader->get_hash()),
                             in_use&0xFFu,in_use>>Vulkan::VULKAN_NUM_USER_SPEC_CONSTANTS,unsigned(s.robustness),unsigned(s.subgroup_control_size),
                             unsigned(s.subgroup_full_group),unsigned(s.subgroup_minimum_size_log2),unsigned(s.subgroup_maximum_size_log2),
                             s.subgroup_control_size?compile.subgroup_size_tag:0u);
    for(unsigned bit=0;bit<Vulkan::VULKAN_NUM_TOTAL_SPEC_CONSTANTS;++bit)
        if(in_use>>bit&1u)length+=std::snprintf(text+length,sizeof text-std::size_t(length)," %u",state.spec_constants[bit]);
    return text;
}

bool parse(const std::string& text,Entry& entry) {
    std::istringstream in(text);
    in>>std::hex>>entry.shader>>entry.user_mask>>entry.internal_mask>>std::dec>>entry.robustness>>entry.subgroup_control
      >>entry.subgroup_full>>entry.subgroup_min>>entry.subgroup_max>>entry.tag;
    if(!in)return false;
    const unsigned in_use=entry.user_mask|(entry.internal_mask<<Vulkan::VULKAN_NUM_USER_SPEC_CONSTANTS);
    for(unsigned bit=0;bit<Vulkan::VULKAN_NUM_TOTAL_SPEC_CONSTANTS;++bit)
        if(in_use>>bit&1u) {unsigned v=0;if(!(in>>v))return false;entry.values.push_back(v);}
    return true;
}

std::vector<std::string> lines(const std::string& text) {
    std::vector<std::string> out;std::istringstream in(text);std::string l;
    while(std::getline(in,l)) {
        while(!l.empty() && (l.back()=='\r' || l.back()==' '))l.pop_back();
        if(!l.empty() && l[0]!='/' && l.find_first_not_of("0123456789abcdef ")==std::string::npos)out.push_back(l);
    }
    return out;
}

struct Record {
    std::string path;
    std::mutex lock;std::set<std::string> seen;
    ~Record() {
        if(path.empty())return;
        std::set<std::string> all;
        {std::ifstream in(path,std::ios::binary);const std::string old((std::istreambuf_iterator<char>(in)),{});for(auto& l:lines(old))all.insert(l);}
        const std::size_t before=all.size();
        all.insert(seen.begin(),seen.end());
        std::ofstream out(path,std::ios::binary);
        out<<"// The compute pipelines BT2 draws with (runtime/gs/gpu/pipeline_warmup.h), recorded by BT2_PIPELINE_RECORD.\n"
             "// One a line: shader hash, specialization constants in use (user, internal), robustness, subgroup control,\n"
             "// full group, minimum and maximum size (log2), size tag, then the constants' values. Numbers only.\n"
             "R\"(\n";
        for(const auto& l:all)out<<l<<"\n";
        out<<")\"\n";
        std::fprintf(stderr,"Pipelines recorded: %zu new, %zu in %s\n",all.size()-before,all.size(),path.c_str());
    }
};
Record record;
std::atomic<bool> installed{false};
std::atomic<unsigned> while_drawing{0},ahead{0},listed{0},missing{0};
std::atomic<long long> ahead_ms{0};
}

void install(Vulkan::Device& device) {
    installed=true;
    if(const char* path=std::getenv("BT2_PIPELINE_RECORD");path && *path)record.path=path;
    // paraLLEl-GS's own start-up compile (thousands of variants, of which BT2 draws with about a hundred) is left out:
    // recording, so every pipeline a draw needs is compiled then; and with the list, which holds what BT2 draws with at
    // every super-sampling setting. On a cold driver cache it ran for over a minute on half the processor's threads
    // beside the game, and its compiles held up the game's own work (2026-12-08). A pipeline not listed is compiled
    // when a draw first needs it, once.
    if(!record.path.empty() || !lines(known).empty()) { // Read by paraLLEl-GS.
#ifdef _WIN32
        _putenv_s("PGS_SKIP_COMPILATION_TASKS","1");
#else
        setenv("PGS_SKIP_COMPILATION_TASKS","1",1);
#endif
    }
    device.on_compute_pipeline_built=[](const Vulkan::DeferredPipelineCompile& compile,Vulkan::CommandBuffer::CompileMode mode) {
        if(mode==Vulkan::CommandBuffer::CompileMode::AsyncThread)return;
        ++while_drawing;
        if(!record.path.empty()) {const auto l=line(compile);std::lock_guard hold(record.lock);record.seen.insert(l);}
    };
}

void compileKnown(Vulkan::Device& device) {
    if(!record.path.empty())return;
    std::vector<Entry> entries;
    for(const auto& l:lines(known)) {Entry e;if(parse(l,e))entries.push_back(std::move(e));}
    listed=unsigned(entries.size());
    if(entries.empty())return;
    // A pipeline with a set subgroup size was recorded for cards with the same subgroup sizes (Granite's size tag):
    // on another card its hash differs, and it is left out.
    const auto& props=device.get_device_features().vk13_props;
    const unsigned card_tag=props.minSubgroupSize|(props.maxSubgroupSize<<8);
    std::erase_if(entries,[&](const Entry& e){const bool other=e.subgroup_control && e.tag!=card_tag;if(other)++missing;return other;});
    const auto started=std::chrono::steady_clock::now();
    std::atomic<std::size_t> next{0};
    const unsigned threads=std::clamp(std::thread::hardware_concurrency(),3u,18u)-2u; // Two left for the rest of the start.
    std::vector<std::thread> workers;
    for(unsigned t=0;t<threads;++t)workers.emplace_back([&] {
        Util::register_thread_index(0); // As paraLLEl-GS's start-up compile: no command buffers are made here.
        for(std::size_t n;(n=next++)<entries.size();) {
            const auto& e=entries[n];
            auto* shader=device.request_shader_by_hash(e.shader);
            if(!shader) {++missing;continue;}
            Vulkan::DeferredPipelineCompile compile{};
            compile.program=device.request_program(shader);
            compile.layout=compile.program->get_pipeline_layout();
            auto& s=compile.static_state.state;
            s.robustness=e.robustness;s.subgroup_control_size=e.subgroup_control;s.subgroup_full_group=e.subgroup_full;
            s.subgroup_minimum_size_log2=e.subgroup_min;s.subgroup_maximum_size_log2=e.subgroup_max;
            compile.subgroup_size_tag=e.tag;
            auto& p=compile.potential_static_state;
            p.spec_constant_mask=std::uint8_t(e.user_mask);p.internal_spec_constant_mask=std::uint8_t(e.internal_mask);
            const unsigned in_use=e.user_mask|(e.internal_mask<<Vulkan::VULKAN_NUM_USER_SPEC_CONSTANTS);
            for(unsigned bit=0,v=0;bit<Vulkan::VULKAN_NUM_TOTAL_SPEC_CONSTANTS;++bit)if(in_use>>bit&1u)p.spec_constants[bit]=e.values[v++];
            Vulkan::CommandBuffer::hash_compute_pipeline(compile);
            if(Vulkan::CommandBuffer::build_compute_pipeline(&device,compile,Vulkan::CommandBuffer::CompileMode::AsyncThread).pipeline)++ahead;
        }
    });
    for(auto& w:workers)w.join();
    ahead_ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count();
}

std::string summary() {
    static std::atomic<bool> said{false};
    if(!installed || said.exchange(true))return {}; // Once a run (each renderer asks).
    char text[256];
    if(!record.path.empty())std::snprintf(text,sizeof text,"Pipelines: %u compiled while drawing, recorded to %s.\n",while_drawing.load(),record.path.c_str());
    else std::snprintf(text,sizeof text,"Pipelines: %u of %u listed compiled ahead in %lld ms (%u not for this build or card); %u compiled while drawing.\n",
                       ahead.load(),listed.load(),ahead_ms.load(),missing.load(),while_drawing.load());
    return text;
}
}
