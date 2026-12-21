# Implementation plan

**Target:** *Dragon Ball Z: Budokai Tenkaichi 2*, North American PS2 release SLUS-21441, running natively on
Windows 10/11 x64 (Visual Studio 2022, MSVC, C++20, CMake).

**Goal:** a native port with the smallest layer that stands in for the PS2, not an emulator. The game's EE code is
recompiled to C++; the hardware under it is replaced by native services and GPU rendering. Then optional
enhancements that never change how the game plays.

## Direction

| Area | Decision |
| --- | --- |
| Game code | The recompiled EE code is the base; hand-written C++ only where it pays (hardware-facing code, hot loops); no full decompilation. An EE interpreter runs only as a logged bridge for code the map lacks, compiled natively at the next build ([plan](../plans/ee/WHOLE_GAME_COVERAGE_PLAN.md), 2026-10-18). |
| IOP side | Native services answer the game's SIF RPC requests (disc, files and heap, pads, memory card, sounds, CRI ADX); no IOP code runs (2026-10-11). |
| Graphics | The game's own GIF and VIF packets, drawn on the GPU by [paraLLEl-GS](../reference/REFERENCE_ARCHITECTURE.md#parallel-gs-gs-rendering-reference), the only renderer (2026-10-21); VU1 programs native; each renderer takes its data on a GS thread of its own (2026-10-25). |
| Films and sound | The game's Sofdec library decodes the films through a native IPU; ADX streams and a native effects sampler are mixed by the port. |
| Enhancements | Off by default, set in the launcher and the in-game menu. The fight's speed, physics and results stay exactly the original's (the user, 2026-10-20); a slow PC loses extras, never game speed. |
| Hardware use | Work that does not feed back into the game runs on threads of its own; RAM and VRAM hold what avoids waits. Emulated work becomes native where a measurement shows it pays (2026-10-25); per-frame costs are weighed against a hook at the game's own function first (2026-12-13). The game's own computation stays the game's. |

## Rules

- **Native service over emulation,** at the highest boundary BT2's evidence supports; emulate only what the game
  drives directly (EE DMA, GIF and VIF packets, VU1, the IPU, the EE kernel).
- **What BT2 needs, in the simplest native form;** one implementation per behavior; generalize verified cases instead
  of handlers gated on guest PCs, stack offsets or call counts; remove what a replacement makes obsolete.
- **Results the game sees match the original** (EE memory, files, replies, frames, sound), compared byte for byte where
  possible. **Fail explicitly** at a checked boundary; never fake success.
- **Tests** for each service request type and each generalized behavior; grades as [PROG.md](../PROG.md) defines them.
- **Performance** is measured on Release builds with representative workloads, as time per frame or share of run time.
  A timing change is kept only when a measurement shows it helps; an exact change that does not help is not kept.
- **Stutters are fixed by cause, not by flip** (the user, 2026-12-15): the benchmark shows where the time goes; the fix
  is the general behavior behind it.
- **Threads:** a renderer is used by one thread at a time; the game's thread waits for a GS thread only for a result
  it needs. Threading changes are checked unpaced and in the window, and under AddressSanitizer when they crash.

## Milestones

| Milestone | State |
| --- | --- |
| Generation, startup to the frame loop, controller and card checks | compared |
| Films, title, menus, every game mode, story mode | played (menus compared) |
| Versus battle with a controller, sound, real-time speed | compared (fight logic), played |
| Saving | compared (byte for byte) |
| Launcher, settings, in-game menu, release package | played |
| Enhancements: HD textures, super-sampling, widescreen, 60 fps, fast loading, Low input lag | played |
| Online battle | played |
| PCSX2 comparison | closed 2026-11-16 ([plan](../plans/validation/PCSX2_COMPARISON_PLAN.md)); the exhaustive battle sweep later |
| 60 fps fights without stutters | in progress: the benchmark recorded 2026-12-15, causes being fixed |

Release v1.0 was published 2026-12-21. History: [October](../progress/2026-10.md), [November](../progress/2026-11.md),
[December](../progress/2026-12.md).

## Next

**Priority since 2026-12-09 (the user):** how the game feels (frame times, input lag, even pictures at 60 and 30 fps),
then the glitches players reported. In order:

1. **The user plays the deferred GS readbacks** (done 2026-12-15, [readback plan](../plans/graphics/GS_READBACK_PLAN.md),
   "Deferred readbacks"): whether the 2 or 3 hitches 1 to 3 s into each fight are gone. The benchmark replays
   windowed and silent like the live session (`BT2_MASTER_VOLUME=0` with the fast-loading fix); use it for every
   timing change below.
