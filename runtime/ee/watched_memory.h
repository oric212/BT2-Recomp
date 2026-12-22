// Guest memory in an allocation Windows watches for writes (docs/plans/ee/RUN_AHEAD_PLAN.md, "Ways not taken"): which 4 KiB
// pages the game wrote since the last look, at no cost to its writes (the processor's dirty bits, read by
// GetWriteWatch). Only with BT2_RUN_AHEAD_MEASURE, BT2_RERUN_CHECK or BT2_RUN_AHEAD; otherwise the memory is allocated as before.
#pragma once
#include <cstddef>
#include <new>
#include <vector>

namespace watched_memory {
bool enabled();                                     // Read once from the environment.
void* allocate(std::size_t bytes);                  // Watched when enabled and at least 1 MiB.
void release(void* pointer,std::size_t bytes);
// The pages written in [base, base + bytes) since the last call, and the watch reset; their offsets into
// `offsets` when given. Throws when the range is not watched.
std::size_t takeWritten(const void* base,std::size_t bytes,std::vector<std::size_t>* offsets=nullptr);
constexpr std::size_t page=4096;
}

template<class T> struct WatchedAllocator {
    using value_type=T;
    WatchedAllocator()=default;
    template<class U> WatchedAllocator(const WatchedAllocator<U>&) {}
    T* allocate(std::size_t n) {return static_cast<T*>(watched_memory::allocate(n*sizeof(T)));}
    void deallocate(T* p,std::size_t n) {watched_memory::release(p,n*sizeof(T));}
    template<class U> bool operator==(const WatchedAllocator<U>&) const {return true;}
};
