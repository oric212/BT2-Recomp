// A fight frame's picture drawn a game frame sooner (docs/plans/ee/RESPONSIVENESS_PLAN.md, step 7).
//
// A fight frame's display list is complete in main RAM at the end of the field in which the frame before it was sent
// (host/list_prediction.h says when and where). The game sends it only after the next flip, and its picture reaches
// the screen after that. Here a second renderer on the main one's GPU device draws that list as soon as it is
// complete: on a copy of VIF1/VU1 as they are at that field's end, over the main renderer's GS memory as it is then
// (kept and taken on the GPU), and scans it out with the display registers that will show it. Nothing is written to
// guest memory, and the main renderer, which draws the list when the game sends it as before, is untouched.
//
// Right after the flip, before the list, the game sends a frame's setup (measured 2026-12-09: one A+D packet that
// points FRAME, ZBUF, XYOFFSET and SCISSOR at the buffer to draw), which alternates with the two buffers. It is
// predicted the same way: the GS input between a kick field's end and the next kick (the "prologue") is taken to be
// the one sent two kicks before, and drawn before the list.
//
// The picture is presented from this renderer's thread as soon as it is drawn, at the same moment after its field's
// start every time (when 99% of the last 120 were drawn, plus a millisecond, as FramePacer::waitToShow does; a later
// one when drawn), so the pictures stay evenly apart and the game's thread never waits for them. It is drawn as the main
// renderer finishes the frame before on the same GPU, so that moment lies past the field's deadline (measured
// 2026-12-09 at 1x: drawn 15.4 ms after the field's start at the median, 16.8 ms for 90%, 28.9 ms for 99%; the long
// tail is the open question in the plan). A picture not drawn within `limit` of its field's start is not shown (the
// picture before stays on the screen a frame longer).
//
// Checked at the kick: the prediction is what the game sent only when the list's words and the prologue's bytes are
// equal and VIF1 ran nothing in between. Otherwise the picture shown was not the game's (for one frame) and the rule
// starts counting again (ListPrediction::broken).
//
// The renderer's GS registers follow the main one's: every GS input of the game is replayed here in order, except the
// prologue and the list of a kick that was predicted, which this renderer already ran. Its GS memory is taken from the
// main renderer before each prediction, so a replay's drawing is only for the registers and the texture names.
//
// With 60 fps battles (`in_between`, docs/plans/ee/RESPONSIVENESS_PLAN.md, step 7 at 60 fps) the renderer first draws the
// in-between picture of the list just sent and the predicted one (the prologue, then the two lists blended at a half,
// vu/vif1_blend.h; none across a camera cut), then takes the state again and draws the predicted frame, presented a
// field after the in-between picture. A prediction still being drawn when the next one is due is not waited for: that
// frame gets the caller's usual picture.
#pragma once
#include "gs/cpu/gs_command_sink.h"
#include "gs/gpu/gpu_gs_mirror.h"
#include "gs/gpu/gs_render_thread.h"
#include "gs/textures/gs_texture_names.h"
#include "host/display_frame.h"
#include "vu/vif1.h"
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

class PredictedFrames {
public:
    using Clock=std::chrono::steady_clock;
    using Registers=std::array<std::uint64_t,15>;
    static constexpr unsigned thread_index=4; // Its GS thread's and its task thread's command pools (gpu_gs_backend.h).

    // `in_between`: 60 fps battles (above); `blend`: the in-between picture's place between the two lists (1 for checks: it
    // must then equal the predicted picture).
    PredictedFrames(GpuGsMirror& primary,unsigned super_sampling,bool hd_textures,bool in_between=false,float blend=0.5f);
    ~PredictedFrames(); // Prints the summary.

    // Every GS transfer of the game as it arrives (GsCommandSink::on_input); `from_vif1`: VIF1's or VU1's output.
    void gsInput(std::span<const std::uint8_t> data,bool from_vif1);
    // The end of a field in which a list was sent: the GS input from here to the next kick is that kick's prologue.
    void kickFieldEnded();
    // A VIF1 chain about to run: whether it is the one predicted (then neither it nor its prologue is replayed here).
    // `vif1_codes`: Vif1::codes now.
    bool kicked(std::span<const std::uint32_t> words,unsigned vif1_codes);
    // After kickFieldEnded: draws the prologue of two kicks back and `words` (the next frame's list, read from guest
    // memory now; taken), on a copy of VIF1/VU1 now, over the main renderer's GS memory now, kept in its slot `slot` (the
    // caller submitted its work and called keepState). The picture is scanned out with `display` and `crt_mode` as field
    // `field` and presented in the main renderer's window (above), the field having started at `field_start`. Returns
    // false, starting nothing, when no prologue of two kicks back is known or the last prediction is still being drawn.
    bool start(std::vector<std::uint32_t>& words,const Vif1& vif1,unsigned slot,const Registers& display,unsigned crt_mode,unsigned field,
               unsigned vif1_codes,Clock::time_point field_start,Clock::duration limit);
    // Whether a prediction is still unchecked.
    bool pending() const {return pending_;}
    void check(); // Rethrows a failure of the renderer's thread.
    GpuGsMirror& renderer() {return mirror_;}
    // For checks: each picture is also read back when drawn; takePicture waits for the one started last.
    bool keep_pictures=false;
    DisplayFrame takePicture();

