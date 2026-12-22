# Fewer issues and better speed: what to adapt from the Armada port and the Linux fork

Asked by the user on 2026-12-08: study the Transformers (Armada) PS2 port, make a plan to adapt what it does so that
this port performs better and has fewer issues, and check the Linux fork of this repository.

## Status

The user gave the go for step 1 on 2026-12-08 ("Yes, start them"). Built on 2026-12-08:

- **R1:** `runtime/host/crash_handler.h`. An unhandled exception, an abort or an unhandled C++ exception on any
  thread writes the reason, the call stack (module and offset) and the frame-drop summary to the run's messages and a
  minidump to the user folder (the newest five kept). An internal error ends with code 9; the in-game menu's return
  to the title moved from code 3 to 6, because abort() also ends with 3 and would have restarted the game silently.
  Tested in a child process (an access violation and an exception on another thread).
- **R2:** "Make a report" in the launcher (Settings, Help; `runtime/host/support_report.h`). One text file instead of
  a zip, so it can be pasted into an issue; the crash dumps are named in it but not included, because they hold
  pieces of the game's memory. Tested: the redaction, the online address left out, the log's last 400 lines.
- **R3:** `runtime/host/stop_reasons.h` and the game program. The runtime's own failures (no Vulkan loader, no usable
  Vulkan device, missing paraLLEl-GS features, a wrong or unreadable disc), crash codes, missing DLLs and Smart App
  Control are explained in plain words when the run stops; a failed start of the runtime names the Windows error; a
  user folder that cannot be written stops before the launcher; a synced folder adds a note. The Vulkan checks are
  read from the runtime's messages, not a separate check before the start.
- **R4 and R5 (built 2026-12-09):**
  - **A lost graphics device.** `tools/graphics/gpu/granite_device_lost.patch` gives Granite's device a callback for a
    submission that reports `VK_ERROR_DEVICE_LOST` (after its post-mortem report). The GPU backend ends the run there
    through the crash handler's new `stopRun`: the reason, the drop summary and a dump, then exit code 10. The game
    program explains it (the driver restarted; your memory card holds what was saved; if it happens again, lower
    super-sampling or turn HD textures off, and update the driver) and asks whether to start again. The plan's "after a
    second time" became one message that always names the lower settings. `BT2_TEST_DEVICE_LOST=<flip>` takes the same
    path without a fault.
  - **A stall watchdog.** `runtime/host/stall_watchdog.h`: the game thread beats once per field; with no beat for 20 s
    in a player's run (`BT2_STALL_SECONDS=<n>` sets it, and turns it on in other runs), the game thread's call stack goes
    to the messages and the run ends through `stopRun` (the dump holds every thread's stack) with exit code 11, which
    the game program explains and offers to start again from. Not a stall: the in-game menus, the window's own message
    loop (Windows keeps the thread there while the window is dragged), waiting for the other player online, a
    debugger, the PC asleep. Guest code that never reaches a field was already stopped by name by the checkpoint
    budget. `BT2_TEST_STALL=<field>` hangs the game thread at that field.
  - **Checked:** the crash handler's tests run both in child processes (code 10 with its lines and a dump; code 11 with
    the stalled thread's stack; a 3 s wait in a Paused scope with a 1 s limit runs on); the stop texts' tests; both
    test hooks in Release runs of the game (codes 10 and 11, the reasons, dumps written); a run through start-up, loading
    and 1,500 flips of a fight with a 2 s limit, never stopped. Not checked: a real device loss (no way to cause one on
    purpose), and the game program's dialog by hand.
- **R6 (built 2026-12-09):** `runtime/host/flight_recorder.h`, a ring of the last 1,200 fields of a paced run (20 s):
  each field's number, flip, end time, lateness at its deadline, game calls, context (fight, loading, film, other;
  run free or not), both ports' pressed bits and sticks as the game read them (`EeRuntime::padHeld`), the 60 fps
  in-between outcome, and the pictures the presenter showed in it with the slowest GPU time. The game's thread is the
  only writer; the presenter adds pictures through atomics. Written as `record-<date>-<time>.txt` (newest five kept)
  beside the dump by the crash handler's extra lines (so a crash, a lost device and a stall each write one), and on
  F8 in a player's run (not when F8 plays the game; the window's corner says "Record saved"). "Make a report"
  includes the newest record whole. The record holds no game memory. The plan's "the screen" became the field's
  context, as the drop log counts it. Checked: the ring's and file's unit test, the report's test with two records,
  and a Release CPU fight at 60 fps in a window stopped by the stall hook (the record beside the dump: 1,200 fields,
  986 of them fight fields, 492 in-between pictures shown, 13 not made). Not checked: F8 by hand.
