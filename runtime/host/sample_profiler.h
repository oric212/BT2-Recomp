// A sampling profiler for the runner's own thread (diagnostic, BT2_SAMPLE_PROFILE=<path>): a helper
// thread stops the sampled thread about a thousand times per second, notes where it is executing
// and lets it go on. At the end it writes one line per place: the module's file name, the offset in
// it, the number of samples and, for a place in another module, the program's code that called it. `tools/perf/profile_report.py` turns the offsets into function
// names with the linker's map file. Callers inside the program are not noted.
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <chrono>
#include <cstdio>
#include <windows.h>
#include <mmsystem.h>
#include <atomic>
#include <cstdlib>
#include <cstdint>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <algorithm>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

class SampleProfiler {
public:
    // Samples the calling thread from now until destruction.
    // own_window: the owner decides the stretch by when it makes and ends the profiler (the probe's game thread).
    explicit SampleProfiler(std::string path,bool own_window=false):path_(std::move(path)),own_window_(own_window) {
        DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),&target_,THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,0);
        const auto* image=reinterpret_cast<const std::uint8_t*>(GetModuleHandleA(nullptr));
        const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(image+reinterpret_cast<const IMAGE_DOS_HEADER*>(image)->e_lfanew);
        program_begin_=reinterpret_cast<std::uint64_t>(image);program_end_=program_begin_+nt->OptionalHeader.SizeOfImage;
        samples_.reserve(capacity); // Filled without allocating: the sampled thread may hold the heap's lock while it is stopped.
        sampler_=std::thread([this]{run();});
    }
    // BT2_SAMPLE_THREAD=<name>:<path>: the calling thread, named `name`, is sampled from now to the end of the run
    // ("gs": the main renderer's GS thread; "in-between": the 60 fps in-between thread; "in-between-gs": its GS thread; "presenter": the window's presenter).
    // Several threads: entries separated by ';'.
    static void sampleThisThreadIfNamed(const std::string& name) {
        const char* text=std::getenv("BT2_SAMPLE_THREAD");if(!text)return;
        static std::mutex lock;static std::vector<std::unique_ptr<SampleProfiler>> profilers; // Written when the run ends.
        std::lock_guard hold(lock);
        const std::string value=text;
        for(std::size_t at=0;at<value.size();) {
            const auto end=std::min(value.find(';',at),value.size());const auto entry=value.substr(at,end-at);at=end+1;
            const auto colon=entry.find(':');
            if(colon!=std::string::npos && entry.compare(0,colon,name)==0)profilers.push_back(std::make_unique<SampleProfiler>(entry.substr(colon+1)));
        }
    }
    // Profilers of other threads (BT2_SAMPLE_GS_THREADS, BT2_SAMPLE_THREAD) note samples only while this is set: the
    // probe sets it from flip BT2_SAMPLE_FROM to flip BT2_SAMPLE_TO, so every thread is sampled over the same stretch.
    static inline std::atomic<bool> window{std::getenv("BT2_SAMPLE_FROM")==nullptr};
    SampleProfiler(const SampleProfiler&)=delete;
    SampleProfiler& operator=(const SampleProfiler&)=delete;
    ~SampleProfiler() {
        stop_=true;sampler_.join();CloseHandle(target_);
        // One line per place: module file name, offset in it, samples, and for a place outside the
        // program the offset of the program's code that called into it (0 when none was found).
        if(unwind_faults_)std::fprintf(stderr,"Sample profiler: %u stacks could not be walked\n",unwind_faults_);
        std::map<std::tuple<std::string,std::uint64_t,std::uint64_t>,unsigned> places;
        for(const auto& sample:samples_) {
            HMODULE module=nullptr;
            if(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCSTR>(sample.at),&module) && module) {
                char full[MAX_PATH];const auto length=GetModuleFileNameA(module,full,MAX_PATH);
                const std::string file(full,length);const auto slash=file.find_last_of("\\/");
                const bool own=sample.at>=program_begin_ && sample.at<program_end_;
                // Outside the program only the module and the caller matter, not the exact place.
                ++places[{slash==std::string::npos?file:file.substr(slash+1),own?sample.at-program_begin_:0,own || !sample.caller?0:sample.caller-program_begin_}];
            } else ++places[{"?",sample.at,0}];
        }
        std::ofstream out(path_);
        out<<"samples "<<samples_.size()<<"\n";
        // BT2_SAMPLE_TIMES=1: also <path>.times, each sample's time (steady clock, us) and its place in the program (0: outside).
        if(std::getenv("BT2_SAMPLE_TIMES")) {
            std::ofstream times(path_+".times");
            for(const auto& s:samples_) {
                const bool own=s.at>=program_begin_ && s.at<program_end_;const auto place=own?s.at:s.caller;
                times<<s.us<<' '<<std::hex<<(place?place-program_begin_:0)<<std::dec<<(own?"":" outside")<<"\n";
            }
        }
        for(const auto& [place,count]:places)out<<std::get<0>(place)<<' '<<std::hex<<std::get<1>(place)<<std::dec<<' '<<count<<' '<<std::hex<<std::get<2>(place)<<std::dec<<"\n";
    }

