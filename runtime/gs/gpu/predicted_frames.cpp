#include "gs/gpu/predicted_frames.h"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>

PredictedFrames::PredictedFrames(GpuGsMirror& primary,unsigned super_sampling,bool hd_textures)
    :primary_(primary),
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
             <<differed_vif1<<" by VIF1 codes in between); "<<shown<<" shown, "<<late<<" not drawn in time; "
             <<(predicted?drawing_seconds*1000/predicted:0)<<" ms per picture drawn (the longest "<<slowest_seconds*1000<<" ms)";
    if(drawn_count_) {
        auto recent=drawn_after_;std::sort(recent.begin(),recent.begin()+drawn_count_);
        const auto ms=[&](std::size_t percent){return std::chrono::duration<double,std::milli>(recent[std::min(drawn_count_-1,drawn_count_*percent/100)]).count();};
        std::cerr<<"; the last "<<drawn_count_<<" drawn after their field's start: median "<<ms(50)<<" ms, 90% "<<ms(90)<<", 99% "<<ms(99);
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
    thread_.drain(); // The last prediction is done with words_, prologue_ and vif1_.
    check();
    {std::lock_guard hold(lock_);drawn_=false;}
    words_.swap(words);
    prologue_=older_;
    if(!vif1_)vif1_=std::make_unique<Vif1>(vif1);else *vif1_=vif1;
    vif1_->vu.hash_kicks=false; // The game's output alone is hashed.
    codes_at_=vif1_codes;pending_=true;++predicted;
    thread_.pushTask([this,slot,display,crt_mode,field,field_start,limit] {
        try {
            const auto begin=Clock::now();
            mirror_.takeState(primary_,slot);
            send(prologue_);
            const Vu1::Kick to_gs=[this](std::span<const std::uint8_t> data){sink_.transfer(data);};
            vif1_->run(words_,to_gs,to_gs);
            mirror_.submit();
            const auto [width,height]=mirror_.vsync(display,crt_mode,field);
            const auto drawn=Clock::now();
            const auto after=drawn-field_start;
            if(!width)++late; // Nothing displayed: not shown.
            else if(after>limit)++late;
            else if(primary_.presentPictureAt(mirror_,field_start+std::max(after,showAfter(after))))++shown;
            DisplayFrame kept;
            if(keep_pictures)kept=mirror_.readback();
            const double took=std::chrono::duration<double>(drawn-begin).count();
            std::lock_guard hold(lock_);
            drawing_seconds+=took;slowest_seconds=std::max(slowest_seconds,took);
            kept_=std::move(kept);drawn_=true;
            done_.notify_all();
        } catch(...) {fail();}
    });
    return true;
}

DisplayFrame PredictedFrames::takePicture() {
    std::unique_lock hold(lock_);
    done_.wait(hold,[this]{return drawn_;});
    if(failure_) {auto failure=failure_;failure_=nullptr;std::rethrow_exception(failure);}
    return std::move(kept_);
}
