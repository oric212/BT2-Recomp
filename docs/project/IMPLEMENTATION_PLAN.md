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

Working rules: [AGENTS.md](../../AGENTS.md). For performance work also:

- **A timing change stays only when a measurement shows it helps,** as time per frame or share of run time.
- **Stutters are fixed by cause, not by flip** (the user, 2026-12-15).
- **Threads:** a renderer is used by one thread at a time; the game's thread waits for a GS thread only for a result it needs. Check
  threading changes unpaced and in the window, and under AddressSanitizer when they crash.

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

**Priority** (the user, 2026-12-09): how the game feels (frame times, input lag, even pictures at 60 and 30 fps), then the glitches players
reported. What is open right now: the [handoff](../progress/ACTIVE_PASS.md).

1. **Low input lag as one setting, with even pictures** ([run-ahead plan](../plans/ee/RUN_AHEAD_PLAN.md)): built; the
   user's play.
2. **Late pictures left at 60 fps** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), step 10): the three long gaps first.
3. **Screens without variable refresh** (the same plan, step 11): each in-between picture blended for the refresh it is shown on.
4. **Cheaper pictures,** for weaker cards (the same plan, steps 13 and 14).
5. **Players' reports:** thin slivers of lava on the destroyed Namek at 60 fps; base Goku stretched once; the widescreen guard-break glow
   ([HD textures plan](../plans/graphics/HD_TEXTURES_PLAN.md)). Stops in a player's play: `discovery_loop.py --player-stop`.
6. **Robustness** ([plan](../plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md)): R7, a player's session replayed, then R8 on.
7. **Picture:** above 16x for 4K ([image quality plan](../plans/graphics/IMAGE_QUALITY_PLAN.md), step 8); upscaled effect textures the HD pack lacks
   ([plan](../plans/graphics/TEXTURE_UPSCALING_PLAN.md)); the menu video's first field ([plan](../plans/video/NATIVE_PICTURE_DECODE_PLAN.md)).
8. **Later:** menu pauses, another way than the two offered ([responsiveness plan](../plans/ee/RESPONSIVENESS_PLAN.md)); online's Dragon Rush
   prompts and lock-on in play ([online plan](../plans/online/ONLINE_BATTLE_PLAN.md)); the exhaustive battle sweep. Releases follow the
   [release plan](../plans/launcher/RELEASE_PLAN.md).

**Not planned again:** 120 fps (built and removed 2026-12-14), redrawing only what moves (dropped 2026-12-14), the BT3 port's way of replaying the
main renderer's draws with blended vertices.
