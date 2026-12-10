# Resume handoff

Updated: 2026-12-10. Finished work: [December history](2026-12.md).

## State

**Priority (the user, 2026-12-09): speed and the feel of play** (input lag, tearing, missing in-between pictures at
60 fps), then the reported glitches. The order is in the [implementation plan](../project/IMPLEMENTATION_PLAN.md).

**Last done (2026-12-10, latest):** presents no longer wait for the display's refresh (sync interval 0 without
tearing, as the BT3 port; `BT2_PRESENT_WAIT=1` the old way): fullscreen on the user's 144 Hz screen flipped directly
in every run, nothing dropped, 17 ms to the screen; the user saw it smoother. Release v0.5 repacked on it and
published. Next: the user's play with it; then the order of the implementation plan.

**Before that (2026-12-10):** plan item 0 step 1 (presents at the display's refreshes) built, measured and
left as an experiment (`BT2_REFRESH_SLOTS=1`): what decides smoothness is whether Windows flips the fullscreen window
directly (smooth) or composes it (a quarter of pictures dropped), which changes from run to run; composed, a heavy
GPU load is what breaks the rhythm. Table in the [60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md) ("Step 1
tried"). The user: windowed looks smoother. Then (same day) five more fullscreen runs were all composed (29 to 31%
dropped) whatever the GPU load, with the game in front and on top; the cause lies outside the game ("Why fullscreen
is composed, first look"). The taskbar the user saw over the game is fixed (fullscreen on top while in front), but
composition stayed. A minimal D3D11 fullscreen program (nothing of the port) is composed too, in every variant: the
cause is on the system side and changes over time ("It is the system, not the port"; `OverlayTestMode = 5` is set).
The minimal program's source was in the session scratchpad (`fliptest.cpp`: D3D11, flip-discard, borderless on the
primary screen). Then it went away: with AMD Software (Adrenalin) closed, the minimal program and the game (presenting without waiting) were flipped directly, nothing dropped ("Then it went away"); to confirm by opening it again. Waiting for the user: HDR on or off, what ran at the two directly flipped runs. The gate
was not run for these two commits (the user's word). PresentMon works without elevation when started after the game's process
exists (`work/latency/r144/` holds this pass's captures; the run script lived in the session's scratchpad: env as in
"How to run", `BT2_VIEWER_FULLSCREEN=1`, `--viewer`, `BT2_VIEWER_CLOSE=1`).

**Before that (2026-12-10, later):** judder on the user's 144 Hz display measured and planned (implementation plan item
0; [60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Smooth on a 144 Hz display without VRR"). Every present
mode is composed by DWM with 13 to 29% of presents dropped; exclusive fullscreen tried and taken back. Next: present
at the display's refreshes. How to measure the display's side: PresentMon elevated (AMD's copy in `C:\Program
Files\AMD\CNext\CNext\PresentMon-x64.exe`, `--process_name bt2-entry-probe.exe --timed 100 --terminate_after_timed`),
its PresentMode, displayed times and dropped presents.

**Before that (2026-12-10):** even pictures at 60 and 30 fps (the user: "not smooth" though the counter shows 60).
Content measured right (in-between at 0.52 of the way); the display timing fixed: DXGI presents prepared ahead and
flipped at their time on a high-priority queue (`granite_dxgi_prepared_present.patch`), three scheduled pictures may
wait, the frame's picture a field after the in-between picture's time, usual moments fall slowly
(`host/usual_moment.h`); 30 fps early pictures scanned out on the GS thread. Numbers and what is left in the [60 fps
plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md) ("Even pictures on the display"). How to measure: fullscreen at the
user's settings with `BT2_LATENCY_LOG` (picture lines by kind) and `BT2_PRESENT_DUMP`. Open: whether VRR engages on
the user's display varies between runs; the user's play.

**Before that (2026-12-09, late night):** the fine outline (hybrid rendering plan step 2: `ink-band` and
`BT2_INK_OUTLINE`), the far fighters' doubled outline gone; every press counted (`press_latch.h`: the sampler counts
presses, each shown two fields down after two fields up, port 2 too). Release v0.5 packed locally (tag not pushed,
notes in `docs/guides/release/RELEASE_NOTES_v0.5.md`), not published: the user decides.

**Before that (2026-12-09, night, later):** fights keep their super-samples (image quality plan, step 9:
`parallel_gs_masked_samples.patch`; the beams, ki blasts and the whole scene at full detail; GPU 10.4 ms a frame
against 9.7). 120 fps and 64-sample 4K measured against the budget and not built (high frame rate plan, image quality
step 8): the user's decision. Next: the user's look; the effects' own textures by the texture upscaling plan.

**Before that (2026-12-09, late night):** early pictures at 60 fps (responsiveness plan, step 7): at the end of a
fight frame's list field the in-between renderer finishes its picture and the main renderer's finished picture
follows a field later; 69.4 ms press to screen instead of 111.1; checked against both neighbours; late fields as
before. Waiting for the user's play. Next in this pass: the look of effects without HD textures (beams, ki blasts;
the user's request).

**Before that (2026-12-09, night):** responsiveness step 7 at 60 fps built (press to screen 75.7 ms against 111.1),
played by the user with live logs ("really bad"), found wrong (its in-between pictures were copies of the next frame:
the predicted list holds nothing that moves) and taken back; the working design is in the [responsiveness
plan](../plans/ee/RESPONSIVENESS_PLAN.md). The frame rate display's text mentions 60 fps fights. Live logging of a
player's session: `BT2_FIELD_LOG` and `BT2_LATENCY_LOG` set before starting `bt2-game.exe` (the runtime inherits
them). Not done: true 4K (image quality plan step 8; 64 samples, a large paraLLEl-GS change; the user asked to do it
now only if small).

**Before that (2026-12-09, evening):** the jerk at 60 fps on the user's display traced to the presenter's wait (a
condition variable woken up to a millisecond late; in-between pictures 0.5 to 1.2 ms late for 6.2% of a fight's
frames) and fixed with a high resolution timer (1.7%). How to measure it: a fullscreen run at the user's settings with
`BT2_LATENCY_LOG`, gaps between main and in-between pictures from the presents (the December history).

**Before that (2026-12-09, late):** the user's 22-minute session read (23 late fight fields of 69,655, no wait for
in-between pictures over 2 ms, the game at its pace; they felt it "slow at times": asked what they saw), the Linux
fork consulted again (it does not draw only what moves), and state copies of half the GS buffer adapted from it
(0.596 to 0.297 ms keeping, 0.528 to 0.270 taking, 60 fps check mode exact without HD). Details in the [December
history](2026-12.md).

**Before that (2026-12-09):** drawn palettes painted on the CPU (`gs/textures/palette_painter.*`, used by
`GsTextureNames`), the general fix for Turles' face losing its lines and Frieza's red dome: the sprites the game builds
a fighter's palettes with are drawn into the names' copy of GS memory with the GS's rules, so a CLUT load reads the
palette as it is at that moment (swaps within a frame included); anything else keeps the copy's way. Checked against
the renderer's memory (`BT2_PALETTE_CHECK`, demo fight 45 s, 1x and 16x): drawn palettes wrong 14 of 10,628 (were
about 3,700 of 13,400), uploaded 0 of 11,490. Before that: responsiveness step 7 at 30 fps, opt-in
(`BT2_PREDICTED_FRAMES=1`), and the game's thread on a core of its own ([responsiveness
plan](../plans/ee/RESPONSIVENESS_PLAN.md)).

**Next pass:** the user's look at Turles' face and Frieza's dome; the user's play with the 60 fps early pictures; the look of effects without HD textures (beams, ki blasts); then the [implementation plan](../project/IMPLEMENTATION_PLAN.md)'s order:
input lag, then the super-attack stutter at 60 fps (D8 in the [robustness and speed
plan](../plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md): the game waits for in-between pictures over budget, three
times per heavy stretch; first a scripted heavy stretch to measure with, then no waiting), then cheaper in-between
pictures. Measured after the palette painter (2026-12-09, demo fight at the user's settings, 75 s): late fight fields
12 and 12 at 30 fps (the previous commit 8 and 11), 10 with prediction, 14 at 60 fps; press to screen with HD
101.2 ms, 83.1 with prediction. Open in the painter's scope: the first relight of a page before its
first CLUT load (one frame per fighter page at a fight's start) still takes the copy's way.

**Useful ids:** fighters Goku 0, Frieza 27 (first form), 28, 29, 30 (final), 31 (Full Power), 32 (Mecha); Burter 24,
Jeice 25; Ginyu 22, Recoome 23; Dodoria 20, Zarbon 21. Stage 13 is Namek at night (with houses), 0 the Wasteland.
The user's latest run: `user\last-run.log` (fullscreen, 16x, HD, widescreen, 60 fps, edge smoothing).

**Release package:** `dist/BT2-Recomp-v0.5.zip` (GitHub release `v0.5`, tag on `7897d5b`, published 2026-12-10; smoke test passed). The folder `D:/bt2-pkgtest` is left for the user to delete (hard links to the disc image only).

## Waiting for the user

- **"The game felt slow at times" (2026-12-09, 60 fps): both buttons late and a jerky picture.** The jerk's cause
  found and fixed the same day (the presenter's wait woke late; off-beat in-between pictures 6.2% to 1.7% in a fight
  on their display): their look at 60 fps. The buttons: early pictures at 60 fps, the next step.
- **Burter (2026-12-09):** their play with the fix: his body (and every fighter's) keeps its lines with HD.
- **Frieza's red dome and Turles' face (2026-12-09):** their look with the painted palettes; if the dome still turns
  red, whether right after hits or also with no hit near (then another cause); F8 right after it saves the record of
  the last 20 seconds.
- **Far fighters and the outline (2026-12-09):** their look with the fine outline (`BT2_INK_OUTLINE=continuous` or
  `game` for the earlier looks).
- **Beam struggles and Dragon Rushes (2026-12-09):** whether mashing and the Dragon Rush buttons answer now.
- **Release v0.5:** the notes and the package (`dist/`); publishing is their word.
- **The record key (2026-12-09):** F8 right after a stutter or glitch saves `user\record-<date>-<time>.txt`.
- **Edge smoothing (2026-12-09):** their look in play; whether to go above 16x for 4K (image quality plan step 8).
- **Base Goku stretched as he kicked (2026-12-09):** seen once in a test window; not looked at.
- **Shader stalls, fighters' lines (2026-12-08):** their play after the next driver update; Frieza's lines.
- **Controllers (2026-11-16):** a DualShock 4 and an 8BitDo pad in play; two pads for 1P vs 2P.
- **Quick start, online:** their try with the release package; for "press O to recover": fighters, attack, side.
- **Open reports, documented only:** the destroyed Namek's flicker at 60 fps; a texture glitch in the first HD fight.
- **Their decisions:** a matchmaking server, rollback, publishing.

## How the user runs things

- **Game folders** next to `bt2-game.exe` (`build\probe\Release`): `data` (disc image; the HD pack in its own subfolder of `data\textures`), `saves` (one folder per card), `user\settings`, `user\last-run.log` (names the card in slot 1; the user's own runs on this PC write `D:\Cs\Cpp\BT2-Recomp\user\last-run.log`, which says why 60 fps or a session stopped).
- **Their settings:** fullscreen at window scale 4, 16x, HD, widescreen, 60 fps, light depth of field.

## How to run (automated)

- **Gate:** `python tools/gate/run_gate.py --disc <iso>`.
- **The CPU fight headless:** `BT2_START_BATTLE=0,1,0` with `run_startup_probe.py --config Release --frames 2000 --pad-script ""`; with HD `BT2_HD_TEXTURES=<absolute path of the pack subfolder>`; a story fight `BT2_START_EPISODE=0,0,marker:14`.
- **Saving:** `BT2_CARD_FOLDER=<card folder>`; the title's New Game with Yes to "create a save file" (pad script: the gate's starts, then `2500:cross,2650:left,2700:cross`). Original saves: `tools/saves/card_image.py` reads PCSX2 card images, `import_save.py` `.cbs` files.
- **Online over loopback:** `BT2_NET=host:7411` and `BT2_NET=join:127.0.0.1:7411`, each its own `--report` and `--pad-script` (two runs at once are allowed here).
- **Input delay:** `session.py ... --set %101A60:1:a0=0,a2=0,a3=1 --set %101AB0:1:a2=0 --set %101AF8:1:a3=0 --log "@102EE0:700,word=3B0C2C[,press=480/2/3B0C2C/4000]" --log @102F08:700,word=3B0A84,word=3B0A80,sum=430000-457000,sum=1100C000-11010000,sum=530000-557000 --until @102F08` (about 4 minutes); the port: `BT2_START_BATTLE=8,120,9,23 BT2_START_BATTLE_PLAYER=1 BT2_EE_CALL_SUMS="<file>:102ee8,102ec8:3b0c2c:430000-457000:1100c000-11010000:530000-557000"`, frame 480's read at field 1489; then `input_delay.py`. Presses during the intro (before frame 471) do nothing.
- **PCSX2 comparison sessions:** `tools/pcsx2_compare/session.py` with the PCSX2 copy, BIOS and card copy under `work/pcsx2-capture/ai-think-before-200/` (`package/pcsx2-qt.exe`, `profile/PCSX2/bios/scph39001.bin`, `profile/PCSX2/memcards/Mcd001.ps2`); about 200 s to the demo battle, which `--site %101A60:1:1:1 --edit %101A60:a0=0,a2=0,a3=1` makes a full versus battle; end with `--until <site>`; each checkpoint 32 MB under `work/pcsx2-compare/`; then `compare_calls.py --session <name>` ([TOOLS.md](../guides/TOOLS.md#comparing-with-pcsx2)).
- **VU1 against PCSX2:** `session.py ... --site "@102ED8:300:3:300:after" --site "@102EE0:300:3:300" --until "@102EE0"` (add `--vu1-interpreter` for PCSX2's VU1 interpreter); `compare_calls.py --session <name>` replays each kick and lists VU1's data memory; compare against the `@102EE0` checkpoint when PCSX2's chain may not have ended at "after" (D1_CHCR in `hardware.bin` word 25).
- **The service log:** `session.py ... --site %101A60:1:1:1 --rpc-log 1000000 --until %101A60` (about 200 s); the port: `BT2_CARD_FOLDER=<absolute copy of work/pcsx2-compare/card-pcsx2> BT2_RPC_LOG=<absolute file>` with `run_startup_probe.py --config Release --frames 3000 --pad-script ""`; then `rpc_compare.py --session <name> --port <file>`.
- **A replay's draws:** `BT2_GIF_DUMP=0:2:<absolute file>` in the environment of `gs_compare.py` (or the replay), then `gif_dump_draws.py <file> --registers`.
- **GS memory against PCSX2:** `session.py ... --site "@102ED8:300:1:1" --site "@102F08:300:1:1" --save-state "@102ED8" --save-state "@102F08" --until "@102F08"`, then `gs_compare.py --session <name> --call "@102ED8-300-before" --settled "@102F08-300-before"` (about 1 minute; pictures in `work/frames/pcsx2-compare/`). Compare at the frame's end: PCSX2's GS may still be drawing just after the kick.
- **The port along PCSX2's route:** `BT2_CARD_FOLDER=<absolute copy of work/pcsx2-compare/card-pcsx2>`, `BT2_EE_CALL_SET="%101A60:1:a0=0,a1=23,a2=0,a3=1;%101AB0:1:a2=0;%101AF8:1:a1=72,a2=0,a3=0,t0=0,t1=0,t2=1,t3=1;%101AF8:2:a1=1080,a2=0,t0=0,t1=0,t2=1,t3=1;%24AF50:1:a0=9"`, `BT2_EE_CALL_RAM=<absolute file>:102ef8:1`, `run_startup_probe.py --config Release --frames 14000 "--pad-script="` (the call comes at field 11,199); then `loaded_data.py --pcsx2 work/pcsx2-compare/loaded/step-b-1-before --port <file>`.
- **Loaded data:** the port's RAM with `BT2_EE_CALL_RAM=<absolute file>:102ef8:1` and the starter's battle (`BT2_START_BATTLE=8,120,9,23 BT2_START_BATTLE_PLAYER=1`, field 531); `loaded_data.py --pcsx2 work/pcsx2-compare/loaded/step-b-1-before --port <file>`. In PowerShell an empty pad script is `"--pad-script="`.
- **Test windows:** `--viewer` waits at the end of the run until the window is closed; `BT2_VIEWER_CLOSE=1` closes it.
- **Pictures:** `BT2_GPU_GS_SNAPSHOT="<flip>:<absolute path>.ppm;…"`; 60 fps: `BT2_SIXTY_FPS_SNAPSHOT`, `BT2_SIXTY_FPS=check`. Other tools: [TOOLS.md](../guides/TOOLS.md).

## Rules learned the hard way

- **Rebuild Release (all) before handing a build over;** a build fails to link while a game window is open.
- **Measure at the user's settings and content;** headless for processor work, the window for what the player sees.
- **60 fps pictures are judged by looking;** the difference score only picks pictures.
- **Every VU1 or VIF1 change keeps the gate's baseline** (`tools/gate/battle_run.py`).
- **The graphics device's lock couples every thread:** change the frame only at the flip, a readback or a picture shown.
- **Paths given to the probe are absolute** (the HD pack, snapshots, cards); the HD pack's path is its subfolder.
- **The Release probe links incrementally:** after editing a `bt2-ee-runtime` source, delete `build/probe/Release/bt2-entry-probe.ilk` before building (a target-only build once kept the old code), and check a new string is in the executable.
- **Shell heredocs corrupt backslashes;** write such files with the file tools.
- **PCSX2 sessions:** the software renderer on one thread (the null one stops at an assertion dialog in a versus battle; with threads it drew a draw's source half done); a stub's data on a page apart from its code (PCSX2 write-protects compiled code); ask only for checkpoints that will come, or end with `--until`.
