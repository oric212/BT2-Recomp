// "Make a report" (docs/plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md, R2): one text file a player attaches to a bug
// report. A text file rather than a zip, so a forum or a chat shows it at once. In it: the version, Windows, the
// processor, memory, the graphics cards and their drivers, Smart App Control, the game's folder and its drive, the
// settings (the online address left out), the disc image's name, the crash dumps' names, the last run's messages and
// the newest flight record (host/flight_recorder.h: the fields' times and the controllers' words, nothing of the game).
// Never in it: saves, the disc or anything read from it, the crash dumps themselves (they can hold pieces of the game's
// memory: send one only when asked). The user's name, home folder and PC name are replaced by <user>, <home>, <pc>.
// Written to the user folder as report-<date>-<time>.txt (launcher: Settings, Game).
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi.h>
#include <shellapi.h>
#pragma comment(lib,"dxgi.lib")
#pragma comment(lib,"advapi32.lib")
#pragma comment(lib,"shell32.lib")
#else
#include "host/linux/support_system.h" // The system's part, below for Windows.
#endif
#include "host/flight_recorder.h"
#include "host/stop_reasons.h"
#include "host/utf8.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace support_report {
namespace fs=std::filesystem;

// Every occurrence of each name (case ignored, longest first) replaced by its stand-in. Pure; unit-tested.
inline std::string redact(std::string text,std::vector<std::pair<std::string,std::string>> names) {
    std::erase_if(names,[](const auto& n){return n.first.size()<2;}); // A one-letter name would blank the whole report.
    std::sort(names.begin(),names.end(),[](const auto& a,const auto& b){return a.first.size()>b.first.size();});
    const auto lower=[](std::string s){for(auto& c:s)c=char(std::tolower(static_cast<unsigned char>(c)));return s;};
    for(const auto& [name,stand_in]:names) {
        const std::string needle=lower(name);
        std::string folded=lower(text),out;
        std::size_t from=0;
        for(std::size_t at=folded.find(needle);at!=std::string::npos;at=folded.find(needle,from)) {
            out.append(text,from,at-from);out+=stand_in;from=at+needle.size();
        }
        out.append(text,from,std::string::npos);
        text=std::move(out);
    }
    return text;
}
// The settings file's lines, but the online address (another player's address, or the player's own).
inline std::string settingsWithoutAddress(const std::string& settings) {
    std::istringstream in(settings);std::string line,out;
    while(std::getline(in,line)) {
        if(line.rfind("online_address",0)==0)line="online_address = (left out)";
        out+=line+"\n";
    }
    return out;
}
// The last `count` lines of a text.
inline std::string lastLines(const std::string& text,std::size_t count) {
    std::size_t at=text.size(),lines=0;
    while(at>0 && lines<=count)if(text[--at]=='\n')++lines;
    return lines>count?text.substr(at+1):text;
}

