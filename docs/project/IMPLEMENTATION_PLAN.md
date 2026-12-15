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

Release v0.6 was published 2026-12-14. History: [October](../progress/2026-10.md), [November](../progress/2026-11.md),
[December](../progress/2026-12.md).

## Next

**Priority since 2026-12-09 (the user):** how the game feels (frame times, input lag, even pictures at 60 and 30 fps),
then the glitches players reported. In order:

1. **A replay that times like live play.** The benchmark (the user's 7 recorded fights,
   `work/perf/bench60-20261215-115121/`; [PROG.md](../PROG.md), "The 60 fps benchmark") replays with the same game
   output, but its pictures at fight starts wait 80 to 150 ms for the graphics queue where the live session waited at
   most 33 ms, on old and new code alike. Find why, in this order:
   1. Replay through the player's own path: `BT2_PLAYER_SETTINGS` and `BT2_HOST_INPUT` as `bt2-game` sets them (check
      first that the pad script still drives port 1 then; the player session replaces `on_pad_input`).
   2. If that is not it: time the whole graphics queue (both renderers, the presenter's copies, DXGI's copy) per
      picture through the stretch flips 2,100 to 2,250, to find what holds the queue while the GPU is only 50 to 80%
      busy. The presenter's thread waits there on the picture's copy fence (42% of its samples).
   Done when a silent replay's fight-start gaps match the live log's (the longest about 33 ms).
2. **Stutters at fights' starts: the game's GS readbacks** ([readback plan](../plans/graphics/GS_READBACK_PLAN.md),
   "Deferred readbacks"). Built and uncommitted: a copy back from the GS is answered when the game first uses it
   instead of at once. Exact (guest memory hash of 10,657 fields and 6.2 MB of copied bytes equal). On the replay of
   item 1, compare with `BT2_SYNC_READBACKS=1`; keep it only with fewer late fields and shorter gaps, otherwise go back
   to the synchronous answer and drop the paraLLEl-GS patch. Then the gate, docs, commit.
3. **Fight 4's first 0.3 s at 30 pictures a second** (flips 10,640 to 10,647): its in-between pictures were not ready
   (`latency.log.replaced`). Find which part of the in-between picture is late at a fight's start (pairing, VU1, the
   second renderer, first-use costs) and fix that part for every fight.
4. **In-between pictures 2 to 5 ms late mid-fight** (about 13 a minute in the benchmark), with the remaining causes
   from 2026-12-14: the in-between renderer's submit waiting 14 to 25 ms, the one slow pairing case, late game fields.
   Measured as a whole on the benchmark's replay, by cause.
5. **No stutter in super attacks at 60 fps** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), D8): camera
   cuts found from the camera first (2026-12-14); waiting for the user's next super-attack fight. Left: never waiting
   at all (step 2), only if a heavy stretch still shows its first late flip.
6. **Cheaper in-between pictures** ([native fight rendering plan](../plans/graphics/NATIVE_FIGHT_RENDERING_PLAN.md)):
   10.8 ms each. Left: the 1.95 MB of texture uploads repeated each frame; the BT3 port's way (replaying the main
   renderer's processed draws with blended vertices) is not planned.
7. **Input lag** ([responsiveness plan](../plans/ee/RESPONSIVENESS_PLAN.md), step 7): run-ahead
   ([plan](../plans/ee/RUN_AHEAD_PLAN.md)), a game frame (33 ms) off every press in fights. Step 1 measured. Next:
   step 2, the save and restore with the rerun check. Menu pauses: the user wants another approach than the two
   offered (same plan, "Menu pauses when an entry changes").
8. **Screens without variable refresh** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Smooth on a 144 Hz
   display without VRR"): each in-between picture blended for the refresh it is shown on.
9. **Players' reports** ([HD textures plan](../plans/graphics/HD_TEXTURES_PLAN.md)): the destroyed Namek's flicker at
   60 fps; base Goku stretched once; the widescreen guard-break glow. Stops in a player's play are mapped with
   `discovery_loop.py --player-stop`.
10. **Robustness** ([plan](../plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md)): R7, a player's session replayed, then R8 on.
11. **Picture:** rendering above 16x for 4K (image quality plan step 8); upscaled versions of the effects' textures the
    HD pack lacks ([plan](../plans/graphics/TEXTURE_UPSCALING_PLAN.md)); the menu video's first field
    ([plan](../plans/video/NATIVE_PICTURE_DECODE_PLAN.md)).
12. **Later:** online's Dragon Rush prompts and lock-on in play ([online plan](../plans/online/ONLINE_BATTLE_PLAN.md));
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