- **D1:** `runtime/host/drop_log.h`, fed by the pacer, the 60 fps picture path and the presenter. Every paced run's
  messages end with the summary ([tools guide](../../guides/TOOLS.md#frame-drops)).

**D2 begun (2026-12-08).** The user saw the drops in fights. Measured on the developer's PC, at the user's settings
(16x, the HD pack, widescreen, 60 fps, HD outline, light depth of field, low input lag) in a window with sound, the
story fight `BT2_START_EPISODE=0,0,marker:14`, 5,000 flips:

- **The first run after a build:** a 1.1 s stall at the fight's opening (flip 60) and 282 and 177 ms ones later;
  one picture took the graphics card 658 ms. These point to first use: pipelines compiled and textures read from a
  cold disk (D6).
- **The same run again:** 4,774 in-between pictures shown, 1 not ready, none left out. 19 of 9,598 fight fields late,
  the worst 17 to 22 ms at flips 60 to 62 (about 51,500 game calls a field, the fight's start), the rest 5 to 7 ms.
  The slowest graphics-card picture took 82 ms.
- **Fixed on the way:** the drop log counted the sound streams' transfers as loading, so every late field in a fight
  read as loading. It now counts loading as fast loading does.

**The user's play (2026-12-08, fullscreen, their settings, two fights, about 12 minutes):**

- **Fights:** 169 of 18,553 fight fields late by over 1 ms, a few by a whole field (the worst 48 and 40 ms, two
  fields in a row at flip 11,468, about 40,000 game calls in the first). 60 fps: 9,154 of 9,186 in-between pictures
  shown, 7 not ready, 25 left out by the `keepsUp` rule.
- **A film:** 29 of 212 film fields late by a whole field (32 to 36 ms, about 127,000 game calls each): the video's
  decoding on the game thread is too slow there (D4).
- **Menus and the rest:** 41 of 2,357 late; loading 6 of 287.
- **Graphics card:** 16 of 21,151 pictures took longer than a field, the slowest 55 ms.
- **Shaders compiled at first use, on the game's path:** 6 stalled compiles, 14 to 129 ms (paraLLEl-GS's
  "Stalled compile ... mode: sync"), two of them during the quick start (D6).
- **Vulkan layers loaded into the game:** RTSS, the Steam overlay and its Fossilize layer, OBS's hook, GOG Galaxy's,
  Epic's and Rockstar's overlays. Overlays can change how pictures are presented; one run with them turned off
  separates their part (D7).

**D3 weighed (2026-12-08, the user chose the 60 fps fallback next):** in the user's two fights the `keepsUp` rule left
out 25 ready in-between pictures and 7 were not ready, of 9,186: 99.7% shown, under a second at 30 in about 12 minutes.
The rule falls to 30 only after 4 late pictures within 32, and it exists because pictures shown now and then make an
uneven cadence. Changing it would gain little in their play; what the drop log cannot see is when the shown pictures
reach the display in fullscreen (D7). Next proposed: one fight of the user's in fullscreen with `BT2_LATENCY_LOG`
(set in the game's environment; `tools/perf/latency_report.py` gives the intervals between pictures as shown).

**D7 measured (2026-12-08, one fight of the user's in fullscreen, `BT2_LATENCY_LOG`, the build with the shader fix):**
the game kept up. In about 111 s of fight, 6,398 of 6,549 intervals between handed-over pictures were a field
(16.7 ms); 89 were two fields, all of them before the presenter (the picture handed over a field later), which
matches the 92 fight frames without an in-between picture by design (unpaired lists, camera cuts, scene changes); 62
others were uneven (under 1%). The drop log: 22 of 6,585 fight fields late, 3,230 of 3,230 in-between pictures shown,
2 pipelines compiled while drawing. Flip to display: median 27.7 ms, 90th percentile 38.3 ms. **The display runs at
144 Hz with "Variable refresh rate" off**, so 59.94 pictures a second cannot be shown evenly: each stays 2 or 3
refreshes (13.9 or 20.8 ms) in an irregular pattern (the high frame rate plan, 4g's display entry), whatever the
game does. DXGI's refresh times confirm the spread (of 8,880 consecutive shown presents, 2,297 a field apart, the
rest shorter or longer). **Next:** the user plays a fight with "Variable refresh rate" on (Display; their display
offers VRR) or the display at 119.88 Hz, and judges the motion by eye; DXGI's statistics cannot check a VRR display.

**Variable refresh tried (2026-12-08, a second fight of the user's, the setting on):** the user saw no difference.
The run itself was cleaner: 22 of 9,401 fight fields late (the worst 15.9 ms), 4,426 of 4,426 in-between pictures
shown, no picture taking the graphics card longer than a field; 94.0% of handed-over pictures a field apart (98.8%
within 2 ms). Whether the display ran in variable refresh is not known (FreeSync in the driver and on the display is
the user's to check; DXGI's statistics cannot show it). The setting was set back to off. With both fights measured,
the port shows no frame drops in fights left to fix in this item: **next, ask the user whether they still see drops
on this build** (after the shader fix) and, if so, where.

**The drops the user still sees (2026-12-08, the user: still seen on this build):** the handed-over pictures of both
fights show about 150 a minute held for two fields (280 in 111 s, 409 in 158 s), single or in runs of up to 55,
none of them late. They are the fight frames without an in-between picture by design, which the drop log does not
count as late: in the second fight 321 of 4,747 fight frames (6.8%) were unpaired, with 203 scene changes (the blend
refusing too many pairs, `sameScene`) and 7 camera cuts. Each shows one picture for 33 ms inside 60 fps motion.
**Next:** count each reason per stretch of play, find which moves make them (save frames around a run of holds for
the user), and pair more of those frames; then count these holds in the drop log.

**Pairing more fight frames (2026-12-08, the user: "go ahead"):** the scene-change limit raised from 5% to 9% and the
lists' line-up limit from 1,024 to 4,096 ([60 fps plan](../graphics/HIGH_FRAME_RATE_PLAN.md)). The user's next
fight: 3.3% of fight frames without an in-between picture (6.3%), "feels better", one tear seen (fixed since: [per-piece plan](../graphics/PER_PIECE_BLEND_PLAN.md)).

**D6 looked into (2026-12-08, the user chose the shader stalls first):**

- **The driver already keeps compiled shaders on disk, across builds.** The first run at 16x with HD (after a build)
  had 34 stalled compiles, up to 130 ms; the same settings after another build had none; the first run after a build
  at other settings had none either. So a pipeline cache file of the port's own (Granite's `init_pipeline_cache` and
  `get_pipeline_cache_data`, unused today) would add little on AMD's driver; it may still help drivers without such a
  cache.
- **paraLLEl-GS already compiles its ubershader's variants ahead of time,** on half the processor's threads, when the
  renderer starts (`GSRenderer::kick_compilation_tasks`: sampling rates, variant flags and formats). A draw that needs a
  variant before its background compile finished compiles it again on the game's path (Granite's
  `build_compute_pipeline` does not wait for the one in flight): that matches the two long stalls during the quick
  start (129 and 106 ms). The others may be pipelines outside that list (the port's native passes, other programs).
- **So the stalls come once per PC** for each new pipeline, after a driver update or a release that changes shaders.
  In the user's 12 minutes they were 6 of 245 late fields; the fights' other late fields are not from compiles.
- **Named on a cold cache (2026-12-08, the user reset AMD's shader cache; the story fight at their settings in a
  window, 5,000 flips, temporary logging in the checkout's Granite):** 54 stalls, 8.6 s in all, nearly all in the
  first 33 s. paraLLEl-GS's start-up compile is 6,250+ variants and was still running at 85 s on 10 threads, beside
  the game (1,013 of 9,598 fight fields late in this run). By pipeline:
  - `ubershader[0][0]`: 19 stalls, 4.7 s (up to 455 ms): variants the start-up compile had not reached yet.
  - `binning` 6, 1.2 s; `vram_copy` 3, 0.8 s (one 691 ms); `triangle_setup` (replacement) 2, 0.3 s; `upload[0]` 8 and
    `upload[1]` 5, 0.3 s; `clut_write`, `single_sample_heuristic`, `sampler_feedback`, `qword_clear` and two scanout
    programs one each: paraLLEl-GS pipelines outside its start-up list.
  - The port's own passes: `glow` 577 ms (at 31 s, in the fight), `dof_weight` 114 ms, `ink_edges` and its resolve
    123 ms, `present_scale` 36 ms.
- **Built (2026-12-08):** a Granite patch (`tools/graphics/gpu/granite_compile_once.patch`: a compute pipeline is
  compiled once; a draw waits for a compile in flight, a background compile leaves it; a hook reports each pipeline
  built), a paraLLEl-GS patch (`parallel_gs_before_precompile.patch`: a call before its start-up compile), the native
  passes' programs made at start, and `runtime/gs/gpu/pipeline_warmup.*` with `pipeline_list.inc` (111 pipelines
  recorded at 1x to 16x). The list is compiled on most threads before the first frame, and paraLLEl-GS's own
  start-up compile is skipped while there is a list. **Measured, the same story fight on an empty driver cache (the
  user reset it before each run):** before, 54 stalls (8.6 s), 1,013 of 9,598 fight fields late, 4,325 of 4,775
  in-between pictures; with the list but the start-up compile kept, 5 stalls (0.6 s) but still 1,039 late (the start-up
  compile held the game up); with it skipped, 3 stalls (48 ms), 22 late, all 4,774 shown; the list compiled in 0.9 s.
  Warm cache: 3 ms, 14 late. Left: the window scaler's program (one 20 to 40 ms compile), two graphics pipelines; on
  cards with other subgroup sizes the pipelines recorded for AMD's are left out (they compile on first use, once).
- **The fix as proposed:** (1) the port's native passes and the presenter create their pipelines when they start,
  on a background thread; (2) a list of the pipelines BT2 uses (program and specialization constants, numbers only,
  recorded from runs) compiled first, before the game's first picture, with paraLLEl-GS's full list after it; (3) a
  draw that needs a pipeline already being compiled waits for that compile instead of compiling it again (a patch to
  the pinned Granite). Verifying it needs one more reset of the driver's cache.
- **Before naming them:** find which pipelines stall, which needs a cold driver cache. AMD's "Reset Shader Cache"
  (Adrenalin, Graphics) empties it for every game on the PC (each recompiles once): the user's decision. Then: name the
  stalled pipelines (their programs), add the missing ones to the start-up compile, and make a draw wait for a compile
  already in flight instead of compiling it twice (a patch to the pinned paraLLEl-GS, `tools/graphics/gpu/`).

So in a window on this PC the fight holds 60 fps once warm. Next: the user's own fight in fullscreen with the drop
summary (D2), to separate first use (D6), the fight's heavy opening fields (D4) and the presenter in fullscreen (D7).

## Sources

- **The Armada port**, [kayliox/transformers-armada-recomp](https://github.com/kayliox/transformers-armada-recomp).
  It was read at commit `7005ef9` (v1.0.7, 2026-12-08): its documents, build scripts, setup program, PS2Recomp patches,
  renderer and the port's own modules. It is GPL-3.0. As with every reference, we take behaviour and ideas, never
  code (AGENTS.md).
- **The Linux fork**, [nicolasgabrielli/BT2-Recomp-Linux](https://github.com/nicolasgabrielli/BT2-Recomp-Linux). It
  was read at commit `b97e7fe`. It branches from our `f04a804` (the current `master`) and adds 53 commits: 202 files,
  about 20,500 lines added.

## What this port already does better, and keeps

- **No build on the player's PC.** Armada compiles the game on every player's PC. That needs Git, Python and Visual
  Studio, about 13 GB, and 15 to 25 minutes. Its [build robustness page](https://github.com/kayliox/transformers-armada-recomp/blob/master/docs/BUILD_ROBUSTNESS.md)
  lists about 25 kinds of install failure, most from the player's toolchain. Our release ships the compiled program
  ([release plan](RELEASE_PLAN.md), decided 2026-11-04), so that whole class of failure does not exist here. That
  decision stands. Armada builds on the player's PC because it holds that the game's compiled code may not be
  shared. Our release model differs on this point, and the user decided it with that known.
- **Checked against the original.** Our PCSX2 comparison checks memory, services, VU1 and GS memory byte for byte.
  Armada checks its native code against its own emulated path, never against the console.
- **The game thread is not the bottleneck.** It uses about 0.7 ms of a 16.7 ms field
  ([performance findings](../../reference/PERFORMANCE_FINDINGS.md)). Most of Armada's speed work went into its
  game thread and into emulated VU1. Our limits are the in-between pictures at 60 fps and the hitches at screen
  changes.

## The Linux fork

**What it holds:**

- **A Linux host layer.** SDL3 provides the window, input and sound; FreeType draws the menus' text. The EE's
  fibers are replaced by `ucontext`. GCC and Clang get flags that keep MSVC's arithmetic (`-ffp-contract=off`,
  `-fwrapv`, `-fno-strict-aliasing`, `-frounding-math` where the rounding mode changes). The fork reports that the
  gate's battle run on Linux matches Windows' hash `aeff76be1011da3b`. That would close
  [issue 2](https://github.com/oric212/BT2-Recomp/issues/2) ("No Linux build").
- **A signed updater** (Linux only). It asks GitHub for the newest release, checks the archive's Ed25519 signature
  with Monocypher against a key compiled into the program, swaps the program's files, keeps the old ones as `.old`,
  and never touches saves, settings or the disc.
- **Smooth-motion work on paraLLEl-GS.**
  - One in-between picture in flight on the GPU.
  - Half-size state copies.
  - A governor that steps the picture rate down and back up and watches video memory.
  - Granite frees finished frame contexts at once.
  - Its record: video memory at 4x and 240 went from 14.4 GB to 3.4 GB.
  - In-between pictures in every 3D scene, not only fights.
  - Fights at 120 and 240 pictures a second.
- **Picture settings:**
  - 8x (64 samples per pixel; AMD cards only)
  - a "Fine" outline
  - an Effects tab (outline, distance blur, glare, depth tint)
  - "Smooth 2D art" (2D textures upscaled on the GPU)
  - the HUD and menus kept in proportion on wide screens
  - the display's own aspect ratio
  - the in-game menu drawn over the running game
  - settings that apply while the game runs
- **Stopped work.** A native GS renderer (stage 2: a GS front end and frame record behind `BT2_GS_DRAW_LIST`) was
  stopped by the fork's user on 2026-12-06.

**What is not verified:**

- **The Windows build.** The fork says the Windows build of its shared changes was not made: there was no Windows
  PC.
- **The gate's comparisons.** The 31 PCSX2 comparisons were not run there: the captures are only on this PC.
- **The new settings in play.** Several of the new picture settings were not yet seen by its user in play.
- **Online between Linux and Windows.** It does not connect: each side hashes its program and refuses a different
  build.

**What conflicts with this project's rules:**

- **Defaults.** "Smooth 2D art" and "HUD in proportion" were made on by default. The implementation plan says
  enhancements are off by default.
- **Display-only work.** Picture work that does not touch the game's logic is safe under the rule that fights stay
  exact. It is still checked with the gate's battle hash and the 60 fps check mode, as the fork did.

**Recommendation.** Bring the fork in as a branch, not by merging `master` in one step, and take it in four parts.
A merge keeps the fork's author on each commit, which GPL-3.0 and fairness both want. After each part, build Debug
and Release on Windows and run the full gate.

1. **The Linux host layer and the GCC/Clang flags** (closes issue 2). Check that Windows builds, that the gate
   passes with the same battle hash, and that the generated code still matches Windows on Linux.
2. **The smooth-motion fixes that apply to 60 fps fights on Windows.** Measure them at the user's settings against
   the record: an in-between picture takes 11 to 12 ms, and 98% are shown.
3. **The signed updater, extended to Windows** (R8 below).
4. **The picture settings, one at a time, each off by default**, after the user has looked at each.

Left out unless the user asks: the stopped native renderer, and 8x (AMD only, five times the cost of 4x, fights
at 30).

## Fewer issues

What players hit today: a start that closed with code 1 and nothing else to go on
([issue 5](https://github.com/oric212/BT2-Recomp/issues/5)), graphics faults that depend on the card (the RX 9070 XT's
stripes, [GPU compatibility](../graphics/GPU_COMPATIBILITY.md)), and reports that cannot be reproduced ("Press O to
recover", Namek's flicker, the one-off texture glitch). The runtime has no crash handler and no handling of a lost
Vulkan device. A search of `runtime/` finds no `SetUnhandledExceptionFilter`, `MiniDumpWriteDump` or
`VK_ERROR_DEVICE_LOST`.

| # | Adapted from | What this port gets | How it is checked |
|---|---|---|---|
| R1 | Armada's crash dumps in its report | **A crash handler.** An unhandled exception writes a minidump and the reason next to `user/last-run.log`. A failed check at a boundary ends with a named exit code. The launcher then says, in plain words, that the game stopped, why if it is known, and where the files are. | A unit test raises an access violation in a child process: the dump is written, the code is named, and the launcher's message is shown. |
| R2 | Armada's F1 > About > "Make a report" | **"Make a report" in the launcher.** One zip with: the version and commit; Windows, the processor and memory; the GPU, its driver and its Vulkan device and features; the settings; the last runs' logs and dumps. It never holds saves, the disc or anything read from it. The user name and PC name are taken out. | A test checks the zip's contents and the redaction. |
| R3 | Armada's preflight checks | **Checks at the first start, with the fix in plain words:** no Vulkan device, or one without the features paraLLEl-GS needs (named, not a black window); a game folder that cannot be written to; a cloud-synced folder (warned); Smart App Control or an antivirus refusing the unsigned program (recognised by its exit code); a wrong disc (as today). | Unit tests with simulated answers. A start on a PC without Vulkan stops at the check, and the check names the cause. |
| R4 | Armada's lost-device recovery | **A lost graphics device.** When the GPU stops responding (`VK_ERROR_DEVICE_LOST`), the run ends with a named code and a report. The launcher says the graphics driver restarted, suggests lower settings after a second time, and offers to start again. The memory card is the save: no save states (the user's decision, [launcher plan](LAUNCHER_PLAN.md)). | A test hook simulates the loss in a headless run: the code, the report and the launcher's page. |
| R5 | Armada's stall watchdog | **A stall watchdog.** If the game thread does not flip for several seconds outside a loading screen, every thread's call stack is written with the symbols and the run stops with a named code, instead of hanging. | A test stalls a child run on purpose. |
| R6 | Armada's flight recorder | **A record of the last 20 seconds of play,** kept in memory: each flip's time, the GPU time, the screen, the pad words and the 60 fps decisions. It is written with a crash, a stall, or on a hotkey, and goes into the report. | A unit test of the ring and its file. |
| R7 | (this port's own strength) | **Replays of a player's session.** The game is paced by fields, and the gate's pad scripts already count fields. A recorded session's pad words, card and settings could be played back by the probe, so that a player's report runs here frame for frame. First check whether a live session replays to the same battle hash. If it does not, the plan stops at R6. | Record a fight live, replay it headless, compare the battle hash. |
| R8 | the fork's updater, Armada's update with resume | **A signed updater on Windows,** from the fork's code. A running program cannot replace itself on Windows, so the launcher renames its files and swaps them before it starts the game. "What's new" comes from the release notes. Saves, settings and texture packs are never touched. Signing needs a key that only the publisher holds. | The fork's `release_check_tests`, `updater_tests`, and a swap test on Windows. |
| R9 | Armada's laptop defaults and settings migration | **Safer settings.** A version number in the settings file, with each format change migrated and tested. On integrated graphics, or a card under a set amount of video memory, the first start picks 1x and leaves HD off. A launcher button starts with every enhancement off, to test whether a problem comes from a setting. | Tests of the settings migration, and of the first start on a simulated integrated GPU. |
| R10 | Armada's CI | **CI on GitHub.** Without a disc it can still build the runtime, the launcher and the tests that do not need generated code, and run the Python suites and `test_package.py`, on Windows (and on Linux after part 1 of the fork). This catches toolchain breaks before a release. | The first green run. Making the workflow public is the user's call. |
| R11 | Armada's release checks | **A scripted release smoke test.** `package.py`, then a start from a clean folder outside the repository with only the package and a disc image, 40 seconds, and the log checked for errors. Today this is done by hand. **Built 2026-12-08:** `tools/build/smoke_package.py`; v0.2's package passed it (40 s, 69 log lines), then v0.3's. | The script runs against v0.2's package. |

### Two controllers (R12)

Asked by the user on 2026-12-08: a second controller did not work the last time they tried; probably the setting
"Player 2 controller" (Controls, off by default, applied from the next start) was off, as it is in their settings file.
**Their decision:** no setting. The game finds a second gamepad by itself and gives it port 2. Online, only the first
local controller is used, because port 2 is the other player.

- **What exists:** `PlayerSession::pad2Input` (`runtime/host/player_session.h`) gives port 2 the second gamepad, or
  the keyboard when only one gamepad is connected; `assignPlayers` (`runtime/host/input_mapping.h`) orders the pads:
  the XInput pads by slot, then the HID pads. Online already replaces port 2 with the other player's input
  (`runtime/probe/online_session.cpp`).
- **Found while reading it:** port 2 does not keep short presses for two fields as port 1 does (`press_latch.h`), so
  quick taps on the second pad are lost in fights, where the game reads the controllers every other field. A DualSense
  or DualShock 4 run through Steam Input or DS4Windows is seen twice, once as an XInput pad and once over HID, so one
  pad can take both places.
- **The change:** remove the setting and its menu entry (an old settings file's key is ignored); in a player's run
  offline, port 2 is always connected and plays the second gamepad, standing idle when there is none; the keyboard
  always plays port 1; port 2's presses latched as port 1's; a pad seen through both XInput and HID counted once.
- **Checks:** the game with an idle pad in port 2 through the title, the menus and a story fight, against a run
  without it (the services' replies and the battle hash); a unit test of the pads' order and of the duplicate; the
  user's play with two pads, 1P vs 2P.

## Better speed

| # | Adapted from | What | Evidence and check |
|---|---|---|---|
| P1 | the Linux fork | **The smooth-motion fixes** (fork part 2): one picture in flight, half-size state copies, a governor that steps back up and watches video memory, Granite's contexts freed at once. **Half-size state copies done 2026-12-09:** 0.596 to 0.297 ms of GPU keeping a state and 0.528 to 0.270 taking it at 16x, 60 fps check mode exact (December history). One picture in flight and the governor serve several pictures a frame (120, 240), which this port does not draw; left. The fork does not redraw only what moves either (its in-between picture draws the whole frame), so that remains P2 and the native fight rendering plan's way. | The record at the user's settings: an in-between picture takes 11 to 12 ms, 98% are shown, and the flip waits about 15.6 ms for the presenter ([performance findings](../../reference/PERFORMANCE_FINDINGS.md)). Measured before and after on Windows in a fullscreen fight, Release. Checked with the 60 fps check mode and the gate's battle hash. |
| P2 | Armada's "run only what changed" (VU1 batches) and the fork's notes on the Tenkaichi 3 port | **A shorter in-between picture.** Do not run VU1 again for batches whose input did not change between the two frames; reuse their output. VIF1 and VU1 take about 3 ms of each in-between picture. | Count the unchanged batches in a fight first (a new counter in the in-between path). Build only if they are a large share. The 60 fps check mode must stay exact. Detail goes into the [native fight rendering plan](../graphics/NATIVE_FIGHT_RENDERING_PLAN.md). **Counted 2026-12-14, not built:** about 90% of batches have unchanged input, but only 5% of the drawing data they produce repeats (the camera lies in VU1 memory set elsewhere); same plan, "Redraw only what moves". |
| P3 | Armada's codegen options (direct calls through the call table, scratchpad constants inline) | **Shorter hitches at screen changes.** About a third of the 22 to 47 ms fields goes to per-call dispatch and memory checks in the recompiled code. Armada measured +1.5% to +4% of its game thread from such options. | Profile the hitch fields first (`BT2_SAMPLE_PROFILE`). Build a change only where the profile shows it, then measure the hitch fields again. The gate checks that game results do not change. |
| P4 | Armada's pipeline seed and shader cache | **No stalls the first time a shader is used.** Keep the Vulkan pipeline cache on disk between runs, and warm the variants a fight uses during the launcher's start. | First measure stalls on first use in a fresh run against a second run. Build only if they show. |
| P5 | Armada's dynamic render scale | **60 fps on weaker GPUs.** When the in-between pictures fall behind, the super-sampling of the second renderer drops a step, then climbs back. The fork's governor already steps the rate; this adds the scale. | On a simulated slow GPU (a GPU load added in a test), the share of pictures shown with and without it. |

## Frame drops at 60 fps and at 30 fps

Added on 2026-12-08 at the user's request: "there are also some drops in the 60 fps modes and could be in the 30 fps
mode".

**What is known:**

- **60 fps, the developer's runs.** In a story fight at the user's settings, 98% of the in-between pictures were
  shown, at 14.7 ms each ([performance findings](../../reference/PERFORMANCE_FINDINGS.md)).
- **60 fps, the user's own play** (2026-10-27, menus and story):
  - Only 84% were shown, at 14.5 ms each, the longest 44.7 ms.
  - Only one picture was reported not ready. The rest were left out by the rule that shows in-between pictures only
    while at least 29 of the last 32 were ready (`keepsUp`). So a few slow pictures turn a whole stretch into 30,
    which looks like a drop.
  - 208 fight frames had no pair.
  - What is left of it: [60 fps plan](../graphics/HIGH_FRAME_RATE_PLAN.md), step 10.
- **30 fps.** Fights had no slow fields on the record. The drops are at screen changes:
  - entering a fight, 50 ms
  - after a menu confirm, 43 ms
  - at a menu change, 26 ms

  The work in those fields is loading work on the game's thread: picture decoding (about 22% of it), the loop guard
  (about 6%) and a byte-by-byte scan (about 5%) ([responsiveness plan](../ee/RESPONSIVENESS_PLAN.md)). In the
  presents' timing, 24 of 5,097 intervals were more than 4 ms off, all at screen changes.
- **Not measured:**
  - 30 fps on heavy stages at 16x with HD textures, where the graphics card could be the limit
  - waits while HD textures stream in (the user suspected streaming for Frieza over the ocean)
  - the first use of a shader
  - the window's presenter missing a refresh

  The user's play is the case that matters, and the runs above do not cover it.

| # | What | How it is checked |
|---|---|---|
| D1 | **A drop log in every player run,** cheap enough to stay on. Each field over its time is logged with its cause: the game thread's time; for each in-between picture, its cost and why it was left out (not ready, `keepsUp`, no pair, video memory); the GPU time; waits for textures or uploads; the present that missed its refresh. `user/last-run.log` ends with a summary: drops a minute, and the 10 worst with the screen or stage and the settings. It goes into the report (R2). | A unit test of the counters. A headless fight shows the known 98% and the screen-change hitches. |
| D2 | **The user's play, measured.** One run at the user's settings, on the content where they saw drops, read with D1. Each drop gets one cause: the game thread, the in-between work, the graphics card, streaming, a shader's first use, or the presenter. Each fix below starts only when D2 points to it. | D1's summary, before and after each fix, on the same content. |
| D3 | **60 fps without whole stretches at 30.** Replace the all-or-nothing `keepsUp` rule. A picture that is not ready is skipped alone, and the cadence goes back to 60 as soon as there is room. This is the fork's governor, which steps back up (P1). Then make each picture cheaper (P1, P2), and consider a second in-between worker (the fork's smooth-motion plan, step 3). | The share shown and the longest run of 30 in a fight, before and after. The 60 fps check mode stays exact, and the gate's battle hash does not change. |
| D4 | **30 fps: the hitches at screen changes.** Finish the responsiveness plan's step 7: profile the slow fields (`BT2_SAMPLE_PROFILE`), make picture decoding faster with SIMD, and make the loop guard and the byte scan faster (P3). The work cannot be spread over more fields, because that would change the game's timing. Only faster code helps. | `BT2_FIELD_LOG` on the gate's path: the slow fields' times before and after. The gate's comparisons and battle hash do not change. |
| D5 | **The graphics card as the limit.** If D2 shows it on heavy stages at 16x, an opt-in "Hold the frame rate" setting lowers super-sampling one step while the GPU falls behind, and raises it again when there is room (P5, for the main renderer). | GPU times (`BT2_GPU_PASS_TIMES`) on the heaviest stage at 16x, and the share of fields on time with the setting on. |
| D6 | **Streaming and first use.** If D2 shows waits for HD textures or new shaders, load the textures a scene needs before it starts, and keep the pipeline cache on disk (P4). | D1's wait counters in a fresh run against a second run. |
| D7 | **The presenter.** If D2 shows pictures ready but shown a refresh late, compare fullscreen with a window, variable refresh on and off, and the compositor's effect, and fix the present timing. | The presents' intervals (as in the responsiveness plan's evenness count) in the user's mode. |
| D8 | **No wait for in-between pictures in heavy stretches** (super attacks, energy blasts; the user, 2026-12-09). The game's thread never waits for an in-between picture at a flip, and the pictures rest from the first one over budget. Steps and evidence below ("Super attacks and energy blasts"). | Late fields and the game's waits for in-between pictures on a scripted heavy stretch, before and after. |

**D2 per picture (2026-12-14), the CPU fight at the user's settings:** the seconds at 55 to 58 pictures were fight
frames without an in-between picture, not late fields: small spare transfers after a list (fixed) and camera cuts
(kept). Numbers in the [December history](../../progress/2026-12.md).
**D8 in the user's super-attack fight (2026-12-14):** no late fields and no waits for in-between pictures; the hitches
were camera cuts held 50 to 75 ms, the in-between thread pairing a cut's lists before naming the cut (up to 41 ms).
Cuts are now found from the scene's camera first (same plan, same section). D8's steps 2 and 3 stay as protection
for slower processors.
**D8 step 3 built (2026-12-14):** the pictures rest from the first sign (`gs/gpu/in_between_pace.h`,
`in_between_pace_tests.cpp`): one wait over 2 ms, or two in-between pictures in a row that took longer than a frame
(the thread then has used its frame of slack); before, three waits in eight flips. Unpaced runs (fast forward, no
window) do not count slow pictures. Checked with `BT2_SIXTY_FPS_SLOW=1000:1100:30` (CPU fight, windowed, 16x, 1,500
flips): 2 stretches rested, the game never waited over 2 ms for them, 4 late fight fields of 2,825. Step 2 (no wait at
all) is not built: with step 3 a stretch costs at most one wait, at its first flip, and only when no slow picture came
before it; skipping a pair needs the second renderer to start from a frame it did not replay.

**D2 read (2026-12-09), the user's run of 2026-12-08 (`user/last-run.log`, fullscreen, 16x, HD, widescreen, 60 fps):**
33 of 11,135 fields late. 60 fps fights: 4,467 in-between pictures shown, 13 not ready, 0 left out to keep a steady
30, 29 not made: D3's rule does not cost pictures now and is left as it is. The worst drops were in films: one heavy
field per burst (about 128,000 game calls, 25 to 34 ms late, the next fields late by the carry-over), three bursts
about 23 flips apart. Reproduced headless in the opening film: field 2,211 decodes 2,160 macroblocks (two pictures)
in 38.9 ms; a usual film field 550 to 780 in 9 ms. Its time: the IPU decoder 40%, the game's code 25%, the runtime
around it 22%.

**Super attacks and energy blasts stutter at 60 fps (the user, 2026-12-09: "super attacks and energy blasts still cause
some stutter").** Read from the user's run (`user/last-run.log`, fullscreen, 16x, HD, widescreen, 60 fps, about six
minutes of play): 34 of 22,934 fields late; the worst ten are two bursts of three flips each (flips 12,497 to 12,499
and 12,595 to 12,597, about 100 flips apart), 23 to 68 ms late, the fields after each heavy one late by the
carry-over. The cause is the game waiting for the in-between pictures: in that run it waited 317 ms for them in all,
over 2 ms at 11 flips, and the in-between pictures rested twice ("2 heavy stretches rested"); the longest in-between
picture took 53.8 ms (13.4 ms on average). Not the graphics card (2 of 22,614 pictures took it longer than a field,
the slowest 20.2 ms) and not loading (the fight reads one sector now and then for its sounds). The rule behind it
(`InBetweenFrames::keepPace`, `gs/gpu/in_between_frames.*`): at a flip the game's thread waits until the in-between
thread is at most one frame behind, and only after 3 such waits in 8 flips does it rest the in-between pictures for
90 flips. So every heavy stretch (a super attack's beam and explosion, a volley of energy blasts, the stage
destroyed) costs the three waits it takes to notice it, each as long as the in-between picture is over budget: the
three late flips of each burst. The heavy frames also have more of the game's own work (67,000 to 79,000 game calls
against about 50,000), but at the measured 8 ms of the game's thread a fight frame that alone stays within the field.
Not reproduced in a scripted run yet: a computer-against-computer fight and a pad script firing blasts and (guessed)
super-attack inputs at the user's settings had no heavy stretch (16 and 19 late fields, all at the fight's start; the
longest in-between picture 35 ms).

**The user's next session (2026-12-09, 22 minutes at the same settings, with the game's thread on a core of its own):**
the game waited 9.9 ms in all for in-between pictures, never over 2 ms at a flip, and rested them for no heavy
stretch; 23 of 69,655 fight fields late; the longest in-between picture 33.3 ms (12.6 ms on average). So the waits
of the earlier run came from the in-between thread losing its processor to the game's (and the reverse), which the
core reserved for the game ended. The steps below stay as protection for slower processors, after the user's report
of what "slow at times" was.

**The fix, in order (D8):**

1. **A scripted heavy stretch to measure with.** A pad script that reliably fires a super attack and a volley of
   blasts in the demo fight (the inputs checked against the game's own command list, the attack seen in saved frames),
   or the user's own session recorded (`run_startup_probe.py --play --record`) and replayed. Measured before and after
   each step: late fields, the game's waits for in-between pictures, the in-between pictures shown.
2. **Never make the game wait for an in-between picture.** At a flip, when the in-between thread is still busy with
   the last pair, the next pair gets no in-between picture (that flip is shown at 30 fps) instead of the game's thread
   waiting. What has to be settled first: whether the second renderer can skip a frame (it starts each picture from
   the main renderer's kept GS state, `keepState` slots, so it may need only that frame's state, not its replay), or
   needs a cheaper replay of the skipped frame's GS input. Check: the user's kind of run with 0 waits over 2 ms, the
   pictures the same as before outside the heavy stretches (`BT2_EARLY_CHECK`-style comparison of the shown
   pictures).
3. **Skip ahead of time.** Rest the in-between pictures from the first over-budget picture, not the third wait (the
   last picture's draw time, and the frame's size in GS words as the early sign), so a heavy stretch costs no late
   flip at all; a steady 30 for its length looks better than a stutter.
4. **Cheaper in-between pictures** (implementation plan item 2: redraw only what moves), so fewer heavy stretches fall
   back to 30 at all.
5. **30 fps:** if the user sees the stutter at 30 fps too (no in-between pictures there), the cause is the game's own
   work in those frames: profile one with `BT2_SAMPLE_PROFILE` on the scripted stretch.

**D4, the films' decoder (2026-12-09):** the input's bit reader in a fixed ring with its hot path inline (it was a
deque read a byte at a time per peek), the colour conversion's chroma terms once per 2 x 2 pixels and its input read
a quadword at a time, decoded and converted output written straight to the destination while the output DMA runs.
Headless opening film, 194 film fields: 1,858 to 1,281 ms in all (31% less), the median field 9.0 to 6.1 ms, the
heaviest 38.9 to 32.9 ms. Exact: GS memory hashed at each of 1,500 flips and the game's RAM at the end byte-identical
to the old decoder's; a test compares the conversion with the per-pixel formula. Left: the heaviest field still
takes about two fields; the rest of its time is the game's code and the runtime's per-call work (P3).
Then the coefficient codes found through lookup tables indexed by the next 16 bits (built from the code tables in the
order the linear search used; that search was the largest decoding cost left): 1,281 to 1,215 ms, the heaviest field
32.9 to 31.2 ms (two runs); exact as above. In all 35% less film work than before D4.

**P3 measured (2026-12-09).** In a fight (CPU fight, flips 1,000 to 1,500, 16x) the dispatcher is the largest single
cost on the game's thread, 10.5% of its samples, beside the entered-function records' set inserts (2%) and the loop
checkpoint (2%); in the film 8%. Its cache in front of the function maps works (0.6% of 75 million calls miss): the
cost is the fixed work of each call (about 50,000 a fight frame), part of which the game's timing depends on (the
calls counted toward a busy field's VBLANK). Tried and reverted: the records as a bitmap over RAM (its misses in the
processor's cache cost what the set did) and the dispatcher's error texts out of line; no change beyond the runs'
noise (3,962 against 4,029 ms of game-thread work over the 500 flips). What is left is calling generated functions
without the dispatcher (Armada's direct calls): a change to the generated code for a few percent, not started. Fights
use about 8 ms of the game's thread a frame, a quarter of the frame's time.
**Direct calls tried and reverted (2026-12-09, the user's go).** `prepare_runtime.py` turned each JAL to a function
of the same program into a call of that function, the runtime still doing the dispatcher's work for it (its preamble,
the busy-field count, the overlay check, the call stack, the coverage records) and making the call through the
dispatcher when the target ran anything else: 94% of the fight's 75 million calls direct, the same call count and
functions entered (the game unchanged), but 4,010 ms against 3,962 (two runs each). A direct call stripped to the
slot check and the busy-field count (an experiment that drops required work) gave 3,893 ms: per-call work can give
at most about 2% of the fight's game thread, about 0.1 ms a frame. The profile's 10.5% in the dispatcher is not
work that can be taken away (the slot's records and the lookups moved samples but not time). P3 is closed: the
game thread's time is the game's own code.
**The films' remaining drops located (2026-12-09).** In the opening films only each film's first field is long (20 ms
for one picture, 31 ms for two; every later field at most 9 ms): the game decodes the film's first pictures in one
field, before anything of the film is shown, so the previous picture is held a field longer. The user's three worst
drops (fields 2622, 2645 and 2670, about 130,000 game calls each) are three such starts; the drops after them are the
catch-up. Per macroblock that field costs what any film field does (14.5 against 13.3 us): the video decoder about
15% of it, the scratchpad through the runtime's checked accesses about 10%, the rest the game's own film code. Both
possible steps (an inline scratchpad path in the generated code, the decoder on its own thread) would leave the field
near 25 ms; not started.
**Direct scratchpad and alias accesses tried and reverted (2026-12-09).** Generated code reaching the scratchpad and
the uncached RAM alias directly (exact: GS memory at every flip and EE RAM unchanged) shortened the two-picture film
start from 31.2 to 29.4 ms, but made the fight 2-3% slower in alternating runs against the same build without it
(3 runs each: 3.96-3.98 s against 4.01-4.10 s per 1,000 fields inline; 3.98-4.08 s against 4.12-4.18 s with the
checks out of line), so it was reverted. The decoder on its own thread was not tried: the game issues one command
per macroblock (about 4 us each) and waits for its output, so the hand-over would cost what it saves. The film-start
field stays as measured above.
**How the BT3 projects play their films (read 2026-12-09 at the user's request, for the approach only):**

- **Tenkaichi3Decomp's port** (`work/references/t3d`, `aec1f8a`; `port/src/plat_movie.c`, `plat_mpeg2.c`): BT3's movie
  player calls Sony's libmpeg (`sceMpegDemuxPss`, `sceMpegGetPicture`), which drives the IPU a macroblock at a time.
  The port replaces the library at that boundary: `sceMpegGetPicture` decodes one whole picture with a small native
  MPEG-2 decoder for intra pictures (both movies are I-pictures only, 512 x 448, 4:2:0; about a tenth of a full
  decoder, integer IDCT, checked against ffmpeg's output) reading the movie file itself, and lays it out in the 16 x 16
  block order the game uploads. The bytes the game feeds to the demuxer are ignored. No IPU, no per-macroblock game
  code: a picture costs the decoder's work and nothing else. It works there because the decompilation owns the
  library's call sites.
- **BT3-Recomp** (`work/references/bt3r`, `e22a34b`): first skipped the films; later the "FMV override" plays an
  injected MP4 (a 4K opening from the texture pack) through FFmpeg on a thread of its own, draws its frames over the
  game's, fades out and pokes the game's skip countdown at the end. The game's own film still runs underneath; it is a
  replacement of the content, not a faster decoder.
- **For this port:** BT2's films go through CRI's Sofdec, which, like libmpeg, issues one IPU command per macroblock
  and waits (above: the film-start field is about 75% the game's own film code, 15% the decoder, 10% the scratchpad).
  The t3d port's gain comes from replacing the per-macroblock loop, not from a faster decoder, which this port already
  has. The equivalent here is a hand-written replacement of Sofdec's decode-a-picture function: the native IPU decoder
  run over the whole picture in one call, writing the same output to the same memory. Open before building it: which
  function is that boundary in BT2, whether its replacement leaves the game's RAM and GS memory byte-identical at every
  flip, and the game's timing (the calls counted toward a busy field's VBLANK change with it; the gate's startup
  comparisons pass through the films). Not started.

**Not adapted, and why:**

- **Armada's own renderer.** paraLLEl-GS is the only renderer (the user, 2026-10-21), and the fork's attempt at a
  native renderer was stopped.
- **Armada's frame-rate changes to the game's logic** (raising the simulation rate). The fight must stay exact (the
  user, 2026-10-20).
- **Save states.** Dropped by the user.
- **Armada's general codegen options.** Not adapted beyond P3: the game thread has room to spare.

## Player features worth taking later

These are smaller and come after the items above, each only if the user wants it:

- **Discord status.** Armada does this through Discord's local pipe, with no SDK and opt-in. It shows the mode, the
  fighters and the stage.
- **Importing a PCSX2 memory card in the launcher.** `tools/saves/card_image.py` already reads card images.
- **A "What's new" page** when a release is first started.

## Order of work

1. **R1, R2, R3 and D1.** They help every future report: issue 5 shows what is missing, and the drops need their
   causes recorded. Then **D2**, one run of the user's play.
2. **Fork part 1, Linux** (closes issue 2), then **R10, CI**, so that Linux and Windows stay built.
3. **D3 with P1 and fork part 2**, measured on Windows; then **D4**; then **D5 to D7** where D2 points.
4. **R12** (two controllers, not urgent for the user), **R4 and R5** (built 2026-12-09), **R6** (built 2026-12-09),
   then **R7** (it depends on the replay check).
5. **R8 and R9**, the updater with fork part 3. (**R11** built 2026-12-08, with release v0.3.)
6. **P2 to P5**, each after its measurement.
7. **Fork part 4** (picture settings) and the later features, as the user chooses.

## Decisions for the user

- **The drops:** in fights (the user, 2026-12-08). Still open: which stages, and one fight of their play in
  fullscreen with the drop summary.

- **The Linux fork:** take it in the four parts above, keeping its commits, or ask for a pull request from its
  author.
- **The updater:** whether to sign releases (a key only the user holds) and to check for updates. The fork's
  updater asks GitHub once per start.
- **CI:** whether the workflow runs on the public repository.
- **The fork's picture settings:** which to take, and which stay off by default.
