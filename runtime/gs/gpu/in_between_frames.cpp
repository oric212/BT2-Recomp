#include "gs/gpu/in_between_frames.h"
#include "gs/gpu/same_output.h"
#include "host/sample_profiler.h"
#include "host/thread_priority.h"
#include "host/thread_time.h"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

InBetweenFrames::InBetweenFrames(GpuGsMirror& primary,const Vif1& vif1,unsigned super_sampling,bool hd_textures,bool replay_only)
    :replay_only(replay_only),main_hold_(std::make_shared<MainHold>(primary)),primary_(primary),
     thread_([](std::span<const std::uint8_t>,bool){throw std::logic_error("60 fps battles: the thread takes tasks only");},
             []{GpuGsBackend::registerRenderThread(1);giveWayToTheGameIfSharing();SampleProfiler::sampleThisThreadIfNamed("in-between");}) {
    mirror_.attachShared(sink_,primary,super_sampling);
    names_.count_drawn=false; // Only the main renderer's names keep the naming log.
    // The renderer's GS thread names its textures; replays draw each frame after its flip.
    if(hd_textures)mirror_.shareHdTextures(primary,names_,replay_only);
    recording_.start=std::make_unique<Vif1>(vif1);
    if(const char* dump=std::getenv("BT2_IN_BETWEEN_GIF_DUMP")) {
        unsigned from=0,count=0;int used=0;
        if(std::sscanf(dump,"%u:%u:%n",&from,&count,&used)!=2 || !used)throw std::runtime_error("BT2_IN_BETWEEN_GIF_DUMP: expected <first flip>:<flips>:<file>");
        gif_dump_.open(dump+used,std::ios::binary);
        if(!gif_dump_)throw std::runtime_error("BT2_IN_BETWEEN_GIF_DUMP: cannot write the file");
        gif_dump_from_=from;gif_dump_to_=from+count;
    }
    if(const char* peek=std::getenv("BT2_IN_BETWEEN_GS_PEEK")) {
        const std::string text(peek);
        const auto a=text.find(':'),b=a==std::string::npos?a:text.find(':',a+1);
        if(b==std::string::npos)throw std::runtime_error("BT2_IN_BETWEEN_GS_PEEK: expected <flip>:<transfer>[,...]:<path prefix>");
        peek_flip_=unsigned(std::strtoul(text.c_str(),nullptr,10));
        for(std::size_t at=a+1;at<b;) {peek_transfers_.push_back(unsigned(std::strtoul(text.c_str()+at,nullptr,10)));at=text.find(',',at);if(at==std::string::npos || at>b)break;++at;}
        peek_prefix_=text.substr(b+1);
    }
}

void InBetweenFrames::peek() {
    if(stream_flip_!=peek_flip_ || std::find(peek_transfers_.begin(),peek_transfers_.end(),stream_transfers_)==peek_transfers_.end())return;
    const auto words=mirror_.readVram();
    std::ofstream(peek_prefix_+"-"+std::to_string(stream_flip_)+"-"+std::to_string(stream_transfers_)+".gsmem",std::ios::binary)
        .write(reinterpret_cast<const char*>(words.data()),std::streamsize(words.size()*4));
}

const char* InBetweenFrames::unpairedName(Unpaired why) {
    switch(why) {
    case Unpaired::NotStreamed:return "older frame not drawn as it came";
    case Unpaired::Unwalkable:return "list not walked";
    case Unpaired::TooManyEdits:return "lists too different";
    case Unpaired::CameraCut:return "camera cut";
    case Unpaired::Transfers:return "transfer counts differ";
    case Unpaired::NoPicture:return "no picture";
    default:return "none";
    }
}

// BT2_UNPAIRED_LOG=<path>: each fight frame without an in-between picture: its flip and why.
void InBetweenFrames::logUnpaired(unsigned flip,Unpaired why,const Vif1Refusals* bones) {
    static std::ofstream log=[] {const char* p=std::getenv("BT2_UNPAIRED_LOG");return p?std::ofstream(p):std::ofstream();}();
    if(!log.is_open())return;
    if(bones)log<<flip<<",bones left,"<<bones->bones_turned<<','<<bones->bones_moved<<','<<bones->bones_unpaired<<','<<bones->bones<<','<<bones->fighters_held<<'\n'<<std::flush;
    else log<<flip<<','<<unpairedName(why)<<'\n'<<std::flush;
}

