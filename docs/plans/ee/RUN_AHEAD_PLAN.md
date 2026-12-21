# Run-ahead

The last step of the [responsiveness plan](RESPONSIVENESS_PLAN.md) (step 8), started 2026-12-14 at the user's word
("do input lag"). Press to screen is now 69 ms at 60 fps and 77 ms at 30 fps with Low input lag (PCSX2: 108 ms); the
rest is the game's own: it reads the pad in one frame and shows the result frames later. Run-ahead hides one game
frame of that: about 33 ms off every press.

## What it is

At each fight frame the game runs one frame further than it shows, with the current input, and that further frame is
what the screen shows; then the game is put back to the frame before. In order, at frame boundary N:

1. **Save** the whole game's state (below).
2. **Run frame N + 1** with the current input; its picture is the one shown; its sound is not played.
3. **Restore** the save, and run frame N + 1 again "for real" next time, with whatever input then holds.

Whatever the game would show one frame after a press now comes one frame sooner. Fights only (the user plays them for
the feel; menus and films need nothing). Opt-in at first (`BT2_RUN_AHEAD=1`), a setting once it holds.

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
4. **Services:** each native service's save and restore, a test each; the rerun check over a whole fight.
5. **The renderer:** its GS memory saved and restored on the GPU; the rerun check on pictures.
6. **Run-ahead:** one frame, fights only, `BT2_RUN_AHEAD=1`; sound from the real frames only; measured with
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

## Not in scope

Save states for players (dropped by the user, [launcher plan](../launcher/LAUNCHER_PLAN.md)); online rollback (it
would use the same saves: [online plan](../online/ONLINE_BATTLE_PLAN.md), step 4).
