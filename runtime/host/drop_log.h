// Frame drops in a paced run (docs/plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md, D1). The run is held at the
// game's field rate by the frame pacer; a field that reaches its deadline late shows its picture late, which a
// display with a fixed refresh shows as a repeated picture. Each such field is kept with what it was doing (a
// fight, a load, a film or something else) and how much game code it ran; for 60 fps fights, what became of
// each fight frame's in-between picture; and how many pictures took the graphics card longer than a field. The
// runtime ends every paced run with summary() in its messages (user/last-run.log for a player).
// Fed from the game's thread (fields, in-between pictures) and the presenter's thread (pictures): guarded.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

class DropLog {
public:
    static constexpr double late_ms=1.0;               // Past its deadline by more: the field's picture can miss a refresh.
    static constexpr double field_ms=1001.0/60.0;      // A whole field (59.94 a second).
    static constexpr std::size_t worst_kept=10;
    enum class Context : std::uint8_t {Fight,Loading,Film,Other,Count};
    struct Field {
        std::uint64_t field=0;   // The field's number (as pad scripts count).
        unsigned flip=0;         // Display flips so far.
        double late_ms=0;        // How far past its deadline the field was when it waited (0: on time).
        std::uint64_t calls=0;   // Game function calls in the field.
        bool fight=false;        // A fight frame waited for its step within the last few fields.
        bool loading=false;      // The field read the disc, asked for a file or waited at a load.
        bool film=false;         // The video decoder decoded pictures in it.
    };
    // A 60 fps fight frame's in-between picture: shown; still being drawn at its deadline; ready but left out
    // because recent ones were not (the cadence stays at 30 until they keep up again); not made, because the two
    // frames' lists did not pair (a camera cut, lists too different: gs/gpu/in_between_frames.h). Each but the first
    // shows the frame's picture for two fields.
    enum class InBetween : std::uint8_t {Shown,NotReady,LeftOut,NotMade,Count};

    static Context context(const Field& f) {
        return f.film?Context::Film:f.loading?Context::Loading:f.fight?Context::Fight:Context::Other;
    }
    static const char* name(Context c) {
        static constexpr const char* names[]{"fight","loading","film","other"};
        return names[std::size_t(c)];
    }

    // A paced field (fields run free, as in fast forward, are not given).
    void field(const Field& f) {
        std::lock_guard hold(lock_);
        const auto c=std::size_t(context(f));
        ++fields_[c];last_field_=f.field;last_flip_=f.flip;
        if(f.late_ms<=late_ms)return;
        ++late_[c];
        if(f.late_ms>=field_ms)++whole_[c];
        worst_.push_back(f);
        std::sort(worst_.begin(),worst_.end(),[](const Field& a,const Field& b){return a.late_ms>b.late_ms;});
        if(worst_.size()>worst_kept)worst_.pop_back();
    }
    void inBetween(InBetween outcome) {std::lock_guard hold(lock_);++in_between_[std::size_t(outcome)];}
    // A picture presented: how long its GPU work took from when the presenter took it.
    void picture(double gpu_ms) {
        std::lock_guard hold(lock_);
        ++pictures_;
        if(gpu_ms>field_ms)++slow_pictures_;
        slowest_picture_ms_=std::max(slowest_picture_ms_,gpu_ms);
    }
    // The time between two pictures presented in a row, `before` and `now` their kinds (gpu_window_presenter.h), in a 60 fps
    // fight: a field each when even. The limits are those of tools/perf/latency_report.py --fights. Where the 60 fps
    // pictures begin or end, the rate changes between 30 and 60 and the gap lies between the two (21 to 29 ms at a fight's
    // start in replays): no picture is missing, so these are counted apart. Two frames' own pictures in a row ('M', at a
    // camera cut) are a gap like any other. `gpu_ms`: the graphics card's time for the picture that ended the gap.
    void gap(double ms,char before,char now,double gpu_ms) {
        const auto sixty=[](char k){return k=='B' || k=='E' || k=='C' || k=='M';};
        if(!sixty(before) && !sixty(now))return;
        std::lock_guard hold(lock_);
        if(!sixty(before) || !sixty(now)) {++rate_changes_;longest_change_ms_=std::max(longest_change_ms_,ms);return;}
        const double off=ms>field_ms?ms-field_ms:field_ms-ms;
        ++gaps_;
        if(off>2.0)++uneven_gaps_;
        if(ms>1.5*field_ms)++long_gaps_;
        longest_gap_ms_=std::max(longest_gap_ms_,ms);
        if(off<=2.0)return;
        worst_gaps_.push_back({ms,gpu_ms,last_field_,last_flip_,before,now});
        std::sort(worst_gaps_.begin(),worst_gaps_.end(),[](const Gap& a,const Gap& b){return a.ms>b.ms;});
        if(worst_gaps_.size()>worst_kept)worst_gaps_.pop_back();
    }
    std::uint64_t pacedFields() const {std::lock_guard hold(lock_);std::uint64_t n=0;for(const auto f:fields_)n+=f;return n;}
    std::uint64_t lateFields() const {std::lock_guard hold(lock_);std::uint64_t n=0;for(const auto f:late_)n+=f;return n;}

