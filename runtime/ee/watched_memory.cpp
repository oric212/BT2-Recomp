#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif
#include "ee/watched_memory.h"
#include <cstdlib>
#include <stdexcept>
#include <string_view>

namespace watched_memory {

bool enabled() {
    // The measure (probe/run_ahead_measure.h) and the saves of the game's state (ee/frame_save.h).
    static const bool on=[] {
        const char* v=std::getenv("BT2_RUN_AHEAD_MEASURE");
        const char* ahead=std::getenv("BT2_RUN_AHEAD");
        return (v && std::string_view(v)!="0") || std::getenv("BT2_RERUN_CHECK") || (ahead && std::string_view(ahead)=="1");
    }();
#ifndef _WIN32
    if(on)throw std::runtime_error("BT2_RUN_AHEAD_MEASURE, BT2_RERUN_CHECK and BT2_RUN_AHEAD need Windows' write watch; it is not available on Linux");
#endif
    return on;
}

#ifdef _WIN32
namespace {
bool watched(std::size_t bytes) {return enabled() && bytes>=(1u<<20);}
}

void* allocate(std::size_t bytes) {
    if(!watched(bytes))return ::operator new(bytes);
    void* p=VirtualAlloc(nullptr,bytes,MEM_RESERVE|MEM_COMMIT|MEM_WRITE_WATCH,PAGE_READWRITE);
    if(!p)throw std::bad_alloc();
    return p;
}

void release(void* pointer,std::size_t bytes) {
    if(!pointer)return;
    if(!watched(bytes)) {::operator delete(pointer);return;}
    VirtualFree(pointer,0,MEM_RELEASE);
}

std::size_t takeWritten(const void* base,std::size_t bytes,std::vector<std::size_t>* offsets) {
    if(!watched(bytes))throw std::logic_error("takeWritten: the memory is not watched (BT2_RUN_AHEAD_MEASURE)");
    thread_local std::vector<void*> pages;
    pages.resize(bytes/page+1);
    ULONG_PTR count=pages.size();DWORD granularity=0;
    if(GetWriteWatch(WRITE_WATCH_FLAG_RESET,const_cast<void*>(base),bytes,pages.data(),&count,&granularity)!=0)
        throw std::runtime_error("GetWriteWatch failed");
    if(offsets) {
        offsets->clear();
        for(ULONG_PTR n=0;n<count;++n)offsets->push_back(static_cast<std::size_t>(static_cast<const char*>(pages[n])-static_cast<const char*>(base)));
    }
    return count;
}

#else // enabled() is false or has thrown.
void* allocate(std::size_t bytes) {return ::operator new(bytes);}
void release(void* pointer,std::size_t) {::operator delete(pointer);}
std::size_t takeWritten(const void*,std::size_t,std::vector<std::size_t>*) {throw std::logic_error("takeWritten: not available on Linux");}
#endif

}
