#include "ee/frame_save.h"
#include "ee/ee_execution_owner.h"
#include "services/native_pad_state.h"
#include <cstring>
#include <optional>
#include <stdexcept>

// The runtime's records a save holds: every member the game can see through a syscall, a register, a service reply
// or the scheduler, and the sound mix and sampler (a frame run ahead is not heard: its voices are put back). Counters kept only for diagnostics are left out; the rerun check (probe/rerun_check.h) shows
// whether anything the game sees was missed.
#define BT2_FRAME_SAVE_FIELDS(X) \
    X(vu0_status_flags_) X(vu0_memory_) X(vu0_random_) \
    X(ee_queued_sound_rpc) X(sound_thread_waiting) X(queued_sounds_bind) X(queued_sound_submissions) \
    X(queued_sound_completions) X(sound_dispatch_bind_id) X(sound_dispatch_wait_ra) X(sound_dispatch_wait_sp) \
    X(startup_scheduler_active) X(main_sleeping) X(main_wakeups) X(main_calls_since_field_) \
    X(main_checkpoints_since_field_) X(busy_main_vblanks) X(main_priority_previous) X(in_interrupt_) \
    X(vblank_deliveries) X(worker_wakes) X(worker_resumes) X(dmac_control) X(dmac_priority) X(vif1_error) \
    X(gs_privileged) X(gs_display_writes) X(gs_display_flips) X(gif_channel) X(frame_syncs) X(frame_vif1) \
    X(gs_readback) X(gs_download_starts_seen) X(timer1) X(frame_budget_reached) X(vsync_flag) X(vsync_csr) \
    X(frame_vsync_deliveries) X(display_intc_stat) X(display_field) X(frame_gs_reset_step) X(frame_gs_resets) \
    X(frame_vsync_handler_removed) X(frame_gs_crt_request) X(frame_vsync_handler) X(timer2) X(delivering_cause_) \
    X(polled_vblanks) X(timer2_deliveries) X(gs_imr) X(gs_csr_cleared) X(gs_crt_request) X(iop_epoch) \
    X(iop_ready_epoch) X(sif_smflag) X(sif_sregs) X(sif0_chcr) X(sif2_chcr) X(sif2_qwc) X(sif_dma_submissions) \
    X(sif_ee_receive_address) X(dma_cis) X(dmac_handlers) X(dmac_handler_order) X(dmac_mask) X(ipu) \
    X(dmac_enabler) X(dmac_suspends) X(scratchpad_dma) X(threads) X(current_thread_id) X(main_thread_priority) \
    X(semaphores) X(syscall_handlers) X(intc_handlers) X(intc_handler_order) X(timer3_interrupt_handler) \
    X(intc_mask) X(expected_return) X(syscall_resume_pc) X(sounds_output_mode) X(service_request_hash) \
    X(audio_fields) X(native_cri_audio) X(native_iop_ram_) X(native_heap_) X(native_dma_tokens_) \
    X(native_cri_channels_) X(native_cri_422s_) X(native_cri_400s_) X(native_sounds_started_) \
    X(native_sounds_banks_) X(native_cri_players_) X(native_files_) X(native_fileio_buffers_) \
    X(native_fileio_next_buffer_) X(scratchpad_) X(call_returns_) X(checkpoints_) X(checkpoint_flips_) \
    X(checkpoint_fields_) X(dispatch_depth_) X(flipless_fields_) X(flipless_flips_) X(field_flips_) \
    X(field_writes_) X(last_branch_source_) X(last_branch_target_) X(kernel_patch_words_) \
    X(heap_dma_polls) X(iop_upload_polls) X(native_pad_transfers) X(native_pad_requests) X(audio_mixer) X(sound_sampler)

struct FrameSave::Records {
#define BT2_FRAME_SAVE_MEMBER(name) decltype(EeRuntime::name) name{};
    BT2_FRAME_SAVE_FIELDS(BT2_FRAME_SAVE_MEMBER)
#undef BT2_FRAME_SAVE_MEMBER
    GsCommandSink::State gs;
    Vif1::Registers vif;
    // VU1's registers and memories (its caches of decoded and native programs follow the program memory).
    decltype(Vu1::data) vu_data;decltype(Vu1::program) vu_program;decltype(Vu1::vf) vf;decltype(Vu1::vi) vi;
    decltype(Vu1::acc) acc;std::uint32_t q=0,i=0,clip=0,pc=0,top=0,itop=0;std::uint64_t kick_hash=0,instructions=0;unsigned runs=0,kicks=0,native_runs=0,hand_written_runs=0;
    R5900Context main{};
    std::optional<Worker> sound;std::vector<Worker> workers;
    std::optional<NativePadState> pad;
};

FrameSave::FrameSave()=default;
FrameSave::~FrameSave()=default;

FrameSave::Worker FrameSave::workerOf(const EeExecutionOwner& owner) {return {owner.context,owner.returns,owner.depth,owner.expected};}

