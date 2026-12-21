// The player's explanations of a stopped run (runtime/host/stop_reasons.h).
#include "host/stop_reasons.h"
#include <cstdlib>
#include <iostream>
#include <source_location>

namespace {
void check(bool ok,std::source_location at=std::source_location::current()) {
    if(!ok) {std::cerr<<"stop reasons: check failed at line "<<at.line()<<'\n';std::exit(1);}
}
bool has(const std::string& text,std::string_view part) {return text.find(part)!=std::string::npos;}
}

int main() {
    using namespace stop_reasons;
    // The runtime's own messages come first.
#ifdef _WIN32
    check(has(explain(1,"Entry probe failed: GPU GS: Vulkan loader unavailable"),"Vulkan, which the game draws with, is not installed"));
#else
    check(has(explain(1,"Entry probe failed: GPU GS: Vulkan loader unavailable"),"your distribution's Vulkan driver"));
    check(has(explain(128+11,""),"crashed (signal 11)"));
    check(has(explain(128+9,""),"ran out of memory"));
    check(has(explain(127,""),"keep its lib folder"));
#endif
    check(has(explain(1,"Entry probe failed: GPU GS: no usable Vulkan device"),"No graphics card with Vulkan 1.2"));
    check(has(explain(1,"Minimum requirements for parallel-gs are not met.\n  - scalarBlockLayout"),"lacks Vulkan features"));
    check(has(explain(1,"Entry probe failed: This disc image is not Dragon Ball Z: Budokai Tenkaichi 2 (USA, SLUS-21441): it has no SLUS_214.41"),"not the USA release"));
    // Crashes and their codes.
    check(has(explain(0xC0000005u,"Crash: access violation"),"crashed (access violation, code 0xC0000005)"));
    check(has(explain(0xC00000FDu,""),"stack overflow"));
    check(has(explain(aborted_exit_code,""),"internal error"));
    check(has(explain(device_lost_exit_code,"Stopped: the graphics device was lost"),"graphics card stopped responding"));
    check(has(explain(device_lost_exit_code,""),"lower Super-sampling (Settings, Picture)"));
    check(has(explain(stalled_exit_code,"Stall watchdog: no field for 20 s"),"stopped making progress"));
    check(has(explain(0xC0000135u,""),"missing or damaged (code 0xC0000135)"));
    check(has(explain(0xC0E90002u,""),"Smart App Control"));
    check(has(explain(0xC0000999u,""),"Windows error code 0xC0000999"));
    // A checked boundary's own message says enough: nothing added.
    check(explain(1,"Entry probe failed: Branch target/source/resume").empty());
    check(explain(0,"").empty());
    // Starting the runtime.
    check(has(startFailure(2),"is missing"));
    check(has(startFailure(225),"antivirus blocked"));
    check(has(startFailure(4551),"Smart App Control"));
    check(has(startFailure(87),"Windows error 87"));
    // Cloud folders.
    check(has(folderNotice("C:\\Users\\Someone\\OneDrive\\Games\\BT2"),"cloud-synced"));
    check(has(folderNotice("D:\\Dropbox\\bt2"),"cloud-synced"));
    check(folderNotice("C:\\Games\\BT2").empty());
    std::cout<<"Stop reason checks passed\n";
}
