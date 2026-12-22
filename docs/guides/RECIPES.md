# Recipes

Runs worth repeating, the ids they need, and lessons. Each variable and tool: [TOOLS.md](TOOLS.md). Paths given to the probe are absolute.

## The user's setup

- **PC:** Core i9-10900K, Radeon RX 9070 XT. Main screen 3840 x 2160 at 144 Hz (HDR, FreeSync), a second one of 1440 x 2560 at 144 Hz to its
  left. They keep using the PC during runs.
- **Their settings:** fullscreen at window scale 4, integer scaling, 16x, HD textures, widescreen, HUD at 4:3, 60 fps, HD outline, light depth
  of field, edge smoothing, Low input lag, Variable refresh rate, fast loading, quick start, struggle buttons, memory card "Card 2".
- **Folders** next to `bt2-game.exe` (`build/probe/Release`): `data` (disc image; the HD pack in a subfolder of `data/textures`), `saves` (a
  folder per card). Their own runs on this PC write `user/last-run.log` and `user/settings` at the repository's root.
- **Test windows** are silent and on the second screen: `BT2_WINDOW_AT=-1780,300`, `BT2_MASTER_VOLUME=0`.
- **Recording a session:** `bt2-game` passes `BT2_PAD_RECORD` and `BT2_LATENCY_LOG` on.

## The benchmark: timing

The user's 7 recorded fights at their settings: `work/perf/bench60-20261215-115121/` (`pad.txt`, `latency.log*`, `run.log`; local only). Every
run is the same by flip.

- **Run** (real time, about 12 minutes): `replay.py`'s variables plus `BT2_VIEWER=1 BT2_VIEWER_CLOSE=1 BT2_AUDIO_DEVICE=1 BT2_MASTER_VOLUME=0
  BT2_VARIABLE_REFRESH=1 BT2_LATENCY_LOG=<file>`, without `BT2_VIEWER_STATS`. `BT2_FRAME_LIMIT=5300` ends in fight 1 (2 minutes), `11000`
  after fight 3, `24098` is all of it.
- **Read:** `python tools/perf/latency_report.py <file> --fights`, and the "Frame drops:" lines of the run.
- **Repeat before believing a change:** runs of one build differ. Saving pictures during a run makes gaps of its own.
- **Experiments run from copies** of `bt2-entry-probe.exe`; the Release folder ends on the committed build, which the user plays.
- Keep `replay-20261215-120500`; delete other replay folders after a pass.

## Pictures

- **The benchmark's** (headless): `python work/perf/bench60-20261215-115121/replay.py work/perf/bench60-20261215-115121`.
- **A flicker:** save every main and in-between picture of a stretch (`BT2_GPU_GS_SNAPSHOT`, `BT2_SIXTY_FPS_SNAPSHOT`) and look for one unlike both
  its neighbours. What the screen got: `BT2_PRESENT_DUMP`.

## Quick fights and saves

- **The CPU fight:** `BT2_START_BATTLE=0,1,0` with `run_startup_probe.py --config Release --frames 2000 --pad-script ""`. In PowerShell an empty
  script is `"--pad-script="`.
- **A story fight:** `BT2_START_EPISODE=0,0,marker:14`.
- **HD textures:** `BT2_HD_TEXTURES=<the pack's own subfolder>`.
- **A new save:** `BT2_CARD_FOLDER=<card folder>`, the title's New Game with Yes (pad script: the gate's starts, then
  `2500:cross,2650:left,2700:cross`).
- **Online on one PC:** `BT2_NET=host:7411` and `BT2_NET=join:127.0.0.1:7411`, each with its own `--report` and `--pad-script` (two runs at once are
  allowed here).

**Ids.** Fighters: Goku 0, Dodoria 20, Zarbon 21, Ginyu 22, Recoome 23, Burter 24, Jeice 25, Frieza 27 (first form), 28, 29, 30 (final), 31 (Full
Power), 32 (Mecha). Stages: 0 the Wasteland, 13 Namek at night (with houses).

## Where time goes

- **Processor:** `BT2_SAMPLE_PROFILE=<file>` with `BT2_SAMPLE_FROM` and `BT2_SAMPLE_TO`, or `BT2_SAMPLE_THREAD=presenter:<file>;gs:<file>`; then
  `profile_report.py`.
- **GPU use per process:** `Get-Counter '\GPU Engine(*engtype_3D)\Utilization Percentage'`, summed by `pid_`.
- **What the display showed:** PresentMon, without elevation once the game runs: `"C:\Program Files\AMD\CNext\CNext\PresentMon-x64.exe" --process_name
  bt2-entry-probe.exe --output_file <csv> --timed 25 --terminate_after_timed --delay 20 --stop_existing_session --session_name bt2pm`. A killed
  capture needs `logman stop bt2pm -ets`.
- **Whether Windows causes it:** a minimal D3D11 borderless fullscreen program (flip-discard, sync interval 0 or 1) under PresentMon tells the
  system's part from the port's.

## Against PCSX2

