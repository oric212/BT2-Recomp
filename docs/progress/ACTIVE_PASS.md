# Handoff

Updated 2026-12-21. The state for the next pass; finished work with its numbers is in the
[December history](2026-12.md), the overall state in [PROG.md](../PROG.md), the order of work in the
[implementation plan](../project/IMPLEMENTATION_PLAN.md#next).

## State

- **Branch:** `master`. Release v0.6 (2026-12-14) is the last release.
- **Gate:** passed 2026-12-21 14:28 with Kaio-ken's colours, the Namek pairing and the smoke (battle hash `aeff76be1011da3b`, 31 of 31
  comparisons).
- **Priority** (the user, 2026-12-09): frame times, input lag and even pictures at 60 and 30 fps; then players'
  glitches. **How** (the user, 2026-12-15): use the benchmark to find what causes the slowdowns and fix those causes
  broadly, not one stutter at a time; refactor where it helps; silent windowed replays are fine for testing.

## The pass: stutters in the user's recorded fights

**The benchmark:** the user's 7 fights at their settings, `work/perf/bench60-20261215-115121/` (`pad.txt`,
`latency.log*`, `run.log`; local only). Numbers in [PROG.md](../PROG.md), "The 60 fps benchmark".

**Done 2026-12-15:**
- **Replays time like live play.** Fast loading read silence after the player's volumes, so the silent replays
  (`BT2_MASTER_VOLUME=0`) ran fight starts free. Fixed in `services/audio_mixer.h` (`audible`, before the volumes).
- **Deferred GS readbacks kept** ([readback plan](../plans/graphics/GS_READBACK_PLAN.md), "Deferred readbacks"): the
  game's copies of the shown picture at fight starts no longer wait for the GPU queue. Full replays: 4 of the 19 copy
  moments over 20 ms against 15 synchronous (live 14). `BT2_SYNC_READBACKS=1` gives the old behaviour; the
  paraLLEl-GS patch `tools/graphics/gpu/parallel_gs_deferred_readbacks.patch` is in `config/parallel_gs.lock.json`.

- **GPU memory made ahead for fights** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Memory grown
  mid-fight"): renderers growing GPU memory mid-fight (a 64 MB block from the driver, 2 to 6 ms under Granite's
  memory lock) made in-between pictures late. `gs/gpu/gpu_memory_reserve.*` makes the blocks at the load before a
  fight and gives them back 5 s after it; Granite patch `tools/graphics/gpu/granite_memory_reserve.patch` in the lock.
  The start table is the most the user's 7 fights used; the user's aim is about 6 GB of video memory in use.
- **GPU memory calls without waits** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "GPU memory calls
  without waits"): each fight's longest gap (29 to 37 ms) was a recycled 64 MB host-visible block mapped again under
  Granite's memory lock (19 to 21 ms, the other renderer waiting). Granite patch
  `tools/graphics/gpu/granite_memory_without_waits.patch`: blocks stay mapped for life (the reserve's mapped as made),
  memory freed under the lock is freed after it. No lock hold over 2 ms in any fight. The committed
  `granite_memory_reserve.patch` had one wrong context line in `device.hpp` (it applied only to the old checkout); fixed,
  and the whole stack now round-trips with `fetch_parallel_gs.py`.

**Done 2026-12-21, fifth pass: Kaio-ken, the destroyed Namek's fountains, smoke.**
- **Kaio-ken with HD textures** ([HD plan](../plans/graphics/HD_TEXTURES_PLAN.md), step 9): the variant's colours fitted to the
  game's; patch `parallel_gs_replacement_recolour.patch`, the last in the lock.
- **The fountains and the sky** in in-between pictures ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "The destroyed
  Namek's fountains"): what stands still in the world goes through the in-between camera; the blend no dearer than before. The user saw the top
  row flicker in the test window: the sky's cut edge moved into the frame, fixed before the commit.
- **Paced replays** of fights 1 and 2 level with the build before ([December history](2026-12.md)).
- **Smoke** soft where it meets the scene, with finer detail ([hybrid plan](../plans/graphics/HYBRID_RENDERING_PLAN.md), step 3).
- **The build folder held an older program from about 12:10 to 12:23** that day (restored before the gate, whose Release run
  tested it); the scripted fight was run again at 12:24 with the right one, same hash. Before a gate: delete
  `bt2-entry-probe.exe` if it was swapped, or Ninja takes it as built.
- Waiting: the user's look at all three (`work/frames/kaioken/`, `namek-fountains/`, `smoke/`).

**Done 2026-12-21, fourth pass: the margin, the threads, text and the HUD.**
- **5 ms margin** for early in-between pictures; core sharing ruled out; the slow pictures have no single cause
  ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "The margin at 5 ms").
