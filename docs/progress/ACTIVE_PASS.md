# Handoff

Updated 2026-12-22. The state for the next pass. Finished work and its numbers: [December history](2026-12.md); the overall
state: [PROG.md](../PROG.md); the order of work: [implementation plan](../project/IMPLEMENTATION_PLAN.md#next).

## State

- **Branch:** `master`. Last release: v1.0 (2026-12-21; the number is the user's choice).
- **Gate:** passed 2026-12-22 00:38 on the current build: 31 of 31 comparisons with the original, the scripted fight on its
  recorded hash `aeff76be1011da3b`.
- **Priority** (the user, 2026-12-09): frame times, input lag and even pictures at 60 and 30 fps; then players' glitches.
  Find what causes the slowdowns with the benchmark and fix the causes broadly, not one stutter at a time (2026-12-15).
- **Linux** ([plan](../plans/linux/LINUX_PORT_PLAN.md)): merged into `master` 2026-12-21, package in the v1.0 release (built from the
  branch `linux`, which its notes link to: keep it). The release does not credit the fork (the user, 2026-12-21). Waits for players'
  reports from real graphics cards.
- **Pass before:** fighters' shadows steady in every in-between picture and with sharp edges
  ([image quality plan](../plans/graphics/IMAGE_QUALITY_PLAN.md), step 14), from the user's play. Awaits their check.

## Next

1. **What the user sees in play:** fights with super attacks at 60 fps. They felt slowdowns on
   2026-12-21; that session's log shows none in the game's speed (15 of 20,524 fields late by over 1 ms, the worst 2.8 ms) but
   had no latency log, so gaps between pictures are unknown. More stutters felt in the evening's session: 1 of 11,948 fields late
   (3.2 ms), 55 in-between pictures not ready. `user/last-run.log` now counts the gaps on screen ("60 fps pictures on
   screen"): read it first when they report again. First such log (17:18): 22 of 9,086 gaps more than 2 ms off a field, 4 longer
   than 1.5 fields, the longest 35.2 ms. The next (17:48, with the new shadows): 21 of 4,440, 2 longer, the longest 35.8 ms.
   Seen in tool runs only: a stop of 0.7 to 1.0 s in the fight's first seconds, in five windowed runs in a row, then in
   none of nine. The game's thread was inside a Windows call made by the window's message handler (`ViewerWindow::proc`); which
   message is not known. It sets the window's title every flip, a possible cause, not proven.
2. **Late pictures left** (PROG.md, Numbers). First the two gaps of 34 to 36 ms after flips 10,633 and 10,634 (fight 3, after the super
   attack): in every v1.0 replay at the same place. The rest: in-between pictures finished late on the GPU or asked for late. Ruled out:
   the graphics card's clock and load, core sharing, thread priority, glow. No single cause
   ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "The margin at 5 ms").
3. **Input lag:** run-ahead (`BT2_RUN_AHEAD=1`, [plan](../plans/ee/RUN_AHEAD_PLAN.md)) runs each frame once since 2026-12-22 and a
   frame again, undrawn, only for changed input that fits in its time: late fields as v1.0's at 60 fps, 12 against none at 30 fps. Left: those; the user's play; about half
   the input changes wait a frame (as in v1.0): a cheaper save, restore and rerun; then the setting.
4. **GPU load:** the in-between renderer reusing the main one's uploads and palettes
   ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Next for a whole frame's GPU cost").

Not checked: dialogue text with HD textures and edge smoothing, two-player split screen with the HUD at the edges, the effect chains'
cost in the in-between renderer and at 2x and 8x.

## Waiting for the user

- **Run-ahead in play** (fights at 30 and 60 fps, `BT2_RUN_AHEAD=1` with the probe, not in the launcher yet): whether presses feel sooner,
  and whether it is as smooth as v1.0 (they found the first version less smooth, 2026-12-22).
- **Shadows in play** (`work/frames/shadow-sharp/`, before above after): steady in dashes, smooth edges, two shadows crossing.
- **Goku's win lines** against other opponents, **the HUD in HD on Namek**.
- **From their play of 2026-12-21** (`work/frames/shadow-hud-text/`, before above after): shadows, dashes, the ki gauge, the text's
  border; whether the slowdowns are gone.
- **A super attack at 60 fps:** the flash, the glow's fading, the debris, camera cuts; whether stutters still come.
- **The destroyed Namek at 60 fps** (`work/frames/namek-fountains/`), **Kaio-ken** (`kaioken/`), **smoke** (`smoke/`), **text and the HUD
  at the edges** (`text-edges/`).
- **Earlier fixes in play:** the health bar on hits, the radar as a fight starts, the fight intro at 60 fps, early 30 fps
  fight frames with Low input lag, the settings tabs (`work/frames/launcher-tabs/`).
- **Beam struggles by buttons:** "beatable, not too easy" ([plan](../plans/input/BEAM_STRUGGLE_PLAN.md)).
- **HD textures:** Burter's lines, Frieza's dome, Turles' face.
- **Not tried by a player:** DualShock 4 and 8BitDo pads, two pads for 1P vs 2P, online with the release download.
- **Their decisions:** whether the story map, results and menus stay stretched in widescreen; sharper effects
  (`work/frames/sharp2/`); rendering above 16x; menu pauses ([responsiveness plan](../plans/ee/RESPONSIVENESS_PLAN.md)); a matchmaking
  server; rollback.

## The benchmark

The user's 7 recorded fights at their settings: `work/perf/bench60-20261215-115121/` (`pad.txt`, `latency.log*`, `run.log`;
local only). Every run is the same by flip.

- **Timing** (windowed and silent, about 12 minutes; times like live play): `replay.py`'s variables plus `BT2_VIEWER=1
  BT2_VIEWER_CLOSE=1 BT2_AUDIO_DEVICE=1 BT2_MASTER_VOLUME=0 BT2_VARIABLE_REFRESH=1 BT2_LATENCY_LOG=<file>`, without
  `BT2_VIEWER_STATS` (`BT2_VIEWER_FULLSCREEN=1` for fullscreen). `BT2_FRAME_LIMIT=11000` ends after fight 3. Then
  `python tools/perf/latency_report.py <file> --fights`. Saving pictures in such a run makes gaps of its own.
- **Pictures** (headless): `python work/perf/bench60-20261215-115121/replay.py work/perf/bench60-20261215-115121`. A flicker is found by saving
  every main and in-between picture of a stretch and looking for one unlike both its neighbours.
- **Experiments run from copies** of `bt2-entry-probe.exe`; the Release folder keeps the committed build, which the user plays.
- Keep `replay-20261215-120500`; delete the other replay folders after a pass.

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
- **A program swapped into the build folder** is taken as built by Ninja: delete it before a gate.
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
