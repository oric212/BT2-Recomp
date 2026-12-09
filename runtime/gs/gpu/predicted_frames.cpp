#include "gs/gpu/predicted_frames.h"
#include "host/drop_log.h"
#include "vu/vif1_blend.h"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
const auto field_time=std::chrono::duration_cast<PredictedFrames::Clock::duration>(std::chrono::duration<double>(1001.0/60000.0)); // An NTSC field.
}

PredictedFrames::PredictedFrames(GpuGsMirror& primary,unsigned super_sampling,bool hd_textures,bool in_between,float blend)
    :in_between(in_between),blend(blend),primary_(primary),
     thread_([](std::span<const std::uint8_t>,bool){throw std::logic_error("predicted frames: the thread takes tasks only");},
             []{GpuGsBackend::registerRenderThread(thread_index);}) {
    mirror_.attachShared(sink_,primary,super_sampling,thread_index);
    names_.count_drawn=false; // Only the main renderer's names keep the naming log.
    if(hd_textures)mirror_.shareHdTextures(primary,names_,false);
}

PredictedFrames::~PredictedFrames() {
    try {thread_.drain();} catch(...) {}
    std::cerr<<std::dec<<"Predicted fight frames: "<<predicted<<" predicted, "<<confirmed<<" as the game sent them, "<<differed<<" not ("
             <<differed_words<<" in the list's words, "<<differed_length<<" in its length, "<<differed_prologue<<" in the prologue, "
             <<differed_vif1<<" by VIF1 codes in between); "<<shown<<" shown, "<<late<<" not drawn in time, "<<busy<<" not started (the last still drawn); "
             <<(predicted?drawing_seconds*1000/predicted:0)<<" ms per picture drawn (the longest "<<slowest_seconds*1000<<" ms)";
    if(drawn_count_) {
        auto recent=drawn_after_;std::sort(recent.begin(),recent.begin()+drawn_count_);
        const auto ms=[&](std::size_t percent){return std::chrono::duration<double,std::milli>(recent[std::min(drawn_count_-1,drawn_count_*percent/100)]).count();};
        std::cerr<<"; the last "<<drawn_count_<<" drawn after their field's start: median "<<ms(50)<<" ms, 90% "<<ms(90)<<", 99% "<<ms(99);
    }
    if(in_between) {
        std::cerr<<"; in-between pictures: "<<in_between_shown<<" shown, "<<in_between_late<<" not drawn in time, "<<in_between_unpaired
                 <<" not drawn (lists unpaired), "<<camera_cuts<<" camera cuts";
        if(in_between_same+in_between_different)std::cerr<<"; blended all the way, "<<in_between_same<<" equal to the predicted picture, "<<in_between_different<<" not";
    }
    std::cerr<<std::endl;
}

void PredictedFrames::fail() {
    std::lock_guard hold(lock_);
    if(!failure_)failure_=std::current_exception();
    drawn_=true;
    done_.notify_all();
}

void PredictedFrames::check() {
    std::lock_guard hold(lock_);
    if(failure_) {auto failure=failure_;failure_=nullptr;std::rethrow_exception(failure);}
}

void PredictedFrames::send(const Input& input) {
    std::size_t from=0;
    for(const auto end:input.ends) {sink_.transfer(std::span<const std::uint8_t>(input.bytes.data()+from,end-from));from=end;}
}

void PredictedFrames::gsInput(std::span<const std::uint8_t> data,bool from_vif1) {
    if(skipping_ && from_vif1)return; // The predicted kick's output: drawn here already.
    skipping_=false;
    if(recording_on_) {recording_.add(data);return;}
    input_.add(data);
    if(input_.bytes.size()>=(1u<<20))handInput(); // Menus replay everything: hand it on in pieces.
}

void PredictedFrames::handInput() {
    if(input_.empty())return;
    thread_.pushTask([this,input=std::move(input_)] {
        {std::lock_guard hold(lock_);if(failure_)return;}
        try {send(input);} catch(...) {fail();}
    });
    input_=Input{};
}

void PredictedFrames::kickFieldEnded() {
    if(recording_on_)input_.addAll(recording_); // No kick came since the last: replayed after all.
    recording_.clear();recording_on_=true;
}

bool PredictedFrames::kicked(std::span<const std::uint32_t> words,unsigned vif1_codes) {
    skipping_=false;
    const bool recorded=recording_on_;
    recording_on_=false;
    bool same=false;
    if(pending_) {
        pending_=false;
        const bool vif1=vif1_codes!=codes_at_,prologue=!recorded || !(recording_==prologue_),length=words.size()!=words_.size();
        same=!vif1 && !prologue && !length && std::memcmp(words.data(),words_.data(),words.size()*4)==0;
        if(same)++confirmed;
        else {
            ++differed;
            if(vif1)++differed_vif1;else if(prologue)++differed_prologue;else if(length)++differed_length;else ++differed_words;
        }
    }
    if(same)skipping_=true; // The prologue and the list ran here already.
    if(in_between) {sent_.assign(words.begin(),words.end());sent_known_=true;} // The older list of the next in-between picture.
    else input_.addAll(recording_);
    std::swap(older_,newer_);older_known_=newer_known_;
    std::swap(newer_,recording_);newer_known_=recorded;
    recording_.clear();
    return same;
}

PredictedFrames::Clock::duration PredictedFrames::showAfter(Clock::duration after) {
    drawn_after_[drawn_next_++%drawn_after_.size()]=after;drawn_count_=std::min(drawn_count_+1,drawn_after_.size());
    auto recent=drawn_after_;std::sort(recent.begin(),recent.begin()+drawn_count_);
    return recent[std::min(drawn_count_-1,drawn_count_*99/100)]+std::chrono::milliseconds(1);
}

