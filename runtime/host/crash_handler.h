// The crash handler (docs/plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md, R1). Without it a crash ended the run with
// a bare exit code and nothing in its messages (issue 5 was reported as "closed with code 1 after 7 s").
// Installed by the runtime for a player's run and by the player's programs. When something goes wrong that no
// checked boundary caught:
// - an unhandled exception (an access violation, a stack overflow...): its code and address, and the call stack as
//   module + offset, go to the run's messages (stderr), with the frame-drop summary; a minidump (the threads' stacks
//   and registers, not the game's memory) is written to the folder given; the process then ends with the
//   exception's code;
// - std::terminate (an exception nobody caught, on any thread) and abort(): the same, ending with `aborted_exit_code`;
// - stopRun: a run the program ends itself (a lost graphics device, a stalled game thread): the reason, the lines
//   given, the same dump, and the code given.
// The game program explains each of these codes to the player (host/stop_reasons.h).
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#include "host/stop_reasons.h"
#include <algorithm>
#include <csignal>
#include <cstdio>
#include <ctime>
#include <exception>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
#pragma comment(lib,"dbghelp.lib")

namespace crash_handler {
// The exit code of a run that ended in std::terminate or abort() (not 3, abort()'s own, nor a code the player's
// programs give a meaning: host/player_session.h).
constexpr unsigned aborted_exit_code=stop_reasons::aborted_exit_code;
constexpr std::size_t kept_dumps=5; // Older crash dumps are deleted when the handler is installed (one more is coming).

namespace detail {
inline std::filesystem::path& folder() {static std::filesystem::path f;return f;}
inline std::function<std::string()>& extra() {static std::function<std::string()> e;return e;}
inline volatile LONG& entered() {static volatile LONG e=0;return e;}

// "bt2-entry-probe.exe+0x1a2b3c" for an address in a loaded module.
inline std::string where(const void* address) {
    HMODULE module=nullptr;
    char text[MAX_PATH+40];
    if(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,static_cast<LPCSTR>(address),&module) && module) {
        char path[MAX_PATH]{};GetModuleFileNameA(module,path,MAX_PATH);
        const char* name=path;for(const char* p=path;*p;++p)if(*p=='\\' || *p=='/')name=p+1;
        std::snprintf(text,sizeof text,"%s+0x%llx",name,static_cast<unsigned long long>(static_cast<const char*>(address)-reinterpret_cast<const char*>(module)));
    } else std::snprintf(text,sizeof text,"0x%p",address);
    return text;
}
inline void writeStack() {
    void* frames[48];
    const USHORT count=RtlCaptureStackBackTrace(0,48,frames,nullptr);
    std::fprintf(stderr,"Crash: call stack (most recent first):\n");
    for(USHORT n=0;n<count;++n)std::fprintf(stderr,"  %s\n",where(frames[n]).c_str());
}
struct DumpJob {EXCEPTION_POINTERS* exception;DWORD thread;std::filesystem::path path;bool written=false;};
// On a thread of its own: a stack overflow leaves the crashed thread too little stack for dbghelp.
inline DWORD WINAPI dumpThread(void* data) {
    auto& job=*static_cast<DumpJob*>(data);
    const HANDLE file=CreateFileW(job.path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return 0;
    MINIDUMP_EXCEPTION_INFORMATION info{job.thread,job.exception,FALSE};
    job.written=MiniDumpWriteDump(GetCurrentProcess(),GetCurrentProcessId(),file,MiniDumpNormal,job.exception?&info:nullptr,nullptr,nullptr)!=FALSE;
    CloseHandle(file);
    return 0;
}
// Everything a crash writes; once per process (a second crash while writing goes straight to the end). `lines`
// (a stop's): written in place of this thread's call stack.
inline void report(const char* what,EXCEPTION_POINTERS* exception,const std::string* lines=nullptr) {
    if(InterlockedExchange(&entered(),1))return;
    std::fprintf(stderr,"\n%s: %s\n",lines?"Stopped":"Crash",what);
    if(lines)std::fprintf(stderr,"%s",lines->c_str());else writeStack();
    if(extra())try {const auto text=extra()();if(!text.empty())std::fprintf(stderr,"%s",text.c_str());} catch(...) {}
    if(!folder().empty()) {
        std::time_t now=std::time(nullptr);std::tm local{};localtime_s(&local,&now);
        char name[64];std::strftime(name,sizeof name,"crash-%Y-%m-%d-%H%M%S.dmp",&local);
        DumpJob job{exception,GetCurrentThreadId(),folder()/name};
        if(const HANDLE thread=CreateThread(nullptr,0,dumpThread,&job,0,nullptr)) {WaitForSingleObject(thread,30000);CloseHandle(thread);}
        if(job.written)std::fprintf(stderr,"Crash: a crash dump was written to %s\n",job.path.string().c_str());
        else std::fprintf(stderr,"Crash: the crash dump could not be written to %s\n",job.path.string().c_str());
    }
    std::fflush(stderr);
}
inline LONG WINAPI unhandled(EXCEPTION_POINTERS* exception) {
    const auto& record=*exception->ExceptionRecord;
    char what[200];
    const char* kind=record.ExceptionCode==EXCEPTION_ACCESS_VIOLATION?"access violation":record.ExceptionCode==EXCEPTION_STACK_OVERFLOW?"stack overflow"
        :record.ExceptionCode==EXCEPTION_ILLEGAL_INSTRUCTION?"illegal instruction":record.ExceptionCode==EXCEPTION_INT_DIVIDE_BY_ZERO?"division by zero":"unhandled exception";
    if(record.ExceptionCode==EXCEPTION_ACCESS_VIOLATION && record.NumberParameters>=2)
        std::snprintf(what,sizeof what,"%s (code 0x%08lX) at %s, %s address 0x%llx",kind,record.ExceptionCode,where(record.ExceptionAddress).c_str(),
                      record.ExceptionInformation[0]==1?"writing":record.ExceptionInformation[0]==8?"executing":"reading",static_cast<unsigned long long>(record.ExceptionInformation[1]));
    else std::snprintf(what,sizeof what,"%s (code 0x%08lX) at %s",kind,record.ExceptionCode,where(record.ExceptionAddress).c_str());
    report(what,exception);
    return EXCEPTION_EXECUTE_HANDLER; // The process ends with the exception's code.
}
[[noreturn]] inline void aborted(const char* what) {
    report(what,nullptr);
    TerminateProcess(GetCurrentProcess(),aborted_exit_code);
    for(;;)Sleep(INFINITE);
}
// The terminate handler is set per thread by the C++ runtime (a thread started later keeps the default, which calls
// abort()), so the abort path also names an exception being handled on its thread.
inline void named(std::string what) {
    if(const auto current=std::current_exception()) {
        what="the program ended on an error nobody handled";
        try {std::rethrow_exception(current);} catch(const std::exception& e) {what+=": ";what+=e.what();} catch(...) {}
    }
    aborted(what.c_str());
}
inline void terminated() {named("the program ended on an error nobody handled");}
inline void abortSignal(int) {named("abort() was called");}
}

// The program ends the run itself: `what` and `lines`, the extra lines, the dump (every thread's stack), then `code`.
[[noreturn]] inline void stopRun(unsigned code,const std::string& what,const std::string& lines) {
    detail::report(what.c_str(),nullptr,&lines);
    TerminateProcess(GetCurrentProcess(),code);
    for(;;)Sleep(INFINITE);
}
// `dumps`: where crash dumps go (made if missing; empty: none written). `extra`: more lines for the run's messages
// at a crash (the frame-drop summary). Call once, early.
inline void install(const std::filesystem::path& dumps,std::function<std::string()> extra={}) {
    std::error_code error;
    if(!dumps.empty()) {
        std::filesystem::create_directories(dumps,error);
        // Only the newest few dumps are kept (each is a few megabytes).
        std::vector<std::filesystem::path> old;
        for(std::filesystem::directory_iterator at(dumps,error),end;!error && at!=end;at.increment(error))
            if(const auto name=at->path().filename().string();name.starts_with("crash-") && at->path().extension()==".dmp")old.push_back(at->path());
        std::sort(old.begin(),old.end()); // The names hold the date and time.
        for(std::size_t n=0;n+kept_dumps<=old.size();++n)std::filesystem::remove(old[n],error);
        error.clear();
    }
    detail::folder()=dumps;
    detail::extra()=std::move(extra);
    SetUnhandledExceptionFilter(detail::unhandled);
    std::set_terminate(detail::terminated);
    std::signal(SIGABRT,detail::abortSignal);
    _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT); // No dialog: the handler above says it.
    // A stack overflow needs stack left for the handler itself.
    ULONG guarantee=64*1024;SetThreadStackGuarantee(&guarantee);
}
}
#else
#include "host/linux/crash_handler.h"
#endif
