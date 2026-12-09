# Resume handoff

Updated: 2026-12-09. Finished work: [December history](2026-12.md).

## State

**Priority (the user, 2026-12-09): speed and the feel of play** (input lag, tearing, missing in-between pictures at
60 fps), then the reported glitches. The order is in the [implementation plan](../project/IMPLEMENTATION_PLAN.md).

**Last done (2026-12-09):** responsiveness step 7 built at 30 fps, opt-in (`BT2_PREDICTED_FRAMES=1` with Low input
lag; `host/list_prediction.h`, `gs/gpu/predicted_frames.*`): every predicted picture equal to the main renderer's
(`BT2_PREDICTED_CHECK`). The late fields it brought (the user's played fight: 128, 21 by a whole field) were the
game's busiest fields slowed by the renderers' threads on its core: the game's thread now has a core of its own in
every paced run (`reserveCoreForTheGame`, `host/thread_priority.h`; `BT2_GAME_CORE=off`): 7 late fight fields without
prediction, 11 with it (were 33 to 87 and 303 to 456); press to screen 75.7 ms with prediction against 108.4. The
window no longer stops answering during predicted fights (`ViewerWindow::presentedElsewhere`). The user's report of
Turles' face losing its lines traced to the same cause as Frieza's red dome (below). Results in the
[responsiveness plan](../plans/ee/RESPONSIVENESS_PLAN.md).

**Next pass: drawn palettes named from what they hold when drawn** ([HD textures plan](../plans/graphics/HD_TEXTURES_PLAN.md),
"Full Power Frieza's head dome" and "Turles' face"), a general fix for every fighter (the user: "make a general fix
and not targeted only at Turles so the bug won't return"). The demo fight (`BT2_START_BATTLE` as in
`press_to_screen.py`: Piccolo against Turles) shows Turles' face; `BT2_HD_VARIANT_LOG` records each lit variant
choice. Then the user's play with `BT2_PREDICTED_FRAMES=1` (60 fps off) before it becomes the default.

**Useful ids:** fighters Goku 0, Frieza 27 (first form), 28, 29, 30 (final), 31 (Full Power), 32 (Mecha); Burter 24,
Jeice 25; Ginyu 22, Recoome 23; Dodoria 20, Zarbon 21. Stage 13 is Namek at night (with houses), 0 the Wasteland.
The user's latest run: `user\last-run.log` (fullscreen, 16x, HD, widescreen, 60 fps, edge smoothing).

**Release package:** `dist/BT2-Recomp-v0.3.zip` (GitHub release `v0.3`, tag on `bb7b8e6`). The folder `D:/bt2-pkgtest`
is left for the user to delete (hard links to the disc image only).

## Waiting for the user

- **Burter (2026-12-09):** their play with the fix: his body (and every fighter's) keeps its lines with HD.
- **Frieza's red dome (2026-12-09):** whether it shows only right after hits, or also with no hit near (then another
  cause); F8 right after it saves the record of the last 20 seconds.
- **Far fighters (2026-12-09):** a screenshot of a fighter far away with HD on, and whether PCSX2 with the same pack
  looks sharper there.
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
