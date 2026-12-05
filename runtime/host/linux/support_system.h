// What the player's report (host/support_report.h) asks the system on Linux: the distribution, kernel and desktop, the
// processor and memory, the graphics cards as the kernel lists them (vendor and device numbers and the kernel's driver),
// the names to leave out, and showing the report's folder.
#pragma once
#include "host/linux/sdl_host.h"
#include "host/utf8.h"
#include <sys/utsname.h>
#include <unistd.h>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace support_report::detail {
inline std::string environment(const char* name) {const char* value=std::getenv(name);return value?value:"";}
// The first line of a system file beginning with `key`, without the key; "" when there is none.
inline std::string lineOf(const std::filesystem::path& file,const std::string& key) {
    std::ifstream in(file);std::string line;
    while(std::getline(in,line)) {
        if(line.rfind(key,0)!=0)continue;
        line=line.substr(key.size());
        const auto skip=[](char c){return std::isspace(static_cast<unsigned char>(c)) || c==':' || c=='"';};
        while(!line.empty() && skip(line.front()))line.erase(line.begin());
        while(!line.empty() && skip(line.back()))line.pop_back();
        return line;
    }
    return {};
}
inline std::string graphicsCards() {
    std::string text;std::error_code error;std::vector<std::filesystem::path> cards;
    for(std::filesystem::directory_iterator at("/sys/class/drm",error),end;!error && at!=end;at.increment(error)) {
        const auto name=at->path().filename().string(); // card0, not card0-HDMI-A-1.
        if(name.rfind("card",0)==0 && name.find('-')==std::string::npos)cards.push_back(at->path()/"device");
    }
    std::sort(cards.begin(),cards.end());
    for(const auto& card:cards) {
        const auto megabytes=std::strtoull(lineOf(card/"mem_info_vram_total","").c_str(),nullptr,10)>>20; // amdgpu's.
        text+="  vendor "+lineOf(card/"vendor","")+" device "+lineOf(card/"device","")+", kernel driver "+lineOf(card/"uevent","DRIVER=")
             +(megabytes?", "+std::to_string(megabytes)+" MB video memory":"")+"\n";
    }
    if(const auto nvidia=lineOf("/proc/driver/nvidia/version","NVRM version");!nvidia.empty())text+="  NVIDIA driver: "+nvidia+"\n";
    return text.empty()?"  (none found)\n":text;
}
inline std::string systemText() {
    utsname kernel{};uname(&kernel);
    const auto distribution=lineOf("/etc/os-release","PRETTY_NAME="),desktop=environment("XDG_CURRENT_DESKTOP"),session=environment("XDG_SESSION_TYPE");
    return "Linux "+std::string(kernel.release)+", "+(distribution.empty()?"unknown distribution":distribution)+"\n"
          +"Desktop: "+(desktop.empty()?"unknown":desktop)+(session.empty()?"":" ("+session+")")+"\n"
          +"Processor: "+lineOf("/proc/cpuinfo","model name")+", "+std::to_string(std::max(1u,std::thread::hardware_concurrency()))+" logical processors\n"
          +"Memory: "+lineOf("/proc/meminfo","MemTotal")+", "+lineOf("/proc/meminfo","MemAvailable")+" available\n"
          +"Graphics cards:\n"+graphicsCards();
}
inline std::vector<std::pair<std::string,std::string>> personalNames() {
    char host[256]{};gethostname(host,sizeof host-1);
    return {{environment("HOME"),"<home>"},{environment("USER"),"<user>"},{host,"<pc>"}};
}
}

namespace support_report {
// Opens the report's folder in the desktop's file manager.
inline void reveal(const std::filesystem::path& report) {
    std::string url="file://";
    static constexpr char digits[]="0123456789ABCDEF";
    for(const char c:utf8(report.parent_path())) {
        const auto byte=static_cast<unsigned char>(c);
        if(std::isalnum(byte) || c=='/' || c=='-' || c=='_' || c=='.' || c=='~')url+=c;
        else {url+='%';url+=digits[byte>>4];url+=digits[byte&15];}
    }
    SDL_OpenURL(url.c_str());
}
}
