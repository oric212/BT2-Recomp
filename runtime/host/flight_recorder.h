// The flight recorder (docs/plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md, R6): the last 20 seconds of a paced run,
// kept in memory, one entry per field: when it ended, how late it was at its deadline, how much game code it ran, what
// it was doing (a fight, a load, a film), the controllers' words the game read, what became of a 60 fps fight frame's
// in-between picture, and the pictures the presenter showed with the slowest one's GPU time. The drop log
// (host/drop_log.h) sums a whole run up; this shows the seconds before something went wrong, field by field.
// Written as a text file (record-<date>-<time>.txt in the user folder, the newest few kept) when a run crashes or
// stops itself (a lost graphics device, a stalled game thread: host/crash_handler.h) and when the player presses
// the record key; "Make a report" includes the newest (host/support_report.h).
// The game's thread adds the fields and is the only writer of the ring; the presenter's thread adds pictures through
// atomics. A crash on another thread reads the ring as it stands (the newest entry may be half written).
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

class FlightRecorder {
public:
    static constexpr std::size_t capacity=1200;  // 20 s of fields at 59.94 a second.
    static constexpr std::size_t kept_files=5;   // Older records are deleted when a new one is written.
    enum class What : std::uint8_t {Fight,Loading,Film,Other};
    enum class InBetween : std::uint8_t {None,Shown,NotReady,LeftOut,NotMade};
    struct Pad {
        bool present=false;          // Port 2 is empty unless a second controller or script plays it.
        std::uint16_t pressed=0;     // The pressed buttons' bits (services/devices/pad_input.h).
        std::array<std::uint8_t,4> sticks{0x80,0x80,0x80,0x80}; // RX, RY, LX, LY.
    };
    // What the game's thread knows of a field at its end.
    struct Field {
        std::uint64_t field=0;
        unsigned flip=0;
        double late_ms=0;        // Past its deadline by this much (0: on time).
        std::uint32_t calls=0;   // Game function calls in the field.
        What what=What::Other;
        bool free_run=false;     // Fast forward, fast loading or quick start: not held to the field rate.
        Pad one,two;
    };
    struct Entry {
        Field f;
        double at_ms=0;          // When the field ended, from the recorder's start.
        InBetween in_between=InBetween::None;
        std::uint16_t pictures=0;
        float slowest_gpu_ms=0;
    };

    // At each field's end, on the game's thread: the field, with the in-between outcome and the pictures since the
    // last field. `now` is given by tests.
    void field(const Field& f,std::chrono::steady_clock::time_point now=std::chrono::steady_clock::now()) {
        if(!started_) {start_=now;started_=true;}
        const std::uint64_t n=count_.load(std::memory_order_relaxed);
        Entry& e=ring_[n%capacity];
        e.f=f;
        e.at_ms=std::chrono::duration<double,std::milli>(now-start_).count();
        e.in_between=InBetween(pending_in_between_.exchange(std::uint8_t(InBetween::None),std::memory_order_relaxed));
        e.pictures=std::uint16_t(std::min<unsigned>(pending_pictures_.exchange(0,std::memory_order_relaxed),0xFFFF));
        e.slowest_gpu_ms=float(pending_gpu_us_.exchange(0,std::memory_order_relaxed))/1000.0f;
        count_.store(n+1,std::memory_order_release);
    }
    // A 60 fps fight frame's in-between picture, decided within the field.
    void inBetween(InBetween outcome) {pending_in_between_.store(std::uint8_t(outcome),std::memory_order_relaxed);}
    // A picture presented (the presenter's thread): its GPU time.
    void picture(double gpu_ms) {
        pending_pictures_.fetch_add(1,std::memory_order_relaxed);
        const auto us=std::uint32_t(std::clamp(gpu_ms,0.0,4.0e6)*1000.0);
        auto seen=pending_gpu_us_.load(std::memory_order_relaxed);
        while(us>seen && !pending_gpu_us_.compare_exchange_weak(seen,us,std::memory_order_relaxed)) {}
    }
    std::uint64_t fields() const {return count_.load(std::memory_order_acquire);}
    // The entries held, oldest first.
    std::vector<Entry> entries() const {
        const std::uint64_t n=count_.load(std::memory_order_acquire);
        const std::uint64_t held=std::min<std::uint64_t>(n,capacity);
        std::vector<Entry> out;out.reserve(std::size_t(held));
        for(std::uint64_t k=n-held;k<n;++k)out.push_back(ring_[k%capacity]);
        return out;
    }