- **Text with HD textures** ([HD plan](../plans/graphics/HD_TEXTURES_PLAN.md), "Outlines and edges of replaced 2D art"):
  patch `parallel_gs_replacement_edges.patch`, the last in the lock.
- **The fight HUD** ([image quality plan](../plans/graphics/IMAGE_QUALITY_PLAN.md), step 12): about the screen's edges, the
  clock's digits, a super attack's name.
- Waiting: the user's look at all three, and a fight for the 2.3 ms. Not checked: dialogue text and edge smoothing's effect
  on text, two-player split screen with the HUD at the edges. Run-ahead not started.

**Done 2026-12-21, third pass: the effect chains native** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "The
effect chains native"): `filtered-layers` (new) and `screen-layers` (extended) draw the depth of field's and bloom's
large passes; about 21% less GPU time a fight frame in the main renderer, GS memory the same. The native pass hook now
finishes the texture uploads of the render passes it takes (`parallel_gs_native_pass_textures.patch`). Not measured: the
in-between renderer's share, 2x and 8x. **Input lag was not touched:** run-ahead's step 2
([run-ahead plan](../plans/ee/RUN_AHEAD_PLAN.md)) is next for it. Waiting: the user's look at a fight.

**Done 2026-12-21, second pass: the destroyed Namek's flicker** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md),
"The destroyed Namek's flicker found"): the lava plane now moves with its mesh in in-between pictures
(`vu/gs_packet_blend.cpp`: pairing by texture place first, partly paired meshes moved by their shared corners, a vote
at shared corners). **Not fixed** (the user played it, 2026-12-21: "slightly better than before"): open, a picture fault, not a timing one. Left: thin slivers of lava in fast
camera moves (CPU fight stage 15, flips 704 to 716). Input lag and the effect chains were examined, not built
(run-ahead step 2 is next for lag; the chains' per-pixel form is written in the 60 fps plan). The frame-time
comparison before and after is PROG.md's Numbers. Scratch of this pass:
`C:\Users\oric2\AppData\Local\Temp\claude\s\605758000622\scratchpad` (`run_bench.sh`, `stats.py`, `namek/runx.sh`,
`namek/odd.py`: the in-between score, `namek/ana.py`: a DIRECT block's units by kind).

**Done 2026-12-21: the glow stutter** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "The glow stutter
found"): the in-between picture's GS packet blend (`vu/gs_packet_blend.cpp`) searched each glow triangle's partner
among hundreds; now outward from its x with an early stop, byte-identical output, 8.2 to 1.5 ms on glow frames and
47 to 2.1 ms after fight 3's super attack (60 fps no longer rests there for 6 s). Waiting: the user's play.
**Next, asked by the user:** a whole frame's GPU cost, by a plan first ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md),
"Next for a whole frame's GPU cost"): the effect chains native (done, above), the in-between renderer reusing the
main renderer's uploads and palettes. Scratch helpers of this pass: `C:\Users\oric2\AppData\Local\Temp\claude\s\591508161373\scratchpad`
(`run_bench.sh`, `replay_env.py`, `blend_bench.cpp`: times the blend on `BT2_VIF1_DUMP` folders and hashes it;
the dumps in `work/vif1-glow/`).

**Next** (the implementation plan's items 1 to 3):
1. The user plays a few fights: whether the hitches 1 to 3 s into each fight are gone, and the mid-fight ones fewer.
2. **Revised 2026-12-20** (the user: clock steady and high in their fights, 90% load unreasonable, still stutters):
   the half clock does not reproduce with the card's own clock read (`tools/perf/gpu_clock_log.py`); the GPU works
   44% of each frame with both renderers; two thirds of late pictures are the in-between picture's processor work, a
   fifth GPU work queued late ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "The GPU's load measured",
   with the revised order). The 2026-12-15 work, `screen-layers` (on by default) and the compute `fighters` pass (off) with their test, is
   committed with the user's word of 2026-12-20 ("commit all after gate").
   **Step (a) looked into the same day** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Step 1 looked
   into"): late in-between pictures are the tail of a pipeline bound by the second renderer's GS thread (about 8.5 ms a
   picture of a 16 ms budget), with the same data as on-time frames; not scheduling (above-normal priority: no change in
   four alternating runs). The bound of the largest cut (the second renderer without texture names) made the work
   3 ms faster but not fewer late: the shown moment follows the 99th percentile. **Done:** the early
   moment's margin 3 ms instead of 1: early pictures late 59 to 21 in two replays each, gaps over 2 ms 14.4 to 8.7 a
   minute, pictures 2.2 ms later. Committed with the gate; waiting: a fight played by the user
   (the 2.2 ms and the stutters).
   **Then the six further ways** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "The ways tried"): the
   pipeline list completed (compiles while drawing 2 a session from 8 or 9); the gap at flip 2,216 a
   camera cut whose main picture is late on the GPU; the compute queue's priority and a cheaper ink-band tried, no
   gain, reverted; the native layers' refusals measured (the rest of the effect passes need the native fight plan's
   step B); the two-stage GS thread not started. Bounded the same day: neither less GPU shading (4x) nor a faster GS thread
   gives fewer gaps; way 5 is for GPU load, way 6 for about 2 ms of input lag.
   **GPU load, 2026-12-20 evening** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "The native passes'
   GPU cost"): ink-band and ink-edges made cheaper with the same output (main renderer 9.9 to 8.7 ms a fight frame;
   about 2.3 ms less GPU per game frame with both renderers); glow tried, no gain. Next for GPU load: which of the
   small passes are the HUD's (the user asked), glow's shading, the blur chains (native plan step B). Late pictures
   did not change with the load.
   **Then, the same night:** the HUD costs nothing measurable; glow shaded per 2 x 2 samples at 16x (0.80 to 0.54 ms
   a call; the user: "looks fine"); late pictures no more frequent on glow frames, and no fewer with the cheaper
   glow beyond the runs' spread. Waiting: the user's fullscreen play, whether stutters still come with glow there.
   **Experiments run from copies** of `bt2-entry-probe.exe` (the scratch `replay_env.py` takes `EXP_EXE`); the
   Release folder keeps the committed build, which the user plays from.
