// A game run for a player rather than for a test: the settings file decides the window, the
// volumes and the controls; the in-game menu and fast forward are available. The game program
// (runtime/game/game_main.cpp) starts the runtime with BT2_PLAYER_SETTINGS set to the settings file;
// automated runs never set it.
#pragma once
#include <array>
#ifdef _WIN32
#include "host/flight_recorder.h"
#include "host/frame_pacer.h"
#include "host/overlay.h"
#include "host/press_latch.h"
#include "services/audio_mixer.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>

class PlayerSession {
public:
    static constexpr int launcher_exit_code=2; // The player chose "Quit to the launcher".
    // The player chose "Return to the title screen": the game program starts the game again. Not 3, which is also what
    // the C library's abort() ends a program with: a failure must never read as this choice.
    static constexpr int title_exit_code=6;
    static constexpr int online_ended_exit_code=4; // The online session ended by itself (the other player left): its reason is in the log.
    Settings settings;
    // An online battle (BT2_NET): the game cannot run fast on one side only, so there is no fast forward; the in-game
    // menu is the online one (Resume, End online battle), during which `online_keep_alive` keeps the session going.
    // The controller counts while the window is in the background too (the players switch to a chat to exchange the
    // codes, and the battle starts meanwhile); the keyboard only while it has the focus.
    bool online=false;
    std::function<void()> online_keep_alive;

    PlayerSession(std::string path,ViewerWindow& window,HostInput& input,AudioMixer& mixer,FramePacer* pacer)
        :path_(std::move(path)),window_(window),input_(input),mixer_(mixer),pacer_(pacer) {
        if(auto loaded=Settings::load(path_))settings=*loaded;else throw std::runtime_error("No settings file at "+path_);
        apply();
        // BT2_PAUSE_TEST=<field>:<milliseconds>[:<picture file>]: the in-game menu opens by itself at
        // that field, closes after that time and writes the last picture it drew (to reproduce what a
        // pause at a certain moment does, without a key press).
        if(const char* test=std::getenv("BT2_PAUSE_TEST")) {
            const std::string text(test);const auto first=text.find(':'),second=text.find(':',first+1);
            if(first==std::string::npos)throw std::runtime_error("BT2_PAUSE_TEST is <field>:<milliseconds>[:<picture file>]");
            pause_test_field_=unsigned(std::stoul(text.substr(0,first)));pause_test_ms_=unsigned(std::stoul(text.substr(first+1,second==std::string::npos?second:second-first-1)));
            if(second!=std::string::npos)pause_test_picture_=text.substr(second+1);
        }
    }
    bool fastForward() const {return fast_;}
    // The picture under the in-game menu when it opens; without it, the last picture given to shown().
    // Set when pictures are shown on the GPU, which then reads the last one back only for the menu.
    std::function<DisplayFrame()> picture_source;