    std::atomic<unsigned> shown{0},late{0}; // Counted on the renderer's thread.
    unsigned busy=0; // Predictions not started: the last one was still being drawn.
    // With `in_between`, on the renderer's thread: in-between pictures shown, drawn too late, not drawn (the lists did not
    // pair, or a camera cut); with blend 1 and keep_pictures, in-between pictures equal to the predicted one and not.
    std::atomic<unsigned> in_between_shown{0},in_between_late{0},in_between_unpaired{0},camera_cuts{0},in_between_same{0},in_between_different{0};
    const bool in_between;
    const float blend;
    unsigned predicted=0,confirmed=0,differed=0;
    // How the differing ones differed: in the list's words, in its length, in the prologue, or by VIF1 codes in between.
    unsigned differed_words=0,differed_length=0,differed_prologue=0,differed_vif1=0;
    double drawing_seconds=0,slowest_seconds=0; // The renderer's thread's time per picture drawn.

private:
    // GS transfers in order: their bytes one after another, `ends` where each ends.
    struct Input {
        std::vector<std::uint8_t> bytes;std::vector<std::size_t> ends;
        void add(std::span<const std::uint8_t> data) {bytes.insert(bytes.end(),data.begin(),data.end());ends.push_back(bytes.size());}
        void addAll(const Input& other) {for(std::size_t n=0,from=0;n<other.ends.size();from=other.ends[n++])add(std::span(other.bytes).subspan(from,other.ends[n]-from));}
        void clear() {bytes.clear();ends.clear();}
        bool empty() const {return ends.empty();}
        bool operator==(const Input&) const=default;
    };
    GpuGsMirror& primary_;
    GsCommandSink sink_;
    GsTextureNames names_;
    GsRenderThread thread_; // Tasks only; destroyed after the renderer.
    GpuGsMirror mirror_;
    std::unique_ptr<Vif1> vif1_; // The copy the prediction runs on (the task's).
    std::vector<std::uint32_t> words_; // The predicted list (read by the task and by kicked; written only when idle).
    // With `in_between`: the list sent last (kicked), and the one the task blends with (taken from it when idle).
    std::vector<std::uint32_t> sent_,older_list_,blended_;
    bool sent_known_=false,older_list_known_=false;
    std::unique_ptr<Vif1> vif1_blended_; // The copy the in-between picture runs on.
    Clock::duration last_offset_{}; // The task's: where after its field's start the last first picture was presented.
    // On the task thread: the in-between picture; whether it was presented, and when (for the predicted one after it).
    bool drawInBetween(unsigned slot,const Registers& display,unsigned crt_mode,unsigned field,Clock::time_point field_start,Clock::duration limit,
                       DisplayFrame* kept);
    Input prologue_;                  // The predicted prologue (the task's while it runs).
    Input recording_;                 // The prologue coming now (after a kick field's end).
    Input older_,newer_;              // The prologues of the last kick but one and of the last kick.
    bool recording_on_=false,older_known_=false,newer_known_=false;
    bool pending_=false,skipping_=false;
    unsigned codes_at_=0;
    Input input_; // GS input to replay, gathered on the game's thread and handed to the task thread in order.
    void handInput();
    std::mutex lock_;std::condition_variable done_;
    bool drawn_=true;DisplayFrame kept_;std::exception_ptr failure_;
    std::array<Clock::duration,120> drawn_after_{};std::size_t drawn_next_=0,drawn_count_=0; // From the field's start (the task's).
    void fail(); // On the task thread, inside a catch.
    void send(const Input& input); // On the task thread.
    // On the task thread: the moment to present a picture drawn `after` its field's start (above).
    Clock::duration showAfter(Clock::duration after);
};