2. **Stutters by cause, revised 2026-12-20** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "The GPU's
   load measured"): the half clock of 2026-12-15 does not reproduce (the card's clock read from its driver: high
   throughout; fight 4's start 11 to 12.5 ms a frame), and the GPU works 44% of each frame with both renderers (an
   overlay's 90% adds the two queues). Of the replay's late pictures, two thirds are the in-between picture's
   processor work (blend and second GS thread 2 to 5 times their usual time), a fifth GPU work queued late. In that
   order: (a) the in-between picture's processor work on its late frames, (b) GPU work ordered by when it is due,
   (c) the GPU's measured costs (native passes 3.7 ms, palettes 1.5, the second renderer's duplicated uploads).
   Native fights ([plan](../plans/graphics/NATIVE_FIGHT_RENDERING_PLAN.md), "Revision of 2026-12-20") only where a
   step cuts a measured cost. The user's decision on this order is open.
3. **In-between pictures 2 to 5 ms late mid-fight** (about 14 a minute in the benchmark). GPU memory calls no longer
   wait under Granite's memory lock (2026-12-15, [60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "GPU memory
   calls without waits": each fight's longest gap). Left: heavy frames' in-between work (the GS thread's time follows
   the frame's draw data), GPU work or copies finishing late. Measured as a whole on the benchmark's replay, by cause.
4. **No stutter in super attacks at 60 fps** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), D8): camera
   cuts found from the camera first (2026-12-14); waiting for the user's next super-attack fight. Left: never waiting
   at all (step 2), only if a heavy stretch still shows its first late flip.
5. **Cheaper in-between pictures** ([native fight rendering plan](../plans/graphics/NATIVE_FIGHT_RENDERING_PLAN.md)):
   10.8 ms each; item 2's native 3D (its step 6) takes the fighters' vertices off the second GS thread. Left: the 1.95 MB of texture uploads repeated each frame; the BT3 port's way (replaying the main
   renderer's processed draws with blended vertices) is not planned.
6. **Input lag** ([responsiveness plan](../plans/ee/RESPONSIVENESS_PLAN.md), step 7): run-ahead
   ([plan](../plans/ee/RUN_AHEAD_PLAN.md)), a game frame (33 ms) off every press in fights. Steps 1 to 6 done at 30 fps
   (`BT2_RUN_AHEAD=1`: pictures 26 ms sooner, the fight unchanged, a quarter of fight fields late). Next: the user's play,
   run-ahead with 60 fps, then the setting (step 7). Menu pauses: the user wants another approach than the two
   offered (same plan, "Menu pauses when an entry changes").
7. **Screens without variable refresh** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Smooth on a 144 Hz
   display without VRR"): each in-between picture blended for the refresh it is shown on.
8. **Players' reports** ([HD textures plan](../plans/graphics/HD_TEXTURES_PLAN.md)): the destroyed Namek's flicker at
   60 fps; base Goku stretched once; the widescreen guard-break glow. Stops in a player's play are mapped with
   `discovery_loop.py --player-stop`.
9. **Robustness** ([plan](../plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md)): R7, a player's session replayed, then R8 on.
10. **Picture:** rendering above 16x for 4K (image quality plan step 8); upscaled versions of the effects' textures the
    HD pack lacks ([plan](../plans/graphics/TEXTURE_UPSCALING_PLAN.md)); the menu video's first field
    ([plan](../plans/video/NATIVE_PICTURE_DECODE_PLAN.md)).
11. **Later:** online's Dragon Rush prompts and lock-on in play ([online plan](../plans/online/ONLINE_BATTLE_PLAN.md));
    the exhaustive battle sweep. **The user's decisions:** a matchmaking server, rollback; releases follow the
    [release plan](../plans/launcher/RELEASE_PLAN.md).

Not planned again: 120 fps (built and removed 2026-12-14), redrawing only what moves (measured and dropped 2026-12-14).

## Working method

- **"Continue"** runs a goal-driven pass as [AGENTS.md](../../AGENTS.md) defines, through "Next" in order: inspect,
  gather evidence, implement the native replacement or general behavior, test and compare, rerun Release, next item.
  A new subsystem gets its plan in `docs/plans/<subsystem>/` first.
- **Evidence:** local captures, the tools and the [reference architecture](../reference/REFERENCE_ARCHITECTURE.md);
  adapt reference behavior, never copy implementations or decompiled game code. Keep facts, hypotheses and unknowns
  apart; keep unknown names neutral.
- **Content:** game content in ignored `rom/` or `game_data/`, analysis in `work/` or `research/`, generated code in
  `game/generated/`; never commit proprietary content.
- **End of a pass:** the gate (only for a change that is kept), [PROG.md](../PROG.md), the handoff and the monthly
  history, a review of the staged files, commit and push.