// The same log: each in-between picture drawn with some of the pieces' bones left at the newer pose (flip, "bones
// left", turned, moved, without one in the older frame, the bones in changed pairs, fighters held whole at the newer
// pose).
void InBetweenFrames::logBonesLeft(unsigned flip,const Vif1Refusals& b) {
    logUnpaired(flip,Unpaired::None,&b);
}

// BT2_SAME_OUTPUT_LOG=<path>: for each pair of fight frames, how much of the newer frame's GS output is the older one's
// (gs/gpu/same_output.h): flip, transfers, unchanged transfers, bytes, unchanged bytes, IMAGE bytes, unchanged IMAGE bytes, the changed share of
// the screen box. A measurement for cheaper in-between pictures; off, it costs nothing.
void InBetweenFrames::logSameOutput(unsigned flip,const Frame& older,const Frame& newer) {
    static std::ofstream log=[] {const char* p=std::getenv("BT2_SAME_OUTPUT_LOG");return p?std::ofstream(p):std::ofstream();}();
    if(!log.is_open() || !older.fight || !newer.fight)return;
    const auto transfers=[](const Frame& f) {
        std::vector<std::span<const std::uint8_t>> out;
        for(std::size_t n=0;n<f.used;++n)f.events[n].eachOutput([&](std::span<const std::uint8_t> data){out.push_back(data);});
        return out;
    };
    const auto same=compareOutput(transfers(older),transfers(newer));
    log<<flip<<','<<same.transfers<<','<<same.same_transfers<<','<<same.bytes<<','<<same.same_bytes<<','<<same.image_bytes<<','<<same.same_image_bytes<<','<<same.changed_area<<'\n'<<std::flush;
}

// BT2_LIST_DUMP=<folder> with BT2_LIST_DUMP_FLIPS=<flip>,<flip>,...: the lists of those fight frames, blended or not,
// each VIF1 transfer k as <flip>-<k>-older.bin and <flip>-<k>-newer.bin (the words as sent), for offline study
// (tools/graphics/vif1_pieces.py, docs/plans/graphics/PER_PIECE_BLEND_PLAN.md).
void InBetweenFrames::dumpListedFlip(unsigned flip,const Frame& newer) {
    static const char* folder=std::getenv("BT2_LIST_DUMP");
    static const std::vector<unsigned> flips=[] {
        std::vector<unsigned> out;const char* text=std::getenv("BT2_LIST_DUMP_FLIPS");
        for(const char* p=text;p && *p;) {char* end=nullptr;out.push_back(unsigned(std::strtoul(p,&end,10)));p=*end?end+1:end;}
        return out;
    }();
    if(!folder || std::find(flips.begin(),flips.end(),flip)==flips.end())return;
    for(std::size_t n=0,k=0;n<newer.used && k<stream_.older.size();++n) {
        if(!newer.events[n].vif1)continue;
        for(const auto& [name,e]:{std::pair<const char*,const Event*>{"older",stream_.older[k]},{"newer",&newer.events[n]}}) {
            std::ofstream out(std::string(folder)+"/"+std::to_string(flip)+"-"+std::to_string(k)+"-"+name+".bin",std::ios::binary);
            out.write(reinterpret_cast<const char*>(e->words.data()),std::streamsize(e->words.size()*4));
        }
        ++k;
    }
}

