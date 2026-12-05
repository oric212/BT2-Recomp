// Text and paths as UTF-8 strings: what the settings file stores and the menus draw, so that a
// folder whose name is not in the system's code page still works.
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <filesystem>
#include <string>

inline std::filesystem::path pathFromUtf8(const std::string& text) {return std::filesystem::path(std::u8string(text.begin(),text.end()));}
inline std::string utf8(const std::filesystem::path& path) {const auto text=path.u8string();return std::string(text.begin(),text.end());}
// For the system's wide-character calls. Bytes that are not UTF-8 become replacement characters.
#ifdef _WIN32
inline std::wstring wideFromUtf8(const std::string& text) {
    if(text.empty())return {};
    std::wstring wide(std::size_t(MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),nullptr,0)),L'\0');
    MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),wide.data(),int(wide.size()));
    return wide;
}
#else
// Linux's wide characters are UTF-32: one per character (the menus' text calls, host/linux/gdi_drawing.h).
inline std::wstring wideFromUtf8(const std::string& text) {
    std::wstring out;
    for(std::size_t i=0;i<text.size();) {
        const unsigned char lead=static_cast<unsigned char>(text[i]);
        const int length=lead<0x80?1:(lead>>5)==6?2:(lead>>4)==14?3:(lead>>3)==30?4:0;
        unsigned c=length==1?lead:length==2?lead&0x1Fu:length==3?lead&0x0Fu:lead&0x07u;
        bool valid=length && i+std::size_t(length)<=text.size();
        for(int k=1;valid && k<length;++k) {
            const unsigned char next=static_cast<unsigned char>(text[i+std::size_t(k)]);
            valid=(next&0xC0)==0x80;c=c<<6|(next&0x3Fu);
        }
        out+=wchar_t(valid?c:0xFFFDu);
        i+=valid?std::size_t(length):1;
    }
    return out;
}
#endif
