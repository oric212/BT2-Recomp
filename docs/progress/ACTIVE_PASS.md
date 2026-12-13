# Resume handoff

Updated: 2026-12-13. Finished work, with numbers: [December history](2026-12.md).

## State

**Priority (the user, 2026-12-09): speed and the feel of play** (input lag, smooth pictures at 60 and 30 fps), then
the glitches players reported. The order of work is in the [implementation plan](../project/IMPLEMENTATION_PLAN.md).

**Release v0.5 is published** (2026-12-10, [GitHub](https://github.com/oric212/BT2-Recomp/releases/tag/v0.5), tag on
`7897d5b`, `dist/BT2-Recomp-v0.5.zip`, smoke test passed). It carries everything since v0.3: faster buttons and even
pictures at 60 fps, full super-sampled detail in fights, the fine outline, every button press counted, natively
decoded films, the record key (F8), clean stops after a driver reset, and the presenting change below.

**Last done (2026-12-13): Codex's work redone.** A reset on 2026-12-11 had dropped three unpushed commits; they are
back. Codex's widescreen HUD and 60 fps gate were redone from measurements: in widescreen the fight HUD is squeezed
to 4:3 piece by piece, each at its side of the screen (`gs/cpu/hud_squeeze.*`, setting "Fight HUD at 4:3"; [image quality plan](../plans/graphics/IMAGE_QUALITY_PLAN.md)
step 12); 60 fps counts only frames of the fight's own frame functions, so the story map gets no in-between
pictures ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md)); 2D triangles read drawn buffers per sample,
so the radar is sharp at 16x (step 13).

**Before (2026-12-10, later): effects per sample, Alt+F4.** The native glow pass shaded per game pixel; it took the
sky's clouds, a dash's afterimages and the glows, all now per sample ([image quality plan](../plans/graphics/IMAGE_QUALITY_PLAN.md)
step 11). Closing the window no longer destroys it under the presenter, so Alt+F4 ends a fight in 0.3 s instead of
the stall watchdog's crash message. Anisotropic filtering assessed (step 10): no effect in paraLLEl-GS; the HD
pack's mips are never read (a decision for the user).

**Before (2026-12-10): pictures no longer wait for the display's refresh.** On the user's 144 Hz screen (4K, HDR,
FreeSync) the game judders at 60 and 30 fps. Measured with PresentMon: presenting with sync interval 1, Windows
composed the fullscreen picture in most runs and a quarter of the pictures were never shown. A minimal D3D11
fullscreen program was composed too at that time, so the cause was partly the system (AMD Software's window was open
during every composed run checked; `OverlayTestMode = 5` is set on that PC). The BT3 port presents with MAILBOX on a
timer of its own; doing the same (sync interval 0 without tearing, `granite_dxgi_no_tearing.patch`) gave direct flip
in every fullscreen run, nothing dropped, 66 to 82% of pictures a field apart, 17 ms to the screen (34 composed). The
user saw it smoother. `BT2_PRESENT_WAIT=1` keeps the old way; `BT2_REFRESH_SLOTS=1` (presents in the middle of a
refresh) stays an experiment that did not pay. The fullscreen window is now on top of the taskbar while in front.
Details: [60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Smooth on a 144 Hz display without VRR".

**The gate** passed on the release's code (2026-12-10 12:25, after the v0.5 release: the battle run on its baseline
hash, 31 of 31 comparisons); it was skipped for the commits between `d800492` and `7897d5b` at the user's word.

**Next:** the user's play with v0.5; then the implementation plan's order (input lag, the super-attack stutter at
60 fps, cheaper in-between pictures). A display without variable refresh still rounds 60 pictures a second to 2 or 3
refreshes at 144 Hz (blending for the refresh shown, 72 pictures a second: planned, not built).

**Useful ids:** fighters Goku 0, Frieza 27 (first form), 28, 29, 30 (final), 31 (Full Power), 32 (Mecha); Burter 24,
Jeice 25; Ginyu 22, Recoome 23; Dodoria 20, Zarbon 21. Stage 13 is Namek at night (with houses), 0 the Wasteland.

## Waiting for the user

- **The fight HUD in widescreen:** 4:3 pieces at their sides (`work/frames/hud/hud-sides.png`), the radar's look at 16x;
  whether the story map, results and menus should stay stretched; that 60 fps no longer runs on the story map.
- **Beam struggles by buttons:** a press now pushes 5.0 radians of stick turn, up to 2.0 a frame (the strongest CPU
  turns 1.55 a frame; with 1.5 it was unbeatable). Against level 7 about 9 presses a second win. The user wants
  "beatable, not too easy": whether it is right against their opponents
  ([beam struggle plan](../plans/input/BEAM_STRUGGLE_PLAN.md), "Repeated presses checked").
- **The look of the sharper effects:** clouds, a dash's afterimages and speed lines, glows (pictures in
  `work/frames/sharp2/`); trees still show their textures' own texels. Whether to read the HD pack's mips by distance
  (image quality plan step 10).
- **v0.5 in play:** smoothness on their 144 Hz screen at 60 and 30 fps, fullscreen and windowed; whether the
  taskbar stays below the game.
- **Buttons at 60 fps:** early pictures (69 ms from press to screen instead of 111); mashing in beam struggles and
  Dragon Rushes.
- **HD textures:** Burter's body lines, Frieza's dome and Turles' face (painted palettes); if the dome still turns
  red, whether right after hits. F8 right after a glitch saves `user\record-<date>-<time>.txt`.
- **The look:** the fine outline on far fighters (`BT2_INK_OUTLINE=continuous` or `game` for the earlier looks),
  edge smoothing, and whether to render above 16x for 4K (image quality plan step 8).
- **Seen once, not looked at:** base Goku stretched as he kicked; a texture glitch in the first HD fight.
- **Not tried by a player yet:** a DualShock 4 and an 8BitDo pad, two pads for 1P vs 2P, online with the release
  download, quick start.
- **Their decisions:** a matchmaking server, rollback.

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
  `BT2_EDGE_FILTER=1`, `BT2_LOW_INPUT_LAG=1`; `BT2_LATENCY_LOG=<file>` for our presents.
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
