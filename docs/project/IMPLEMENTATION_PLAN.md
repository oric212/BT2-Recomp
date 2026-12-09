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

Done: native services, GPU rendering, films, the 3D pipeline, sound, controller, all modes without input, performance, the enhancements, the launcher and release package, online battles, the PCSX2 comparison (closed 2026-11-16, [plan](../plans/validation/PCSX2_COMPARISON_PLAN.md)) (history: [October](../progress/2026-10.md), [November](../progress/2026-11.md)).

Next, in order:

1. **The user's open reports**, as detail comes: in-between pictures paired piece by piece, done 2026-12-08 ([per-piece plan](../plans/graphics/PER_PIECE_BLEND_PLAN.md); the user: tearing fixed); the destroyed Namek's flicker at 60 fps, put back for a later pass at the user's word ([60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md)); base Goku stretched for a moment as he kicked (the user, 2026-12-09, in the edge filter's test run: not yet looked at); Frieza's lines with HD fixed 2026-12-08 (taken as the "over the ocean" report too); characters under water with HD, solved (the user, 2026-12-08) ([HD textures plan](../plans/graphics/HD_TEXTURES_PLAN.md)). Stops in the user's play are mapped with `discovery_loop.py --player-stop`.
2. **Picture and responsiveness:** an edge filter, built 2026-12-09, the user's look left; rendering at a 4K screen's resolution, waiting for the user's decision (both [image quality plan](../plans/graphics/IMAGE_QUALITY_PLAN.md) steps 7 and 8); 60 fps load work ([native fight rendering plan](../plans/graphics/NATIVE_FIGHT_RENDERING_PLAN.md)); responsiveness steps 7 and 8 ([plan](../plans/ee/RESPONSIVENESS_PLAN.md); waiting for the user's go).
3. **Online, left for later** ([online plan](../plans/online/ONLINE_BATTLE_PLAN.md)): the Dragon Rush's prompts; lock-on in play.
4. **Later features:** textures the HD pack lacks upscaled by the port ([plan](../plans/graphics/TEXTURE_UPSCALING_PLAN.md)); the exhaustive battle sweep.
5. **The user's decisions:** a matchmaking server, rollback, publishing releases ([release plan](../plans/launcher/RELEASE_PLAN.md)).
6. **Films decoded natively, in progress since 2026-12-09** (the user's request): Sofdec's picture decode (0x318FC8) and its macroblock rows (0x319208) as native code driving the native IPU, estimated to make film fields about 3 times shorter; step 1 begun (the row function read; next the trace of one picture and the macroblock layer) ([plan](../plans/video/NATIVE_PICTURE_DECODE_PLAN.md)).
7. **In progress since 2026-12-08** (step 1 built: crash reports, Make a report, plain stop reasons, the frame-drop log; D2 read from the user's run 2026-12-09: drops in films; D4's decoder work done, the heaviest film field still two fields; P3 measured and closed 2026-12-09: direct calls tried, per-call work gives under 2%; R4 and R5 built 2026-12-09: a lost graphics device and a stalled game thread end cleanly; R6 built 2026-12-09: the record of the last 20 seconds, written with a crash or a stop and on F8; next R7, replaying a player's session, which starts with a check that a live session replays to the same battle hash): fewer issues and better speed, adapted from the Armada port and the Linux fork: crash reports, start-up checks, frame drops at 60 and 30 fps, the Linux fork in parts, the in-between pictures' cost ([plan](../plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md)).

## Working method

- **"Continue"** runs a goal-driven pass as [AGENTS.md](../../AGENTS.md) defines: work through "Current next step" in order: inspect → evidence → native replacement or general behavior → tests and comparisons → Release rerun → next item. A new subsystem gets its plan in `docs/plans/<subsystem>/` first.
- **Evidence:** local captures, the tools and the [reference architecture](../reference/REFERENCE_ARCHITECTURE.md); adapt reference behavior, never copy implementations or decompiled game code. Record confirmed facts, hypotheses and unknowns separately; keep unknown names neutral.
- **Content:** game content in ignored `rom/` or `game_data/`, analysis in `work/` or `research/`, generated code in `game/generated/`; never commit proprietary content.
- **End of a pass:** the gate, [PROG.md](../PROG.md), the handoff and the monthly history, a review of the staged files, commit and push.
