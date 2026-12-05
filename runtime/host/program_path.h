// The running program's own file: its folder holds the assets and the runtime program (runtime/game/game_main.cpp),
// and an online battle hashes it so two different builds refuse each other (probe/online_session.cpp).
#pragma once
#include <filesystem>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

inline std::filesystem::path programPath() {
    wchar_t path[MAX_PATH];
    const DWORD length=GetModuleFileNameW(nullptr,path,MAX_PATH);
    if(!length || length==MAX_PATH)throw std::runtime_error("The program's path is not found");
    return std::filesystem::path(path);
}
#else
inline std::filesystem::path programPath() {
    std::error_code error;
    auto path=std::filesystem::read_symlink("/proc/self/exe",error);
    if(error)throw std::runtime_error("The program's path is not found");
    return path;
}
#endif
