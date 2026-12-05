// The crash handler on Linux (host/crash_handler.h), with the interface and the messages of the Windows one:
// - a fatal signal (SIGSEGV, SIGBUS, SIGILL, SIGFPE): its name and address, and the call stack as module + offset, go
//   to the run's messages (stderr) with the extra lines; the process then ends by that signal, as without a handler,
//   so the desktop's own crash collector (systemd-coredump and its kin) still gets it;
// - std::terminate and abort(): the same, ending with `aborted_exit_code`;
// - stopRun: a run the program ends itself, with the code given.
// No dump file is written: the call stack is in the messages, and the system keeps core dumps where it is set up to.
// The handler runs on a stack of its own on the thread that installed it, so a stack overflow there is told too. What it
// does beyond write() is not signal-safe; an alarm ends a handler that hangs (a crash inside the allocator).
#pragma once
#include "host/stop_reasons.h"
#include <cxxabi.h>
#include <dlfcn.h>
#include <execinfo.h>
#include <signal.h>
#include <unistd.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <functional>
#include <string>

namespace crash_handler {
constexpr unsigned aborted_exit_code=stop_reasons::aborted_exit_code;

namespace detail {
inline std::function<std::string()>& extra() {static std::function<std::string()> e;return e;}
inline std::atomic<bool>& entered() {static std::atomic<bool> e{false};return e;}

// "bt2-entry-probe+0x1a2b3c" for an address in a loaded module.
inline std::string where(const void* address) {
    char text[320];Dl_info info{};
    if(dladdr(address,&info) && info.dli_fname) {
        const char* slash=std::strrchr(info.dli_fname,'/');
        std::snprintf(text,sizeof text,"%.255s+0x%llx",slash?slash+1:info.dli_fname,
                      static_cast<unsigned long long>(static_cast<const char*>(address)-static_cast<const char*>(info.dli_fbase)));
    } else std::snprintf(text,sizeof text,"%p",address);
    return text;
}
inline std::string stackText(void* const* frames,int count) {
    std::string text;
    for(int n=0;n<count;++n)text+="  "+where(frames[n])+"\n";
    return text;
}
// Everything a crash writes; once per process. `lines` (a stop's): written in place of this thread's call stack.
inline void report(const char* what,const std::string* lines=nullptr) {
    if(entered().exchange(true))return;
    ::signal(SIGALRM,SIG_DFL);::alarm(30);
    std::fprintf(stderr,"\n%s: %s\n",lines?"Stopped":"Crash",what);
    if(lines)std::fprintf(stderr,"%s",lines->c_str());
    else {
        void* frames[48];
        const int count=::backtrace(frames,48);
        std::fprintf(stderr,"Crash: call stack (most recent first):\n%s",stackText(frames,count).c_str());
    }
    std::fflush(stderr);
    if(extra())try {const auto text=extra()();if(!text.empty())std::fprintf(stderr,"%s",text.c_str());} catch(...) {}
    std::fflush(stderr);
    ::alarm(0);
}
inline void fatalSignal(int number,siginfo_t* info,void*) {
    const char* kind=number==SIGSEGV?"access violation":number==SIGBUS?"bus error":number==SIGILL?"illegal instruction":"arithmetic error";
    char what[160];
    std::snprintf(what,sizeof what,"%s (signal %d), address 0x%llx",kind,number,static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(info->si_addr)));
    report(what);
    ::signal(number,SIG_DFL);::raise(number); // Delivered as this handler returns: the process ends by it.
}
[[noreturn]] inline void aborted(const char* what) {
    report(what);
    ::_exit(int(aborted_exit_code));
}
inline void named(std::string what) {
    if(const auto current=std::current_exception()) {
        what="the program ended on an error nobody handled";
        try {std::rethrow_exception(current);} catch(const std::exception& e) {what+=": ";what+=e.what();}
        catch(abi::__forced_unwind&) {throw;} catch(...) {}
    }
    aborted(what.c_str());
}
inline void terminated() {named("the program ended on an error nobody handled");}
inline void abortSignal(int) {named("abort() was called");}
}

// The program ends the run itself: `what` and `lines`, the extra lines, then `code`.
[[noreturn]] inline void stopRun(unsigned code,const std::string& what,const std::string& lines) {
    detail::report(what.c_str(),&lines);
    ::_exit(int(code));
}
// `extra`: more lines for the run's messages at a crash. The folder is Windows' dumps' and unused here. Call once, early.
inline void install(const std::filesystem::path&,std::function<std::string()> extra={}) {
    detail::extra()=std::move(extra);
    void* first[1];::backtrace(first,1); // Its first call loads the unwinder, which must not happen inside a crash.
    static char alternate[256*1024];
    stack_t stack{};stack.ss_sp=alternate;stack.ss_size=sizeof alternate;::sigaltstack(&stack,nullptr);
    struct sigaction action{};
    action.sa_sigaction=detail::fatalSignal;action.sa_flags=SA_SIGINFO|SA_ONSTACK;
    sigemptyset(&action.sa_mask);
    for(const int number:{SIGSEGV,SIGBUS,SIGILL,SIGFPE})::sigaction(number,&action,nullptr);
    std::set_terminate(detail::terminated);
    ::signal(SIGABRT,detail::abortSignal);
}
}
