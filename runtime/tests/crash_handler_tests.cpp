// The crash handler (runtime/host/crash_handler.h) and the stall watchdog (runtime/host/stall_watchdog.h), in child
// processes of this test: an access violation ends with its code, says where in the messages with a call stack and the
// extra lines, and leaves a crash dump; an exception nobody caught ends with the aborted code and its message; a stop
// the program chose ends with its code, its lines and a dump; a thread that stops beating ends with the stalled code
// and its call stack, and one waiting in a Paused scope runs on.
#include "host/crash_handler.h"
#include "host/stall_watchdog.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <source_location>
#include <stdexcept>
#include <thread>

namespace fs=std::filesystem;
namespace {
void check(bool ok,std::source_location at=std::source_location::current()) {
    if(!ok) {std::cerr<<"crash handler: check failed at line "<<at.line()<<'\n';std::exit(1);}
}
// Runs this program with `mode` and the dump folder; returns its exit code and its error output.
std::pair<DWORD,std::string> child(const std::string& mode,const fs::path& folder) {
    char self[MAX_PATH]{};GetModuleFileNameA(nullptr,self,MAX_PATH);
    const fs::path out=folder/("messages-"+mode+".txt");
    SECURITY_ATTRIBUTES inherit{sizeof inherit,nullptr,TRUE};
    const HANDLE file=CreateFileW(out.c_str(),GENERIC_WRITE,FILE_SHARE_READ,&inherit,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    check(file!=INVALID_HANDLE_VALUE);
    STARTUPINFOA startup{};startup.cb=sizeof startup;startup.dwFlags=STARTF_USESTDHANDLES;startup.hStdOutput=startup.hStdError=file;
    PROCESS_INFORMATION process{};
    std::string command="\""+std::string(self)+"\" "+mode+" \""+folder.string()+"\"";
    check(CreateProcessA(nullptr,command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process)!=FALSE);
    WaitForSingleObject(process.hProcess,60000);
    DWORD code=0;GetExitCodeProcess(process.hProcess,&code);
    CloseHandle(process.hThread);CloseHandle(process.hProcess);CloseHandle(file);
    std::ifstream in(out);
    return {code,std::string(std::istreambuf_iterator<char>(in),{})};
}
bool has(const std::string& text,const char* part) {return text.find(part)!=std::string::npos;}
}

int main(int argc,char** argv) {
    if(argc==3) { // A child: crash as asked.
        crash_handler::install(argv[2],[]{return std::string("Extra line for the crash.\n");});
        const std::string mode=argv[1];
        if(mode=="access") {volatile int* nowhere=nullptr;*nowhere=1;}
        if(mode=="throw") {std::thread([]{throw std::runtime_error("a test failure");}).join();}
        if(mode=="stop")crash_handler::stopRun(stop_reasons::device_lost_exit_code,"a stop for the test","Line given by the stop.\n");
        if(mode=="stall" || mode=="paused") {
            stall_watchdog::start(std::chrono::seconds(1));
            for(int field=0;field<20;++field) {stall_watchdog::beat();Sleep(20);}
            if(mode=="paused") {const stall_watchdog::Paused waiting;Sleep(3000);return 0;}
            Sleep(30000); // No more fields: the watchdog ends the run.
        }
        return 0;
    }
    const fs::path folder=fs::temp_directory_path()/("bt2-crash-handler-test-"+std::to_string(GetCurrentProcessId()));
    fs::remove_all(folder);fs::create_directories(folder);
    {
        const auto [code,messages]=child("access",folder);
        check(code==0xC0000005u);
        check(has(messages,"Crash: access violation (code 0xC0000005) at bt2-crash-handler-tests.exe+0x"));
        check(has(messages,"writing address 0x0"));
        check(has(messages,"call stack"));
        check(has(messages,"Extra line for the crash."));
        check(has(messages,"a crash dump was written"));
        bool dump=false;
        for(const auto& entry:fs::directory_iterator(folder))dump|=entry.path().extension()==".dmp" && fs::file_size(entry.path())>0;
        check(dump);
    }
    {
        const auto [code,messages]=child("throw",folder);
        check(code==crash_handler::aborted_exit_code);
        check(has(messages,"nobody handled: a test failure"));
    }
    {
        const auto [code,messages]=child("stop",folder);
        check(code==stop_reasons::device_lost_exit_code);
        check(has(messages,"Stopped: a stop for the test"));
        check(has(messages,"Line given by the stop."));
        check(has(messages,"Extra line for the crash."));
        check(has(messages,"a crash dump was written"));
    }
    {
        const auto [code,messages]=child("stall",folder);
        check(code==stop_reasons::stalled_exit_code);
        check(has(messages,"Stopped: the game thread stopped making progress"));
        check(has(messages,"Stall watchdog: no field for 1 s after field 20"));
        check(has(messages,"bt2-crash-handler-tests.exe+0x")); // The stalled thread's stack.
    }
    {
        const auto [code,messages]=child("paused",folder);
        check(code==0);
        check(!has(messages,"Stall watchdog"));
    }
    fs::remove_all(folder);
    std::cout<<"Crash handler and stall watchdog checks passed\n";
}
