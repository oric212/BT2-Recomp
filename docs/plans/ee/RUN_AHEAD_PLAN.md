# Run-ahead

The last step of the [responsiveness plan](RESPONSIVENESS_PLAN.md) (step 8), started 2026-12-14 at the user's word
("do input lag"). Press to screen is now 69 ms at 60 fps and 77 ms at 30 fps with Low input lag (PCSX2: 108 ms); the
rest is the game's own: it reads the pad in one frame and shows the result frames later. Run-ahead hides one game
frame of that: about 33 ms off every press.

## What it is

**Now (2026-12-22, `probe/run_ahead.*`, `BT2_RUN_AHEAD=1`): each picture is drawn as soon as the frame's logic has built its list.**
A fight frame, traced on the user's recorded fight (1,382 frames, all alike):

| Moment (median) | What |
| --- | --- |
| 0 ms | The fight's wait (`0x28C790`). |
| to 0.3 ms | Two fields end; after each the controllers are read. |
| 0.4 ms | The flip. |
| 1.0 ms | The display list the frame **before** built is sent. |
| then about 7 ms | The frame's logic, with those controller readings; it builds the next list. |

So at the wait the next picture's list is complete, a game frame before the game sends it, and nothing up to the list depends on
what the player does in the two fields. The port runs that prelude at once (its fields' sound kept, the controllers as last
read), shows the picture when its list is drawn, and then lets the two fields pass in the game's time: each is heard at its
deadline, then the controllers are read and written into the blocks the prelude's fields wrote. The logic then runs once with
what the game would have read. Nothing is guessed, saved, put back or run twice, and both readings of a frame gain.

The first two versions (Results) saved the game's state, ran a whole frame ahead and ran it again: the logic they repeated never
was part of the picture they showed. The sections "What a save holds", "Cost" and "Steps" describe those versions; the save
remains for the rerun check (`BT2_RERUN_CHECK`).

## What a save holds

| State | Where | Size and how |
| --- | --- | --- |
| Guest memory | `EeRuntime::memory_` (32 MB) and the scratchpad | Only the pages written since the last save: guest memory moved to an allocation Windows watches for writes (`MEM_WRITE_WATCH`, `GetWriteWatch`); no cost on the game's writes. |
| The main thread's host stack | the game's thread | Not saved: the boundary is a site the main thread reaches by the same native call chain every frame (below), so the stack is alike at save and restore, as in the BT3 recompilation's state saves. |
| Other guest threads (sound thread 3, the CRI helpers 4 to 7) | Windows fibers (`ee/retained_ee_stack.cpp`) | Each parked fiber's live stack and its saved registers. Windows keeps a fiber's registers in an opaque record: the stacks move to a fiber switch of our own (the BT3 recompilation's `ps2_fiber`), whose saved registers are ours to copy. |
| Kernel and runtime records | `EeRuntime` (threads, semaphores, alarms, timers, interrupt state, DMA and VIF registers, VU0 and VU1 memory) | Copied as values; host pointers and callbacks excluded and checked. |
| Native services | `runtime/services/` (sound, sampler, CRI streams, disc and file reads, pad, memory card, IOP heap) | Each service saves and restores its own state (a `save`/`restore` pair each, tested). Sound output is not part of the state: the mixer plays only what the "for real" frames send. |
| The GS | the main renderer (paraLLEl-GS), the command sink's registers | The renderer draws both frames (the ahead frame shown, the real one kept for the next frame's state): its GS memory needs no save, but the ahead frame's drawing must be undone: the renderer's GS memory saved on the GPU (a copy) and put back at the restore. |

## The boundary

The save and the restore happen where every guest thread is parked and the main thread is at the same native call
chain each frame: the fight's flip (the game's frame end, where the pacer waits). Step 1 checks that it is such a
site in every fight frame: the main thread's native stack depth and return addresses the same each time, every worker
parked in a wait.

## Cost

A fight frame takes about 8 ms of the game's thread and 8.2 ms of the main renderer's GS thread at the user's
settings (2026-12-14). Run-ahead runs each frame twice: about 16 ms of the game's thread and 16 ms of the GS thread
in a 33 ms frame, plus the save and restore (pages written, to be measured) and the in-between picture's thread as
now. It fits on the user's PC if the save is small; at 60 fps the in-between thread's GS work comes on top.