    static const char* name(What w) {static constexpr const char* names[]{"fight","loading","film","other"};return names[std::size_t(w)];}
    static const char* name(InBetween b) {static constexpr const char* names[]{"-","shown","not-ready","left-out","not-made"};return names[std::size_t(b)];}
    static std::string padText(const Pad& p) {
        if(!p.present)return "-";
        char t[24];std::snprintf(t,sizeof t,"%04X:%02X%02X%02X%02X",p.pressed,p.sticks[0],p.sticks[1],p.sticks[2],p.sticks[3]);
        return t;
    }
    // The record as text: `why` (what made it be written) first, then the columns, then one line per field, oldest
    // first, with its time counted from the oldest field shown.
    std::string text(const std::string& why) const {
        const auto held=entries();
        std::string out="BT2 Recomp flight record: "+why+"\n";
        char line[200];
        if(held.empty())return out+"No field was recorded.\n";
        std::snprintf(line,sizeof line,"The last %zu fields (%.1f s), fields %llu to %llu.\n",held.size(),(held.back().at_ms-held.front().at_ms)/1000.0,
                      static_cast<unsigned long long>(held.front().f.field),static_cast<unsigned long long>(held.back().f.field));
        out+=line;
        out+="Columns: the field; display flips so far; ms from the first field here; ms late at its deadline (0: on time);"
             " game calls; what it was doing (fight, loading, film, other; +fast when run free); port 1 and port 2 as"
             " pressed buttons:sticks RX RY LX LY in hex (-: no controller); the 60 fps in-between picture (-: none due);"
             " pictures shown in the field and the slowest one's GPU ms.\n";
        out+="field flip ms late calls what port1 port2 in-between pictures gpu\n";
        const double origin=held.front().at_ms;
        for(const auto& e:held) {
            std::snprintf(line,sizeof line,"%llu %u %.1f %.1f %u %s%s %s %s %s %u %.1f\n",static_cast<unsigned long long>(e.f.field),e.f.flip,e.at_ms-origin,e.f.late_ms,
                          e.f.calls,name(e.f.what),e.f.free_run?"+fast":"",padText(e.f.one).c_str(),padText(e.f.two).c_str(),name(e.in_between),unsigned(e.pictures),double(e.slowest_gpu_ms));
            out+=line;
        }
        return out;
    }
    // Writes the record to `folder` as record-<date>-<time>.txt (older ones beyond the newest few deleted); returns
    // its path, or an empty one when it could not be written.
    std::filesystem::path write(const std::filesystem::path& folder,const std::string& why) const {
        namespace fs=std::filesystem;
        std::error_code error;
        fs::create_directories(folder,error);
        std::time_t now=std::time(nullptr);std::tm local{};
#ifdef _WIN32
        localtime_s(&local,&now);
#else
        localtime_r(&now,&local);
#endif
        char name[64];std::strftime(name,sizeof name,"record-%Y-%m-%d-%H%M%S.txt",&local);
        const fs::path path=folder/name;
        {
            std::ofstream out(path,std::ios::binary);
            out<<text(why);
            if(!out)return {};
        }
        std::vector<fs::path> old;
        for(fs::directory_iterator at(folder,error),end;!error && at!=end;at.increment(error))
            if(isRecord(at->path()))old.push_back(at->path());
        std::sort(old.begin(),old.end()); // The names hold the date and time.
        for(std::size_t n=0;n+kept_files<old.size();++n)fs::remove(old[n],error);
        return path;
    }
    static bool isRecord(const std::filesystem::path& path) {
        const auto name=path.filename().u8string();
        return name.starts_with(u8"record-") && path.extension()==".txt";
    }
    // A path as UTF-8 text, for the run's messages (any folder name).
    static std::string pathText(const std::filesystem::path& path) {const auto t=path.u8string();return std::string(t.begin(),t.end());}

private:
    std::array<Entry,capacity> ring_{};
    std::atomic<std::uint64_t> count_{0};
    std::atomic<std::uint8_t> pending_in_between_{std::uint8_t(InBetween::None)};
    std::atomic<std::uint32_t> pending_pictures_{0},pending_gpu_us_{0};
    std::chrono::steady_clock::time_point start_{};bool started_=false;
};

// The run's one recorder: the game's thread and the presenter feed it.
inline FlightRecorder flight_recorder;
