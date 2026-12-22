// 60 fps battles (docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md, way 4): a picture between each two fight
// frames, drawn from the game's own commands with the camera and the bones halfway. The game keeps
// stepping 30 times a second exactly as before; this only draws and never touches guest state.
//
// Each frame's GS input is recorded in order: VIF1 transfers (with the GS data their run produced) and
// all other GIF data. A second renderer on the main one's GPU device draws the in-between picture of the
// last two frames: the newer frame's input with its VIF1 lists blended against the older frame's, run on
// a copy of the VIF1/VU1 state at the newer frame's start, from the main renderer's GS state on the GPU as
// it was then (copied at each flip), and scans it out at the newer frame's flip. A frame without an
// in-between picture (not a fight, or lists that do not align) is replayed instead, so the second
// renderer still takes every register the game writes. The frame recorded up to flip F is on screen at
// flip F + 1 (checked pixel for pixel), so the picture between F - 1 and F can be shown a field after flip
// F, before F's own: no delay is added.
// A fight frame's VIF1 list (one transfer of about 600,000 words) comes right after the flip before it,
// about 33 ms before its own flip, and nothing follows it. So when the older frame was a fight frame, the
// newer one is drawn as it comes: each VIF1 transfer is handed, with the input before it, to a thread of
// its own that blends and runs it while the game goes on, and the second renderer's GS thread names and
// draws the result meanwhile (gs/gpu/gpu_gs_mirror.h); the second renderer submits after each, so the
// device's frame changes never wait for it. At the flip only the check that the lists paired and the
// scanout are left. The game's thread waits for the thread only where it needs the result (wait, for
// checks and snapshots); otherwise the thread may run up to a frame behind (keepPace): a picture it
// finishes after its field is left out, and the game's thread waits only when the thread is more than a
// frame behind, so a slower processor costs in-between pictures, not the game's pace.
#pragma once
#include "host/usual_moment.h"
#include "gs/cpu/gs_command_sink.h"
#include "gs/gpu/gpu_gs_mirror.h"
#include "gs/gpu/in_between_pace.h"
#include "gs/textures/gs_texture_names.h"
#include "vu/vif1.h"
#include "vu/vif1_blend.h"
#include <cstdlib>
#include <array>
#include <atomic>
#include <bitset>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <exception>
#include <fstream>
#include <functional>
#include <mutex>
#include <memory>
#include <optional>
#include <span>
#include <vector>

class InBetweenFrames {
public:
    // `vif1` is the VIF1 state now (the first frame's start). With HD textures the second renderer names
    // textures itself and draws with the primary's pack. `replay_only` (for checks): the frames are only
    // replayed (no in-between pictures) and each replay is scanned out, so the second renderer's picture
    // can be compared with the main one's.
    InBetweenFrames(GpuGsMirror& primary,const Vif1& vif1,unsigned super_sampling,bool hd_textures,bool replay_only=false);
    ~InBetweenFrames();

    // Recording, from the runtime's hooks: a VIF1 transfer before it runs (its vector taken, a spare buffer given
    // back; the transfer then runs from the recorded words), and each GS input (`from_vif1`: produced by the VIF1
    // transfer that runs now).
    std::span<const std::uint32_t> takeVif1Transfer(std::vector<std::uint32_t>& words);
    void gsInput(std::span<const std::uint8_t> data,bool from_vif1);