private:
    struct Sample {std::uint64_t at,caller;std::int64_t us;};
    // To the first frame inside the program. False when the walk itself faulted: a driver's code can leave registers its unwind data does not
    // describe, and the frame read from them is then not memory.
    static bool unwind(CONTEXT& context,std::uint64_t begin,std::uint64_t end) {
        __try {
            for(unsigned depth=0;depth<24 && context.Rip && !(context.Rip>=begin && context.Rip<end);++depth) {
                DWORD64 base=0;
                auto* function=RtlLookupFunctionEntry(context.Rip,&base,nullptr);
                if(!function) { // A leaf: the return address is on top of the stack.
                    context.Rip=*reinterpret_cast<const DWORD64*>(context.Rsp);context.Rsp+=8;
                } else {
                    void* handler_data=nullptr;DWORD64 frame=0;
                    RtlVirtualUnwind(UNW_FLAG_NHANDLER,base,context.Rip,function,&context,&handler_data,&frame,nullptr);
                }
            }
            return true;
        } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
    }
    static constexpr std::size_t capacity=4'000'000;
    void run() {
        timeBeginPeriod(1); // Millisecond sleeps: about a thousand samples per second.
        // BT2_SAMPLE_INTERVAL_US below 1000: a shorter interval, waited for by spinning (one core busy).
        const char* interval_text=std::getenv("BT2_SAMPLE_INTERVAL_US");
        const long long interval_us=interval_text?std::atoll(interval_text):1000;
        LARGE_INTEGER frequency;QueryPerformanceFrequency(&frequency);
        while(!stop_ && samples_.size()<capacity) {
            if(interval_us>=1000)Sleep(DWORD(interval_us/1000));
            else {
                LARGE_INTEGER begin,now;QueryPerformanceCounter(&begin);
                do {YieldProcessor();QueryPerformanceCounter(&now);} while((now.QuadPart-begin.QuadPart)*1000000/frequency.QuadPart<interval_us);
            }
            if(!window.load(std::memory_order_relaxed) && !own_window_)continue;
            if(SuspendThread(target_)==DWORD(-1))continue;
            CONTEXT context{};context.ContextFlags=CONTEXT_CONTROL|CONTEXT_INTEGER;
            if(GetThreadContext(target_,&context)) {
                Sample sample{context.Rip,0,std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()};
                // Outside the program: unwind to the first frame inside it.
                if(!unwind(context,program_begin_,program_end_)) {++unwind_faults_;context.Rip=0;}
                if(sample.at!=context.Rip && context.Rip>=program_begin_ && context.Rip<program_end_)sample.caller=context.Rip;
                samples_.push_back(sample);
            }
            ResumeThread(target_);
        }
        timeEndPeriod(1);
    }
    std::string path_;bool own_window_=false;HANDLE target_=nullptr;
    std::uint64_t program_begin_=0,program_end_=0;
    std::vector<Sample> samples_;unsigned unwind_faults_=0;
    std::atomic<bool> stop_{false};std::thread sampler_;
};
#else
#include <atomic>
#include <cstdlib>
#include <stdexcept>
#include <string>

// Linux has no such sampler: the system's profiler covers it (`perf record -g` on the runtime program, then
// `perf report`). Asking for one stops the run with that advice instead of running without it.
class SampleProfiler {
public:
    static inline std::atomic<bool> window{true};
    static void sampleThisThreadIfNamed(const std::string&) {if(std::getenv("BT2_SAMPLE_THREAD"))SampleProfiler("");}
    explicit SampleProfiler(const std::string&,bool=false) {
        throw std::runtime_error("BT2_SAMPLE_PROFILE is not available on Linux: profile the run with perf record -g instead");
    }
};
#endif