    // Plain lines for the run's messages: drops a minute by context, the 60 fps pictures, the slow pictures,
    // and the worst fields. Empty when nothing was paced.
    std::string summary() const {
        std::lock_guard hold(lock_);
        std::uint64_t fields=0,late=0,whole=0;
        for(std::size_t c=0;c<fields_.size();++c) {fields+=fields_[c];late+=late_[c];whole+=whole_[c];}
        if(!fields)return {};
        const double minutes=double(fields)*field_ms/60000.0;
        std::string text;char line[200];
        std::snprintf(line,sizeof line,"Frame drops: %llu of %llu paced fields late by over %.0f ms (%.1f a minute), %llu of them by a whole field or more",
                      static_cast<unsigned long long>(late),static_cast<unsigned long long>(fields),late_ms,minutes>0?double(late)/minutes:0.0,
                      static_cast<unsigned long long>(whole));
        text+=line;
        for(std::size_t c=0;c<fields_.size();++c) {
            if(!fields_[c])continue;
            std::snprintf(line,sizeof line,"%s %s %llu of %llu",c?";":":",name(Context(c)),static_cast<unsigned long long>(late_[c]),static_cast<unsigned long long>(fields_[c]));
            text+=line;
        }
        text+=".\n";
        const auto shown=in_between_[0],not_ready=in_between_[1],left_out=in_between_[2],not_made=in_between_[3];
        if(shown+not_ready+left_out+not_made) {
            std::snprintf(line,sizeof line,"Frame drops, 60 fps fights: %llu in-between pictures shown, %llu not ready in time, %llu ready but left out to keep a steady 30, %llu not made (the frames' lists did not pair).\n",
                          static_cast<unsigned long long>(shown),static_cast<unsigned long long>(not_ready),static_cast<unsigned long long>(left_out),static_cast<unsigned long long>(not_made));
            text+=line;
        }
        if(gaps_) {
            const double shown_minutes=double(gaps_)*field_ms/60000.0;
            std::snprintf(line,sizeof line,"Frame drops, 60 fps pictures on screen: %llu gaps, %llu more than 2 ms off a field (%.1f a minute), %llu longer than 1.5 fields, the longest %.1f ms.\n",
                          static_cast<unsigned long long>(gaps_),static_cast<unsigned long long>(uneven_gaps_),double(uneven_gaps_)/shown_minutes,
                          static_cast<unsigned long long>(long_gaps_),longest_gap_ms_);
            text+=line;
        }
        if(rate_changes_) {
            std::snprintf(line,sizeof line,"Frame drops, 60 fps pictures beginning or ending: %llu times, the longest gap there %.1f ms (between 30 and 60 fps, no picture missing).\n",
                          static_cast<unsigned long long>(rate_changes_),longest_change_ms_);
            text+=line;
        }
        for(const auto& g:worst_gaps_) {
            std::snprintf(line,sizeof line,"Frame drops, uneven gap: %.1f ms near field %llu (flip %u), %s then %s, the graphics card took %.1f ms.\n",
                          g.ms,static_cast<unsigned long long>(g.field),g.flip,pictureName(g.before),pictureName(g.now),g.gpu_ms);
            text+=line;
        }
        if(pictures_) {
            std::snprintf(line,sizeof line,"Frame drops, graphics card: %llu of %llu pictures took it longer than a field (the slowest %.1f ms).\n",
                          static_cast<unsigned long long>(slow_pictures_),static_cast<unsigned long long>(pictures_),slowest_picture_ms_);
            text+=line;
        }
        for(const auto& f:worst_) {
            std::snprintf(line,sizeof line,"Frame drops, worst: field %llu (flip %u, %s, %llu game calls) %.1f ms late.\n",
                          static_cast<unsigned long long>(f.field),f.flip,name(context(f)),static_cast<unsigned long long>(f.calls),f.late_ms);
            text+=line;
        }
        return text;
    }

private:
    struct Gap {double ms,gpu_ms;std::uint64_t field;unsigned flip;char before,now;};
    static const char* pictureName(char kind) {return kind=='M'?"a frame's own picture":kind=='C'?"a repeat at a cut":"an in-between picture";}
    mutable std::mutex lock_;
    std::array<std::uint64_t,std::size_t(Context::Count)> fields_{},late_{},whole_{};
    std::array<std::uint64_t,std::size_t(InBetween::Count)> in_between_{};
    std::uint64_t gaps_=0,uneven_gaps_=0,long_gaps_=0;double longest_gap_ms_=0;
    std::uint64_t rate_changes_=0;double longest_change_ms_=0;std::vector<Gap> worst_gaps_;
    std::uint64_t last_field_=0;unsigned last_flip_=0; // For where a gap was.
    std::uint64_t pictures_=0,slow_pictures_=0;double slowest_picture_ms_=0;
    std::vector<Field> worst_;
};

// The run's one log: the game's thread, the 60 fps path and the presenter feed it.
inline DropLog drop_log;