InBetweenFrames::~InBetweenFrames() {
    try {thread_.drain();} catch(...) {} // A queued frame uses this.
    std::cerr<<std::dec<<"60 fps battles: "<<drawn<<" in-between pictures drawn, "<<shown<<" shown; "<<unpaired<<" fight frames unpaired, "
        <<not_fights<<" other frames, "<<camera_cuts<<" camera cuts, "<<blended_words<<" words blended, "<<refused_pairs<<" changed unpack pairs left as the newer frame's; "<<late<<" not ready in time (skipped); the game waited "<<waited_seconds*1000<<" ms for them (over 2 ms at "<<paced_waits<<" flips; "<<pace_.rests<<" heavy stretches rested); "
        <<(drawn?drawing_seconds*1000/drawn:0)<<" ms per in-between picture drawn (the longest "<<slowest_seconds*1000<<" ms)";
    if(unpaired) {
        std::cerr<<"; fight frames unpaired by reason:";
        for(std::size_t n=1;n<unpaired_by.size();++n)if(unpaired_by[n])std::cerr<<' '<<unpairedName(Unpaired(n))<<' '<<unpaired_by[n];
    }
    std::cerr<<"; lists blended by changed pairs refused (percent of pairs: count):";
    for(std::size_t n=0;n<refused_share.size();++n)if(refused_share[n])std::cerr<<' '<<n<<(n+1==refused_share.size()?"+":"")<<':'<<refused_share[n];
    for(const auto& [name,by]:{std::pair<const char*,const Vif1Refusals&>{"lists blended",refusals}})
        std::cerr<<"; refused pairs in "<<name<<": "<<by.no_transform<<" without a transform, "<<by.older_not_rigid<<" none in the older frame, "
            <<by.turned<<" turned too far, "<<by.moved<<" moved too far";
    std::cerr<<"; the pieces' bones left at the newer pose: "<<refusals.bones_turned<<" turned too far, "<<refusals.bones_moved<<" moved too far, "
        <<refusals.bones_unpaired<<" without one in the older frame, of "<<refusals.bones<<" in changed pairs, in "<<frames_with_bones_left<<" in-between pictures; fighters held whole at the newer pose for it: "<<refusals.fighters_held;
    if(early_shown+early_late+early_unpaired)std::cerr<<"; early (at their list's field's end): "<<early_shown<<" shown, "<<early_late<<" too late, "<<early_unpaired<<" unpaired";
    if(names_.shared_hits+names_.shared_misses)std::cerr<<"; texture hashes taken from the main renderer's: "<<names_.shared_hits<<" of "<<names_.shared_hits+names_.shared_misses;
    if(drawn) {
        const double per=1000.0/drawn;
        std::cerr<<"; per picture drawn: state taken "<<split.take*per<<" ms, lists paired and blended "<<split.blend*per
            <<", VIF1/VU1 run and handed on "<<split.run*per<<", the rest handed on and waits for the GS thread "<<split.finish*per
            <<" (the thread's processor time "<<split.processor*per<<" ms)";
    }
    if(started_) {
        const auto gs=mirror_.renderThreadTotals();
        std::cerr<<"; its GS thread per frame: "<<gs.busy*1000/double(started_)<<" ms working, "<<gs.processor*1000/double(started_)<<" ms of processor time";
    }
    std::cerr<<std::endl;
}

void InBetweenFrames::run() {
    Job job;
    {std::lock_guard<std::mutex> hold(lock_);job=std::move(jobs_.front());jobs_.pop_front();}
    bool ready=false;std::exception_ptr failure;
    try {ready=draw(std::move(job.frame),job);}
    catch(...) {failure=std::current_exception();}
    {
        std::lock_guard<std::mutex> hold(lock_);ready_=ready;if(ready)ready_at_=std::chrono::steady_clock::now();if(failure && !failure_)failure_=failure;++finished_;
        held_[job.id%held_.size()]=Held{job.id,ready && !failure,picture_};
    }
    done_.notify_all();
}

bool InBetweenFrames::readyFor(std::uint64_t job) {
    std::lock_guard<std::mutex> hold(lock_);
    const auto& h=held_[job%held_.size()];return h.job==job && h.ready && !failure_;
}

std::pair<unsigned,unsigned> InBetweenFrames::pictureSizeFor(std::uint64_t job) {
    std::lock_guard<std::mutex> hold(lock_);
    const auto& h=held_[job%held_.size()];return h.job==job?h.size:std::pair<unsigned,unsigned>{0,0};
}

bool InBetweenFrames::wait() {
    // Also what is drawn as it comes, when no frame is pending.
    const auto begin=std::chrono::steady_clock::now();
    thread_.drain();
    waited_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count();
    std::lock_guard<std::mutex> hold(lock_);
    if(failure_) {auto failure=failure_;failure_=nullptr;std::rethrow_exception(failure);}
    return ready_;
}

