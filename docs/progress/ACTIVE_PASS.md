# Handoff

Updated 2026-12-15. The state for the next pass; finished work with its numbers is in the
[December history](2026-12.md), the overall state in [PROG.md](../PROG.md).

## State

- **Branch:** `master`, pushed. Release v0.6 (2026-12-14, `dist/BT2-Recomp-v0.6.zip`) is the last release;
  everything since is unreleased.
- **Gate:** passed 2026-12-15 12:14 on this pass's code (battle hash `aeff76be1011da3b`, 31 of 31 comparisons).
- **Priority** (the user, 2026-12-09): frame times, input lag and even pictures at 60 and 30 fps; then players'
  glitches. Order: the implementation plan's [Next](../project/IMPLEMENTATION_PLAN.md#next).
- **Standing rule** (the user, 2026-12-13): before building something costly per frame, weigh a native hook at the
  game's own function against it, in cost and robustness (AGENTS.md).

## The 60 fps benchmark: the user's recorded fights (2026-12-15, latest)

The user played 7 fights at their settings with input recorded: `work/perf/bench60-20261215-115121/` (`pad.txt`,
`latency.log*`, `run.log`, local only). This is the benchmark for input delay and frame times at 60 fps (the user).
Fights: 99.07% of gaps within 1 ms of a field, 13.0 a minute more than 2 ms off, 24 longer than 1.5 fields (mostly
1 to 3 s into each fight, where the game's own fields come 4 to 8 ms late), the longest 33.5 ms; table in
[PROG.md](../PROG.md), "The 60 fps benchmark".

- **Measure a live session:** `python tools/perf/latency_report.py <latency.log> --fights` (and without `--fights`
  for flip to display).
- **Replay it silently** (the user wants replays without a window or sound): `python
  work/perf/bench60-20261215-115121/replay.py work/perf/bench60-20261215-115121` (headless, about 5 minutes, a copy of
  the memory card, the user's settings as `bt2-game` sets them; writes `replay-<time>/run.log`). Exact against the
  live run (HUD pieces, texture uploads, palette loads equal). The display's rhythm needs a windowed replay (ask the
  user first).
- **Next:** the late game fields early in each fight (flips 2,159, 6,365, 6,389, 12,841, 12,858, 21,485, 21,502:
  30,000 to 60,000 game calls each), fight 4's first 0.3 s at 30 pictures a second (flips 10,640 to 10,647), then the
  in-between pictures 2 to 5 ms late mid-fight.

## Late in-between pictures (2026-12-14)

The user: 60 fps fights "looked uneven". Measured on the CPU fight at their settings: about one in-between picture
every 1.5 s drawn 4 to 13 ms late, delaying the frame's picture after it too. Now the frame's picture keeps its moment
and the in-between threads run at normal priority when the game has its own core (gaps over 2 ms off 38 to 27, the
worst 29.9 to 26.0 ms; [60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Late in-between pictures").
Then the cause: frames with a fighter drawn a second time (an afterimage) took 9 to 19 ms to pair; now 0.3 to 1.8 ms
with the same result (pictures over 3 ms late 19 to 8; PROG.md, "How even 60 fps is"). The user's own fights,
measured (fullscreen, 5.4 minutes, `work/perf/user-fight-20261214-193913/`): 98.9% of fight gaps within 1 ms, 15 a
minute more than 2 ms off; most late pictures follow fields the game finished late. **Next:** the in-between pictures
after late game fields, the renderer's submit waiting 14 to 25 ms, the 49.8 ms gap (the frame's picture twice), then
the one remaining slow pairing (flip 1,209). **Waiting for the user:** a look at a
fight; a fight of theirs with `BT2_LATENCY_LOG` would show their own cadence.

## 120 fps removed (2026-12-14)

The user: "there are visual artifacting, i think we should scrap this 120 fps mode", then "remove it completely"
(never released). "Battle frame rate" is 30 or 60 again; `fights_120_fps`, `BT2_IN_BETWEEN_PICTURES`, the redraws and
the presenter's five scheduled pictures are gone, and the line is out of the user's settings file. Why and what was
measured: [60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Removed". 60 and 30 fps are as before.

## Earlier the same day: settings as tabs

The user: "too much clutter" in the launcher's settings, "condense the settings text and amount". Settings is one screen
of five tabs (Display, Picture, Controls, Sound, Game), one-line notes, a few entries folded into values; the settings
file unchanged ([launcher plan](../plans/launcher/LAUNCHER_PLAN.md), "Settings as tabs"). **Waiting for the user:** a
look at it (pictures in `work/frames/launcher-tabs/`). The FPS counter (the user: "still flickers", twice) now
averages two seconds and holds its number until the rate is 0.75 away (`host/frame_rate_display.h`); on the recorded
120 fps fight it changes only at real dips; since the user's ask it notes every quarter second over the last second.
Its black box showed the picture through in blocks: the two blits into the swapchain now have a barrier between them;
the user saw it solid (2026-12-14).

## The pass before: run-ahead planned, step 1 measured

The user: "do input lag". [Run-ahead plan](../plans/ee/RUN_AHEAD_PLAN.md) written; step 1 measured (`BT2_RUN_AHEAD_MEASURE`):
a fight frame writes about 1 MiB of guest memory, the fight's wait (0x28C790) is reached by the same native call
chain every frame and every worker is parked at the same site there. **Next: step 2**, the save and restore of guest
memory (a shadow copy updated from the written pages) and of the runtime's records, with the rerun check
(`BT2_RERUN_CHECK`): the inventory of `EeRuntime`'s about 600 members, its services and the sound sampler, which of
them a fight frame changes.

**Menu pauses (open).** The user sees the frame rate drop when scrolling menus and stopping. Measured in the main
menu: the game itself does not flip for 9 fields while its loader reads and decodes a new entry (one step a field,
mostly idle); details in the [responsiveness plan](../plans/ee/RESPONSIVENESS_PLAN.md), "Menu pauses when an entry
changes". The two fixes offered (those fields run free with their sound queued ahead; fewer fields for the loader)
were declined as compromises; the user asked for another approach. Not yet done: the original's pause measured in
PCSX2 (`--log @3140a8` for the pad, `@320148` reads, a stop site at the decoder call `@24bf18`; do not put a `--site`
on 0x28BDA0 with `--pad-script`: the two stubs share that entry and the game hangs).

## Earlier: cuts repeat, earlier rests, fewer copies

The user's "do 3 4 and 6 7 and 8". Done: camera cuts repeat their picture at the in-between moment (7); the
in-between pictures rest from the first sign of falling behind, D8 step 3 (3); the in-between thread copies only the
blocks it changes (6). Not done: 120 fps (4): at 16x it does not fit a frame (about 32 ms of thread time, four main
pictures of GPU time); it needs the user's choice of a lower super-sampling for it, or the BT3 port's cheaper
in-between pictures first. Input lag (8): Low input lag was already on by default; what is left is run-ahead, a
subsystem that needs its own plan. D8 step 2 (no wait at all) not built. Numbers in the [history](2026-12.md).

## Earlier (2026-12-14): cheaper in-between pictures measured

D8 skipped at the user's word. Item 3's "redraw only what moves" measured and dropped: the camera moves every fight
frame, only 5% of the drawing data repeats, the changed drawing covers the whole screen in 98% of frames
(`BT2_SAME_OUTPUT_LOG`, [native fight rendering plan](../plans/graphics/NATIVE_FIGHT_RENDERING_PLAN.md), "Redraw only
what moves"). Two native passes no longer read the environment per render pass (about 2% of each GS thread). Left in
item 3: the 1.95 MB of texture uploads each frame repeats (texture names already shared by page content), the
in-between thread's copies (off the picture's path). Fighters blurry far away: the game draws the same model and
textures at every distance without mip levels; only more samples help (the user's decision on image quality step 8).
Items 4 to 6 and 9 wait for the user (play, a screen without VRR, decisions).

## Earlier (2026-12-14): camera cuts in the user's super-attack fight

The user played one fight with super attacks (`work/perf/play-20261214-070929/`, their settings): no late fight
fields, no in-between picture late; the hitches were camera cuts held 50 to 75 ms, the in-between thread pairing a
cut's lists (up to 41 ms) before its camera check. Now the scene's first camera block is compared first
(`firstCameraTurn` in `vu/vif1_blend.*`, called in `InBetweenFrames::drawEvents`): CPU fight, every gap after the
intro 25 to 34 ms. **Waiting for the user:** a second super-attack fight to confirm the hitches are gone.

## Earlier (2026-12-14): the 55 to 58 seconds per picture

The CPU fight at the user's settings, each gap on the panel joined to its flips: the dips were fight frames without
an in-between picture. Small spare transfers after a list (28, 4, 28, 4 words; 9 a fight) no longer refuse the pair
(`vif1SpareTransfer` in `vu/vif1_blend.h`, `InBetweenFrames::pairedToEnd`); "lists too different" (6 a fight) found
to be camera cuts, kept. After the intro 4 seconds under 59 (7 before), all cuts; 2,905 in-between pictures shown
(2,894), two runs. Details: [60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "The seconds at 55 to 58, per
picture". The user asked about native VIF1 transfers: the answer is in the history entry's end, not started.

## Earlier (2026-12-13/14): frame time

| Change | Where | Checked |
| --- | --- | --- |
| Early fight frames at 30 fps with Low input lag (predicted frames removed) | `host/early_picture.h`, the GPU presenter | 1,991 of 1,991 early pictures equal to their flip's; press to screen 76.7 ms (104.3 before) |
| Widescreen HUD placed at the game's HUD records, not by parsing packets (`gs/cpu/hud_squeeze.*` removed) | `ee/hud_widescreen.*` (hooks `0x113620`, `0x113510`) | unit tests; pictures through hits; the 1P bar's side changes 70 to 0 with 8 px slack |
| Palette painter: constant fills without per-pixel work; known blocks in visit order | `gs/textures/palette_painter.cpp`, `gs_texture_names.cpp` | unit test; six flips pixel-equal |
| Presenter forgets a single slow picture (the slow fight intro) | `host/usual_moment.h` | unit tests; intro 30 + 30 pictures a second, none lost |
| Radar's blue disc at a fight's start under super-sampling | `tools/graphics/gpu/parallel_gs_2d_triangle_samples.patch` | 2x and 16x, flips 512 to 540; picture otherwise pixel-equal |
| Docs rewritten: PROG.md, the implementation plan, the README, this handoff; the status map removed | `docs/`, `README.md` | links checked |

Against v0.5 at the user's settings: 60 pictures a second from a fight's fourth second (v0.5: 9th and 32nd), 2 and 0
pictures lost (1,175 and 196), a GS thread's work 8.2 ms a frame (10.4)
([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Compared with v0.5"). 120 fps assessed, not started (same
plan, "120 fps").

## Waiting for the user

- **This pass in play:** the health bar on hits (both players), the radar as a fight starts, the fight intro at 60 fps,
  early 30 fps fight frames with Low input lag.
- **The fight HUD in widescreen:** 4:3 pieces at their sides, the radar at 16x; whether the story map, results and
  menus should stay stretched.
- **Beam struggles by buttons:** 5.0 radians a press, at most 2.0 a frame; about 9 presses a second beat level 7.
  "Beatable, not too easy" against their opponents ([plan](../plans/input/BEAM_STRUGGLE_PLAN.md)).
- **The look:** sharper clouds, afterimages and glows (`work/frames/sharp2/`); the fine outline on far fighters
  (`BT2_INK_OUTLINE=continuous` or `game` for earlier looks); edge smoothing; rendering above 16x for 4K; reading the
  HD pack's mips by distance (image quality plan steps 8 and 10).
- **v0.5 in play:** smoothness on their 144 Hz screen at 60 and 30 fps; buttons at 60 fps; mashing in beam struggles
  and Dragon Rushes; whether the taskbar stays below the game.
- **HD textures:** Burter's body lines, Frieza's dome, Turles' face; F8 right after a glitch saves
  `user\record-<date>-<time>.txt`.
- **Seen once:** base Goku stretched as he kicked; a texture glitch in the first HD fight.
- **Not tried by a player:** DualShock 4 and 8BitDo pads, two pads for 1P vs 2P, online with the release download,
  quick start.
- **Their decisions:** a matchmaking server, rollback.

## Useful ids

Fighters: Goku 0, Frieza 27 (first form), 28, 29, 30 (final), 31 (Full Power), 32 (Mecha); Burter 24, Jeice 25;
Ginyu 22, Recoome 23; Dodoria 20, Zarbon 21. Stages: 13 Namek at night (with houses), 0 the Wasteland.

## How the user runs things

- **Game folders** next to `bt2-game.exe` (`build\probe\Release`): `data` (disc image; the HD pack in its own
  subfolder of `data\textures`), `saves` (one folder per card), `user\settings`, `user\last-run.log` (the user's own
  runs on this PC write `D:\Cs\Cpp\BT2-Recomp\user\last-run.log`, which says why 60 fps or a session stopped).
- **Their settings:** fullscreen at window scale 4, 16x, HD, widescreen, 60 fps, HD outline, light depth of field,
  edge smoothing, Low input lag, Variable refresh rate on.
- **Their PC:** Core i9-10900K, Radeon RX 9070 XT; main screen 3840 x 2160 at 144 Hz (HDR, FreeSync), a second screen
  1440 x 2560 at 144 Hz to its left. They keep using the PC during runs.

## How to run (automated)

- **Gate:** `python tools/gate/run_gate.py --disc <iso>`.
- **The CPU fight:** `BT2_START_BATTLE=0,1,0` with `run_startup_probe.py --config Release --frames 2000 --pad-script ""`;
  with HD `BT2_HD_TEXTURES=<absolute path of the pack subfolder>`; a story fight `BT2_START_EPISODE=0,0,marker:14`.
- **At the user's settings in fullscreen:** add `--viewer`, `BT2_VIEWER_FULLSCREEN=1`, `BT2_VIEWER_CLOSE=1`,
  `BT2_GPU_GS=on`, `BT2_SUPER_SAMPLING=16`, `BT2_GAME_PATCHES=widescreen`, `BT2_SIXTY_FPS=1`, `BT2_DOF_STRENGTH=25`,
  `BT2_EDGE_FILTER=1`, `BT2_LOW_INPUT_LAG=1`; `BT2_LATENCY_LOG=<file>` for our presents (`tools/perf/latency_report.py`), `BT2_FLIGHT_RECORD=<folder>` for the last 20 s.
- **The display's side:** PresentMon (AMD's copy, `C:\Program Files\AMD\CNext\CNext\PresentMon-x64.exe`) works without
  elevation when started after the game's process exists: `--process_name bt2-entry-probe.exe --output_file <csv>
  --timed 25 --terminate_after_timed --delay 20 --stop_existing_session --session_name bt2pm`. Read PresentMode,
  DisplayedTime (empty: dropped) and DisplayLatency. A PresentMon killed mid-run leaves its ETW session running and
  blocks the next capture: `logman stop bt2pm -ets`.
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
- **Measure at the user's settings and content;** headless for processor work, the window for what the player sees.
- **Smoothness is judged on the display's side** (PresentMon's displayed times), not by our presents' times alone;
  and runs of the same setup can differ by what else runs on the PC: repeat a run before believing a change.
- **60 fps pictures are judged by looking;** the difference score only picks pictures.
- **Every VU1 or VIF1 change keeps the gate's baseline** (`tools/gate/battle_run.py`).
- **The graphics device's lock couples every thread:** change the frame only at the flip, a readback or a picture shown.
- **Paths given to the probe are absolute** (the HD pack, snapshots, cards); the HD pack's path is its subfolder.
- **The Release probe links incrementally:** after editing a `bt2-ee-runtime` source, delete `build/probe/Release/bt2-entry-probe.ilk` before building (a target-only build once kept the old code), and check a new string is in the executable.
- **Granite and paraLLEl-GS changes are patches** listed in `config/parallel_gs.lock.json`: add a new patch at the end
  (made from the checkout after the others), then `tools/graphics/gpu/fetch_parallel_gs.py` checks the stack.
- **Shell heredocs corrupt backslashes;** write such files with the file tools.
- **PCSX2 sessions:** the software renderer on one thread (the null one stops at an assertion dialog in a versus battle; with threads it drew a draw's source half done); a stub's data on a page apart from its code (PCSX2 write-protects compiled code); ask only for checkpoints that will come, or end with `--until`.
