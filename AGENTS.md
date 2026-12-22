# BT2 project working instructions

Use this repository as the project root.

## Start of a session

1. Read [the handoff](docs/progress/ACTIVE_PASS.md): the state, what is open, what waits for the user.
2. For "continue", take the next item of ["Next"](docs/project/IMPLEMENTATION_PLAN.md#next) and read the plan it links to.
3. Look the rest up when needed:

| Need | Where |
| --- | --- |
| How to run, measure or compare; ids; lessons | [RECIPES.md](docs/guides/RECIPES.md) |
| A tool's options, a `BT2_` variable | [TOOLS.md](docs/guides/TOOLS.md) |
| Where code lives and new code goes | [RUNTIME_LAYOUT.md](docs/guides/RUNTIME_LAYOUT.md) |
| What works, known problems, numbers | [PROG.md](docs/PROG.md) |
| An unfamiliar PS2 subsystem, or architecture | [REFERENCE_ARCHITECTURE.md](docs/reference/REFERENCE_ARCHITECTURE.md) and its sources, then the plan in `docs/plans/`: before the work |
| Which document to update | [PROGRESS_TRACKING.md](docs/project/PROGRESS_TRACKING.md) |

## Goal and architecture

BT2-Recomp is a native Windows x64 port of *Dragon Ball Z: Budokai Tenkaichi 2* (SLUS-21441) with a minimal compatibility layer, not a PS2 emulator. It also builds for Linux x86-64 ([plan](docs/plans/linux/LINUX_PORT_PLAN.md)): the same runtime, with the host layer's Linux versions in `runtime/host/linux/`.

- **Recompiled game code is the base.** EE code runs as generated native C++ (the main executable and the `DBZP.BIN` overlay). Replace single functions with hand-written C++ only where it pays off. No full decompilation or full-system emulation. The EE interpreter is only a logged bridge for code the map lacks, compiled natively at the next build; the gate runs interpret nothing ([plan](docs/plans/ee/WHOLE_GAME_COVERAGE_PLAN.md)).
- **Native services over emulation,** at the highest boundary BT2's evidence supports: SIF RPC services (disc, files, sound, controller, memory card, CRI). No IOP code runs. Emulate only what the game drives directly: EE DMA, GIF and VIF packets, VU1 microprograms, the IPU, the EE kernel.
- **Graphics:** the game's own GIF/VIF output, drawn on the GPU by paraLLEl-GS, the only renderer. The GS command sink checks the packets and follows the GS registers and transfers.
- **Sound:** the game decodes its streams; the port mixes what the native services receive, with a native sampler for effects ([plans](docs/plans/sound/)).
- **Smallest layer.** Only what BT2 reaches, in the simplest native form. One implementation per behavior; generalize verified cases instead of adding handlers gated on guest PCs, stack offsets or call counts; remove what a replacement makes obsolete.
- **Native before costly processing** (the user). When a change looks costly per frame (parsing every packet, walking every vertex), also consider a hook at the game's own function, compare cost and robustness, and choose before implementing.
- **Fail explicitly.** Unsupported requests stop at a checked boundary that names them; never fake success.
- **References:** adapt behavior, never copy implementations 1:1, never copy decompiled game code (for example Tenkaichi3Decomp's `src/`). Keep unknown function names neutral.

## Correctness and status

- **Game-visible results must match the original:** EE memory, files, replies, frames, sound. Validate with tests and PCSX2 comparisons; add a test for each service request type and generalized behavior.
- **Compare where it is exact:** bytes of memory, requests and registers before the final picture or sound. For sound, tests plus the user's listening are enough; the comparison with the original is optional and blocks nothing.
- **The user verifies by inspection.** They know how the game looks and sounds: save frames to `work/frames/` and audio to `work/audio/` and ask. Record what they confirmed, apart from comparisons with the original.
- **Honest status.** Keep Verified apart from Operational or untested. Say what was measured, on which run. Never infer gameplay performance from startup progress; measure Release builds on representative workloads.

## Meaning of "continue"

A plain "continue" (any spelling or case) runs a goal-driven pass, automatically and across sessions: work through "Next" in order: inspect -> gather evidence (captures, tooling, references) -> implement the native replacement or general behavior -> tests and original comparisons -> Release rerun -> next item. A new execution boundary is input to the plan: decide whether it belongs behind a native service or needs general EE-side behavior, and implement it at subsystem scale.

- **Scope follows the request.** Finishing one item is not a stopping point by default. For a small pass, do one item and stop at its verified, committed checkpoint. When the user says not to start a pass, do only what was asked.
- **Stop only when** a new major subsystem needs its own plan (write it in `docs/plans/`; if actionable, follow it and continue), required information or access is unavailable, or the next change would be speculative after consulting the evidence. State the condition and the evidence.
- **End of every pass:** run the gate; update the documents ([which](docs/project/PROGRESS_TRACKING.md)); clean up; review the diff and staged files; commit and push.
- Reduce scope for the usage allowance only when the remaining usage is actually low.

## Content rules

Never download or commit proprietary game/BIOS content, retail executables, disc images, extracted assets, captures, recordings or proprietary-derived generated code. Local content (`rom/`, `game_data/`), analysis output (`work/`, `research/`), generated code (`game/generated/`) and build output stay ignored. Documents hold numbers and descriptions only. One exception (the user): a few README screenshots in `docs/images/`, chosen for players.

## Builds and runs

- **Narrow checks first:** unit tests, offline tools, targeted builds. Batch related changes. Every pass completes the full gate before commit.
- **Build with Ninja:** `python tools/build/msvc.py cmake --build build/probe --config <Debug|Release> [--target bt2-entry-probe]`. Keep the precompiled headers; no unity builds; never merge generated units.
- **Gate:** `python tools/gate/run_gate.py --disc <iso>`.
- **Long runs use Release:** `run_startup_probe.py --config Release --frames <n> --pad-script <script>`. Pad scripts count fields; snapshots count flips.
- **New code the game reaches:** `python tools/ps2recomp/discovery_loop.py` runs, discovers, regenerates and rebuilds until the run passes or a stop needs a decision.
- **Headers reached by generated code** (`ps2_runtime.h`, `ps2_runtime_macros.h`, `ps2_fpu.h`) hold only the CPU context and the entry points generated code calls; an edit recompiles every generated unit (about 6 minutes). Runtime state goes in `ee_runtime.h` (`EeRuntime`), implementation in focused `.cpp` files. A new entry point is declared in `ps2_runtime.h` and forwarded in `guest_interface.cpp`.
- **One at a time:** no concurrent native builds or probe runs. Exception (the user): a sweep tool's own parallel runs (`--jobs`), with nothing else building or running, at most 6 at a time: the user keeps using the PC (4 of its 10 cores stay free).
- **On Linux** the same commands run with GCC or Clang (`python3`; `tools/build/msvc.py` passes its command through), and programs have no `.exe`.
- **Long-running commands** write a timestamped log. Each time one starts, give the user a working command to follow it, with the absolute path, for their shell (PowerShell and cmd on Windows; `tail -f` on Linux).
- **Shell heredocs corrupt backslash escapes** here: write or edit files that contain backslashes with the file tools, or with a script file created that way.
- **After a pass,** keep only intentional build outputs and required diagnostic artifacts; delete temporary residue, stale logs, abandoned builds, old dumps and backups. Never delete source inputs, probe inputs, reference data or test artifacts without verifying they are unused.

## Code organization

Small focused files with one clear purpose; explicit dependencies; check whether new code belongs in its own file before growing an existing one; no artificial splits; preserve existing behavior and generated-code boundaries. The probe is the runner for automated work. The player-facing programs (game, launcher, in-game overlay) follow `docs/plans/launcher/LAUNCHER_PLAN.md`; their files live in the ignored `user/` folder.

## Documentation

- **One fact, one place.** [PROGRESS_TRACKING.md](docs/project/PROGRESS_TRACKING.md) says which document holds what; the others link to it.
- **Rewrite, don't append** (the user). When a document changes, rewrite the part it touches so it reads as if written today: replace what is outdated, merge what overlaps, delete what no longer matters. No "update" notes or dated additions beside old text. Exception: history (`docs/progress/YYYY-MM.md`), which is appended to and kept.
- **Layout:** `README.md` at the root, everything else in `docs/`, never loose in it: `PROG.md`, `progress/`, `guides/`, `project/`, `reference/`, `plans/<subsystem>/` (add a folder only when none fits).
- **Links:** when a file moves, update every relative link and `docs/...` path to it (Markdown, code comments, CMake messages) and check that all resolve. Historical entries change only in such paths.
- **Encoding:** UTF-8; check changed files for replacement characters and mojibake before committing.

## Commits

Review the staged files before each commit: no proprietary or generated content, no stray artifacts. Commit messages describe the change; no tool or assistant attribution lines.

## Parallel work

Use sub-agents only when the user asks for them, for independent investigation, reference comparison, capture analysis or test design, with clear file ownership. The primary agent coordinates scheduler, RPC and runtime state changes; avoid speculative parallel runtime edits.