void InBetweenFrames::keepPace(bool paced) {
    const auto begin=std::chrono::steady_clock::now();
    std::unique_lock<std::mutex> hold(lock_);
    done_.wait(hold,[this]{return finished_+1>=started_ || failure_;});
    if(failure_) {auto failure=failure_;failure_=nullptr;std::rethrow_exception(failure);}
    const double waited=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count();
    waited_seconds+=waited;
    const bool long_wait=waited>0.002;
    paced_waits+=long_wait;
    pace_.flip(paced && long_wait,paced);
    if(pace_.tooSlow())
        throw std::runtime_error("the processor does not keep up with the in-between pictures (they rested at "+std::to_string(pace_.restedRecently())
                                 +" of the last "+std::to_string(InBetweenPace::window)+" flips, the game waiting for them); turned off to keep the game's pace");
}

bool InBetweenFrames::busy() {
    std::lock_guard<std::mutex> hold(lock_);
    return finished_<started_;
}

bool InBetweenFrames::keepsUp(bool late) {
    recent_=(recent_<<1)|(late?0u:1u);
    return std::popcount(recent_)>=29;
}

bool InBetweenFrames::ready() {
    std::lock_guard<std::mutex> hold(lock_);
    return finished_==started_ && !failure_ && ready_;
}

void InBetweenFrames::start(bool fight,const Vif1& vif1,const std::array<std::uint64_t,15>& privileged,unsigned crt_mode,unsigned field,unsigned next_slot) {
    {
        // Done at the flip already (wait or keepPace); kept for callers that start without it.
        std::unique_lock<std::mutex> hold(lock_);
        done_.wait(hold,[this]{return finished_+1>=started_ || failure_;});
    }
    // The recording becomes the job's frame; a frame the thread is done with records the next one.
    Frame finished=std::move(recording_);
    finished.fight=fight;
    {
        std::lock_guard<std::mutex> hold(lock_);
        if(free_.empty())recording_=Frame{};
        else {recording_=std::move(free_.back());free_.pop_back();}
    }
    recording_.used=0;recording_.handed=0;recording_.fight=false;recording_.streamed=false;recording_.early=false;
    recording_.start=std::make_unique<Vif1>(vif1);recording_.slot=next_slot;
    previous_fight_=fight && !replay_only && !pace_.resting(); // The next frame is drawn as it comes (not while resting: keepPace).
    {
        std::lock_guard<std::mutex> hold(lock_);
        jobs_.push_back(Job{std::move(finished),privileged,crt_mode,field,started_});
        ready_=false;++started_;
    }
    thread_.pushTask([this]{run();});
}

InBetweenFrames::Event& InBetweenFrames::Frame::next(bool vif1) {
    if(used==events.size())events.emplace_back();
    auto& e=events[used++];
    e.vif1=vif1;e.words.clear();e.output.clear();e.ends.clear();e.walked=false;
    return e;
}

std::span<const std::uint32_t> InBetweenFrames::takeVif1Transfer(std::vector<std::uint32_t>& words) {
    // The event's words are not written again until its frame is recycled (events lie in a deque: they stay put).
    auto& e=recording_.next(true);
    e.words.swap(words);
    if(previous_fight_) {
        if(before_main_ && !recording_.streamed)
            main_hold_->begin(*before_main_+Clock::duration(early_moment_now_.load())+std::chrono::microseconds(16683)); // A field after the in-between picture.
        before_main_.reset();
        hand();
    }
    return e.words;
}

void InBetweenFrames::MainHold::begin(Clock::time_point due) {
    std::lock_guard<std::mutex> guard(lock);
    // What it recently took from its start to its scanout's submission, and half a field for the card.
    const auto usual=takes.count()?takes.now():std::chrono::duration_cast<Clock::duration>(std::chrono::milliseconds(12));
    const auto until=due-usual-std::chrono::milliseconds(8);
    if(until<=Clock::now())return;
    hold=main.hold(until);opened=until;measured=false;
}