bool PredictedFrames::start(std::vector<std::uint32_t>& words,const Vif1& vif1,unsigned slot,const Registers& display,unsigned crt_mode,unsigned field,
                            unsigned vif1_codes,Clock::time_point field_start,Clock::duration limit) {
    if(!older_known_)return false;
    handInput();
    check();
    {
        // The game's thread never waits for a prediction: one still being drawn (a heavy frame) leaves this frame to the
        // caller's usual picture (waiting up to 3 ms halved those and made the game's late fields half as many again,
        // 2026-12-09). The task is then done with words_, prologue_, the lists and the VIF1 copies.
        std::lock_guard hold(lock_);
        if(!drawn_) {++busy;return false;}
    }
    {std::lock_guard hold(lock_);drawn_=false;}
    words_.swap(words);
    prologue_=older_;
    if(!vif1_)vif1_=std::make_unique<Vif1>(vif1);else *vif1_=vif1;
    vif1_->vu.hash_kicks=false; // The game's output alone is hashed.
    if(in_between) {
        older_list_.swap(sent_);older_list_known_=sent_known_;sent_known_=false;
        if(!vif1_blended_)vif1_blended_=std::make_unique<Vif1>(vif1);else *vif1_blended_=vif1;
        vif1_blended_->vu.hash_kicks=false;
    }
    codes_at_=vif1_codes;pending_=true;++predicted;
    thread_.pushTask([this,slot,display,crt_mode,field,field_start,limit] {
        try {
            const auto begin=Clock::now();
            DisplayFrame kept_in_between;
            const bool in_between_shown_now=in_between && older_list_known_
                && drawInBetween(slot,display,crt_mode,field,field_start,limit,keep_pictures?&kept_in_between:nullptr);
            mirror_.takeState(primary_,slot);
            send(prologue_);
            const Vu1::Kick to_gs=[this](std::span<const std::uint8_t> data){sink_.transfer(data);};
            vif1_->run(words_,to_gs,to_gs);
            mirror_.submit();
            const auto [width,height]=mirror_.vsync(display,crt_mode,field);
            const auto drawn=Clock::now();
            const auto after=drawn-field_start;
            if(!in_between) {
                if(!width)++late; // Nothing displayed: not shown.
                else if(after>limit)++late;
                else if(primary_.presentPictureAt(mirror_,field_start+std::max(after,showAfter(after))))++shown;
            } else {
                // A field after the in-between picture as presented; without one, a field after where it would have been. A
                // late one still goes out, as soon as drawn: a picture a few ms late is not seen, one left out holds the last
                // for two fields (a visible hitch about once a second, the user's look, 2026-12-09). The next frame's
                // pictures cannot come first: they are drawn on this thread after it.
                if(!width || after>limit+2*field_time)++late;
                else if(in_between_shown_now?primary_.presentPictureOf(mirror_,field_time)
                                            :primary_.presentPictureAt(mirror_,std::max(drawn,field_start+field_time+last_offset_)))++shown;
            }
            DisplayFrame kept;
            if(keep_pictures)kept=mirror_.readback();
            if(kept_in_between.width)++(kept_in_between.bgra==kept.bgra && kept_in_between.width==kept.width?in_between_same:in_between_different);
            const double took=std::chrono::duration<double>(drawn-begin).count();
            std::lock_guard hold(lock_);
            drawing_seconds+=took;slowest_seconds=std::max(slowest_seconds,took);
            kept_=std::move(kept);drawn_=true;
            done_.notify_all();
        } catch(...) {fail();}
    });
    return true;
}

bool PredictedFrames::drawInBetween(unsigned slot,const Registers& display,unsigned crt_mode,unsigned field,Clock::time_point field_start,
                                    Clock::duration limit,DisplayFrame* kept) {
    // Paired as the in-between renderer pairs a fight frame's list with the one before (gs/gpu/in_between_frames.cpp).
    const auto older=walkVif1(older_list_),newer=walkVif1(words_);
    const auto pairing=older && newer?pairVif1(*older,*newer):std::nullopt;
    if(!pairing) {++in_between_unpaired;drop_log.inBetween(DropLog::InBetween::NotMade);return false;}
    if(cameraTurn(*pairing,older_list_,words_)<vif1_camera_cut) {++camera_cuts;drop_log.inBetween(DropLog::InBetween::NotMade);return false;}
    blendVif1(blended_,*pairing,older_list_,words_,blend);
    mirror_.takeState(primary_,slot);
    send(prologue_);
    const Vu1::Kick to_gs=[this](std::span<const std::uint8_t> data){sink_.transfer(data);};
    vif1_blended_->run(blended_,to_gs,to_gs);
    mirror_.submit();
    const auto [width,height]=mirror_.vsync(display,crt_mode,field);
    const auto after=Clock::now()-field_start;
    // Late, it still goes out as soon as drawn (as the predicted picture after it), unless the predicted one's time has passed.
    if(!width || after>limit+field_time) {++in_between_late;drop_log.inBetween(DropLog::InBetween::NotReady);return false;}
    const auto at=field_start+std::max(after,showAfter(after));
    last_offset_=at-field_start;
    if(kept)*kept=mirror_.readback();
    if(!primary_.presentPictureAt(mirror_,at))return false;
    ++in_between_shown;drop_log.inBetween(DropLog::InBetween::Shown);
    return true;
}

DisplayFrame PredictedFrames::takePicture() {
    std::unique_lock hold(lock_);
    done_.wait(hold,[this]{return drawn_;});
    if(failure_) {auto failure=failure_;failure_=nullptr;std::rethrow_exception(failure);}
    return std::move(kept_);
}
