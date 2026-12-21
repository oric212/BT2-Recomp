// Why a run stopped, in plain words for the player (docs/plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md, R1 and R3).
// The game program asks this when the runtime ends with a code it did not choose (host/player_session.h) or could not
// be started at all, and shows the answer above the run's last messages. Each answer names the cause and what to do.
// Pure text functions, unit-tested (runtime/tests/stop_reasons_tests.cpp).
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace stop_reasons {
constexpr std::uint32_t aborted_exit_code=9; // host/crash_handler.h
// The graphics card stopped answering (VK_ERROR_DEVICE_LOST; gs/gpu/gpu_gs_backend.cpp, plan R4).
constexpr std::uint32_t device_lost_exit_code=10;
// The game thread made no progress for the watchdog's limit (host/stall_watchdog.h, plan R5).
constexpr std::uint32_t stalled_exit_code=11;

// The runtime ended with `code`; `log` is its messages (user/last-run.log). Empty when nothing more is known than the
// messages themselves say (a checked boundary's own message, for one).
inline std::string explain(std::uint32_t code,std::string_view log) {
    const auto has=[&](std::string_view part){return log.find(part)!=std::string_view::npos;};
    char hex[16];std::snprintf(hex,sizeof hex,"0x%08X",code);
    // What the run's messages name, first: they are the most precise.
#ifndef _WIN32
    if(has("GPU GS: Vulkan loader unavailable") || has("GPU GS: no usable Vulkan device"))
        return "No graphics card with Vulkan 1.2 was found, which the game draws with. Install your distribution's Vulkan driver for "
               "your card (Mesa's for AMD and Intel, NVIDIA's own for NVIDIA) and the Vulkan loader, then start the game again.";
#endif
    if(has("GPU GS: Vulkan loader unavailable"))
        return "Vulkan, which the game draws with, is not installed on this PC. Install the newest driver for your graphics card "
               "from AMD, NVIDIA or Intel (Windows Update's driver often has no Vulkan), then start the game again.";
    if(has("GPU GS: no usable Vulkan device"))
        return "No graphics card with Vulkan 1.2 was found. Install the newest driver for your graphics card from AMD, NVIDIA or Intel. "
               "On a laptop with two graphics chips, choose the stronger one for bt2-entry-probe.exe in Windows' graphics settings.";
    if(has("Minimum requirements for parallel-gs are not met") || has("paraLLEl-GS initialization failed"))
        return "Your graphics card or its driver lacks Vulkan features the game's renderer needs (the messages below list them). "
               "Update the graphics driver; graphics cards older than about 2016 cannot run the game.";
    if(has("This disc image is not Dragon Ball Z: Budokai Tenkaichi 2"))
        return "The disc image chosen is not the USA release of Budokai Tenkaichi 2 (SLUS-21441), or it is damaged. "
               "Choose another image under Settings, Game.";
    if(has("The disc image could not be read"))
        return "The disc image could not be read. Check that it is still in the data folder and not open in another program.";
    switch(code) {
    case 0xC0000005u:case 0xC00000FDu:case 0xC0000409u:case 0xC000001Du:case 0xC0000094u:
        return "The game crashed ("+std::string(code==0xC00000FDu?"stack overflow":code==0xC0000005u?"access violation":"error")+", code "+hex+"). "
               "A crash dump was saved in the user folder. To report it, open the launcher's Settings, Game, Make a report, "
               "and attach the report it makes.";
    case aborted_exit_code:
        return "The game stopped on an internal error (the messages below name it). To report it, open the launcher's Settings, "
               "Game, Make a report, and attach the report it makes.";
    case device_lost_exit_code:
        return "The graphics card stopped responding and its driver was restarted. This can happen when the card is "
               "overloaded or its driver has a fault; your memory card holds everything saved before it. Start the game again. "
               "If it happens again, lower Super-sampling (Settings, Picture) or turn HD textures off, and update the graphics driver.";
    case stalled_exit_code:
        return "The game stopped making progress and was ended instead of hanging. "
#ifdef _WIN32
               "The state of each of its threads was saved in the user folder. "
#endif
               "To report it, open the launcher's Settings, Game, Make a report, and attach the report it makes.";
    case 0xC0000135u:case 0xC000007Bu:case 0xC0000142u:
        return "A file the game needs is missing or damaged (code "+std::string(hex)+"). Unpack the whole release again into an "
               "empty folder: the three programs and the DLL files next to them belong together.";
    case 0xC0E90002u:
        return "Windows blocked the game: Smart App Control or an antivirus refused its programs, which are not signed. "
               "Allow the game's folder in your antivirus; Smart App Control cannot allow single programs (it can only be turned off).";
#ifndef _WIN32
    case 128+4:case 128+7:case 128+8:case 128+11: // Ended by SIGILL, SIGBUS, SIGFPE or SIGSEGV (game_main.cpp).
        return "The game crashed (signal "+std::to_string(code-128)+"). Its messages say where. To report it, open the launcher's "
               "Settings, Game, Make a report, and attach the report it makes.";
    case 128+9:
        return "The system ended the game (signal 9), most often because the PC ran out of memory. Close other programs, or lower "
               "Super-sampling (Settings, Picture) or turn HD textures off.";
    case 127:
        return "A library the game needs is missing (the messages below name it). Unpack the whole release again into an empty "
               "folder and keep its lib folder next to the programs.";
#endif
    default:break;
    }
    if(code>=0xC0000000u)
        return "The game ended with Windows error code "+std::string(hex)+". To report it, open the launcher's Settings, Game, "
               "Make a report, and attach the report it makes.";
    return {};
}

// The runtime program could not be started: Windows' error `error` (GetLastError of CreateProcess).
inline std::string startFailure(std::uint32_t error) {
    switch(error) {
    case 2:case 3:
        return "The game's runtime program, bt2-entry-probe.exe, is missing. Unpack the whole release again into an empty folder; "
               "if it disappears again, your antivirus removed it: allow the game's folder there.";
    case 5:
        return "Windows refused to start bt2-entry-probe.exe (access denied). Your antivirus may hold it: allow the game's folder there.";
    case 225:
        return "Your antivirus blocked bt2-entry-probe.exe as a threat. The game's programs are not signed; allow the game's folder "
               "in the antivirus, or unpack the release again.";
    case 1260:case 4551:case 4553:
        return "Windows blocked the game: Smart App Control or an application control policy refused bt2-entry-probe.exe, which "
               "is not signed. Smart App Control cannot allow single programs (it can only be turned off in Windows Security).";
    default:break;
    }
    return "The game's runtime program could not be started (Windows error "+std::to_string(error)+").";
}

// A notice about where the game's folder is, for a start that failed and for the report: a cloud-synced folder holds
// files while it uploads them, which can make writing a save or the settings fail now and then. Empty when none applies.
inline std::string folderNotice(std::string_view folder) {
    std::string lower(folder);for(auto& c:lower)c=char(c>='A' && c<='Z'?c-'A'+'a':c);
    for(const std::string_view cloud:{"onedrive","dropbox","google drive","googledrive","icloud"})
        if(lower.find(cloud)!=std::string::npos)
            return "The game's folder is in a cloud-synced folder ("+std::string(folder)+"). Syncing can hold the saves and settings "
                   "while it uploads them; a folder outside it (for example C:\\Games) avoids that.";
    return {};
}
}
