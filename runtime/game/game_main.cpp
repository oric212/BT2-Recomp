// The player's programs (docs/plans/launcher/LAUNCHER_PLAN.md). Built twice from this file:
//   bt2-game      starts the game with the stored settings; while the game is not set up (no
//                 settings file, or no disc image of the data folder chosen) it shows the launcher first.
//   bt2-launcher  always shows the launcher (BT2_LAUNCHER_ALWAYS).
// Next to the programs: `data` (the disc image) and `saves` (the memory cards), made on the first start
// and never emptied (host/game_folders.h), and `assets` (the launcher's logo, from the build).
// Both then run the runtime program (bt2-entry-probe, next to this one) as a player's run: window,
// sound, live input, the GPU renderer, the settings file. It needs only the player's disc image.
// When the player chooses "Quit to the launcher" in the game, the launcher comes back.
#include "host/crash_handler.h"
#include "host/game_folders.h"
#include "host/launcher.h"
#include "host/player_session.h"
#include "host/stop_reasons.h"
#include "host/program_path.h"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#ifndef _WIN32
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cerrno>
extern char** environ;
#endif

namespace {
namespace fs=std::filesystem;

fs::path programFolder() {return programPath().parent_path();}
// Where `user` (settings, the last run's messages) lives and the runtime runs: a developer's repository above the
// program (it has work/bt2-generation), else the program's own folder (a release).
fs::path findRoot(const fs::path& program) {
    fs::path from=program;
    for(unsigned up=0;up<8;++up,from=from.parent_path()) {
        std::error_code error;
        if(fs::is_directory(from/"work"/"bt2-generation",error))return from;
        if(!from.has_parent_path() || from.parent_path()==from)break;
    }
    return program;
}
// The runtime program's switches (its environment, which it inherits): set, or removed with nullptr.
void setSwitch(const char* name,const char* value) {
#ifdef _WIN32
    SetEnvironmentVariableA(name,value);
#else
    if(value)setenv(name,value,1);else unsetenv(name);
#endif
}
// A switch naming a path, removed when the path is empty. Windows sets it as wide characters, so a folder whose name is
// outside the system's code page still works.
void setPathSwitch(const char* name,const fs::path& path) {
#ifdef _WIN32
    const std::wstring wide(name,name+std::strlen(name));
    SetEnvironmentVariableW(wide.c_str(),path.empty()?nullptr:path.wstring().c_str());
#else
    setSwitch(name,path.empty()?nullptr:path.c_str());
#endif
}
// A message for the player in a box of its own.
void showMessage(const std::string& text,bool error) {
#ifdef _WIN32
    MessageBoxA(nullptr,text.c_str(),"BT2 Recomp",MB_OK|(error?MB_ICONERROR:MB_ICONINFORMATION));
#else
    std::fprintf(stderr,"%s\n",text.c_str());
    SDL_ShowSimpleMessageBox(error?SDL_MESSAGEBOX_ERROR:SDL_MESSAGEBOX_INFORMATION,"BT2 Recomp",text.c_str(),nullptr);
#endif
}
// A question with Yes and No; false when it could not be shown.
bool askToStartAgain(const std::string& text) {
#ifdef _WIN32
    return MessageBoxA(nullptr,text.c_str(),"BT2 Recomp",MB_YESNO|MB_ICONINFORMATION)==IDYES;
#else
    std::fprintf(stderr,"%s\n",text.c_str());
    const SDL_MessageBoxButtonData buttons[]{{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,0,"No"},{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,1,"Yes"}};
    const SDL_MessageBoxData box{SDL_MESSAGEBOX_INFORMATION,nullptr,"BT2 Recomp",text.c_str(),2,buttons,nullptr};
    int chosen=0;
    return SDL_ShowMessageBox(&box,&chosen) && chosen==1;
#endif
}

#ifdef _WIN32
std::string inQuotes(const fs::path& path) {return "\""+path.string()+"\"";}

// Whether a process shows a top-level window yet.
bool showsWindow(DWORD process_id) {
    struct Look {DWORD id;bool found=false;} look{process_id};
    EnumWindows([](HWND window,LPARAM data)->BOOL {
        auto& l=*reinterpret_cast<Look*>(data);
        DWORD owner=0;GetWindowThreadProcessId(window,&owner);
        if(owner==l.id && IsWindowVisible(window) && !GetWindow(window,GW_OWNER)) {l.found=true;return FALSE;}
        return TRUE;
    },reinterpret_cast<LPARAM>(&look));
    return look.found;
}

// Starts the runtime program with STOP_REPORT DISC_IMAGE (as its command line is defined) in `root`, its messages to
// `log` after `header`; returns its exit code. The launcher's window keeps answering meanwhile and is hidden once the
// game's window shows.
int startRuntime(const fs::path& runtime,const fs::path& report,const fs::path& disc,const fs::path& root,const fs::path& log,
                 const std::string& header,ViewerWindow* launcher) {
    const std::string command=inQuotes(runtime)+" "+inQuotes(report)+" "+inQuotes(disc);
    SECURITY_ATTRIBUTES inherit{sizeof inherit,nullptr,TRUE};
    const HANDLE out=CreateFileA(log.string().c_str(),GENERIC_WRITE,FILE_SHARE_READ,&inherit,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(out==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot write "+log.string());
    if(!header.empty()) {
        std::string line=header;
        for(std::size_t at=line.find('\n');at!=std::string::npos;at=line.find('\n',at+2))line.insert(at,1,'\r');
        DWORD written=0;WriteFile(out,line.data(),DWORD(line.size()),&written,nullptr);
    }
    STARTUPINFOA startup{};startup.cb=sizeof startup;startup.dwFlags=STARTF_USESTDHANDLES;startup.hStdOutput=startup.hStdError=out;
    PROCESS_INFORMATION process{};
    std::string mutable_command=command;
    if(!CreateProcessA(nullptr,mutable_command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,root.string().c_str(),&startup,&process)) {
        const DWORD failure=GetLastError();
        CloseHandle(out);throw std::runtime_error(stop_reasons::startFailure(failure)); // host/stop_reasons.h
    }
    bool handed=!launcher || !launcher->opened();
    for(;;) {
        if(MsgWaitForMultipleObjects(1,&process.hProcess,FALSE,handed?INFINITE:50,QS_ALLINPUT)==WAIT_OBJECT_0)break;
        if(launcher)launcher->pump(); // Hidden or not, the launcher's window keeps answering.
        if(!handed && showsWindow(process.dwProcessId)) {launcher->setVisible(false);handed=true;}
    }
    if(launcher)launcher->setVisible(false); // Also when the game ended before its window opened.
    DWORD code=1;GetExitCodeProcess(process.hProcess,&code);
    CloseHandle(process.hThread);CloseHandle(process.hProcess);CloseHandle(out);
    return int(code);
}
#else
// Linux: as on Windows, with the game's window telling when it shows through a pipe (BT2_WINDOW_SHOWN_FD,
// host/linux/viewer_window.h), since a program cannot look at another's windows on every desktop. A runtime ended by
// a signal returns 128 and the signal's number, as a shell gives it.
int startRuntime(const fs::path& runtime,const fs::path& report,const fs::path& disc,const fs::path& root,const fs::path& log,
                 const std::string& header,ViewerWindow* launcher) {
    const int out=::open(log.c_str(),O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0644);
    if(out<0)throw std::runtime_error("Cannot write "+log.string());
    if(!header.empty() && ::write(out,header.data(),header.size())<0) {::close(out);throw std::runtime_error("Cannot write "+log.string());}
    int shown[2];
    if(::pipe2(shown,O_CLOEXEC)) {::close(out);throw std::runtime_error("The runtime program could not be started.");}
    constexpr int shown_descriptor=3; // The pipe's writing end in the runtime program.
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions,out,STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions,out,STDERR_FILENO);
    posix_spawn_file_actions_adddup2(&actions,shown[1],shown_descriptor);
    posix_spawn_file_actions_addchdir_np(&actions,root.c_str());
    setSwitch("BT2_WINDOW_SHOWN_FD",std::to_string(shown_descriptor).c_str());
    std::string program=runtime.string(),report_text=report.string(),disc_text=disc.string();
    char* arguments[]{program.data(),report_text.data(),disc_text.data(),nullptr};
    pid_t process=0;
    const int failed=posix_spawn(&process,program.c_str(),&actions,nullptr,arguments,environ);
    posix_spawn_file_actions_destroy(&actions);
    setSwitch("BT2_WINDOW_SHOWN_FD",nullptr);
    ::close(out);::close(shown[1]);
    if(failed) {::close(shown[0]);throw std::runtime_error(std::string("The runtime program could not be started: ")+std::strerror(failed));}
    bool handed=!launcher || !launcher->opened();
    int status=0;
    for(;;) {
        pollfd wait{shown[0],POLLIN,0};
        const int ready=::poll(&wait,1,handed?50:20);
        if(launcher)launcher->pump(); // Hidden or not, the launcher's window keeps answering.
        if(!handed && ready>0) {launcher->setVisible(false);handed=true;} // The window showed, or the game ended first.
        const pid_t ended=::waitpid(process,&status,WNOHANG);
        if(ended==process)break;
        if(ended<0 && errno!=EINTR) {status=1<<8;break;}
    }
    ::close(shown[0]);
    if(launcher)launcher->setVisible(false); // Also when the game ended before its window opened.
    return WIFEXITED(status)?WEXITSTATUS(status):WIFSIGNALED(status)?128+WTERMSIG(status):1;
}
#endif

// Runs the game; returns the runtime's exit code. Its messages go to `log`.
// `online`: BT2_NET for an online battle (probe/online_session.h), empty for a game of one's own.
// `launcher`: the launcher's window, kept up (and answering) until the game's window opens in its place, then hidden:
// the player sees one window from the launcher to the game (the user, 2026-11-12: reaching an online battle opened two
// windows). Before, the launcher's window closed first and the game's opened elsewhere a moment later.
int runGame(const fs::path& root,const fs::path& settings_path,const Settings& settings,const GameFolders& folders,const fs::path& log,
            const std::string& online,ViewerWindow* launcher) {
#ifdef _WIN32
    const fs::path runtime=programFolder()/"bt2-entry-probe.exe";
#else
    const fs::path runtime=programFolder()/"bt2-entry-probe";
#endif
    std::error_code error;
    if(!fs::is_regular_file(runtime,error))throw std::runtime_error("The runtime program is missing: "+runtime.string());
    for(const char* name:{"BT2_VIEWER","BT2_AUDIO_DEVICE","BT2_HOST_INPUT"})setSwitch(name,"1");
    setSwitch("BT2_GPU_GS","on");
    setPathSwitch("BT2_PLAYER_SETTINGS",settings_path);
    setSwitch("BT2_NET",online.empty()?nullptr:online.c_str());
    setSwitch("BT2_NET_DELAY",online.empty()?nullptr:std::to_string(settings.online_delay).c_str()); // 0: chosen from the round trip.
    setSwitch("BT2_NET_UPNP",online.empty() || !settings.online_upnp?nullptr:"1");
    // The picture settings the renderer takes at its start: HD textures (when a pack is there) and super-sampling.
    const fs::path pack=settings.hd_textures?folders.texturePack():fs::path{};
    setPathSwitch("BT2_HD_TEXTURES",pack);
    setPathSwitch("BT2_HD_USED",pack.empty()?fs::path{}:settings_path.parent_path()/"hd-textures-used.txt"); // gs/gpu/hd_texture_pack.h
    setSwitch("BT2_HD_BUTTONS",settings.playstation_buttons?nullptr:"xbox");
    setSwitch("BT2_SUPER_SAMPLING",std::to_string(settings.super_sampling).c_str());
    setSwitch("BT2_GAME_PATCHES",settings.widescreen?"widescreen":nullptr); // ee/game_patches.h
    setSwitch("BT2_HUD_STRETCHED",settings.hud_4_3?nullptr:"1"); // ee/hud_widescreen.h
    setSwitch("BT2_SIXTY_FPS",settings.sixty_fps?"1":nullptr); // gs/gpu/in_between_frames.h
    setSwitch("BT2_NATIVE_PASSES",settings.hd_outline?nullptr:"-ink-edges"); // gs/gpu/native/native_passes.h
    setSwitch("BT2_DOF_STRENGTH",settings.light_depth_of_field?"25":nullptr); // gs/gpu/native/dof_weight.cpp
    setSwitch("BT2_EDGE_FILTER",settings.edge_smoothing?"1":nullptr); // gs/gpu/gpu_window_presenter.cpp
    setSwitch("BT2_FAST_LOADING",settings.fast_loading?"1":nullptr); // host/loading_skip.h
    // Quick start (probe/quick_start.h): not for an online battle; the return to the title (BT2_QUICK_TITLE) keeps the title.
    setSwitch("BT2_QUICK_START",settings.quick_start && online.empty()?"1":nullptr);
    setSwitch("BT2_VARIABLE_REFRESH",settings.variable_refresh?"1":nullptr); // gs/gpu/gpu_window_presenter.cpp
    setSwitch("BT2_LOW_INPUT_LAG",settings.low_input_lag?"1":nullptr); // host/early_picture.h, probe/run_ahead.h
    setSwitch("BT2_STRUGGLE_BUTTONS",settings.struggle_buttons?"1":nullptr); // ee/struggle_buttons.h
    // Its prompt: the port's own art over the turning stick, in the chosen button style.
    const fs::path prompt=folders.assets/"struggle-buttons"/(settings.playstation_buttons?"playstation":"xbox");
    setPathSwitch("BT2_TEXTURE_OVERRIDES",settings.struggle_buttons?prompt:fs::path{});
    // The memory card folder in slot 1, when the settings name one of the saves folder.
    setPathSwitch("BT2_CARD_FOLDER",folders.card(settings));
    // BT2_PAD_RECORD stays: a player's session recorded at the player's settings is a benchmark to replay.
    for(const char* name:{"BT2_FRAME_LIMIT","BT2_PAD_SCRIPT","BT2_VIEWER_SCALE","BT2_GPU_GS_SNAPSHOT"})setSwitch(name,nullptr);
    const auto at=launcher?launcher->position():std::nullopt;
    setSwitch("BT2_WINDOW_AT",at?(std::to_string(at->x)+","+std::to_string(at->y)).c_str():nullptr); // host/viewer_window.h
    // Which pack the run uses, first in its messages.
    const std::string header=!settings.hd_textures?std::string()
        :pack.empty()?"HD textures: on, but no pack in "+utf8(folders.textures)+" (no folder there holds \"replacements\")\n"
        :"HD textures: the pack "+utf8(pack)+"\n";
    return startRuntime(runtime,root/"user"/"last-run.json",folders.disc(settings),root,log,header,launcher);
}
// The end of the runtime's messages, for the player when a run stops by itself.
std::string lastLines(const fs::path& log,unsigned count) {
    std::ifstream in(log);std::vector<std::string> lines;std::string line;
    while(std::getline(in,line))if(!line.empty() && line.rfind("[INFO]",0)!=0)lines.push_back(line.substr(0,300));
    std::string text;
    for(std::size_t n=lines.size()>count?lines.size()-count:0;n<lines.size();++n)text+=lines[n]+"\n";
    return text;
}
// The runtime's messages, whole.
std::string wholeLog(const fs::path& log) {std::ifstream in(log);return std::string(std::istreambuf_iterator<char>(in),{});}
// Why a run stopped in plain words (host/stop_reasons.h), with a note when the game's folder is synced to a cloud.
std::string stopExplanation(std::uint32_t code,const fs::path& log) {
    std::string text=stop_reasons::explain(code,wholeLog(log));
    if(const auto notice=stop_reasons::folderNotice(utf8(programFolder()));!notice.empty())text+=(text.empty()?"":"\n\n")+notice;
    return text;
}
// Why an online battle ended: the runtime's "Online session: ..." stop, without its prefix; empty for other stops.
std::string onlineReason(const fs::path& log) {
    std::ifstream in(log);std::string line,reason;
    for(const std::string_view stop:{"failed: Online session: ","ended: Online session: "}) {
        in.clear();in.seekg(0);
        while(std::getline(in,line))if(const auto at=line.find(stop);at!=std::string::npos)reason=line.substr(at+stop.size());
        if(!reason.empty())break;
    }
    if(!reason.empty())reason[0]=char(std::toupper(static_cast<unsigned char>(reason[0])));
    return reason.empty()?reason:reason+".";
}
// How many places of untranslated code the session ran through the interpreter (its log lines).
unsigned interpretedPlaces(const fs::path& log) {
    std::ifstream in(log);std::string line;unsigned count=0;
    while(std::getline(in,line))if(line.find("runs interpreted")!=std::string::npos)++count;
    return count;
}

int run(const std::string& arguments) {
    try {
        if(arguments=="--preview-paused") {
            // The in-game menu over a stand-in picture, without starting the game: for looking at it and trying its screens.
            Settings preview;DisplayFrame picture;picture.width=640;picture.height=448;picture.bgra.resize(640*448);
            for(unsigned y=0;y<448;++y)for(unsigned x=0;x<640;++x)picture.bgra[y*640+x]=((x*255/640)<<16)|((y*255/448)<<8)|0x60;
            ViewerWindow window;HostInput input;
            const auto file=(fs::temp_directory_path()/"bt2-preview-settings").string();
            runOverlay(preview,file,window,input,picture,[&]{window.setScaling(preview.integer_scaling?ViewerWindow::Scaling::Integer:ViewerWindow::Scaling::Stretch);window.setLayout(preview.window_scale,preview.fullscreen);});
            return 0;
        }
        const fs::path root=findRoot(programFolder()),user=root/"user",settings_path=user/"settings",log=user/"last-run.log";
        {
            // The game writes its settings, messages and saves next to itself: a folder it may not write to (Program
            // Files, a protected or read-only folder) is said plainly, before anything else fails on it.
            std::error_code error;fs::create_directories(user,error);
            const fs::path probe=user/"write-check.tmp";
            if(error || !std::ofstream(probe))
                throw std::runtime_error("The game cannot write to its folder ("+utf8(root)+"). Move the whole game folder to a folder of "
                                         "your own"
#ifdef _WIN32
                                         ", such as C:\\Games\\BT2 (not Program Files),"
#endif
                                         " and start it from there.");
            fs::remove(probe,error);
        }
        crash_handler::install(user); // A crash of this program leaves a dump in user too (host/crash_handler.h).
        const GameFolders folders(programFolder());
        {
            std::error_code error;
            const bool first_start=!fs::exists(folders.saves,error);
            folders.create();
            if(first_start)folders.copyCardsFrom(user/"memcards");
        }
        Settings settings;
        if(auto stored=Settings::load(settings_path.string()))settings=*stored;
#ifdef BT2_LAUNCHER_ALWAYS
        bool launcher=true;
#else
        std::error_code error;
        bool launcher=!fs::is_regular_file(settings_path,error) || !folders.configured(settings);
#endif
        LauncherResult chosen=LauncherResult::Start; // Host or Join: the next run is an online battle.
        std::unique_ptr<ViewerWindow> window; // The launcher's, kept while the game runs (runGame).
        bool back_from_online=false;std::string online_notice; // The launcher opens on its online page, saying how it ended.
        for(;;) {
            if(launcher) {
                if(!window || window->closed())window=std::make_unique<ViewerWindow>();
                else window->setVisible(true);
                HostInput input;
                settings.save(settings_path.string());
                chosen=runLauncher(settings,settings_path.string(),folders,*window,input,back_from_online,std::move(online_notice));
                back_from_online=false;online_notice.clear();
                if(chosen==LauncherResult::Quit)return 0;
            }
            if(!folders.configured(settings)) {launcher=true;continue;} // No disc image of the data folder: choose one.
            if(folders.card(settings).empty()) {
                // The game always has a card to save to: the first card of the saves folder, or a new
                // empty one when there is none. Existing cards are never replaced.
                const auto cards=folders.cards();
                settings.memory_card=cards.empty()?folders.newCard():cards.front();settings.save(settings_path.string());
            }
            const bool online=chosen==LauncherResult::Host || chosen==LauncherResult::Join;
            // Joining: the host's code (host/connection_code.h) gives the address and port, else the address and the port setting.
            const bool host_code=!connection_code::readAll(settings.online_address).empty();
            const std::string net=chosen==LauncherResult::Host?"host:"+std::to_string(settings.online_port)
                :chosen!=LauncherResult::Join?std::string()
                :host_code?"join:"+settings.online_address:"join:"+settings.online_address+":"+std::to_string(settings.online_port);
            chosen=LauncherResult::Start;
            const int code=runGame(root,settings_path,settings,folders,log,net,window.get());
            setSwitch("BT2_QUICK_TITLE",nullptr);
            if(auto stored=Settings::load(settings_path.string()))settings=*stored; // The in-game menu may have changed them.
            const std::string log_name=(fs::path("user")/"last-run.log").string();
            if(online) { // Back to the launcher's online page; why it ended, when it did not end here, at its top.
                back_from_online=true;
                if(code!=0 && code!=PlayerSession::launcher_exit_code) {
                    online_notice=onlineReason(log);
                    if(online_notice.empty())online_notice=stop_reasons::explain(unsigned(code),wholeLog(log)).substr(0,160);
                    if(online_notice.empty())online_notice="The game stopped: "+lastLines(log,1).substr(0,80)+" (all in "+log_name+")";
                    while(!online_notice.empty() && (online_notice.back()=='\n' || online_notice.back()==' '))online_notice.pop_back();
                }
                launcher=true;continue;
            }
            if(code==PlayerSession::launcher_exit_code) {launcher=true;continue;}
            // "Return to the title screen": the game again, its startup in fast forward up to the title.
            if(code==PlayerSession::title_exit_code) {launcher=false;setSwitch("BT2_QUICK_TITLE","1");continue;}
            // Code that was never translated ran interpreted (slower), or stopped the game: the discovery
            // loop builds it in.
#ifdef _WIN32
            const std::string discover="double-click\n"+(root/"work"/"scripts"/"discover.cmd").string()+"\nand play again.\n";
#else
            const std::string discover="run\npython3 tools/ps2recomp/discovery_loop.py\nin "+root.string()+"\nand play again.\n";
#endif
            const unsigned interpreted=interpretedPlaces(log);
            if(code!=0) {
                const std::string last=lastLines(log,6);
                const std::string hint=last.find("Branch target")!=std::string::npos||interpreted?"\nThe game reached code that is not translated yet. To build it in, "+discover:"";
                const std::string why=stopExplanation(unsigned(code),log);
                // The graphics card stopped answering, or the game thread stalled: the next start may well run, so it is
                // offered at once (docs/plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md, R4 and R5).
                if(code==int(stop_reasons::device_lost_exit_code) || code==int(stop_reasons::stalled_exit_code)) {
                    if(askToStartAgain("The game stopped.\n\n"+why+"\n\nStart the game again?")) {launcher=false;continue;}
                    return code;
                }
                showMessage("The game stopped.\n\n"+(why.empty()?"":why+"\n\n")+last+hint+"\nThe full messages are in "+log.string(),false);
            } else if(interpreted) {
                showMessage("The game ran "+std::to_string(interpreted)+" place(s) of code that is not translated yet, more slowly than the rest.\nTo build it in, "+discover,false);
            }
            return code;
        }
    } catch(const std::exception& error) {
        showMessage(error.what(),true);
        return 1;
    }
}
}

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE,HINSTANCE,LPSTR arguments,int) {return run(arguments);}
#else
int main(int argc,char** argv) {return run(argc>1?argv[1]:"");}
#endif