void FrameSave::bringShadowUpToDate(EeRuntime& runtime) {
    const auto memory=runtime.memory();
    if(!watched_memory::enabled())throw std::logic_error("FrameSave needs watched guest memory (BT2_RERUN_CHECK or BT2_RUN_AHEAD)");
    if(!shadow_whole_) {
        watched_memory::takeWritten(memory.data(),memory.size()); // From here on, written pages are counted.
        shadow_.assign(memory.begin(),memory.end());shadow_whole_=true;
        saved_pages_=memory.size()/watched_memory::page;
        return;
    }
    watched_memory::takeWritten(memory.data(),memory.size(),&pages_);
    for(const auto offset:pages_)std::memcpy(shadow_.data()+offset,memory.data()+offset,watched_memory::page);
    saved_pages_=pages_.size();
}

void FrameSave::save(EeRuntime& rt,const R5900Context& main) {
    rt.settleGsDownloads(); // Deferred readbacks written first: guest memory whole (ee/gs_downloads_later.h).
    bringShadowUpToDate(rt);
    if(!records_)records_=std::make_unique<Records>();
    auto& r=*records_;
#define BT2_FRAME_SAVE_COPY(name) r.name=rt.name;
    BT2_FRAME_SAVE_FIELDS(BT2_FRAME_SAVE_COPY)
#undef BT2_FRAME_SAVE_COPY
    r.gs=rt.gs_sink.state;r.vif=rt.vif1.r;
    const auto& vu=rt.vif1.vu;
    r.vu_data=vu.data;r.vu_program=vu.program;r.vf=vu.vf;r.vi=vu.vi;r.acc=vu.acc;
    r.q=vu.q;r.i=vu.i;r.clip=vu.clip;r.pc=vu.pc;r.top=vu.top;r.itop=vu.itop;r.kick_hash=vu.kick_hash;r.instructions=vu.instructions;r.runs=vu.runs;r.kicks=vu.kicks;r.native_runs=vu.native_runs;r.hand_written_runs=vu.hand_written_runs;
    r.main=main;
    r.sound.reset();if(rt.sound_execution_)r.sound=workerOf(*rt.sound_execution_);
    r.workers.clear();for(const auto& owner:rt.worker_executions_)r.workers.push_back(owner?workerOf(*owner):Worker{});
    r.pad.reset();if(rt.native_pad_)r.pad=*rt.native_pad_;
    saved_=true;
}

void FrameSave::restore(EeRuntime& rt,R5900Context& main,bool drawing) {
    if(!saved_)throw std::logic_error("FrameSave::restore without a save");
    auto& r=*records_;
    // The guest threads' native stacks are those of the save only if the same threads exist (the boundary's rule).
    if(bool(r.sound)!=bool(rt.sound_execution_) || r.workers.size()!=rt.worker_executions_.size() || bool(r.pad)!=bool(rt.native_pad_))
        throw std::runtime_error("FrameSave: the guest threads or services changed since the save");
    rt.settleGsDownloads(); // None left waiting to write over the restored memory.
    const auto memory=rt.memory();
    watched_memory::takeWritten(memory.data(),memory.size(),&pages_);
    for(const auto offset:pages_)std::memcpy(memory.data()+offset,shadow_.data()+offset,watched_memory::page);
    restored_pages_=pages_.size();
    // The mix's volumes are the player's settings, which may change meanwhile: they stay as they are now.
    const auto music=rt.audio_mixer.music_percent,speech=rt.audio_mixer.speech_percent,extra=rt.audio_mixer.extra_percent,master=rt.audio_mixer.master_percent;
#define BT2_FRAME_SAVE_BACK(name) rt.name=r.name;
    BT2_FRAME_SAVE_FIELDS(BT2_FRAME_SAVE_BACK)
#undef BT2_FRAME_SAVE_BACK
    rt.audio_mixer.music_percent=music;rt.audio_mixer.speech_percent=speech;rt.audio_mixer.extra_percent=extra;rt.audio_mixer.master_percent=master;
    if(drawing) {
    rt.gs_sink.state=r.gs;rt.vif1.r=r.vif;
    auto& vu=rt.vif1.vu;
    vu.data=r.vu_data;
    if(vu.program!=r.vu_program) {vu.program=r.vu_program;++vu.program_generation;} // Its caches follow the generation.
    vu.vf=r.vf;vu.vi=r.vi;vu.acc=r.acc;vu.q=r.q;vu.i=r.i;vu.clip=r.clip;vu.pc=r.pc;vu.top=r.top;vu.itop=r.itop;vu.kick_hash=r.kick_hash;vu.instructions=r.instructions;vu.runs=r.runs;vu.kicks=r.kicks;vu.native_runs=r.native_runs;vu.hand_written_runs=r.hand_written_runs;
    }
    main=r.main;
    const auto back=[](EeExecutionOwner& owner,const Worker& w) {owner.context=w.context;owner.returns=w.returns;owner.depth=w.depth;owner.expected=w.expected;};
    if(r.sound)back(*rt.sound_execution_,*r.sound);
    for(std::size_t n=0;n<r.workers.size();++n)if(rt.worker_executions_[n])back(*rt.worker_executions_[n],r.workers[n]);
    if(r.pad)*rt.native_pad_=*r.pad;
}