void InBetweenFrames::MainHold::open() {
    std::shared_ptr<GsRenderThread::Hold> held;
    {
        std::lock_guard<std::mutex> guard(lock);
        if(!hold)return;
        held=std::move(hold);hold.reset();
        opened=std::min(opened,Clock::now());
    }
    main.openHold(*held);
}

void InBetweenFrames::MainHold::drawn() {
    std::lock_guard<std::mutex> guard(lock);
    if(measured)return;
    measured=true;
    takes.note(std::max(Clock::now()-opened,Clock::duration::zero()));
}

void InBetweenFrames::gsInput(std::span<const std::uint8_t> data,bool from_vif1) {
    auto& f=recording_;
    const bool own=from_vif1 && f.used && f.events[f.used-1].vif1;
    auto& e=own?f.events[f.used-1]:f.next(false);
    e.output.insert(e.output.end(),data.begin(),data.end());e.ends.push_back(e.output.size());
}

void InBetweenFrames::hand() {
    auto& f=recording_;
    std::vector<const Event*> events;
    for(std::size_t n=f.handed;n<f.used;++n)events.push_back(&f.events[n]);
    if(events.empty())return;
    const bool first=!f.streamed;
    if(first)f.answer=std::make_shared<EarlyAnswer>();
    f.streamed=true;f.handed=f.used;
    // Its failure is the frame's (wait rethrows it); nothing is drawn after one.
    thread_.pushTask([this,events=std::move(events),first,start=f.start.get(),slot=f.slot,answer=f.answer] {
        bool failed;
        {std::lock_guard<std::mutex> hold(lock_);failed=failure_!=nullptr;}
        if(!failed)try {drawEvents(events,first,start,slot,answer);}
        catch(...) {std::lock_guard<std::mutex> hold(lock_);if(!failure_)failure_=std::current_exception();failed=true;}
        if(failed)main_hold_->open();
    });
}

bool InBetweenFrames::finishEarly(const std::array<std::uint64_t,15>& display,unsigned crt_mode,unsigned field,Clock::time_point field_end,
                                  Clock::duration limit,std::function<void(bool shown,Clock::time_point at,Clock::time_point planned)> then) {
    if(!recording_.streamed || recording_.early)return false;
    hand(); // What came after the list in this field.
    recording_.early=true;
    const auto answer=recording_.answer;
    answer->asked(std::move(then),field_end+Clock::duration(early_moment_now_.load()));
    thread_.pushTask([this,display,crt_mode,field,field_end,limit,answer] {
        {std::unique_lock<std::mutex> hold(lock_);if(failure_) {hold.unlock();main_hold_->open();return;}}
        try {
            early_drawn_=true;
            const auto task_begin=Clock::now();
            mirror_.submit();
            const auto submitted=Clock::now();
            bool shown_now=false;Clock::time_point at=field_end,planned=field_end;
            if(!pairedToEnd())++early_unpaired;
            else {
                picture_=mirror_.vsync(display,crt_mode,field);
                const auto after=Clock::now()-field_end;
                // BT2_EARLY_TIMES_LOG=<file>: each early in-between picture's times in ms after its field's end (the task's
                // start, its submit, the scanout done, the usual moment before it), the frame's streamed parts in ms, and the field's end
                // when the list began to stream (steady clock, us), and its GS thread's time since the last one (ms).
                static std::ofstream times=[] {const char* p=std::getenv("BT2_EARLY_TIMES_LOG");std::ofstream f;if(p) {f.open(p);f<<"field,task,submitted,scanned,usual,take,blend,run,finish,streamed,pairing,aligned,edits,field_end_us,list_us,gs_busy,gs_processor,gs_paused,processor,sent_kb\n";}return f;}();
                if(times.is_open()) {
                    const auto ms=[&](Clock::time_point t){return std::chrono::duration<double,std::milli>(t-field_end).count();};
                    const auto& s=stream_.split;
                    times<<field<<','<<ms(task_begin)<<','<<ms(submitted)<<','<<std::chrono::duration<double,std::milli>(after).count()<<','
                         <<std::chrono::duration<double,std::milli>(early_moment_.now()).count()<<','<<s.take*1e3<<','<<s.blend*1e3<<','<<s.run*1e3<<','
                         <<s.finish*1e3<<','<<stream_.seconds*1e3<<','<<stream_.pairing*1e3<<','<<stream_.aligned<<','<<stream_.edits<<','
                         <<std::chrono::duration_cast<std::chrono::microseconds>(field_end.time_since_epoch()).count()<<','
                         <<std::chrono::duration_cast<std::chrono::microseconds>(stream_.began.time_since_epoch()).count()<<',';
                    // The renderer's GS thread since the last early picture: working (wall), its processor time, standing still.
                    static GsRenderThread::Totals last;
                    const auto gs=mirror_.renderThreadTotals();
                    times<<(gs.busy-last.busy)*1e3<<','<<(gs.processor-last.processor)*1e3<<','<<(gs.paused-last.paused)*1e3<<','
                         <<s.processor*1e3<<','<<stream_.sent/1024<<'\n';
                    last=gs;
                }
                if(!picture_.first || after>limit)++early_late;
                else {
                    planned=field_end+early_moment_.note(after);
                    at=std::max(planned,field_end+after);
                    early_moment_now_=early_moment_.now().count();
                    shown_now=primary_.presentPictureAt(mirror_,at,'E',[held=main_hold_]{held->open();});
                    if(shown_now)++early_shown;
                }
            }
            if(!shown_now) {main_hold_->open();at=planned=field_end+early_moment_.now();}
            answer->give(shown_now,at,planned);
        } catch(...) {
            main_hold_->open();
            std::lock_guard<std::mutex> hold(lock_);if(!failure_)failure_=std::current_exception();}
    });
    return true;
}