## Steps

1. **Measure** (no behaviour change; done, Results): the pages a fight frame writes (`GetWriteWatch` on a watched copy of guest
   memory), the main thread's call chain at each fight flip (the same every frame?), where each worker is parked, and
   the native services' state each holds. Decide from the numbers whether the save fits a frame.
2. **Save and restore guest memory and the runtime's records** at the boundary (done 2026-12-22, Results), and a **rerun check**
   (`BT2_RERUN_CHECK=<flip>`): save, run a frame, restore, run it again with the same input; the two runs' state
   hashes (`on_field_end`), GS output and service requests must be byte-equal. Workers parked through the frame first.
3. **Fibers of our own** with saved registers, their live stacks in the save; the rerun check across frames in which
   the workers run.
4. **Services** (done 2026-12-22): each native service's save and restore, a test each; the rerun check over a whole fight.
5. **The renderer** (done 2026-12-22): its GS memory saved and restored on the GPU; the rerun check on pictures.
6. **Run-ahead** (done 2026-12-22, at 30 and 60 fps): one frame, fights only, `BT2_RUN_AHEAD=1`; sound from the real frames only; measured with
   `press_to_screen.py` (target about 36 ms at 60 fps) and the late fields; the gate's battle run unchanged with it
   off and its hash checked with it on (the real frames are the game's).
7. **The setting**, after the user's play.

## Results

**Step 1 measured (2026-12-14)** (`BT2_RUN_AHEAD_MEASURE=1`, `probe/run_ahead_measure.*`, guest memory write-watched
by `ee/watched_memory.*`; CPU fight, headless, 16x, widescreen, 3,000 flips, 2,925 fight frames):

| What | Measured |
| --- | --- |
| Guest memory written a fight frame | 264 pages median (1 MiB), p99 314, at most 387 (1.5 MiB). A save copies the pages written since the last into a shadow copy; a restore copies back those written since the save: about 2 MiB a frame, a fraction of a millisecond. |
| Where | Mostly 0x1600000 to 0x1BFFFFF (the fight's work areas) and 0x300000 to 0x5FFFFF (the VIF1 lists at 0x430600 and 0x530680, the game's data); one page a frame at 0x0, 0x1200000, 0x1300000. |
| The main thread at the fight's wait | One native call chain, 17 frames deep, in all 2,925 frames: the boundary holds. |
| Other guest threads at the wait | The same in every frame: 3, 5 and 6 waiting at 0x32EB88; 4 and 7 suspended at their entries (0x2EDE58, 0x2EE140; never run in a fight); 2 dormant. |
| The game's thread | 7.5 ms a fight frame (mean): run-ahead's second run of each frame costs about that. |

So the save fits easily, and the workers are always parked at the same site: like the main thread, their native
stacks are alike at save and restore, and their saved guest registers may be enough (step 3 becomes a check, not
fibers of our own, if the rerun check passes with them parked through frames in which they ran).

**Looked at again (2026-12-21; the user: "minimize input lag in this pass").** The levers short of run-ahead are
bounded (the [60 fps plan](../graphics/HIGH_FRAME_RATE_PLAN.md)): the early moment's margin (3 ms; 2 ms tried: most
of the late pictures back for 1 ms), the GS thread in two stages (about 1 to 2 ms, no fewer late pictures), the
native effect chains (GPU load only). The pad is already read at the start of the field the game reads it in, and
pictures go out when drawn. So the remaining lag is the game's own frames, and run-ahead is the one large cut;
steps 2 to 6 are several passes of work (every native service's save and restore, the renderer's GS memory on the
GPU, the rerun checks) and were not started in this pass: its usage allowance went to the Namek flicker and the
measurement. Next pass: step 2.

**Step 2 done (2026-12-22).** `ee/frame_save.*` saves the game's state at the fight's wait and puts it back:
guest memory by pages (a shadow copy kept up to date with the pages written since the last look; a restore copies back
those written since the save), the scratchpad, VU0, VU1's memories and registers, the main thread's registers, the
parked workers' registers and return stacks, and the runtime's records the game can see (threads, semaphores,
interrupt handlers, timers, DMA, VIF1 and GS registers, the SIF, the native services' small records: CRI channels and
players, files, the IOP heap and memory, the controllers). The rerun check (`BT2_RERUN_CHECK=<flip>[:<count>]`,
`probe/rerun_check.*`) runs each fight frame twice from the save and compares guest memory by page, the registers, the
GS input and the service requests (hashed in order).

