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

Release v0.5 was published 2026-12-10. History: [October](../progress/2026-10.md), [November](../progress/2026-11.md),
[December](../progress/2026-12.md).

## Next

**Priority since 2026-12-09 (the user):** how the game feels (frame times, input lag, even pictures at 60 and 30 fps),
then the glitches players reported. In order:

1. **Frame times at 60 fps.** Done 2026-12-13/14: the widescreen HUD placed at the game's own records, a
   constant-colour path in the palette painter, the presenter forgetting a single slow picture; against v0.5, 60
   pictures a second from a fight's fourth second and a GS thread's work 10.4 to 8.2 ms a frame
   ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Compared with v0.5"). The seconds at 55 to 58 early in
   a fight measured per picture (2026-12-14): small spare transfers after a list refused 9 in-between pictures a
   fight (fixed); the rest are the game's camera cuts (same plan, "The seconds at 55 to 58, per picture"). Heavy
   moments go with item 2.
   The benchmark since 2026-12-15: the user's 7 recorded fights at their settings, replayable exactly and silently
   ([PROG.md](../PROG.md), "The 60 fps benchmark"); next, the game's late fields 1 to 3 s into each fight.
   The user's super-attack fight (2026-12-14): the hitches were camera cuts held 50 to 75 ms (pairing a cut's lists
   took up to 41 ms); cuts are now found from the scene's camera first. Waiting for the user's next such fight.
2. **No stutter in super attacks at 60 fps** (the user, 2026-12-09; same plan, D8): resting the in-between pictures
   from the first slow one is built (2026-12-14); camera cuts repeat their picture at the in-between moment (as the
   BT3 port does). Left: never waiting at all (step 2), only if a heavy stretch still shows its first late flip.
3. **Cheaper in-between pictures** ([native fight rendering plan](../plans/graphics/NATIVE_FIGHT_RENDERING_PLAN.md)):
   10.8 ms each now (2.0 pairing and blending, 2.3 VIF1 and VU1, 6.4 waiting for the second renderer, which draws the
   whole frame again). Redrawing only what moves was measured 2026-12-14 and dropped: the camera moves every fight
   frame, only 5% of the drawing data repeats, and the changed drawing covers the whole screen in 98% of frames (same
   plan, "Redraw only what moves"); reusing unchanged VU1 batches (P2) falls with it. The in-between thread copies
   only the blocks it changes (2026-12-14). Left: the 1.95 MB of texture uploads repeated each frame; the big step
   would be the BT3 port's way, replaying the main renderer's processed draws with blended vertices (not planned).
4. **Input lag** ([responsiveness plan](../plans/ee/RESPONSIVENESS_PLAN.md), step 7): early pictures at 60 fps (69 ms
   from press to screen) and at 30 fps with Low input lag (77 ms; PCSX2 108), on by default. Now: run-ahead
   ([plan](../plans/ee/RUN_AHEAD_PLAN.md)), a game frame (33 ms) off every press in fights. Step 1 measured: a save
   copies about 1 MiB a frame and the fight's wait is a clean boundary. Next: the rerun check (step 2).
5. **Screens without variable refresh** ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Smooth on a 144 Hz
   display without VRR"): each in-between picture blended for the refresh it is shown on; 72 pictures a second at
   144 Hz.
6. **120 fps** (same plan, "120 fps"): built 2026-12-14 as an experiment and removed the same day, never released
   (the user: visual artifacts, motion off). Not planned again.
7. **Players' reports** ([HD textures plan](../plans/graphics/HD_TEXTURES_PLAN.md)): fighters blurry far away (measured
   2026-12-14: the same model and textures at every distance, no mip levels; only more samples help, item 9); the
   destroyed Namek's flicker at 60 fps; base Goku stretched once; the widescreen guard-break glow. Stops in a player's
   play are mapped with `discovery_loop.py --player-stop`.
8. **Robustness** ([plan](../plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md)): R7, a player's session replayed, then R8 on.
9. **Picture:** rendering above 16x for 4K (image quality plan step 8); upscaled versions of the effects' textures the
   HD pack lacks ([plan](../plans/graphics/TEXTURE_UPSCALING_PLAN.md)); the menu video's first field
   ([plan](../plans/video/NATIVE_PICTURE_DECODE_PLAN.md)).
10. **Later:** online's Dragon Rush prompts and lock-on in play ([online plan](../plans/online/ONLINE_BATTLE_PLAN.md));
    the exhaustive battle sweep; run-ahead (responsiveness step 8).
11. **The user's decisions:** a matchmaking server, rollback; releases follow the
    [release plan](../plans/launcher/RELEASE_PLAN.md).

## Working method

- **"Continue"** runs a goal-driven pass as [AGENTS.md](../../AGENTS.md) defines, through "Next" in order: inspect,
  gather evidence, implement the native replacement or general behavior, test and compare, rerun Release, next item.
  A new subsystem gets its plan in `docs/plans/<subsystem>/` first.
- **Evidence:** local captures, the tools and the [reference architecture](../reference/REFERENCE_ARCHITECTURE.md);
  adapt reference behavior, never copy implementations or decompiled game code. Keep facts, hypotheses and unknowns
  apart; keep unknown names neutral.
- **Content:** game content in ignored `rom/` or `game_data/`, analysis in `work/` or `research/`, generated code in
  `game/generated/`; never commit proprietary content.
- **End of a pass:** the gate, [PROG.md](../PROG.md), the handoff and the monthly history, a review of the staged
  files, commit and push.