    // After a display flip's own work (the main renderer's flip and picture): the frame recorded since
    // the last flip is complete; `fight` says it was a fight frame (it waited for the fight's 30 fps step).
    // `vif1` is the VIF1 state as the next frame starts, and the main renderer's state then is in its
    // keepState slot `next_slot`. The thread finishes the in-between picture of the last two frames when
    // both were fight frames whose lists pair, scanning it out with `privileged` (display registers that
    // show the newer frame's buffer); otherwise it replays the newer frame.
    void start(bool fight,const Vif1& vif1,const std::array<std::uint64_t,15>& privileged,unsigned crt_mode,unsigned field,unsigned next_slot);
    // Early pictures (60 fps fights with Low input lag; docs/plans/ee/RESPONSIVENESS_PLAN.md, step 4): at the end
    // of the field in which the frame being recorded sent its list, its picture is complete (the game shows it two
    // flips later), and so is the in-between picture streamed as the list came. The thread finishes that picture now,
    // scanned out with `display` (the registers that will show the newer frame), and presents it in the main
    // renderer's window at the moment such pictures are usually drawn after `field_end` (unless later than `limit`
    // after it); then calls `then(shown,at,planned)` with whether it was presented, when, and the usual moment it was
    // planned for (later than it only when the picture was late), for the newer frame's picture to follow a field
    // after the planned moment. False, starting nothing, when the recording was not drawn as it came. The flip's job
    // then draws no picture of its own.
    using Clock=std::chrono::steady_clock;
    bool finishEarly(const std::array<std::uint64_t,15>& display,unsigned crt_mode,unsigned field,Clock::time_point field_end,Clock::duration limit,
                     std::function<void(bool shown,Clock::time_point at,Clock::time_point planned)> then);
    // The next frame's in-between picture first on the graphics card: from its list on, the main renderer's input waits
    // until that picture's copy to the window is with the card, or no picture can come of it, or the main picture needs
    // its time (a field after the in-between picture's moment after `field_end`, less what the main renderer recently
    // took from its start). Drawn side by side, the finished in-between picture waited behind the main one on the
    // graphics queue, though that one is due a field later; when the card was slow for a moment it came up to 17 ms late
    // (2026-12-22, docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md). Only a frame drawn as it comes is held for. On the
    // game's thread, before the frame's list.
    void drawBeforeMain(Clock::time_point field_end) {before_main_=field_end;}
    // To call when the main renderer's picture of the frame handed over last is with the graphics card (its GS thread).
    std::function<void()> mainDrawn() {return [held=main_hold_]{held->drawn();};}
    unsigned early_shown=0,early_late=0,early_unpaired=0; // On the thread: early in-between pictures presented, too late, not paired.
    // Waits for the frame (rethrowing its failure); returns whether an in-between picture is
    // ready. Called before the main renderer's flip, before showing or reading the second renderer's
    // picture, and harmless when nothing is running.
    bool wait();
    // At a flip, instead of wait: returns when the thread is at most one frame behind (rethrowing a failure).
    // A heavy stretch rests the in-between pictures from its first sign (gs/gpu/in_between_pace.h): those frames are
    // replayed (no VIF1/VU1 run; a steady 30 shown), so the game stops waiting, and the pictures resume after it. Once
    // they rested on over half of the last 1,024 flips the processor is too slow for them: it throws, and the caller
    // turns them off. (Before 2026-11-10 17 waits in 64 flips turned them off for the rest of the session: the user's
    // online fight lost 60 fps after one such super attack; until 2026-12-14 a rest began at the third wait in 8 flips.)
    // `paced`: the game keeps the PS2's time (a run without a pacer, or in fast forward, outruns the thread by design: its
    // waits are not late fields and do not rest the pictures).
    void keepPace(bool paced=true);
    unsigned rests() const {return pace_.rests;} // Heavy stretches rested.
    // Whether the frame is done (without waiting) and its in-between picture is ready.
    bool ready();
    // When the last picture became ready (meaningful while ready()).
    std::chrono::steady_clock::time_point readyAt() {std::lock_guard<std::mutex> hold(lock_);return ready_at_;}
    bool busy(); // Whether the frame is still to be drawn (without waiting).
    // Whether the in-between pictures keep up, called once per frame with whether its picture was `late` (still
    // being drawn at its field's deadline): at least 29 of the last 32 frames were not. Shown now and then they
    // would make an uneven cadence that looks worse than a steady 30 (Tenkaichi3Decomp likewise shows only as many
    // as fit). A frame without an in-between picture by design (unpaired lists, a camera cut) is not
    // late: counted as one, a few of them in a row turned 60 fps off for about 30 frames at a time (the user's
    // session of 2026-11-03: 28 such runs in a fight, up to 45 frames long).
    bool keepsUp(bool late);
    std::pair<unsigned,unsigned> pictureSize() const {return picture_;}
    // The jobs by number (the n-th start is job n - 1). For pictures shown a field later than drawn (the
    // delayed fights): whether job `job` is done with its in-between picture, held in the renderer's slot
    // job % held_slots (GpuGsMirror::showHeld), and its size; the last job started.
    bool readyFor(std::uint64_t job);
    std::pair<unsigned,unsigned> pictureSizeFor(std::uint64_t job);
    std::uint64_t lastJob() const {return started_-1;} // The game's thread's, after a start.
    GpuGsMirror& renderer() {return mirror_;}
    const bool replay_only;
    // For checks: the "in-between" picture is drawn all the way to the newer frame (blend 1), so it must
    // equal the main renderer's picture of that frame.
    bool scan_replay=false;
    // Online battles: the other player's view left out here as in the main renderer (GsCommandSink::hidden_view).
    void hideView(unsigned mark) {sink_.hidden_view=mark;}
    unsigned drawn=0,unpaired=0,not_fights=0,camera_cuts=0,late=0; // late: counted by the caller.
    // Why a fight frame had no in-between picture: the older frame was not drawn as it came (not a fight, or resting),
    // a list could not be walked, the lists differ by too many unpacks, a camera cut, the frames have different numbers of VIF1 transfers, or the scanout gave no picture. Counted per fight frame.
    enum class Unpaired {None,NotStreamed,Unwalkable,TooManyEdits,CameraCut,Transfers,NoPicture,Count};
    std::array<unsigned,std::size_t(Unpaired::Count)> unpaired_by{};
    static const char* unpairedName(Unpaired why);
    Vif1Refusals refusals; // The refused pairs of the lists blended, by kind.
    std::array<unsigned,12> refused_share{}; // Lists blended, by their changed pairs refused in percent of the pairs (11: 11% or more).
    std::atomic<unsigned> shown{0}; // Counted by whoever shows them (the caller, or on_picture on the thread).
    // Called on the thread as soon as a fight's in-between picture is drawn (its job id), to show it from there.
    std::function<void(std::uint64_t job)> on_picture;
    std::uint64_t refused_pairs=0,blended_words=0; // Changed unpack pairs left as they are, words blended (vu/vif1_blend.h).
    double waited_seconds=0; // The game's thread waiting for the frame.
    unsigned paced_waits=0; // Flips at which keepPace waited (more than 2 ms).
    double drawing_seconds=0,slowest_seconds=0; // The thread's time on the in-between pictures drawn, and the longest.
    // That time in parts, summed over the pictures drawn: taking the main renderer's state, pairing and blending the
    // lists, running VIF1/VU1 with the GS data handed to the renderer's GS thread, the waits for that thread (its
    // submissions and the scanout); and the thread's processor time in all of it.
    struct Split {double take=0,blend=0,run=0,finish=0,processor=0;};
    Split split;

private:
    // An event's GS data: the transfers one after another, `ends` where each ends.
    struct Event {
        bool vif1=false;std::vector<std::uint32_t> words;std::vector<std::uint8_t> output;std::vector<std::size_t> ends;
        // The list's unpacks and DIRECT blocks, walked when first needed (as the newer frame, then kept for its turn
        // as the older).
        mutable bool walked=false;mutable std::optional<Vif1Walk> blocks;
        const Vif1Walk* walk() const {if(!walked) {blocks=walkVif1(words);walked=true;}return blocks?&*blocks:nullptr;}
        template<class Each> void eachOutput(Each each) const {
            std::size_t from=0;
            for(const auto end:ends) {each(std::span<const std::uint8_t>(output.data()+from,end-from));from=end;}
        }
    };
    // A frame's answer to finishEarly's caller, given once: "not shown" as soon as its lists turn out not to pair (a camera
    // cut, seen in the list's first millisecond) and not after the whole list has run, when its moment had often passed.
    struct EarlyAnswer {
        std::mutex lock;bool unpaired=false;std::function<void(bool,Clock::time_point,Clock::time_point)> then;Clock::time_point at{};
        void asked(std::function<void(bool,Clock::time_point,Clock::time_point)> to,Clock::time_point usual) {
            {std::lock_guard<std::mutex> hold(lock);then=std::move(to);at=usual;if(!unpaired)return;}
            give(false,usual,usual);
        }
        void notPaired() {
            Clock::time_point usual;
            {std::lock_guard<std::mutex> hold(lock);unpaired=true;usual=at;if(!then)return;}
            give(false,usual,usual);
        }
        void give(bool shown,Clock::time_point when,Clock::time_point planned) {
            decltype(then) to;
            {std::lock_guard<std::mutex> hold(lock);std::swap(to,then);}
            if(to)to(shown,when,planned);
        }
    };
    // Frames are reused, so their buffers keep their size from frame to frame: `used` events are this
    // frame's. A deque: the thread reads the events handed to it while the game's thread adds more.
    // `handed`: the events already handed to the thread (drawn as they came); `slot`: the keepState slot
    // holding the main renderer's state as the frame started.
    struct Frame {std::deque<Event> events;std::size_t used=0,handed=0;std::unique_ptr<Vif1> start;bool fight=false,streamed=false,early=false;unsigned slot=0;std::shared_ptr<EarlyAnswer> answer;Event& next(bool vif1);};
    Frame recording_,previous_; // recording_ is the game's thread's; previous_ (the older frame) the thread's.
    std::vector<Frame> free_; // Frames the thread is done with, to record into again (under lock_).
    bool previous_fight_=false; // The game's thread's copy of the last finished frame's `fight`.
    // The thread's job at a flip: the finished frame and how to scan it out.
    struct Job {Frame frame;std::array<std::uint64_t,15> privileged{};unsigned crt_mode=0,field=0;std::uint64_t id=0;};
    struct Held {std::uint64_t job=~0ull;bool ready=false;std::pair<unsigned,unsigned> size{};};
    std::array<Held,GpuGsBackend::held_slots> held_; // By job % held_slots (under lock_).
    // Jobs in order (the thread takes the front one with its task); `started` and `finished` count them.
    std::deque<Job> jobs_;std::uint64_t started_=0,finished_=0;bool ready_=false;std::chrono::steady_clock::time_point ready_at_{};std::exception_ptr failure_;
    InBetweenPace pace_; // keepPace's rule; resting read by start (the same thread), pictures noted by the thread.
    std::mutex lock_;std::condition_variable done_;
    void run(); // The task: finishes job_.
    bool draw(Frame finished,const Job& job);
    // The frame being drawn as it comes (the thread's): the VIF1/VU1 copy it runs on, the older frame's VIF1
    // events in order and how many were used, whether the lists paired so far, the time spent.
    struct Stream {std::optional<Vif1> vif1;std::vector<const Event*> older;std::size_t next=0;bool paired=true;Unpaired why=Unpaired::None;Vif1Refusals bones;double seconds=0;Split split;double pairing=0;std::size_t aligned=0,edits=0,sent=0;std::chrono::steady_clock::time_point began{};std::shared_ptr<EarlyAnswer> answer;}; // bones: the pieces' bones left at the newer pose; sent: GS bytes to the renderer.
    Stream stream_;
    // Whether the newer frame's transfers all paired with the older frame's, but for spare ones past the other's last
    // (vif1SpareTransfer: run as they are, or left out).
    bool pairedToEnd() const;
    bool early_drawn_=false; // The thread's: the newer frame's picture was drawn early (finishEarly).
    // When early pictures were drawn after their field's end. Its margin over the recent 99th percentile is 5 ms: the
    // picture's processor work varies by a few ms from frame to frame with the same data, and a faster pipeline only
    // moves the moment earlier. In two replays each of seven fights, pictures late by over 1 ms: 49 and 38 of 18,000
    // with 3 ms, 9 and 8 with 5, 6 and 15 with 7; 5 ms shows pictures 2.3 ms later than 3 (docs/plans/graphics/
    // HIGH_FRAME_RATE_PLAN.md, "The margin").
    // Since 2026-12-22 the card draws this picture first (drawBeforeMain), 2 ms sooner, and 7 ms: that time spent on the
    // pictures the processor finishes late, the only late ones left.
    // BT2_EARLY_MARGIN_US=<microseconds> sets it (for comparisons).
    UsualMoment early_moment_{std::chrono::microseconds(std::getenv("BT2_EARLY_MARGIN_US")?std::atoi(std::getenv("BT2_EARLY_MARGIN_US")):7000),UsualMoment::Rise::Gentle};
    // drawBeforeMain: the frame asked for (the game's thread), its hold on the main renderer's thread and when it was opened.
    std::optional<Clock::time_point> before_main_;
    // Shared with the calls other threads make later (the presenter's, the main GS thread's), which may outlive this.
    struct MainHold {
        GpuGsMirror& main;std::mutex lock{};std::shared_ptr<GsRenderThread::Hold> hold{};
        Clock::time_point opened{};bool measured=true;UsualMoment takes{std::chrono::milliseconds(3)};
        void begin(Clock::time_point due); // Holds the main renderer; its picture is due then.
        void open();                       // Any thread; harmless when nothing is held.
        void drawn();
    };
    // finishEarly's `then`, called with "not shown" as soon as the frame's lists turn out not to pair (a camera cut, seen in
    // the list's first millisecond) and not after the whole list has run: by then its moment had often passed.
    std::shared_ptr<MainHold> main_hold_;std::atomic<Clock::duration::rep> early_moment_now_{early_moment_.now().count()};
    Vif1Overlay blended_; // The VIF1 list being run, blended: its changed blocks copied (the thread's; its storage reused).
    void hand(); // The game's thread: the recorded events not yet handed go to the thread.
    void drawEvents(const std::vector<const Event*>& events,bool first,const Vif1* start,unsigned slot,const std::shared_ptr<EarlyAnswer>& answer); // The thread: blends and runs them.
    GpuGsMirror& primary_;
    GsCommandSink sink_;
    GsTextureNames names_;
    GsRenderThread thread_; // Tasks only (thread index 1, as the renderer's GS thread); destroyed after the renderer.
    GpuGsMirror mirror_;
    std::pair<unsigned,unsigned> picture_{0,0};
    std::uint32_t recent_=~0u; // Whether each of the last 32 pictures was ready at its field (newest in bit 0).
    void send(std::span<const std::uint8_t> data);
    void logUnpaired(unsigned flip,Unpaired why,const Vif1Refusals* bones=nullptr);
    void logBonesLeft(unsigned flip,const Vif1Refusals& bones);
    unsigned frames_with_bones_left=0;
    void dumpListedFlip(unsigned flip,const Frame& newer); // BT2_LIST_DUMP
    void logSameOutput(unsigned flip,const Frame& older,const Frame& newer); // BT2_SAME_OUTPUT_LOG
    // BT2_IN_BETWEEN_GIF_DUMP=<first flip>:<flips>:<file>: the GS data of the in-between pictures of the frames started
    // at those flips (the flips BT2_SIXTY_FPS_SNAPSHOT counts), in BT2_GIF_DUMP's form (tools/graphics/gpu/gif_dump_draws.py
    // lists the draws), to compare them draw by draw with the main pictures around them. The thread's.
    std::ofstream gif_dump_;unsigned gif_dump_from_=0,gif_dump_to_=0;
    std::vector<char> gif_dump_frame_; // The picture being drawn, written at its flip when in range.
    void dumpFrame(unsigned flip);
    // BT2_IN_BETWEEN_GS_PEEK=<flip>:<transfer>[,<transfer>...]:<path prefix>: the second renderer's GS memory (4 MB, the
    // resolved plane) just before those transfers of that flip's in-between picture, counted as in its
    // BT2_IN_BETWEEN_GIF_DUMP record, to <prefix>-<flip>-<transfer>.gsmem (the main renderer's is BT2_GS_PEEK_MEMORY).
    unsigned peek_flip_=0;std::vector<unsigned> peek_transfers_;std::string peek_prefix_;
    unsigned last_field_=0,stream_flip_=0,stream_transfers_=0; // The flip the picture being streamed will be dumped as.
    void peek();
};
