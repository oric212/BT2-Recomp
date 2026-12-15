# Handoff

Updated 2026-12-15. The state for the next pass; finished work with its numbers is in the
[December history](2026-12.md), the overall state in [PROG.md](../PROG.md), the order of work in the
[implementation plan](../project/IMPLEMENTATION_PLAN.md#next).

## State

- **Branch:** `master`, pushed up to `cf00b7b`. Release v0.6 (2026-12-14) is the last release.
- **Gate:** passed 2026-12-15 12:14 on `cf00b7b` (battle hash `aeff76be1011da3b`, 31 of 31 comparisons).
- **Uncommitted, not gated:** deferred GS readbacks (below). The user stopped the gate for it: no gate for a change
  not shown to help.
- **Priority** (the user, 2026-12-09): frame times, input lag and even pictures at 60 and 30 fps; then players'
  glitches. **How** (the user, 2026-12-15): use the benchmark to find what causes the slowdowns and fix those causes
  broadly, not one stutter at a time; refactor where it helps; silent windowed replays are fine for testing.

## The pass: stutters in the user's recorded fights

**The benchmark:** the user's 7 fights at their settings, `work/perf/bench60-20261215-115121/` (`pad.txt`,
`latency.log*`, `run.log`; local only). Numbers in [PROG.md](../PROG.md), "The 60 fps benchmark".

**Cause 1 found: the game's GS readbacks at fight starts.** The 2 or 3 long gaps 1 to 3 s into every fight. The game
copies the shown picture back from the GS 2 to 4 times a fight (0x281360 → 0x27AB98 → 0x27A970, both 512 x 224
PSMCT24 halves of the front buffer, read through 0x27A448 into an EE packet it uploads to GS 0x1C00/0x2300 after the
next flip for a fade it draws with 0x27A740). paraLLEl-GS answered each copy by waiting for every queued GPU job, and
the game's thread waited with it. Headless replay: 19 slow fight fields (88 to 154 ms) at the live worst flips
(2,014, 2,114, 2,215, 2,281, 2,347, 6,219, 6,365, 6,389, 8,539, 8,740, 8,806, 8,872, 12,841, 12,858, 16,753,
16,837, 16,861, 21,485, 21,502); the game thread 76% in `GsRenderThread::drain`, the GS thread 75% in
`wait_timeline` under `init_transfer`; GPU drawing normal (about 12 ms a flip).

**Built, uncommitted: deferred readbacks** ([readback plan](../plans/graphics/GS_READBACK_PLAN.md), "Deferred
readbacks"). The GPU snapshots GS memory at the copy; the bytes reach guest memory when the game first could see them
(the next field, a DMA reading that memory, a SIF DMA, the scratchpad or IPU, the evidence dumps).
- Files: `ee/gs_downloads_later.*` (new, with `tests/gs_downloads_later_tests.cpp`), `ee/ee_gs_readback.cpp`,
  `ee/ee_runtime.h`, `ee/ps2_runtime_memory.cpp`, `ee/ee_sound_dispatch.cpp`, `ee/ps2_runtime_syscalls.cpp`,
  `gs/cpu/gs_command_sink.*`, `gs/gpu/gpu_gs_backend.*`, `gs/gpu/gpu_gs_mirror.h`, `probe/entry_probe.cpp`,
  `probe/probe_reports.cpp`; the paraLLEl-GS patch `tools/graphics/gpu/parallel_gs_deferred_readbacks.patch` (last in
  `config/parallel_gs.lock.json`, applied in the local checkout). `BT2_SYNC_READBACKS=1` gives the old behaviour.
- Diagnostics added: `BT2_SAMPLE_FROM`/`TO` now also limit the GS-thread and worker samplers; `BT2_SAMPLE_THREAD`
  knows `presenter` (TOOLS.md).
- **Checked:** unit tests; replay to flip 6,420 with `BT2_STATE_HASH`: all 10,657 fields' guest memory hashes and
  the 6,193,152 readback bytes (`BT2_READBACK_DUMP`) equal to the synchronous run.
- **Not shown to help:** the replays' graphics timing is unlike live play (next section), so the wait moved but did
  not vanish: headless paced 45 late fight fields against 35 synchronous; silent windowed: fight 1's readbacks no
  longer late, the worst 42.9 ms at field 10,597.

**Open: replays do not time like live play.** In every replay of fight 1's start (flips 2,100 to 2,450), windowed or
fullscreen, pictures wait 80 to 150 ms where live waited at most 33 ms. Ruled out, each by a replay: my change (the
build of `cf00b7b` the same), HD textures, `BT2_VIEWER_STATS`, the window in the background (it was in front), other
GPU users (none; the probe's 3D engine 50 to 80% busy a second). Seen: the presenter thread waits on the picture's
copy fence (42% of its samples) while the game and GS threads idle; per-flip GPU pass times stay under 25 ms. Not yet
tried: the player's own path (`BT2_PLAYER_SETTINGS`, `BT2_HOST_INPUT`).

**Next** (the implementation plan's items 1 to 4):
1. A replay that times like live play: through the player's path first; else time the whole graphics queue per
   picture over flips 2,100 to 2,250.
2. On it: deferred against synchronous readbacks; keep the change only if it helps, else revert it and the patch.
   Then the gate, docs, commit.
3. Fight 4's first 0.3 s at 30 pictures a second (flips 10,640 to 10,647, in-between pictures not ready).
4. Mid-fight in-between pictures 2 to 5 ms late (13 a minute), with the in-between renderer's submit stalls.

**Replay tools** (scratch, not committed, in `C:\Users\oric2\AppData\Local\Temp\claude\s\346500664770\scratchpad`):
`replay_env.py <bench> <flips> KEY=VALUE...` (the bench's `replay.py` plus variables; `KEY=-` removes one) and
`stretch.py <latency.log> <first flip> <last flip>` (gaps of a stretch). Silent fullscreen replay: `BT2_VIEWER=1
BT2_VIEWER_CLOSE=1 BT2_VIEWER_FULLSCREEN=1 BT2_AUDIO_DEVICE=1 BT2_MASTER_VOLUME=0 BT2_VARIABLE_REFRESH=1
BT2_VIEWER_STATS=- BT2_LATENCY_LOG=<file>`. Without `BT2_VIEWER_CLOSE` the window stays open after the run.

## Waiting for the user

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
  a replay's graphics timing is not yet the live one (above): check it against the live log before trusting it.
- **Show a timing change helps before the gate;** an exact change without a gain is not kept.
- **Smoothness is judged on the display's side** and runs of the same setup can differ: repeat a run before believing
  a change.
- **Every VU1 or VIF1 change keeps the gate's baseline** (`tools/gate/battle_run.py`).
- **The graphics device's lock couples every thread:** change the frame only at the flip, a readback or a picture shown.
- **Paths given to the probe are absolute** (the HD pack, snapshots, cards); the HD pack's path is its subfolder.
- **The Release probe links incrementally:** after editing a `bt2-ee-runtime` source, delete
  `build/probe/Release/bt2-entry-probe.ilk` before building, and check a new string is in the executable.
- **Granite and paraLLEl-GS changes are patches** listed in `config/parallel_gs.lock.json`, applied in the local
  checkout `work/dependencies/parallel-gs-cc6184af7e0c`: to build without one, `git apply -R` it there.
- **`git stash -u` takes untracked patch files with it;** read them back with `git show 'stash@{0}^3:<path>'`.
- **Shell heredocs corrupt backslashes;** write such files with the file tools.
- **PCSX2 sessions:** the software renderer on one thread; a stub's data on a page apart from its code; ask only for
  checkpoints that will come, or end with `--until`.