| What (CPU fight, headless, 2,000 fight frames from flip 480) | Measured |
| --- | --- |
| Frames rerun byte-equal | 1,998 of 2,000. The two others (flips 505 and 506, the fight's opening) are exactly the frames that read GS memory back (2 readbacks each): the second run read what the first had drawn (170 pages at 0x17F1000). That is the renderer's GS memory, step 5. |
| A save | 0.44 to 0.6 ms (about 210 pages); the first save copies all 32 MiB (6 ms). |
| A restore | 0.5 to 0.7 ms. |

So step 3 holds as a check: the workers (the sound thread, the CRI helpers) run inside fight frames and their native
stacks are alike at save and restore; their registers and return stacks in the save are enough, no fibers of our own.
Step 4: with music and sound requests in those frames, the service replies came out equal without saving the sound
sampler; for run-ahead the sampler must still not play the ahead frame's sounds (a save of its voices, or its requests
held back in ahead frames). Next: step 5 (the renderer's GS memory), then step 6.

**Steps 3 to 6 done at 30 fps (2026-12-22; the user: "do all the steps now").** `probe/run_ahead.*`, opt-in with
`BT2_RUN_AHEAD=1`. The cycle at the fight's wait (`0x28C790`):

1. After a real frame, the state is saved (`FrameSave`, now with the sound mix and the sampler's voices) and the
   renderer keeps its GS memory (a GPU copy, queued on its thread). The next frame runs ahead: unpaced, silent (no
   field of sound is mixed for it), and with the pad held as the real frame read it (now `EeRuntime::pad_input_instead`: no
   pad script step and no new live input is taken in a frame ahead, so the real frame reads the same input).
2. At the frame ahead's wait its picture is shown, on the GS thread at the field's usual moment: the picture its own
   list drew, displayed as at its own flip (the game would show it at the flip after next). The state is restored, the renderer's GS memory put
   back, and the GS drawing registers sent again from the saved command sink (an A+D packet, TEX0 without a CLUT load).
3. The real frame runs, paced and heard; its flip is not shown (the frame ahead's picture was).

Run-ahead stops by itself where the fight's loop ends (two flips without the wait, or six fields), in free run (fast
forward, fast loading) and online.

| What (Release) | Measured |
| --- | --- |
| The gate's scripted fight with `BT2_RUN_AHEAD=1` (headless, VU1 verified) | VU1 kick hash `aeff76be1011da3b`, 724,712,690 VU1 instructions, 2,140,194 runs: exactly the baseline. 623 fight frames ran ahead; the real frames are the game's. |
| Pictures (CPU fight, headless, flips 700, 901, 1200) | Byte-identical with and without run-ahead. Without the GS memory put back after a frame ahead they differed (12 to 55% of pixels, at most 8 of 765): effects that build on the last picture saw it twice. |
| Rerun check over the CPU fight, with the sound mix and sampler in the save | 1,998 of 2,000 frames equal, as before (the two that read GS memory back; run-ahead puts the renderer's back). |
| Save, restore | 0.95 ms and 1.16 ms a frame in a window (1.1 and 1.2 ms headless with VU1 verified). |
| Press to picture (CPU fight in a window, 30 fps, Low input lag, 16x; a pad press every 100 fields, 28 presses) | First measured 26.2 ms sooner, showing the picture the frame ahead completed for the flip before (the latency log's `flip` lines). Since the 60 fps pass the frame ahead's own picture: 32.2 ms sooner on screen (median; p10 24.5, p90 35.0; `shown` lines matched to the presenter's). |
| Picture pacing (same run, 1,300 gaps) | Median 33.37 ms, none more than 2 ms off a frame, at most 35.3 ms (without run-ahead: 74 of 1,300 more than 2 ms off, at most 45.4 ms). 1,925 of 1,925 frames ahead's pictures shown. |
| Late fields | 892 of 3,785 fight fields late by more than 1 ms (at most 13.6 ms; without run-ahead 4): the game's thread runs two frames in one field's time. The pictures do not show it (above); the sound may (the window run was silent): the user's play decides. |

**Step 6 at 60 fps (2026-12-22; the user: "Do 60 fps next").** The in-between renderer records only the frames ahead
(`run_ahead::recording()`): the real frames' VIF1 lists and GS input are the same frames again. At each save the
recording of the last frame ahead closes into an in-between job, over the GS memory kept at that save; at the frame
ahead's wait the two pictures go out as 60 fps's early pair (`show_early_sixty`, now shared with Low input lag): the
in-between picture at the field's usual moment (finished up to two fields after the field's start: a frame ahead ends
late in its field), the frame ahead's own picture a field after it.

Found on the way: a picture of the frame ahead scanned out with no submit of its work before lacked the radar disc,
which looked like a picture not yet complete at the wait; with the submit (as every present does) it is complete.

| What (Release) | Measured |
| --- | --- |
| The gate's scripted fight with `BT2_RUN_AHEAD=1 BT2_SIXTY_FPS=1` (headless, VU1 verified) | Exactly the baseline (hash `aeff76be1011da3b`, 724,712,690 instructions, 2,140,194 runs). The verify count is twice the runs: the frames ahead are verified too. |
| Pictures (CPU fight, headless, 60 fps, flips 700 to 703, 901, 1200) | Main and in-between pictures byte-identical with and without run-ahead; the same counts (1,176 in-between pictures, 10 frames unpaired, 9 cuts, 15,178,662 words blended). At 30 fps the six main pictures, all from frames ahead, byte-identical too. |
| Press to picture (CPU fight in a window, 60 fps, Low input lag, 16x; 28 presses; `shown` lines matched to the presenter's) | 29.4 ms sooner on screen (median; p10 26.9, p90 33.3), main and in-between pictures alike. |
| Pictures (same run) | 1,925 of 1,925 frames ahead's pictures shown; 1,913 in-between pictures, 12 not ready (without run-ahead 1,912 and 11). Gaps: 3,841, 10 more than 2 ms off a field, at most 24.9 ms (without: 28, at most 46.4 ms). |
| Late fields | 1,120 of 3,785 fight fields late by more than 1 ms (without run-ahead 5): as at 30 fps (847 there in this pass), the game's thread runs two frames in a field's time; the pictures do not show it, the sound may (the window runs were silent). |
| Save, restore | 0.95 ms and 1.21 ms a frame. |

**Each frame once (2026-12-22; the user: less input lag must not cost frame drops or slowdowns).** The user watched the first
version beside v1.0 and found v1.0 smoother. It ran every fight frame twice, and on their recorded fight 43% of the fight's
fields came late by over 1 ms (v1.0: 4 of 6,687). The pictures' times on screen did not show a difference; the design was
replaced for the late fields. What the references do:

| Reference | Its way |
| --- | --- |
| RetroArch, run-ahead | Every frame twice or more: the first version here. |
| RetroArch, preemptive frames (`runahead.c`) | A state saved every frame; frames run again only when the input changed, without video or sound. |
| The BT3 port's rollback (`bt3r`, "render skip") | A frame run again drops its VIF1 and GIF work at the DMA; the game still sees every completion. |
| NetherRealm's rollback (GDC 2018, from a write-up) | Parts of the work left out of frames run again; the restore made cheaper. |

None of them limits a rerun that does not fit in the frame's time. The design now (`probe/run_ahead.*`):

1. At the fight's wait the state is saved and the next frame runs ahead, its sound kept.
2. At its own wait its picture is shown, then its fields are played: each waits for its deadline, is heard and reads the pad.
3. Input as the frame had it: the frame stays as the game's own. No restore, no second run.
4. Input changed: the save is put back and the frame's logic runs again, drawing nothing (`EeRuntime::drawing_skipped`),
   if that and the next frame ahead fit before the next deadline. A frame that read GS memory back is drawn again.
5. If they do not fit, the frame stands and the next one gets the input (a button let go meanwhile too): that press is as
   late as without run-ahead, and no field is late.

| What (Release; the user's first recorded fight to flip 4,500, their settings, window) | v1.0 | First version | Now |
| --- | --- | --- | --- |
| Fight fields late by over 1 ms, 60 fps (v1.0 and first version to flip 5,300) | 3 and 4 of 6,687 | 2,860 of 6,608 | 1 of 5,106 |
| The same at 30 fps | 0 (7 with this code's run-ahead off) | 2,747 of 6,608 | 12 of 5,106 |
| Fight pictures sooner than v1.0's, 60 / 30 fps (median) | | 23 / 28 ms | 32 / 36 ms |
| Frames whose input changed: run again / put into the next frame | | | 396 / 404 (30 fps 397 / 403) |

The pictures' times are not the input lag: a press gains only when its frame is run again. **Press to screen** (Start pressed on
scripted fields of a `BT2_START_BATTLE` fight, from the field that reads it to the first main picture sent to the window that shows
the pause menu closing; 11 presses a rate, 6 on a game frame's first field and 5 on its last; v1.0's side is calculated: the
frame that shows the press in a run without run-ahead, and v1.0's median time from flip to picture):

| Mean, ms | v1.0 (calculated) | Now (measured) | Presses a frame sooner |
| --- | --- | --- | --- |
| 60 fps, all | 78.8 | 61.5 | 6 of 11 |
| 30 fps, all | 61.6 | 38.1 | 8 of 11 |

An earlier run with all 11 presses on a frame's last field gained in 1 of 11 (60 fps) and 2 of 11 (30 fps): the gain is in the
first field's presses (12 of 12), and a last field's press is mostly as late as in v1.0. The time from sending a picture to the
panel and the controller's own delay are not in these numbers.

At 30 fps the late fields are few but not v1.0's none: not yet at the user's bar.

The scripted fight, headless (every rerun done): with
`BT2_RUN_AHEAD_REDRAW=1` the baseline's hash; without it 109 s of sound and 30 of 30 pictures identical to a run without
run-ahead (11 reruns only).

Replaced the same day (below).

**Each picture at its list (2026-12-22; the user: "make every press gain, also make the slowdowns better than 1.0, consult bt3 as
well").** The BT3 port (`bt3r`) skips the drawing of a frame it runs again and copies all of memory for its saves; it still runs the
frame again. The trace above showed that no rerun is needed ("What it is").

| What | Result |
| --- | --- |
| Exactness | The gate's scripted fight with it on: the baseline's hash, runs and instructions, nothing extra. The user's recorded fight headless to flip 3,300 (off and on, 30 and 60 fps): 86.7 s of sound without a different sample, equal VU1 runs and instructions, 21 of 21 pictures. |
| Press to screen (as above: 11 presses a rate, 6 on a frame's first reading, 5 on its last; v1.0's side calculated) | 60 fps 48.5 ms on average (v1.0 78.8), 30 fps 32.5 ms (61.6). All 22 presses 25 to 33 ms sooner. |
| Late fight fields (over 1 ms), the whole recorded fight, of 6,687 | 60 fps 0, 1, 0 (v1.0 3, 4); 30 fps 0, 0 (v1.0 0). |
| Picture gaps more than 2 ms off, flips 1,960 to 5,250 | 60 fps 27, 28, 16 of 6,579 (v1.0 26, 22); 30 fps 28, 22 of 3,289 (v1.0 55). |
| Gaps over 1.5 fields | 60 fps 6, 6, 2 (v1.0 3, 1), the longest 33.5 ms (27.3): nearly all one in-between picture whose GPU work took about 11 ms or more, the late pictures of the [60 fps plan](../graphics/HIGH_FRAME_RATE_PLAN.md), cause not known. 30 fps 1, 0 (v1.0 0), 54.5 ms. |

**The processor's wake-up.** At first 8 to 39 fight fields were late, the thread running all the while and the logic taking two to
three times as long. The logic now starts right after a field in which the whole processor was nearly idle; Windows' Balanced plan
probably slows it there. With the wait's last 10 ms spent awake instead of 6 (`FramePacer::run_ahead_wake`, only while run-ahead is
on in a fight) none were (17 ms: none; 6 ms again in between: 16). A higher priority for the game's thread changed nothing and was
not kept.

Windows' write watch is no longer needed, so nothing known keeps it from Linux; not tried there.

Next: the user's play, then the setting (step 7).

## Not in scope

Save states for players (dropped by the user, [launcher plan](../launcher/LAUNCHER_PLAN.md)); online rollback (it
would use the same saves: [online plan](../online/ONLINE_BATTLE_PLAN.md), step 4).