void InBetweenFrames::send(std::span<const std::uint8_t> data) {
    if(data.empty())return;
    if(gif_dump_.is_open()) {
        const auto size=std::uint32_t(data.size());
        gif_dump_frame_.push_back('T');
        gif_dump_frame_.insert(gif_dump_frame_.end(),reinterpret_cast<const char*>(&size),reinterpret_cast<const char*>(&size)+4);
        gif_dump_frame_.insert(gif_dump_frame_.end(),reinterpret_cast<const char*>(data.data()),reinterpret_cast<const char*>(data.data())+data.size());
    }
    if(!peek_transfers_.empty())peek();
    ++stream_transfers_;
    stream_.sent+=data.size();
    sink_.transfer(data);
}

// On the thread: the newer frame's input with its lists blended against the older frame's, run on a copy of
// VIF1/VU1 as the frame started and drawn over the main renderer's GS state as it started. The VIF1 transfers
// pair in order and each pair must pair code for code; no in-between picture across a camera cut
// (vu/vif1_blend.h). Once a pair fails the rest runs as it is (that picture is not shown).
void InBetweenFrames::drawEvents(const std::vector<const Event*>& events,bool first,const Vif1* start,unsigned slot,const std::shared_ptr<EarlyAnswer>& answer) {
    using Clock=std::chrono::steady_clock;
    const auto since=[](Clock::time_point from){return std::chrono::duration<double>(Clock::now()-from).count();};
    const auto begin=Clock::now();
    const double begin_processor=threadProcessorSeconds();
    if(first) {
        stream_=Stream{};stream_.answer=answer;stream_.began=begin;early_drawn_=false;
        stream_flip_=last_field_+1;stream_transfers_=0;
        for(std::size_t n=0;n<previous_.used;++n)if(previous_.events[n].vif1)stream_.older.push_back(&previous_.events[n]);
        stream_.vif1.emplace(*start);stream_.vif1->vu.hash_kicks=false; // The game's output alone is hashed.
        mirror_.takeState(primary_,slot);
        stream_.split.take+=since(begin);
    }
    const Vu1::Kick to_gs=[this](std::span<const std::uint8_t> data){send(data);};
    for(const auto* e:events) {
        if(!e->vif1) {
            const auto at=Clock::now();
            e->eachOutput([this](std::span<const std::uint8_t> data){send(data);});
            stream_.split.run+=since(at);
            continue;
        }
        const auto blend_begin=Clock::now();
        const Event* older=stream_.next<stream_.older.size()?stream_.older[stream_.next]:nullptr;
        ++stream_.next;
        bool mid=false; // The list blended into blended_.
        if(stream_.paired && older) {
            const auto* x=older->walk();const auto* y=e->walk();
            // A cut is found from the scene's camera first: pairing a cut's lists took up to 41 ms (vu/vif1_blend.h).
            const float first_turn=x && y?firstCameraTurn(*x,older->words,*y,e->words):1.0f;
            const auto pair_begin=Clock::now();
            auto pairing=x && y && first_turn>=vif1_camera_cut?pairVif1(*x,*y):std::nullopt;
            stream_.pairing+=since(pair_begin);
            if(pairing) {stream_.aligned+=pairing->aligned;stream_.edits+=pairing->edits;}
            if(x && y && first_turn<vif1_camera_cut) {++camera_cuts;stream_.paired=false;stream_.why=Unpaired::CameraCut;}
            else if(!pairing) {stream_.paired=false;stream_.why=x && y?Unpaired::TooManyEdits:Unpaired::Unwalkable;}
            else if(cameraTurn(*pairing,older->words,e->words)<vif1_camera_cut) {++camera_cuts;stream_.paired=false;stream_.why=Unpaired::CameraCut;}
            else {
                std::size_t refused=0,words=0;
                Vif1Refusals kinds;
                blended_.reset(e->words);
                blendVif1(blended_,*pairing,older->words,e->words,scan_replay?1.0f:0.5f,&words,nullptr,&refused,&kinds);mid=true;
                refused_pairs+=refused;blended_words+=words;
                const auto pairs=pairing->pairs.size();
                ++refused_share[std::min<std::size_t>(pairs?refused*100/pairs:0,refused_share.size()-1)];
                refusals.no_transform+=kinds.no_transform;refusals.older_not_rigid+=kinds.older_not_rigid;refusals.turned+=kinds.turned;refusals.moved+=kinds.moved;
                stream_.bones.bones+=kinds.bones;stream_.bones.bones_turned+=kinds.bones_turned;stream_.bones.bones_moved+=kinds.bones_moved;stream_.bones.bones_unpaired+=kinds.bones_unpaired;stream_.bones.fighters_held+=kinds.fighters_held;stream_.bones.bones_held+=kinds.bones_held;
            }
        } else if(older || !vif1SpareTransfer(e->words.size())) {
            if(stream_.paired)stream_.why=Unpaired::Transfers; // More transfers in the newer frame.
            stream_.paired=false;
        } // Else a small transfer past the older frame's last: run as it is.
        if(!stream_.paired) { // No in-between picture.
            main_hold_->open();
            stream_.answer->notPaired();
        }
        const auto run_begin=Clock::now();
        stream_.split.blend+=std::chrono::duration<double>(run_begin-blend_begin).count();
        if(mid)blended_.each([&](std::span<const std::uint32_t> words){stream_.vif1->run(words,to_gs,to_gs);}); // In pieces (vu/vif1_blend.h).
        else stream_.vif1->run(e->words,to_gs,to_gs);
        stream_.split.run+=since(run_begin);
    }
    const auto submit_begin=Clock::now();
    mirror_.submit(); // The device's frame changes never wait for an open command buffer of this renderer.
    stream_.split.finish+=since(submit_begin);
    stream_.seconds+=since(begin);
    stream_.split.processor+=threadProcessorSeconds()-begin_processor;
}

