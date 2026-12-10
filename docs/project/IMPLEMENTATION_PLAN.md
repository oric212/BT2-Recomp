# Implementation plan

Target: *Dragon Ball Z: Budokai Tenkaichi 2*, North American PS2 release SLUS-21441, running the original game logic natively on Windows 10/11 x64. Build with Visual Studio 2022, MSVC, C++20 and CMake.

**Goal:** a native Windows x64 port with a minimal compatibility layer, not a PS2 emulator. The game's EE code is statically recompiled to C++; the PS2 hardware underneath is replaced by native services (disc, sound, controller, memory card) and GPU rendering through paraLLEl-GS. Then optional enhancements that never change how the game plays.

## Direction

| Area | Decision |
| --- | --- |
| Game code | The recompiled EE code is the base. Hand-written C++ only where it pays off (hardware-facing code, hot loops). No full decompilation. An EE interpreter only as a logged bridge for code the map does not hold yet, compiled natively at the next build (2026-10-18, [plan](../plans/ee/WHOLE_GAME_COVERAGE_PLAN.md)). |
| IOP side | Native RPC services answer the game's SIF RPC requests (disc, files and heap, controller, memory card, sounds, CRI ADX); no IOP code runs (2026-10-11). |
| Graphics | The game's own GIF and VIF packets, rendered on the GPU by [paraLLEl-GS](../reference/REFERENCE_ARCHITECTURE.md#parallel-gs-gs-rendering-reference); VU1 programs native, the heaviest hand-written. The only renderer; the GS command sink checks the packets on the game's thread (the CPU renderer was removed 2026-10-21), and each renderer takes its data on a GS thread of its own (2026-10-25). |
| Films and sound | The game's Sofdec library decodes the films through a native IPU; ADX streams and a native effects sampler are mixed by the port. |
| Enhancements | Off by default, settings in the launcher and the in-game menu. They must leave the fight's speed, physics and results exactly as in the original (the user, 2026-10-20), and the port must not be held back by the processor or the graphics card. |
| Hardware use | The port uses the machine: work that does not feed back into the game runs on threads of its own (the GS threads, the in-between pictures), and RAM and VRAM hold what avoids waits (HD textures streamed ahead). Emulated work becomes native code where a measurement shows it pays (the user, 2026-10-25). The game's own computation (its lighting, its physics) stays the game's. |

## Architecture rules

- **Native service over emulation**, at the highest boundary BT2's evidence supports; emulate only what the game drives directly (EE DMA, GIF and VIF packets, VU1, the IPU, the EE kernel).
- **Implement what BT2 requires,** in the simplest native form; **one implementation per behavior**; generalize verified special cases instead of handlers gated on guest PCs, stack offsets or call counts; remove what a replacement makes obsolete.
- **Game-visible results must match** the original (EE memory, files, replies, frames, sound); compare byte-exactly where possible. **Fail explicitly** at a checked boundary; never fabricate success.
- **Tests** for each service request type and each generalized behavior; status in the vocabulary of [PROG.md](../PROG.md).
- **Performance:** measure Release builds on representative workloads; report time per frame or share of run time, never projected gameplay performance.
- **Threads:** a renderer is used by one thread at a time; the game's thread waits for a GS thread only where it needs the renderer's result. A threading change is checked unpaced (headless) as well as in the window, and under AddressSanitizer when it crashes.

## Milestones