    // Once per field: the controller state for the game. Opens the in-game menu when its combination
    // is pressed (the game stands still meanwhile) and follows the fast forward key and button.
    PadInput padInput() {
        if(pause_test_field_ && ++fields_==pause_test_field_) {
            DisplayFrame drawn;
            takePicture();
            if(online)runOnlineOverlay(window_,input_,picture_,online_keep_alive,pause_test_ms_);
            else runOverlay(settings,path_,window_,input_,picture_,[this]{apply();},pause_test_ms_,&drawn);
            if(!pause_test_picture_.empty() && drawn.width)writePpm(pause_test_picture_,drawn);
            std::fprintf(stderr,"Pause test: menu shown at field %u over a picture of %u x %u\n",fields_,picture_.width,picture_.height);
        }
        const bool focused=window_.focused();
        // The record key: the flight recorder's last 20 s to the user folder, for a report (host/flight_recorder.h).
        // Not while the key plays the game.
        const bool record_key=focused && HostInput::keyDown(record_key_code)
            && std::find(settings.mapping.keys.begin(),settings.mapping.keys.end(),std::uint8_t(record_key_code))==settings.mapping.keys.end();
        if(record_key && !record_held_)writeRecord();
        record_held_=record_key;
        if(!focused && !online) {fast_switch_.stop();setFast(false);return {};}
        const auto players=assignPlayers(input_.gamepads());
        const auto& pad=players.one;
        const bool keyboard=focused && !(settings.second_controller && players.keyboard_two); // The keyboard plays port 2 then.
        if(trigger_.update(pad,focused && HostInput::keyDown(VK_ESCAPE),settings.overlay_start_select)) {
            if(online) {openOnlineMenu();return {};}
            setFast(false);
            takePicture();
            const auto result=runOverlay(settings,path_,window_,input_,picture_,[this]{apply();});
            if(result!=OverlayResult::Resume)std::exit(result==OverlayResult::Launcher?launcher_exit_code:result==OverlayResult::Title?title_exit_code:0);
            trigger_.swallow();swallow_=true;
            return {};
        }
        const bool fast_button=settings.fast_forward_button<GamepadState::Count && pad.connected && pad.held(GamepadState::Button(settings.fast_forward_button));
        if(!online)setFast(fast_switch_.update((settings.fast_forward_key && HostInput::keyDown(std::uint8_t(settings.fast_forward_key))) || fast_button,settings.fast_forward_toggle));
        auto mapped=mapInput(settings.mapping,masked(pad),[keyboard](std::uint8_t key){return keyboard && HostInput::keyDown(key);});
        // Each press since the last field, sampled between fields, given to the game so that its reads see it (press_latch.h).
        input_.sampleBetweenFields(std::vector<std::uint8_t>(settings.mapping.keys.begin(),settings.mapping.keys.end()));
        const auto presses=fieldPresses();
        GamepadState pressed_pad=pad;
        pressed_pad.buttons=presses.pads.empty()?0u:presses.pads.front();
        const auto pressed=mapInput(settings.mapping,masked(pressed_pad),[keyboard,&presses](std::uint8_t key){return keyboard && key && presses.keys[key];});
        mapped.pressed=latch_.field(mapped.pressed,pressed.pressed);
        // What was held when the menu closed (the button that confirmed Resume) reaches the game only after its release.
        if(swallow_) {if(mapped.pressed)mapped.pressed=0;else swallow_=false;}
        return mapped;
    }
    // An online battle's menu (Resume, End online battle); ending it returns to the launcher, the other player told.
    void openOnlineMenu() {
        takePicture();
        if(runOnlineOverlay(window_,input_,picture_,online_keep_alive)!=OverlayResult::Resume)std::exit(launcher_exit_code);
        trigger_.swallow();swallow_=true;
    }
    // While an online game waits for the other player (no field is played, so padInput is not asked): the menu's
    // combination opens the online menu there too. Before, a player whose opponent had paused could do nothing until
    // they resumed (the user, 2026-11-12: pausing online froze the game and would not unpause).
    void menuWhileWaiting() {
        const auto players=assignPlayers(input_.gamepads());
        if(trigger_.update(players.one,window_.focused() && HostInput::keyDown(VK_ESCAPE),settings.overlay_start_select))openOnlineMenu();
    }
    // Once per field with "Player 2 controller" (asked before padInput): port 2's controller state, the second
    // gamepad's or, with one gamepad, the keyboard's (assignPlayers). The in-game menu and fast forward stay player 1's.
    PadInput pad2Input() {
        presses_=input_.takePressed();presses_taken_=true; // This field's presses, for both ports (fieldPresses).
        if(!window_.focused())return {};
        const auto players=assignPlayers(input_.gamepads());
        PadInput mapped;
        GamepadState pressed_pad=players.two;
        if(players.keyboard_two) {
            mapped=mapInput(settings.mapping,GamepadState{},&HostInput::keyDown);
            pressed_pad.buttons=0;
        } else {
            mapped=mapInput(settings.mapping,players.two,[](std::uint8_t){return false;});
            pressed_pad.buttons=presses_.pads.size()>1?presses_.pads[1]:0u;
        }
        const bool keys=players.keyboard_two;
        const auto pressed=mapInput(settings.mapping,pressed_pad,[&](std::uint8_t key){return keys && key && presses_.keys[key];});
        mapped.pressed=latch2_.field(mapped.pressed,pressed.pressed); // As port 1's (press_latch.h).
        return mapped;
    }
    // Each picture shown: counted for the frame rate display; a picture given here is kept for the
    // in-game menu's background (when there is no picture_source).
    void shown(const DisplayFrame* frame=nullptr) {
        if(frame && !picture_source)picture_=*frame;
        ++pictures_;
        const auto now=std::chrono::steady_clock::now();
        const double seconds=std::chrono::duration<double>(now-window_start_).count();
        if(seconds>=0.5) {
            // On the GPU the presents themselves over the last second, from its first to its last: the pictures handed
            // over come in bursts (at 120 fps a fight frame's four at once, a field after it), which made the number jump.
            // A whole number, updated every half second: with a tenth it changed at every update (119.8, 120.3, 118.9;
            // the user, 2026-12-14: "the fps counter still flickers").
            const auto presents=window_.presents();
            double rate=pictures_/seconds;
            if(presents.count) {
                const auto& before=presents_before_[0];
                const double span=std::chrono::duration<double>(presents.last-before.last).count();
                if(before.count && presents.count>before.count && span>0)rate=double(presents.count-before.count)/span;
                presents_before_[0]=presents_before_[1];presents_before_[1]=presents;
            }
            char text[48];std::snprintf(text,sizeof text,"%.0f fps%s",rate,fast_?"  >>":"");
            frame_rate_=settings.show_frame_rate || fast_?text:"";
            window_.setStatus(statusLine());
            pictures_=0;window_start_=now;
        }
    }
    // An online battle's line beside the frame rate (the connection, or a wait for the other player); `now`: shown at
    // once over the last picture, for a game that stands still meanwhile.
    // Keeps the window answering while the game stands still (the online session's end).
    void pumpWindow() {window_.pump();Sleep(10);}
    void onlineStatus(std::string text,bool now) {
        if(text==online_status_ && !now)return;
        online_status_=std::move(text);
        if(now)window_.showStatusNow(statusLine());else window_.setStatus(statusLine());
    }

private:
    std::string path_;ViewerWindow& window_;HostInput& input_;AudioMixer& mixer_;FramePacer* pacer_;
    OverlayTrigger trigger_;FastForward fast_switch_;bool fast_=false,swallow_=false;
    PressLatch latch_,latch2_;
    HostInput::Pressed presses_;bool presses_taken_=false;
    // The presses since the last field: taken by pad2Input when port 2 is asked (before padInput), else here.
    HostInput::Pressed fieldPresses() {
        if(!presses_taken_)presses_=input_.takePressed();
        presses_taken_=false;
        return presses_;
    }
    unsigned pause_test_field_=0,pause_test_ms_=0,fields_=0;std::string pause_test_picture_;
    std::string frame_rate_,online_status_;
    static constexpr unsigned record_key_code=0x77; // F8.
    bool record_held_=false;
    std::string notice_;std::chrono::steady_clock::time_point notice_until_{};
    std::string statusLine() const {
        std::string line;
        for(const auto* part:{&frame_rate_,&online_status_,&notice_}) {
            if(part->empty() || (part==&notice_ && std::chrono::steady_clock::now()>=notice_until_))continue;
            line+=(line.empty()?"":"   ")+*part;
        }
        return line;
    }
    void writeRecord() {
        const auto folder=std::filesystem::path(path_).parent_path();
        const auto record=flight_recorder.write(folder,"the player pressed F8.");
        if(record.empty())std::fprintf(stderr,"Flight record: could not be written to %s\n",FlightRecorder::pathText(folder).c_str());
        else std::fprintf(stderr,"Flight record: the last fields written to %s\n",FlightRecorder::pathText(record).c_str());
        notice_=record.empty()?"Record not saved":"Record saved";notice_until_=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        window_.setStatus(statusLine());
    }
    DisplayFrame picture_;unsigned pictures_=0;std::chrono::steady_clock::time_point window_start_=std::chrono::steady_clock::now();
    std::array<WindowPresenter::Presents,2> presents_before_{}; // The presents a second and half a second ago.

    void takePicture() {if(picture_source)picture_=picture_source();}
    void apply() {
        window_.setScaling(settings.integer_scaling?ViewerWindow::Scaling::Integer:ViewerWindow::Scaling::Stretch);
        window_.setLayout(settings.window_scale,settings.fullscreen);
        mixer_.master_percent=settings.master_volume;mixer_.music_percent=settings.music_volume;mixer_.speech_percent=settings.voice_volume;mixer_.extra_percent=settings.effects_volume;
        if(!settings.show_frame_rate && !fast_){frame_rate_.clear();window_.setStatus(statusLine());}
    }
    void setFast(bool on) {
        if(on==fast_)return;
        fast_=on;if(pacer_)pacer_->free_run=on;
        if(!on && !settings.show_frame_rate){frame_rate_.clear();window_.setStatus(statusLine());} // The fast forward mark goes at once.
    }
    // The fast forward button does not reach the game.
    GamepadState masked(GamepadState pad) const {
        if(settings.fast_forward_button<GamepadState::Count)pad.buttons&=~(1u<<settings.fast_forward_button);
        return pad;
    }
};
#endif
