#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif
#include "retained_ee_stack.h"
#include <exception>
#include <stdexcept>
#include <utility>

#ifdef _WIN32
struct RetainedEeStack::Impl {
    struct Cancel {};
    std::function<void()> entry;
    void* fiber = nullptr;
    void* parent = nullptr;
    DWORD owner = GetCurrentThreadId();
    State state = State::Ready;
    bool cancel = false;
    std::exception_ptr error;
    static void WINAPI run(void* pointer) noexcept {
        auto& self = *static_cast<Impl*>(pointer);
        try {
            self.entry();
            self.state = State::Completed;
        } catch (const Cancel&) {
            self.state = State::Cancelled;
        } catch (...) {
            self.error = std::current_exception();
            self.state = State::Failed;
        }
        SwitchToFiber(self.parent);
        // A terminal stack must never be scheduled again.
        std::terminate();
    }
};
RetainedEeStack::RetainedEeStack(std::function<void()> entry) : impl_(std::make_unique<Impl>()) {
    if (!entry) throw std::invalid_argument("Missing EE stack entry");
    impl_->entry = std::move(entry);
    impl_->fiber = CreateFiberEx(64 * 1024, 4 * 1024 * 1024, FIBER_FLAG_FLOAT_SWITCH, Impl::run, impl_.get());
    if (!impl_->fiber) throw std::runtime_error("Cannot allocate retained EE stack");
}
RetainedEeStack::~RetainedEeStack() {
    if (impl_->owner != GetCurrentThreadId() || impl_->state == State::Running) std::terminate();
    if (impl_->state == State::Waiting) {
        impl_->cancel = true;
        try { resume(); } catch (...) { std::terminate(); }
        if (impl_->state != State::Cancelled) std::terminate();
    }
    DeleteFiber(impl_->fiber);
}
void RetainedEeStack::resume() {
    auto& self = *impl_;
    if (self.owner != GetCurrentThreadId() || (self.state != State::Ready && self.state != State::Waiting))
        throw std::logic_error("Invalid retained EE dispatch");
    const bool converted = !IsThreadAFiber();
    self.parent = converted ? ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH) : GetCurrentFiber();
    if (!self.parent) throw std::runtime_error("Cannot retain EE parent stack");
    self.state = State::Running;
    SwitchToFiber(self.fiber);
    if (converted && !ConvertFiberToThread()) std::terminate();
    if (self.error) std::rethrow_exception(self.error);
}
void RetainedEeStack::yield() {
    auto& self = *impl_;
    if (self.owner != GetCurrentThreadId() || self.state != State::Running || GetCurrentFiber() != self.fiber)
        throw std::logic_error("EE yield outside owned stack");
    self.state = State::Waiting;
    SwitchToFiber(self.parent);
    if (self.cancel) throw Impl::Cancel{};
}
#else
// Linux: the same cooperative stacks as Windows' fibers, with the C library's contexts. A context switch
// keeps the floating-point control state (MXCSR) with each stack, as FIBER_FLAG_FLOAT_SWITCH does. The
// stack is reserved as on Windows (4 MB, committed as it is touched) with an inaccessible page below it, so
// an overflow stops at once instead of writing over other memory.
#include <sys/mman.h>
#include <ucontext.h>
#include <cstdint>
#include <thread>

namespace {
constexpr std::size_t stack_bytes = 4 * 1024 * 1024, guard_bytes = 4096;
}
struct RetainedEeStack::Impl {
    static thread_local Impl* current; // The stack running on this thread (GetCurrentFiber's part).
    struct Cancel {};
    std::function<void()> entry;
    ucontext_t context{}, parent{};
    void* memory = nullptr;
    std::thread::id owner = std::this_thread::get_id();
    State state = State::Ready;
    bool cancel = false;
    std::exception_ptr error;
    // makecontext passes int arguments only: the object's address in two halves.
    static void run(unsigned low, unsigned high) noexcept {
        auto& self = *reinterpret_cast<Impl*>(std::uintptr_t(high) << 32 | low);
        try {
            self.entry();
            self.state = State::Completed;
        } catch (const Cancel&) {
            self.state = State::Cancelled;
        } catch (...) {
            self.error = std::current_exception();
            self.state = State::Failed;
        }
        swapcontext(&self.context, &self.parent);
        // A terminal stack must never be scheduled again.
        std::terminate();
    }
};
thread_local RetainedEeStack::Impl* RetainedEeStack::Impl::current = nullptr;
RetainedEeStack::RetainedEeStack(std::function<void()> entry) : impl_(std::make_unique<Impl>()) {
    if (!entry) throw std::invalid_argument("Missing EE stack entry");
    auto& self = *impl_;
    self.entry = std::move(entry);
    self.memory = mmap(nullptr, guard_bytes + stack_bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_STACK, -1, 0);
    if (self.memory == MAP_FAILED) {self.memory = nullptr;throw std::runtime_error("Cannot allocate retained EE stack");}
    if (mprotect(self.memory, guard_bytes, PROT_NONE) || getcontext(&self.context)) {
        munmap(self.memory, guard_bytes + stack_bytes);
        throw std::runtime_error("Cannot allocate retained EE stack");
    }
    self.context.uc_stack.ss_sp = static_cast<char*>(self.memory) + guard_bytes;
    self.context.uc_stack.ss_size = stack_bytes;
    self.context.uc_link = nullptr;
    const auto address = reinterpret_cast<std::uintptr_t>(&self);
    makecontext(&self.context, reinterpret_cast<void (*)()>(&Impl::run), 2, unsigned(address), unsigned(address >> 32));
}
RetainedEeStack::~RetainedEeStack() {
    if (impl_->owner != std::this_thread::get_id() || impl_->state == State::Running) std::terminate();
    if (impl_->state == State::Waiting) {
        impl_->cancel = true;
        try { resume(); } catch (...) { std::terminate(); }
        if (impl_->state != State::Cancelled) std::terminate();
    }
    munmap(impl_->memory, guard_bytes + stack_bytes);
}
void RetainedEeStack::resume() {
    auto& self = *impl_;
    if (self.owner != std::this_thread::get_id() || (self.state != State::Ready && self.state != State::Waiting))
        throw std::logic_error("Invalid retained EE dispatch");
    self.state = State::Running;
    Impl* const previous = Impl::current;
    Impl::current = &self;
    if (swapcontext(&self.parent, &self.context)) std::terminate();
    Impl::current = previous;
    if (self.error) std::rethrow_exception(self.error);
}
void RetainedEeStack::yield() {
    auto& self = *impl_;
    if (self.owner != std::this_thread::get_id() || self.state != State::Running || Impl::current != &self)
        throw std::logic_error("EE yield outside owned stack");
    self.state = State::Waiting;
    if (swapcontext(&self.context, &self.parent)) std::terminate();
    if (self.cancel) throw Impl::Cancel{};
}
#endif
RetainedEeStack::State RetainedEeStack::state() const { return impl_->state; }