| Milestone | Status |
| --- | --- |
| Foundation, generation, startup to the frame loop, controller and card checks | ✅ Verified |
| Films, title, menus, all game modes, story mode (all parts and towns without input) | 🟢 Operational |
| Versus battle with a controller, sound, real-time speed | 🟢 Operational |
| Saving | ✅ Verified (byte-identical to the original's) |
| Launcher, settings, in-game menu, release package | 🟢 Operational |
| Enhancements: HD textures, super-sampling, widescreen, 60 fps battles, fast loading, Low input lag | 🟢 Operational |
| Online battle | 🟢 Operational |
| Final validation: the PCSX2 comparison, the exhaustive battle sweep | 🟢 The comparison closed 2026-11-16 (the fight's logic, VU1, GS memory and loaded data, the first menus, the services to the title demo equal or explained); the sweep later |

## Current next step

Done: native services, GPU rendering, films (decoded by native code since 2026-12-09), the 3D pipeline, sound,
controllers, every game mode, saving, the enhancements, the launcher and release packages (v0.3, 2026-12-08), online
battles, crash reports and the record of the last 20 seconds, and the PCSX2 comparison (closed 2026-11-16,
[plan](../plans/validation/PCSX2_COMPARISON_PLAN.md)). History: [October](../progress/2026-10.md),
[November](../progress/2026-11.md), [December](../progress/2026-12.md).

**Priority since 2026-12-09 (the user): speed and how the game feels to play: input lag, tearing and the missing
in-between pictures at 60 fps.** Next, in order:

0. **Smooth at 60 and 30 fps on a 144 Hz display without VRR** (the user, 2026-12-10: out of the box, no switch to
   120 Hz; [60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Smooth on a 144 Hz display without VRR").
   Measured: our presents even, but DWM composes every present mode tried and drops 13 to 29% of presents; exclusive
   fullscreen did not help. Presents at the display's refreshes tried 2026-12-10 and left as an experiment
   (`BT2_REFRESH_SLOTS=1`): fullscreen is flipped directly in some runs (smooth, nothing dropped) and composed in
   others (22 to 34% dropped). Since 2026-12-10 presents no longer wait for the refresh (as the BT3 port): fullscreen
   flipped directly in every run, nothing dropped, display latency 17 ms. Next: the user's play; a display without
   variable refresh (blending for the refresh shown, 72 pictures a second at 144 Hz).

1. **Shorter input lag: a frame's lists drawn when the game has built them**
   ([responsiveness plan](../plans/ee/RESPONSIVENESS_PLAN.md) step 7). Built 2026-12-09 at 30 fps, opt-in
   (`BT2_PREDICTED_FRAMES=1`): every predicted picture equal to the main renderer's; with the game's thread on a core
   of its own (the late fields' cause, fixed for every run) 75.7 ms from press to screen against 108 without (PCSX2
   108), 11 late fight fields in 75 s. At 60 fps (the user's setting) a first form was taken back (its pictures did not
   move); built again the same night as early pictures: the in-between renderer finishes its picture at the end of the
   list's field and the main renderer's finished picture follows a field later (press to screen 69.4 ms instead of
   111.1, each in-between picture between its neighbours). Next: the user's play; predicted frames at 30 fps replaced
   by the same early scanout.
2. **No stutter in super attacks and energy blasts at 60 fps** (the user, 2026-12-09;
   [robustness and speed plan](../plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md), D8): the game's thread waits for
   in-between pictures over budget (up to 54 ms), three times per heavy stretch before they rest. Next: a scripted
   heavy stretch to measure with, then never waiting for an in-between picture, then resting them from the first slow
   one. The user's 22-minute session of 2026-12-09 (the game's thread on its own core) had no such wait over 2 ms;
   they still felt the game "slow at times", which its counts do not show: their description decides what comes next.
3. **Cheaper in-between pictures** (60 fps; [native fight rendering plan](../plans/graphics/NATIVE_FIGHT_RENDERING_PLAN.md)).
   Measured 2026-12-09 (CPU fight at the user's settings, Release headless): 10.8 ms per in-between picture (the
   longest 33.7 ms), of which 2.3 ms pairing and blending, 2.5 ms VIF1 and VU1, 6.0 ms waiting for the second
   renderer, which draws the whole frame again; the profiles are flat. In the user's fight of 2026-12-09: 11.8 ms
   on average, the longest 43.8 ms, 6 not ready in time, 28 ready but left out to keep a steady 30, 56 frames whose
   lists did not pair. The way to a large gain is redrawing only what moves between the frames (the fighters and their
   effects) over the older frame's picture. The Linux fork has no such step (checked 2026-12-09); its half-size state
   copies are taken (about 0.56 ms of GPU less a fight frame).
4. **Fight frames late by a field** (the user's run of 2026-12-09: 4 fields late by a whole field or more, the worst
   36.7 ms at flip 5,637 with 59,085 game calls): profile those frames
   ([robustness and speed plan](../plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md), D2).
5. **The user's open reports** ([HD textures plan](../plans/graphics/HD_TEXTURES_PLAN.md)): Burter's lines fixed
   2026-12-09 (their play left); Full Power Frieza's dome red and Turles' face without its lines for a moment (drawn
   palettes named from a copy a few frames old: fixed 2026-12-09 for every fighter by painting them on the CPU, their
   look left); fighters blurry from far away (next: which textures and LOD the far draws
   use); the destroyed Namek's flicker at 60 fps (put back by the user,
   [60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md)); base Goku stretched once as he kicked (not looked at);
   the widescreen guard-break glow a third too large. Stops in a player's play are mapped with
   `discovery_loop.py --player-stop`.
6. **Robustness** ([plan](../plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md)): R7, a player's session replayed (first
   whether a live session replays to the same battle hash), then R8 onwards.
7. **Picture:** rendering above 16x for a 4K screen (image quality plan step 8, the user's decision); the menu video's
   first field (18.3 ms, [plan](../plans/video/NATIVE_PICTURE_DECODE_PLAN.md)).
8. **Later:** online's Dragon Rush prompts and lock-on in play ([online plan](../plans/online/ONLINE_BATTLE_PLAN.md));
   textures the HD pack lacks upscaled by the port ([plan](../plans/graphics/TEXTURE_UPSCALING_PLAN.md)); the
   exhaustive battle sweep; run-ahead (responsiveness step 8).
9. **The user's decisions:** a matchmaking server, rollback, publishing releases ([release plan](../plans/launcher/RELEASE_PLAN.md)).

## Working method

- **"Continue"** runs a goal-driven pass as [AGENTS.md](../../AGENTS.md) defines: work through "Current next step" in order: inspect → evidence → native replacement or general behavior → tests and comparisons → Release rerun → next item. A new subsystem gets its plan in `docs/plans/<subsystem>/` first.
- **Evidence:** local captures, the tools and the [reference architecture](../reference/REFERENCE_ARCHITECTURE.md); adapt reference behavior, never copy implementations or decompiled game code. Record confirmed facts, hypotheses and unknowns separately; keep unknown names neutral.
- **Content:** game content in ignored `rom/` or `game_data/`, analysis in `work/` or `research/`, generated code in `game/generated/`; never commit proprietary content.
- **End of a pass:** the gate, [PROG.md](../PROG.md), the handoff and the monthly history, a review of the staged files, commit and push.
