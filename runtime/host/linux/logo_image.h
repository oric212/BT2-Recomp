// The launcher's logo on Linux (host/logo_image.h): the PNG read by SDL3 and scaled with its linear filter to the
// size a screen needs, premultiplied as the Windows imaging component gives it; without the file there is no logo.
#pragma once
#include "host/linux/sdl_host.h"
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <vector>

struct LogoImage {
    unsigned width=0,height=0;
    std::vector<std::uint32_t> bgra; // Premultiplied alpha.
    bool empty() const {return bgra.empty();}

    // The image in `path` scaled to fit `max_width` x `max_height` (keeping its shape); empty when
    // the file is missing or cannot be read.
    static LogoImage load(const std::filesystem::path& path,unsigned max_width,unsigned max_height) {
        LogoImage image;
        std::error_code error;
        if(!max_width || !max_height || !std::filesystem::is_regular_file(path,error))return image;
        SDL_Surface* loaded=SDL_LoadPNG(path.string().c_str());
        if(!loaded)return image;
        SDL_Surface* source=SDL_ConvertSurface(loaded,SDL_PIXELFORMAT_ARGB8888);
        SDL_DestroySurface(loaded);
        if(!source)return image;
        const double scale=std::min(double(max_width)/source->w,double(max_height)/source->h);
        const int w=std::max(1,int(source->w*scale+0.5)),h=std::max(1,int(source->h*scale+0.5));
        SDL_Surface* scaled=SDL_ScaleSurface(source,w,h,SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(source);
        if(!scaled)return image;
        image.bgra.resize(std::size_t(w)*std::size_t(h));
        // ARGB8888 is 0xAARRGGBB in each pixel, the order of the Windows path's 32bppPBGRA.
        if(SDL_PremultiplyAlpha(w,h,scaled->format,scaled->pixels,scaled->pitch,SDL_PIXELFORMAT_ARGB8888,image.bgra.data(),w*4,false)) {
            image.width=unsigned(w);image.height=unsigned(h);
        } else image.bgra.clear();
        SDL_DestroySurface(scaled);
        return image;
    }
};