bool InBetweenFrames::pairedToEnd() const {
    if(!stream_.paired || stream_.older.empty())return false;
    for(std::size_t n=stream_.next;n<stream_.older.size();++n)if(!vif1SpareTransfer(stream_.older[n]->words.size()))return false;
    return true;
}

// On the thread, at the newer frame's flip: the in-between picture drawn as the frame came, or else the
// real frame. The second renderer only submits (its flushes leave the device's frame to the main renderer).
bool InBetweenFrames::draw(Frame finished,const Job& job) {
    const auto begin=std::chrono::steady_clock::now();
    const double begin_processor=threadProcessorSeconds();
    // BT2_SIXTY_FPS_SLOW=<from flip>:<to flip>:<ms>: each in-between picture of those flips takes that much longer (a heavy
    // stretch on demand, to check keepPace's rest).
    static const auto slow=[]()->std::array<unsigned,3> {
        const char* text=std::getenv("BT2_SIXTY_FPS_SLOW");unsigned from=0,to=0,ms=0;
        if(text && std::sscanf(text,"%u:%u:%u",&from,&to,&ms)!=3)throw std::runtime_error("BT2_SIXTY_FPS_SLOW is <from flip>:<to flip>:<ms>");
        return {from,to,ms};
    }();
    if(finished.streamed && job.field>=slow[0] && job.field<slow[1])std::this_thread::sleep_for(std::chrono::milliseconds(slow[2]));
    bool ready=false;
    if(finished.streamed) {
        for(std::size_t n=finished.handed;n<finished.used;++n) {
            finished.events[n].eachOutput([this](std::span<const std::uint8_t> data){send(data);});
        }
        mirror_.submit();
        if(finished.fight)dumpListedFlip(job.field,finished);
        if(early_drawn_) {
            // Drawn and shown at its list's field's end (finishEarly): no picture of its own here.
            ready=finished.fight && pairedToEnd() && picture_.first!=0;
        } else if(finished.fight && pairedToEnd()) {
            picture_=mirror_.vsync(job.privileged,job.crt_mode,job.field);
            ready=picture_.first!=0;
            if(ready)mirror_.holdPicture(unsigned(job.id%GpuGsBackend::held_slots)); // Shown a field later in delayed fights.
            if(ready && on_picture)on_picture(job.id);
        }
        if(finished.fight && !ready) {
            auto why=stream_.why;
            if(why==Unpaired::None)why=!pairedToEnd()?Unpaired::Transfers:Unpaired::NoPicture;
            ++unpaired_by[std::size_t(why)];
            logUnpaired(job.field,why);
        }
        if(ready) {
            ++drawn;
            const auto& b=stream_.bones;
            if(b.bones_turned+b.bones_moved+b.bones_unpaired) {
                ++frames_with_bones_left;
                refusals.bones+=b.bones;refusals.bones_turned+=b.bones_turned;refusals.bones_moved+=b.bones_moved;refusals.bones_unpaired+=b.bones_unpaired;refusals.fighters_held+=b.fighters_held;refusals.bones_held+=b.bones_held;
                logBonesLeft(job.field,b);
            }
            const double finishing=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count();
            const double took=stream_.seconds+finishing;
            drawing_seconds+=took;slowest_seconds=std::max(slowest_seconds,took);
            pace_.picture(took);
            split.take+=stream_.split.take;split.blend+=stream_.split.blend;split.run+=stream_.split.run;
            split.finish+=stream_.split.finish+finishing;
            split.processor+=stream_.split.processor+threadProcessorSeconds()-begin_processor;
        } else ++(finished.fight?unpaired:not_fights);
    } else {
        if(!replay_only)++(finished.fight?unpaired:not_fights);
        if(!replay_only && finished.fight) {++unpaired_by[std::size_t(Unpaired::NotStreamed)];logUnpaired(job.field,Unpaired::NotStreamed);}
        for(std::size_t n=0;n<finished.used;++n) {
            finished.events[n].eachOutput([this](std::span<const std::uint8_t> data){send(data);});
        }
        mirror_.submit();
        if(replay_only) {picture_=mirror_.vsync(job.privileged,job.crt_mode,job.field);ready=picture_.first!=0;}
    }
    logSameOutput(job.field,previous_,finished);
    dumpFrame(job.field);
    {std::lock_guard<std::mutex> hold(lock_);free_.push_back(std::move(previous_));}
    previous_=std::move(finished);
    previous_.start.reset(); // Only the newer frame's start is used.
    return ready;
}

void InBetweenFrames::dumpFrame(unsigned flip) {
    last_field_=flip;stream_transfers_=0;
    if(!gif_dump_.is_open())return;
    if(flip>=gif_dump_from_ && flip<gif_dump_to_) {
        gif_dump_.write(gif_dump_frame_.data(),std::streamsize(gif_dump_frame_.size()));
        gif_dump_.put('F');gif_dump_.write(reinterpret_cast<const char*>(&flip),4);
    }
    gif_dump_frame_.clear();
}