3. Mid-fight in-between pictures 2 to 5 ms late: heavy frames' in-between work (its GS thread's time follows the
   frame's draw data; the early-times CSV's GS columns count since the last early picture, so after an unpaired frame
   they cover two frames), then GPU work or copies finishing late.

**Replaying the benchmark windowed and silent** (about 12 minutes for all fights; times like live play):
`replay.py`'s variables plus `BT2_VIEWER=1 BT2_VIEWER_CLOSE=1 BT2_AUDIO_DEVICE=1 BT2_MASTER_VOLUME=0
BT2_VARIABLE_REFRESH=1 BT2_LATENCY_LOG=<file>` and without `BT2_VIEWER_STATS` (add `BT2_VIEWER_FULLSCREEN=1` for
fullscreen); `BT2_FRAME_LIMIT=2700` stops after fight 1's start. Then `latency_report.py <file> --fights`. Scratch
helpers (not committed) in `C:\Users\oric2\AppData\Local\Temp\claude\s\544818068675\scratchpad`:
`replay_env.py <bench> <flips> KEY=VALUE...` (`KEY=-` removes one), `stretch.py <log> <first> <last>`,
`at_flips.py <logs>` (the worst gap at each of the 19 readback flips), `run_bench.sh <name> [KEY=VALUE...]` (a
replay with all logs; `FLIPS=<n>` stops early), `classify2.py <log>` (each late picture's cause from the picture
line and the early-times CSV), `abreport.py <runs>` (fight 1's first 40 s).

## Open from the user's play

- **The destroyed Namek's flicker at 60 fps:** the fountains and the sky fixed 2026-12-21 (fifth pass), not yet seen by the user. If
  they still see it: thin slivers of lava in fast camera moves are left (CPU fight, stage 15, flips 704 to 716).

## Waiting for the user

- **Text, the HUD at the edges, the clock and the attack name** (2026-12-21; `work/frames/text-edges/`).
- **A super-attack fight at 60 fps:** whether the camera-cut hitches are gone (fixed 2026-12-14).
- **This week's fixes in play:** the health bar on hits, the radar as a fight starts, the fight intro at 60 fps,
  early 30 fps fight frames with Low input lag, the settings tabs (`work/frames/launcher-tabs/`).
- **The fight HUD in widescreen:** whether the story map, results and menus should stay stretched.
- **Beam struggles by buttons:** "beatable, not too easy" ([plan](../plans/input/BEAM_STRUGGLE_PLAN.md)).
- **The look:** sharper effects (`work/frames/sharp2/`), the outline on far fighters, rendering above 16x for 4K.
- **HD textures:** Burter's lines, Frieza's dome, Turles' face; F8 right after a glitch saves a record.
- **Menu pauses:** another approach than the two offered ([responsiveness plan](../plans/ee/RESPONSIVENESS_PLAN.md)).
- **Not tried by a player:** DualShock 4 and 8BitDo pads, two pads for 1P vs 2P, online with the release download.
- **Their decisions:** a matchmaking server, rollback.

## Useful ids

Fighters: Goku 0, Frieza 27 (first form), 28, 29, 30 (final), 31 (Full Power), 32 (Mecha); Burter 24, Jeice 25;
Ginyu 22, Recoome 23; Dodoria 20, Zarbon 21. Stages: 13 Namek at night (with houses), 0 the Wasteland.

## How the user runs things

- **Game folders** next to `bt2-game.exe` (`build\probe\Release`): `data` (disc image; the HD pack in its own
  subfolder of `data\textures`), `saves` (one folder per card), `user\settings`, `user\last-run.log` (the user's own
  runs on this PC write `D:\Cs\Cpp\BT2-Recomp\user\last-run.log`).
- **Their settings:** fullscreen at window scale 4, integer scaling, 16x, HD, widescreen, HUD at 4:3, 60 fps, HD
  outline, light depth of field, edge smoothing, Low input lag, Variable refresh rate, fast loading, quick start,
  struggle buttons, memory card "Card 2".
- **Their PC:** Core i9-10900K, Radeon RX 9070 XT; main screen 3840 x 2160 at 144 Hz (HDR, FreeSync), a second screen
  1440 x 2560 at 144 Hz to its left. They keep using the PC during runs.
- **Recording a session:** `bt2-game` passes `BT2_PAD_RECORD` and `BT2_LATENCY_LOG` on.

## How to run (automated)

- **Gate:** `python tools/gate/run_gate.py --disc <iso>`; only for a change that is kept.
- **The benchmark:** `python tools/perf/latency_report.py <latency.log> --fights`; replay headless with
  `python work/perf/bench60-20261215-115121/replay.py work/perf/bench60-20261215-115121` (about 5 minutes; writes
  `replay-<time>/run.log`; keep `replay-20261215-120500`, delete the others after a pass).
- **Where time goes:** `BT2_SAMPLE_PROFILE=<file>` with `BT2_SAMPLE_FROM`/`BT2_SAMPLE_TO` (flips),
  `BT2_SAMPLE_GS_THREADS=<prefix>`, `BT2_SAMPLE_THREAD=presenter:<file>;gs:<file>`; read with
  `tools/perf/profile_report.py <file> build/probe/Release/bt2-entry-probe.map`. `BT2_FIELD_LOG`, `BT2_GPU_PASS_TIMES`,
  `BT2_STATE_HASH`, `BT2_READBACK_DUMP`: [TOOLS.md](../guides/TOOLS.md).
- **GPU use per process:** `Get-Counter '\GPU Engine(*engtype_3D)\Utilization Percentage'`, summed by `pid_`.
- **The CPU fight:** `BT2_START_BATTLE=0,1,0` with `run_startup_probe.py --config Release --frames 2000 --pad-script ""`;
  with HD `BT2_HD_TEXTURES=<absolute path of the pack subfolder>`; a story fight `BT2_START_EPISODE=0,0,marker:14`.
- **The display's side:** PresentMon (`C:\Program Files\AMD\CNext\CNext\PresentMon-x64.exe`) without elevation when
  started after the game's process exists: `--process_name bt2-entry-probe.exe --output_file <csv> --timed 25
  --terminate_after_timed --delay 20 --stop_existing_session --session_name bt2pm`; a killed capture needs
  `logman stop bt2pm -ets`.
- **Whether Windows composes everything:** a minimal D3D11 borderless fullscreen program with PresentMon tells the
  system's part from the port's (the one used on 2026-12-10 was a scratch file: flip-discard, sync interval 1 or 0).
- **Saving:** `BT2_CARD_FOLDER=<card folder>`; the title's New Game with Yes to "create a save file" (pad script: the
  gate's starts, then `2500:cross,2650:left,2700:cross`). Original saves: `tools/saves/card_image.py` reads PCSX2 card
  images, `import_save.py` `.cbs` files.
- **Online over loopback:** `BT2_NET=host:7411` and `BT2_NET=join:127.0.0.1:7411`, each its own `--report` and
  `--pad-script` (two runs at once are allowed here).
- **Input delay:** `session.py ... --set %101A60:1:a0=0,a2=0,a3=1 --set %101AB0:1:a2=0 --set %101AF8:1:a3=0 --log "@102EE0:700,word=3B0C2C[,press=480/2/3B0C2C/4000]" --log @102F08:700,word=3B0A84,word=3B0A80,sum=430000-457000,sum=1100C000-11010000,sum=530000-557000 --until @102F08` (about 4 minutes); the port: `BT2_START_BATTLE=8,120,9,23 BT2_START_BATTLE_PLAYER=1 BT2_EE_CALL_SUMS="<file>:102ee8,102ec8:3b0c2c:430000-457000:1100c000-11010000:530000-557000"`, frame 480's read at field 1489; then `input_delay.py`. Presses during the intro (before frame 471) do nothing.
- **PCSX2 comparison sessions:** `tools/pcsx2_compare/session.py` with the PCSX2 copy, BIOS and card copy under `work/pcsx2-capture/ai-think-before-200/` (`package/pcsx2-qt.exe`, `profile/PCSX2/bios/scph39001.bin`, `profile/PCSX2/memcards/Mcd001.ps2`); about 200 s to the demo battle, which `--site %101A60:1:1:1 --edit %101A60:a0=0,a2=0,a3=1` makes a full versus battle; end with `--until <site>`; each checkpoint 32 MB under `work/pcsx2-compare/`; then `compare_calls.py --session <name>` ([TOOLS.md](../guides/TOOLS.md#comparing-with-pcsx2)).
- **VU1 against PCSX2:** `session.py ... --site "@102ED8:300:3:300:after" --site "@102EE0:300:3:300" --until "@102EE0"` (add `--vu1-interpreter` for PCSX2's VU1 interpreter); `compare_calls.py --session <name>` replays each kick and lists VU1's data memory; compare against the `@102EE0` checkpoint when PCSX2's chain may not have ended at "after" (D1_CHCR in `hardware.bin` word 25).
- **The service log:** `session.py ... --site %101A60:1:1:1 --rpc-log 1000000 --until %101A60` (about 200 s); the port: `BT2_CARD_FOLDER=<absolute copy of work/pcsx2-compare/card-pcsx2> BT2_RPC_LOG=<absolute file>` with `run_startup_probe.py --config Release --frames 3000 --pad-script ""`; then `rpc_compare.py --session <name> --port <file>`.
- **A replay's draws:** `BT2_GIF_DUMP=0:2:<absolute file>` in the environment of `gs_compare.py` (or the replay), then `gif_dump_draws.py <file> --registers`.
- **GS memory against PCSX2:** `session.py ... --site "@102ED8:300:1:1" --site "@102F08:300:1:1" --save-state "@102ED8" --save-state "@102F08" --until "@102F08"`, then `gs_compare.py --session <name> --call "@102ED8-300-before" --settled "@102F08-300-before"` (about 1 minute; pictures in `work/frames/pcsx2-compare/`). Compare at the frame's end: PCSX2's GS may still be drawing just after the kick.
- **The port along PCSX2's route:** `BT2_CARD_FOLDER=<absolute copy of work/pcsx2-compare/card-pcsx2>`, `BT2_EE_CALL_SET="%101A60:1:a0=0,a1=23,a2=0,a3=1;%101AB0:1:a2=0;%101AF8:1:a1=72,a2=0,a3=0,t0=0,t1=0,t2=1,t3=1;%101AF8:2:a1=1080,a2=0,t0=0,t1=0,t2=1,t3=1;%24AF50:1:a0=9"`, `BT2_EE_CALL_RAM=<absolute file>:102ef8:1`, `run_startup_probe.py --config Release --frames 14000 "--pad-script="` (the call comes at field 11,199); then `loaded_data.py --pcsx2 work/pcsx2-compare/loaded/step-b-1-before --port <file>`.
- **Loaded data:** the port's RAM with `BT2_EE_CALL_RAM=<absolute file>:102ef8:1` and the starter's battle (`BT2_START_BATTLE=8,120,9,23 BT2_START_BATTLE_PLAYER=1`, field 531); `loaded_data.py --pcsx2 work/pcsx2-compare/loaded/step-b-1-before --port <file>`. In PowerShell an empty pad script is `"--pad-script="`.
- **Pictures:** `BT2_GPU_GS_SNAPSHOT="<flip>:<absolute path>.ppm;…"`; 60 fps: `BT2_SIXTY_FPS_SNAPSHOT`, `BT2_SIXTY_FPS=check`; what the screen got: `BT2_PRESENT_DUMP`. Other tools: [TOOLS.md](../guides/TOOLS.md).
- **Releases:** `python tools/build/package.py` (the name from `git describe`: tag the commit first), then
  `python tools/build/smoke_package.py --package dist/<name> --disc <iso> --settings user/settings` (runs the game
  40 s and closes it), then `gh release create <tag> dist/<name>.zip --notes-file docs/guides/release/RELEASE_NOTES_<tag>.md`.

## Rules learned the hard way

- **Rebuild Release (all) before handing a build over;** a build fails to link while a game window is open.
- **Measure at the user's settings and content;** headless for processor work, the window for what the player sees;
  a silent replay times like live play only since the fast-loading fix (2026-12-15): check a new replay setup against the live log before trusting it.
- **Show a timing change helps before the gate;** an exact change without a gain is not kept.
- **Smoothness is judged on the display's side** and runs of the same setup can differ: repeat a run before believing
  a change.
- **Every VU1 or VIF1 change keeps the gate's baseline** (`tools/gate/battle_run.py`).
- **The graphics device's lock couples every thread:** change the frame only at the flip, a readback or a picture shown.
- **Paths given to the probe are absolute** (the HD pack, snapshots, cards); the HD pack's path is its subfolder.
- **The Release probe links incrementally:** after editing a `bt2-ee-runtime` source, delete
  `build/probe/Release/bt2-entry-probe.ilk` before building, and check a new string is in the executable.
- **A new patch is made against the real stack:** rebuild the files before it from the pinned revision with every
  listed patch applied (`git apply --include=...`, LF line endings), diff against the checkout, then check that
  `fetch_parallel_gs.py` takes the whole stack off and puts it back. A patch made against a hand-rebuilt file can apply
  only to the old checkout.
- **Timing Granite's memory lock** (each hold and wait over 2 ms, with the allocator's driver calls) found the
  memory stalls in one run; a diagnostic only, kept out of the patches.
- **Granite and paraLLEl-GS changes are patches** listed in `config/parallel_gs.lock.json`, applied in the local
  checkout `work/dependencies/parallel-gs-cc6184af7e0c`: to build without one, `git apply -R` it there.
- **`git stash -u` takes untracked patch files with it;** read them back with `git show 'stash@{0}^3:<path>'`.
- **Shell heredocs corrupt backslashes;** write such files with the file tools.
- **PCSX2 sessions:** the software renderer on one thread; a stub's data on a page apart from its code; ask only for
  checkpoints that will come, or end with `--until`.