namespace detail {
#ifdef _WIN32
inline std::string fromWide(const std::wstring& w) {
    if(w.empty())return {};
    std::string s(std::size_t(WideCharToMultiByte(CP_UTF8,0,w.data(),int(w.size()),nullptr,0,nullptr,nullptr)),'\0');
    WideCharToMultiByte(CP_UTF8,0,w.data(),int(w.size()),s.data(),int(s.size()),nullptr,nullptr);
    return s;
}
inline std::string environment(const wchar_t* name) {
    wchar_t value[1024]{};const DWORD n=GetEnvironmentVariableW(name,value,1024);
    return n && n<1024?fromWide(value):std::string();
}
inline std::string registryText(HKEY root,const wchar_t* key,const wchar_t* value) {
    wchar_t data[512]{};DWORD size=sizeof data;
    if(RegGetValueW(root,key,value,RRF_RT_REG_SZ,nullptr,data,&size)!=ERROR_SUCCESS)return {};
    return fromWide(data);
}
inline std::optional<DWORD> registryNumber(HKEY root,const wchar_t* key,const wchar_t* value) {
    DWORD data=0,size=sizeof data;
    if(RegGetValueW(root,key,value,RRF_RT_REG_DWORD,nullptr,&data,&size)!=ERROR_SUCCESS)return std::nullopt;
    return data;
}
inline std::string windowsVersion() {
    using RtlGetVersion=LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW info{sizeof info};
    if(const auto get=reinterpret_cast<RtlGetVersion>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"RtlGetVersion"))))get(&info);
    const auto display=registryText(HKEY_LOCAL_MACHINE,L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",L"DisplayVersion");
    char text[96];std::snprintf(text,sizeof text,"Windows %s %lu.%lu build %lu",info.dwBuildNumber>=22000?"11":"10",info.dwMajorVersion,info.dwMinorVersion,info.dwBuildNumber);
    return std::string(text)+(display.empty()?"":" ("+display+")");
}
inline std::string graphicsCards() {
    std::string text;
    IDXGIFactory1* factory=nullptr;
    if(FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1),reinterpret_cast<void**>(&factory))))return "  (not available)\n";
    IDXGIAdapter1* adapter=nullptr;
    for(UINT n=0;factory->EnumAdapters1(n,&adapter)!=DXGI_ERROR_NOT_FOUND;++n) {
        DXGI_ADAPTER_DESC1 desc{};adapter->GetDesc1(&desc);
        LARGE_INTEGER version{};
        std::string driver="unknown";
        if(SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice),&version))) {
            char v[48];std::snprintf(v,sizeof v,"%u.%u.%u.%u",unsigned(HIWORD(version.HighPart)),unsigned(LOWORD(version.HighPart)),unsigned(HIWORD(version.LowPart)),unsigned(LOWORD(version.LowPart)));
            driver=v;
        }
        char line[160];
        std::snprintf(line,sizeof line,"  %s: %llu MB video memory, %llu MB shared, driver %s, vendor 0x%04X device 0x%04X%s\n",fromWide(desc.Description).c_str(),
                      static_cast<unsigned long long>(desc.DedicatedVideoMemory>>20),static_cast<unsigned long long>(desc.SharedSystemMemory>>20),driver.c_str(),
                      desc.VendorId,desc.DeviceId,desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE?" (software)":"");
        text+=line;
        adapter->Release();
    }
    factory->Release();
    return text.empty()?"  (none found)\n":text;
}
inline std::string systemText() {
    MEMORYSTATUSEX memory{sizeof memory};GlobalMemoryStatusEx(&memory);
    const auto smart=registryNumber(HKEY_LOCAL_MACHINE,L"SYSTEM\\CurrentControlSet\\Control\\CI\\Policy",L"VerifiedAndReputablePolicyState");
    return windowsVersion()+"\nProcessor: "+registryText(HKEY_LOCAL_MACHINE,L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",L"ProcessorNameString")
          +", "+std::to_string(std::max(1u,std::thread::hardware_concurrency()))+" logical processors\n"
          +"Memory: "+std::to_string(memory.ullTotalPhys>>20)+" MB, "+std::to_string(memory.ullAvailPhys>>20)+" MB free\n"
          +"Graphics cards:\n"+graphicsCards()
          +"Smart App Control: "+(!smart?"not present":*smart==0?"off":*smart==1?"on (it can block the game's unsigned programs)":"evaluating (it can block the game's unsigned programs)")+"\n";
}
// The user's own names, as Windows has them.
inline std::vector<std::pair<std::string,std::string>> personalNames() {
    std::vector<std::pair<std::string,std::string>> names{{environment(L"USERPROFILE"),"<home>"},{environment(L"USERNAME"),"<user>"},{environment(L"COMPUTERNAME"),"<pc>"}};
    if(const auto home=environment(L"USERPROFILE");!home.empty()) {std::string forward=home;std::replace(forward.begin(),forward.end(),'\\','/');names.push_back({forward,"<home>"});}
    return names;
}
#endif
inline std::string fileText(const fs::path& path) {std::ifstream in(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(in),{});}
// The program's version: a release's folder name and the first line of its SOURCE.txt (the source's address and
// commit), else the repository's commit.
inline std::string version(const fs::path& program,const fs::path& root) {
    if(auto source=fileText(program/"SOURCE.txt");!source.empty()) {
        source=source.substr(0,source.find_first_of("\r\n"));
        return "release "+utf8(program.filename())+"; "+source;
    }
    auto head=fileText(root/".git"/"HEAD");
    while(!head.empty() && std::isspace(static_cast<unsigned char>(head.back())))head.pop_back();
    if(head.rfind("ref: ",0)==0) {
        const std::string ref=head.substr(5);
        auto commit=fileText(root/".git"/fs::path(ref));
        while(!commit.empty() && std::isspace(static_cast<unsigned char>(commit.back())))commit.pop_back();
        return "development build, "+ref+(commit.empty()?"":" at "+commit.substr(0,12));
    }
    return head.empty()?"development build (version unknown)":"development build at "+head.substr(0,12);
}
}