The PCSX2 copy, BIOS and card are under `work/pcsx2-capture/ai-think-before-200/`: `package/pcsx2-qt.exe`,
`profile/PCSX2/bios/scph39001.bin`, `profile/PCSX2/memcards/Mcd001.ps2`. About 200 s to the demo battle, which
`--site %101A60:1:1:1 --edit %101A60:a0=0,a2=0,a3=1` makes a full versus battle. A checkpoint takes 32 MB. The port needs the same card:
`BT2_CARD_FOLDER=<copy of work/pcsx2-compare/card-pcsx2>`.

- **VU1:** `session.py ... --site "@102ED8:300:3:300:after" --site "@102EE0:300:3:300" --until "@102EE0"`, then `compare_calls.py --session <name>`. When
  PCSX2's chain may not have ended at "after" (D1_CHCR, word 25 of `hardware.bin`), compare with the `@102EE0` checkpoint.
- **GS memory** (about 1 minute): `session.py ... --site "@102ED8:300:1:1" --site "@102F08:300:1:1" --save-state "@102ED8" --save-state "@102F08"
  --until "@102F08"`, then `gs_compare.py --session <name> --call "@102ED8-300-before" --settled "@102F08-300-before"`. Compare at the frame's end. The
  replay's draws: `BT2_GIF_DUMP=0:2:<file>` in its environment, then `gif_dump_draws.py <file> --registers`.
- **Services:** `session.py ... --site %101A60:1:1:1 --rpc-log 1000000 --until %101A60`; the port with `BT2_RPC_LOG=<file>`, `--frames 3000`; then
  `rpc_compare.py --session <name> --port <file>`.
- **Loaded data:** the port with `BT2_START_BATTLE=8,120,9,23 BT2_START_BATTLE_PLAYER=1 BT2_EE_CALL_RAM=<file>:102ef8:1` (field 531), then
  `loaded_data.py --pcsx2 work/pcsx2-compare/loaded/step-b-1-before --port <file>`.
- **The same along PCSX2's route:** without the starter, `--frames 14000`, and
  `BT2_EE_CALL_SET="%101A60:1:a0=0,a1=23,a2=0,a3=1;%101AB0:1:a2=0;%101AF8:1:a1=72,a2=0,a3=0,t0=0,t1=0,t2=1,t3=1;%101AF8:2:a1=1080,a2=0,t0=0,t1=0,t2=1,t3=1;%24AF50:1:a0=9"`
  (the call comes at field 11,199).
- **Input delay** (about 4 minutes):
  `session.py ... --set %101A60:1:a0=0,a2=0,a3=1 --set %101AB0:1:a2=0 --set %101AF8:1:a3=0 --log "@102EE0:700,word=3B0C2C[,press=480/2/3B0C2C/4000]" --log @102F08:700,word=3B0A84,word=3B0A80,sum=430000-457000,sum=1100C000-11010000,sum=530000-557000 --until @102F08`;
  the port: `BT2_START_BATTLE=8,120,9,23 BT2_START_BATTLE_PLAYER=1 BT2_EE_CALL_SUMS="<file>:102ee8,102ec8:3b0c2c:430000-457000:1100c000-11010000:530000-557000"`;
  then `input_delay.py`. Frame 480's read is at field 1489; presses before frame 471 do nothing.

## A release

1. Tag the commit (the package's name comes from `git describe`), then `python tools/build/package.py`.
2. `python tools/build/smoke_package.py --package dist/<name> --disc <iso> --settings user/settings`.
3. `gh release create <tag> dist/<name>.zip --notes-file docs/guides/release/RELEASE_NOTES_<tag>.md`.

The Linux package's release notes do not credit the fork (the user, 2026-12-21).

## Lessons

**Measuring**

- Measure at the user's settings and content: headless for processor work, a window for what the player sees. Check a new replay setup against
  a live log first.
- Smoothness is judged on the display's side, and the user's eye counts: when they see it worse, the measurement is missing something.
- When pictures appear is not the input lag: measure from the press to the picture that shows it.
- Show that a timing change helps before the gate. An exact change without a gain is not kept.

**Building**

- Rebuild all of Release before handing a build over; linking fails while a game window is open.
- After editing a `bt2-ee-runtime` source, delete `build/probe/Release/bt2-entry-probe.ilk` first (the probe links incrementally), and check a new
  string is in the executable.
- Ninja takes a program swapped into the build folder as built: delete it before a gate.

**Graphics**

- Every VU1 or VIF1 change keeps the gate's baseline (`tools/gate/battle_run.py`).
- The graphics device's lock couples every thread: change the frame only at the flip, a readback or a picture shown.
- Both renderers' scanouts and window copies share the card's graphics queue: work due later must not be sent first.

**Patches to Granite and paraLLEl-GS**

- They are listed in `config/parallel_gs.lock.json` and applied in `work/dependencies/parallel-gs-cc6184af7e0c`; to build without one,
  `git apply -R` it there.
- Make a new one against the real stack: rebuild the files from the pinned revision with every listed patch applied
  (`git apply --include=...`, LF line endings), diff against the checkout, then check that `fetch_parallel_gs.py` takes the whole stack off and puts
  it back.
- `git stash -u` takes untracked patch files along; read them back with `git show 'stash@{0}^3:<path>'`.

**PCSX2 sessions**

- The software renderer on one thread; a stub's data on a page apart from its code; ask only for checkpoints that will come, or end with
  `--until`.