// Writes the report; returns its path. `program`: the programs' folder; `root`: where `user` is; `disc`: the chosen
// disc image's name.
inline fs::path write(const fs::path& program,const fs::path& root,const std::string& disc) {
    using namespace detail;
    const fs::path user=root/"user";
    std::ostringstream r;
    std::time_t now=std::time(nullptr);std::tm local{};
#ifdef _WIN32
    localtime_s(&local,&now);
#else
    localtime_r(&now,&local);
#endif
    char stamp[32];std::strftime(stamp,sizeof stamp,"%Y-%m-%d %H:%M:%S",&local);
    r<<"BT2 Recomp report, made "<<stamp<<"\n";
    r<<"Version: "<<version(program,root)<<"\n\n";
    r<<"== This PC\n"<<systemText()<<"\n";
    r<<"== The game\n";
    r<<"Folder: "<<utf8(program)<<"\n";
    std::error_code error;
    if(const auto space=fs::space(program,error);!error)r<<"Its drive: "<<(space.available>>20)<<" MB free of "<<(space.capacity>>20)<<" MB\n";
    if(const auto notice=stop_reasons::folderNotice(utf8(program));!notice.empty())r<<notice<<"\n";
    r<<"Disc image: "<<(disc.empty()?"(none chosen)":disc)<<"\n";
    error.clear();
    std::vector<std::string> dumps;
    for(fs::directory_iterator at(user,error),end;!error && at!=end;at.increment(error))
        if(at->path().extension()==".dmp")dumps.push_back(utf8(at->path().filename())+" ("+std::to_string(fs::file_size(at->path(),error)>>10)+" KB)");
    std::sort(dumps.begin(),dumps.end());
    r<<"Crash dumps in the user folder (not included; send one only when asked): "<<(dumps.empty()?"none":"")<<"\n";
    for(const auto& d:dumps)r<<"  "<<d<<"\n";
    r<<"\n== Settings (user\\settings)\n"<<settingsWithoutAddress(fileText(user/"settings"));
    const auto log=fileText(user/"last-run.log");
    r<<"\n== The last run's messages (user\\last-run.log, the last 400 lines)\n"<<(log.empty()?"(none)\n":lastLines(log,400));
    // The newest flight record (host/flight_recorder.h): the last 20 s before a crash, a stop or the record key.
    std::vector<fs::path> records;
    for(fs::directory_iterator at(user,error),end;!error && at!=end;at.increment(error))
        if(FlightRecorder::isRecord(at->path()))records.push_back(at->path());
    error.clear();
    if(records.empty())r<<"\n== The newest flight record\n(none)\n";
    else {
        const auto newest=*std::max_element(records.begin(),records.end()); // The names hold the date and time.
        r<<"\n== The newest flight record (user\\"<<utf8(newest.filename())<<")\n"<<fileText(newest);
    }
    const std::string text=redact(r.str(),personalNames());
    char name[64];std::strftime(name,sizeof name,"report-%Y-%m-%d-%H%M%S.txt",&local);
    const fs::path path=user/name;
    std::ofstream out(path,std::ios::binary);
    out<<text;
    if(!out)throw std::runtime_error("The report could not be written to "+utf8(path));
    return path;
}
#ifdef _WIN32
// Shows the report in Explorer, selected.
inline void reveal(const fs::path& report) {
    const std::wstring arguments=L"/select,\""+report.wstring()+L"\"";
    ShellExecuteW(nullptr,L"open",L"explorer.exe",arguments.c_str(),nullptr,SW_SHOWNORMAL);
}
#endif
}
