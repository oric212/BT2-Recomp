# Developer tools

How to build, run, test and measure the port. For a first build see [building from source](BUILDING.md); players need neither page.

- Run every command from the root of your checkout, in PowerShell.
- Names that start with `BT2_` are environment variables, set before a test run: `$env:BT2_SUPER_SAMPLING = '4'`.
- `<iso>` is your disc image. `rom/`, `work/`, `research/`, `game_data/` and `game/generated/` are ignored by Git.
- Dumps, captures and generated code come from the game: keep them in those folders, never commit them ([content rules](../project/LEGAL.md)).
- This page says what a tool does and how to run it. Why it exists and what it measured is in the plan each section links to.

## Contents

1. [Checking your game files](#checking-your-game-files)
2. [Building and the gate](#building-and-the-gate)
3. [Turning the game's code into C++](#turning-the-games-code-into-c)
4. [Running the game for tests](#running-the-game-for-tests)
5. [Automated sweeps](#automated-sweeps)
6. [Pictures and graphics](#pictures-and-graphics)
7. [60 fps battles](#60-fps-battles)
8. [VU1 programs](#vu1-programs)
9. [Sound](#sound)
10. [Speed and input lag](#speed-and-input-lag)
11. [Finding a bug in the game's logic](#finding-a-bug-in-the-games-logic)
12. [Comparing with PCSX2](#comparing-with-pcsx2)
13. [Online battles and controllers](#online-battles-and-controllers)
14. [The player's programs, saves and the release](#the-players-programs-saves-and-the-release)

## Checking your game files

These only read your files. They need Python 3.10 or newer.

```powershell
python tools/verify_game/verify_game.py rom/SLUS_214.41
python tools/verify_game/verify_disc.py <iso> --executable rom/SLUS_214.41
python tools/inspect_elf/inspect_elf.py rom/SLUS_214.41 > work/elf_report.json
```

- `verify_game.py` checks the name, that it is a PS2 executable and `SYSTEM.CNF` if present (`--system-cnf PATH`). It does not prove the
  retail version: give `--expected-sha256 HASH`, or check the disc.
- `verify_disc.py` compares the image with the Redump values in `config/retail_revision.json` and the executable inside it with yours.
- `inspect_elf.py` prints the ELF, program and section headers as JSON.

## Building and the gate

```powershell
python tools/build/msvc.py cmake --build build/probe --config Release --target bt2-entry-probe
python tools/gate/run_gate.py --disc <iso>
```

- **`msvc.py`** runs a command in the Visual Studio x64 environment. `BT2_VS_ROOT` chooses the installation.
- **The gate** must pass before every commit: Debug and Release builds, CTest, the Python suites, the Debug runs compared with the
  original and the Release battle run (`tools/gate/battle_run.py`). `--skip-build` uses the current build. Comparisons run by hand only
  are in the script's `NOT_IN_GATE`.
- **Open-source parts**, pinned in `config/*.lock.json`, go to `work/dependencies/`:

  | Script | What it fetches |
  | --- | --- |
  | `tools/ps2recomp/build_tools.py` | The recompiler PS2Recomp, built in `build/ps2recomp-tools/`; `tools/ps2recomp/smoke_test.py` checks it. |
  | `tools/graphics/gpu/fetch_parallel_gs.py` | The GPU renderer paraLLEl-GS with Granite, and the project's patches applied. |
  | `tools/graphics/textures/fetch_xxhash.py` | xxHash, for PCSX2's texture names. |

- **The GPU renderer** is built with `-DBT2_GPU_GS=ON`; without it there are no pictures. `BT2_GPU_GS`, if set, must be `on`
  ([plan](../plans/graphics/GPU_RENDERING_PLAN.md)).
- **Shaders of the native passes:** `python tools/graphics/gpu/build_native_shaders.py` (`--check` only compares) needs the Vulkan SDK's
  `glslc`. A changed paraLLEl-GS shader also needs its SPIR-V in `slangmosh.hpp` (`glslc --target-env=vulkan1.1`, include path from
  `slangmosh.json`) or, for the ubershader, in `ubershader_replacement.hpp` (command in its first line).
- **Python tests of one tool:** `python -m unittest discover -s tools/<folder> -p "test_*.py"`.

## Turning the game's code into C++

Ghidra finds the functions, `prepare_map.py` checks them, PS2Recomp writes the C++ and `prepare_runtime.py` adjusts it for the
runtime ([build guide](BUILDING.md); [whole-game coverage plan](../plans/ee/WHOLE_GAME_COVERAGE_PLAN.md)).

```powershell
python tools/ghidra/analyze_game.py --ghidra-home "PATH_TO_GHIDRA" --java-home "PATH_TO_JDK"
python tools/ps2recomp/prepare_map.py
python tools/ps2recomp/generate_game.py --candidate-map work/bt2-generation/candidates.csv
python tools/ps2recomp/run_pipeline.py
```

| Tool | What it does |
| --- | --- |
| `analyze_game.py` | Analyses the executable (versions in `config/ghidra.lock.json`) into `work/ghidra/`; delete the project for a fresh analysis. `--discover-prologues` adds functions the analysis missed, `--discover-blocker` the one the last run stopped at. |
| `prepare_map.py` | Writes the function map to `work/bt2-generation/`. Keeps only candidates it can prove (whole, aligned, no overlap, switch tables and padding explained); the rest is set aside with the reason. `entries.json` adds functions by address. |
| `map_gaps.py` | Lists code the map still misses. `--write` adds it to `entries.json` or `entry-hints.json`, `--add <hex>...` adds addresses, `--check` fails when anything is left (in the gate). |
| `generate_game.py` | Writes the C++ to `game/generated/bt2/`. `--function-map PATH` uses a map you reviewed. |
| `prepare_runtime.py` | Writes the adjusted copies the build uses and counts each correction in `runtime-preparation.json` (the script explains them). Run it after a change to the selection or to `config/game_patches.json`. |
| `expand_startup.py --all` | Registers every mapped function and its inner labels with the runtime. `--report`, `--callees N` and `--neighbours BYTES` select single ones. `BT2_NO_INTERIOR_ENTRIES=1` leaves the labels out of a run, to compare. |
| `run_pipeline.py` | The whole chain with build and tests. `--reuse-generated` skips generation when nothing changed. |
| `generate_interpreter.py` | Makes the [interpreter bridge](#the-interpreter-bridge)'s handlers. |
| `inspect_blocker.py` | Says where the address a run stopped at lies in the map and in Ghidra's candidates. |
| `runtime_census.py` | Lists the system calls, hardware registers and VU1 instructions the game can use, and how the runtime handles each (`--report` names a run's report). |

### The overlay (DBZP.BIN)

`python tools/ps2recomp/overlay_programs.py --extract <iso>` takes the game's second program from the disc. `analyze_game.py`,
`prepare_map.py` and `generate_game.py` take `--program dbzp` for it.

### The discovery loop

`python tools/ps2recomp/discovery_loop.py` maps, generates and builds until nothing is missing. Log:
`work/bt2-generation/discovery-loop.log`.

- `--map-all` maps everything `map_gaps.py` finds, without a run.
- `--player-stop` starts from where the last session of `bt2-game.exe` stopped.
- `--disc <iso> --frames <n> [--pad-script-file <file>] [--rounds <n>]` runs the game and repeats at every stop at unmapped code.

The loop stops when a file already in use changes in a way the new functions do not explain.

## Running the game for tests

`bt2-entry-probe.exe` ("the probe") is the game with options for tests. It ends with a JSON report of how far it got and why it
stopped. Start it with:

```powershell
python tools/ps2recomp/run_startup_probe.py --disc <iso> --config Release --frames 3000 --pad-script "<script>"
```

| Option | What it does |
| --- | --- |
| `--config Release` | The optimized build, about 7 times faster than Debug. |
| `--frames N` | How many display flips to run. |
| `--pad-script <script>` | Buttons to press. The default answers the no-memory-card question; an empty one presses nothing. |
| `--report PATH` | Where the report goes, so several runs can run at once. |
| `--viewer [--scale integer\|stretch]` | Shows the pictures in a window (`BT2_VIEWER`, `BT2_VIEWER_SCALE`). |
| `--sound` | Plays the sound (`BT2_AUDIO_DEVICE`). |
| `--play` | Window, sound and your own input (`BT2_HOST_INPUT`; keys in `runtime/host/input_mapping.h`). |
| `--record <file>` | With `--play`, writes your input as a pad script (`BT2_PAD_RECORD`, also for `bt2-game.exe`). |

**Pad scripts** are steps of `FIELD:buttons`, a field being a 60th of a second: `900:square+lx=00`. `-` releases everything. Sticks
are `lx`, `ly`, `rx`, `ry` in hex: `00` left or up, `80` rest. Scripts count fields, pictures count flips; each saved picture
prints both.

**The window in test runs:** `BT2_VIEWER_FULLSCREEN=1` uses the player's fullscreen layout, `BT2_VIEWER_CLOSE=1` closes it at the end,
`BT2_WINDOW_AT=<x>,<y>` places it.

### Limits that stop a run

| Variable | Stops the run |
| --- | --- |
| `BT2_FRAME_LIMIT=<n>` | After n flips (default 120, `0` for none). |
| `BT2_STALL_FIELDS=<n>` | After n fields without a flip (default 3,600). The report's `pc`, `ra` and `stop_returns` point at the waiting loop. |
| `BT2_EE_LOOP_LIMIT=<n>` | When one thread loops n times in a field (default 400 million). |
| `BT2_PHASE_STOP=<hex address>` | At the first entry to that address. |

### Starting straight into a battle, a screen or the story

For test runs only, with `--pad-script ""` (`runtime/probe/game_starter.cpp`).

- **A battle: `BT2_START_BATTLE=<fighter>[:<variant>],<fighter>[:<variant>],<stage>[,<music>]`**, CPU against CPU. Fighters 0 to 129,
  variants 0 to 8, stage 0 the Wasteland, 1 the Rocky Area, music 9 by default. With `BT2_CARD_FOLDER` it uses that card's save.
  - `BT2_START_BATTLE_PLAYER=1` gives side 0 to controller port 1, `2` also side 1 to port 2.
  - `BT2_START_BATTLE_CPU_LEVEL` sets side 1's level (default 2).
  - `BT2_START_BATTLE_STRUGGLE_CPU=1` hands side 1 to the CPU in a beam struggle.
- **A menu screen: `BT2_START_SCREEN=<mode>`**: 6 Dragon Adventure, 10 Ultimate Battle Z, 24 Dragon Tournament, 30 Dueling, 61 Ultimate
  Training, 53 Evolution Z, 5 Item Shop, 38 Data Center, 48 Options, 43 Dragon Library. The CPU plays both sides unless
  `BT2_START_SCREEN_PLAYERS=1`. Mode 7 cannot be started directly.
- **A story episode: `BT2_START_EPISODE=<episode>[,<part>[,marker:<m>]]`** (episodes 0 to 24). With a marker the run plays the part by
  itself: battles, chases, towns, the shop and every message. The report's `starter_` fields say how far it got
  ([story mode plan](../plans/ee/STORY_MODE_PLAN.md)).

### The interpreter bridge

Code no generated function holds is interpreted, printed (`EE interpreter: unmapped code at 0x...`) and listed in the report
(`ee_interpreted_entries`); `discovery_loop.py` then maps it. The gate fails when anything was interpreted. `BT2_EE_INTERPRET=off` stops
there instead; `=all` interprets everything, to compare a whole run.

### Checking that a change alters nothing

- **`BT2_STATE_HASH=<file>`** writes a hash of the game's memory per field; `BT2_STATE_HASH_PAGES=<field>` adds every page's hash at that
  field. `python tools/ps2recomp/compare_state_hash.py <a> <b>` names the first difference.
- **`BT2_NO_NATIVE_FUNCTIONS=1`** uses the generated code instead of `ee/native_functions.cpp`.
- **`BT2_NATIVE_CHECK=<file>:<hex address>[:<calls>[:<first flip>]]`** runs calls of a replaced function both ways and writes the
  differences and both times. `BT2_NO_NATIVE_SOFDEC=1` keeps the generated film decoder.
- **`BT2_RERUN_CHECK=<flip>[:<count>]`** saves the game's state, runs a fight frame, puts the state back and runs it again: the two must
  be equal ([run-ahead plan](../plans/ee/RUN_AHEAD_PLAN.md), "Ways not taken"). `BT2_RUN_AHEAD_MEASURE=1` measures what such a save holds.
- **`BT2_KERNEL_READS=<file>`** writes each kernel word the run read.

## Automated sweeps

These play the Release game many times. `--jobs` sets how many runs go at once (at most 6). Finished cases are skipped unless you
pass `--again`. Results go to `work/coverage/`, with a `summary.tsv` per sweep. All take `--disc <iso>`.

| Tool (`tools/ps2recomp/`) | What it runs |
| --- | --- |
| `battle_sweep.py [--characters 0-120] [--variants 0-8] [--opponent n] [--stages 0-30] [--frames 4500]` | One battle per case, about 65 s each. `--case <BT2_START_BATTLE text>` runs given ones, `--picture` sets the picture's flip. |
| `story_scenes.py` | Lists the story's scenes and map markers from the disc into `story/scenes.json`; the next one needs it. |
| `story_sweep.py [--episodes 0-24] [--frames 15000] [--pictures 2500,4000]` | Every story part; all 200 take 56 minutes with 6 jobs. `--optional` runs the 73 optional scenes, `--case` given parts, `--watch <hex,...>` lists which functions each entered. |
| `screen_run.py [--modes 10,24,61] [--flips 30000] [--down-every 400]` | Menu screens through their battles. Training needs `--flips 90000 --down-every 400`, all Ultimate Battle Z courses `--flips 600000`. |
| `menu_explorer.py [--modes ...] [--runs 200] [--buttons ...] [--crosses 12]` | Presses growing paths of buttons in the menus and reports stops and unmapped code. |
| `quick_start_check.py [--card <card folder>]` | [Quick start](#the-players-programs-saves-and-the-release) from end to end (in the gate). |

## Pictures and graphics

### Saving pictures

| Variable | What it writes |
| --- | --- |
| `BT2_GPU_GS_SNAPSHOT=<flip>:<path>.ppm[;...]` | The picture of that flip. |
| `BT2_SCANOUT_QUAD=1` | Makes a run without a window save at four times the game's resolution (with 16x). |
| `BT2_PRESENT_DUMP=<first>:<count>:<folder>` | The pictures the window presented, 480 pixels wide, with `index.txt` (number, kind, time). |
| `BT2_EDGE_FILTER_SAVE=<picture>:<prefix>` | The window's n-th picture before and after edge smoothing. |
| `BT2_GS_MEMORY_HASHES=<file>` | A hash of GS memory after each flip. A native pass must not change it at 1x. |

### Image settings for test runs

The first group are the launcher's settings.

| Variable | Setting |
| --- | --- |
| `BT2_SUPER_SAMPLING=<1\|2\|4\|8\|16>` | Samples per pixel; from 4 up pictures have twice the resolution ([plan](../plans/graphics/IMAGE_QUALITY_PLAN.md)). |
| `BT2_HD_TEXTURES=<pack folder>[:<budget MB>]` | HD textures from a PCSX2 pack ([plan](../plans/graphics/HD_TEXTURES_PLAN.md)). `BT2_HD_BUTTONS=xbox` uses its Xbox buttons. |
| `BT2_GAME_PATCHES=widescreen` | Widescreen (`runtime/ee/game_patches.cpp`). `BT2_HUD_STRETCHED=1` stretches the fight HUD too. A new patch's instructions go in `config/game_patches.json`. |
| `BT2_DOF_STRENGTH=<percent>` | Depth of field's strength; "Light depth of field" is 25. |
| `BT2_EDGE_FILTER=1` | Edge smoothing. |
| `BT2_NATIVE_PASSES=<name>[,...]` or `none` | The native passes to use; `-name` removes one from the defaults ([plan](../plans/graphics/HYBRID_RENDERING_PLAN.md)). Names below. |
| `BT2_INK_OUTLINE=fine\|continuous\|game` | The outline above 1x (default `fine`). |
| `BT2_SMOKE=0\|1\|2\|3` | Smoke as the game's, soft, finer, or both (default). |
| `BT2_SUPER_SAMPLED_TEXTURES=0` | Super-sampled textures off, to compare. |
| `BT2_SHARP_SCALING=0` | The window scales with a plain stretch, to compare. |
| `BT2_VIEWER_GDI=1` | The window draws with GDI instead of a swapchain. |

Native passes: `ink-edges`, `ink-band` (the outline), `glow`, `fighters` (with 60 fps battles), `dof-weight`, `screen-layers`,
`filtered-layers`, and `alpha-fill` (a check, off). The run ends with how many render passes each drew.

### Textures

| Variable or tool | What it does |
| --- | --- |
| `BT2_HD_SHOW_MISSING=1` | Draws every texture the pack lacks in magenta. |
| `BT2_TEXTURE_DUMP=<folder>` | Writes each texture the pack lacks as a TGA. Not together with the one above. |
| `BT2_TEXTURE_NAMES=<file>` | Writes the PCSX2 name of every texture drawn. `python tools/graphics/textures/texture_name_check.py <file> <pack folder>...` counts how many each pack has. |
| `BT2_HD_VARIANT_LOG=<file>` | Writes which lit variant each relit palette got and why (`runtime/gs/gpu/hd_texture_pack.cpp`). |
| `BT2_PALETTE_CHECK=1` | Compares palette loads with GS memory; slow. |
| `BT2_PALETTE_DRAW_LOG=<file>` | Writes the draws over palettes that the palette painter left out, with the reason. |

### Looking inside a frame

- **`BT2_GIF_DUMP=<first flip>:<flips>:<file>`** records all GS data of those flips. **`python tools/graphics/gpu/gif_dump_draws.py <file>
  [--flip N] [--touching-y Y] [--registers] [--area]`** lists its draws. Transfer numbers are the same in the next run.
- **`BT2_GS_PEEK=<transfer>[,...]:<prefix>`** with **`BT2_GS_PEEK_BUFFERS=<block>,<width>,<psm>[;...]`** saves those buffers just before
  those transfers; `BT2_GS_PEEK_MEMORY=1` saves all GS memory. Needs a GIF dump in the same run and, without a window, a picture saved
  before it.
- **`BT2_READBACK_DUMP=<file>`** writes every byte the GS hands back to the game.
- **`BT2_VIF1_DUMP=<first flip>,<flips>:<folder>`** writes the VIF1 transfers; **`BT2_VIF1_REPLACE=<flip>:<file>`** sends a changed file of
  the same size instead.
- **`python tools/graphics/gpu/driver_check/check_unaligned_load.py`** checks this PC's Vulkan driver for the striped-fade fault
  ([GPU compatibility](../plans/graphics/GPU_COMPATIBILITY.md)).

## 60 fps battles

**`BT2_SIXTY_FPS=1`** draws a picture between each two fight frames with a second renderer (`runtime/gs/gpu/in_between_frames.*`,
[plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md)). The run ends with how many were shown, why the others were not, and the time per
picture. The in-between picture of flip F lies between the main pictures of F and F + 1. With HD textures it can differ between
runs, because replacements stream in; without them it is repeatable.

| Variable | What it does |
| --- | --- |
| `BT2_SIXTY_FPS=check` | Draws each in-between picture all the way to the newer frame: it must equal the main picture of F + 1. |
| `BT2_SIXTY_FPS=replay` | Only replays the frames on the second renderer. |
| `BT2_SIXTY_FPS_SNAPSHOT="<flip>:<path>;..."` | Saves in-between pictures. |
| `BT2_SIXTY_FPS_DISPLAY=<n>` | Uses the display registers of n flips back (default 1). |
| `BT2_SIXTY_FPS_SLOW=<from flip>:<to flip>:<ms>` | Slows the pictures down, to test pausing and resuming. |
| `BT2_IN_BETWEEN_GRAPHICS_QUEUE=1` | Puts the second renderer on the graphics queue. |
| `BT2_IN_BETWEEN_GIF_DUMP=...`, `BT2_IN_BETWEEN_GS_PEEK=<flip>:<transfer>[,...]:<prefix>` | As the main renderer's dump and peek. |
| `BT2_UNPAIRED_LOG=<path>` | Lists the fight frames without an in-between picture and the pictures with bones left at the newer pose. |
| `BT2_LIST_DUMP=<folder>` with `BT2_LIST_DUMP_FLIPS=<flip>,...` | Writes both frames' display lists. `python tools/graphics/gpu/vif1_pieces.py <older> <newer> [--list]` shows how their pieces pair. |
| `BT2_SAME_OUTPUT_LOG=<path>` | Writes how much of each frame's GS data equals the frame before. |
| `BT2_FIGHT_UNCAPPED=<flip>` | Lifts the fight's 30 fps wait from that flip on: double speed. |

The variables for when these pictures go out are under [Input lag and showing pictures](#input-lag-and-showing-pictures).

## VU1 programs

The game's VU1 programs run as native C++ ([performance plan](../plans/ee/PERFORMANCE_PLAN.md)).

| Variable or tool | What it does |
| --- | --- |
| `BT2_VU1_CENSUS=<existing folder>` | Writes every program a run starts, and `cost.txt`. |
| `python tools/vu1/translate_programs.py <folder> game/generated/vu1/vu1_native.cpp` | Translates them; configure again the first time. |
| `python tools/vu1/disassemble.py <census file>` | Lists a program as text. |
| `BT2_VU1_NO_HAND_WRITTEN=1` | Leaves out the hand-written programs (`runtime/vu/vu1_handwritten_registry.cpp`). |
| `BT2_VU1_INTERPRET=1` | Runs every program in the interpreter. |
| `BT2_VU1_VERIFY=1` | Runs each start both ways and stops at a difference; several times slower. |
| `BT2_VU1_KICK_HASH=1` | Hashes every GS packet VU1 sends into the report's `vu1_kick_hash`. |

## Sound

| Variable or tool | What it does |
| --- | --- |
| `BT2_AUDIO_WAV=<path>` | Writes the mix as a 48 kHz stereo WAV. The report's `audio_` and `sound_` fields count what was played. |
| `BT2_AUDIO_DEVICE=1` (`--sound`) | Plays it. A window or the audio device holds the run at the game's speed; a run with neither is not paced. |
| `BT2_MASTER_VOLUME=<percent>` | The volume; 0 for silent runs. |
| `BT2_SOUND_LOG=<existing folder>` | Writes every sound request and the loaded sound banks. |
| `python tools/audio/compare_audio.py <port.wav> <reference.wav> [--segment s] [--search s]` | Compares with a recording of the original, per segment. Needs numpy and scipy. |

## Speed and input lag

What was measured with these: [performance findings](../reference/PERFORMANCE_FINDINGS.md),
[responsiveness plan](../plans/ee/RESPONSIVENESS_PLAN.md), [60 fps plan](../plans/graphics/HIGH_FRAME_RATE_PLAN.md).

### Frame times

| Variable | What it writes |
| --- | --- |
| `BT2_VIEWER_STATS=1` | With the window: speed and time per flip by part, every 120 flips. |
| `BT2_FLIP_TIMES=<file>` | With the one above: each flip's time, to find single slow ones. |
| `BT2_PROFILE_TOTALS=1` | At the end of a run without a window: seconds per part. |
| `BT2_FIELD_LOG=<file>` | One line per field: its time, game calls, flips, disc and stream requests, sound peak, film blocks. |
| `BT2_FIELD_CALLS=<file>:<field>` | How often each function was called in that field. |

### Frame drops

Every paced run ends with "Frame drops:" lines (`host/drop_log.h`): late fields and where they were, in-between pictures not ready,
slow GPU pictures, the ten worst fields and the ten worst uneven gaps between pictures (where, between which pictures, the graphics
card's time). The gap where a fight's 60 fps pictures begin or end lies between 30 and 60 fps and is counted apart. A player's are in `user/last-run.log`.

**The flight recorder** (`host/flight_recorder.h`) keeps the last 1,200 fields: time, lateness, what the game did, both controllers and
the pictures. A crash, a stop or F8 in play writes it as `record-<date>-<time>.txt`. `BT2_FLIGHT_RECORD=<folder>` writes it at a test
run's end.

### Shader compiles

The run's "Pipelines:" line counts the pipelines compiled ahead and while drawing (`gs/gpu/pipeline_warmup.h`). When a shader changes,
set `BT2_PIPELINE_RECORD=<absolute path of runtime/gs/gpu/pipeline_list.inc>` on runs that cover what the game draws (a story fight and
the menus at 16x; the CPU fight at 1x, 2x, 4x and 8x with 60 fps), then rebuild. To test for stalls, empty the driver's shader cache
first.

### GPU time

| Variable or tool | What it measures |
| --- | --- |
| `BT2_GPU_TIMESTAMPS=1` | The renderer's GPU time per stage and kind of pass, at the end. |
| `BT2_GPU_PASS_TIMES=<file>` | One line per render pass. |
| `BT2_GPU_WHEN_LOG=<file>` | When each picture's drawing, scanout and copy to the window ran on the card. |
| `BT2_GPU_BUSY=<file>[:<load loops>:<first flip>-<last flip>[,...]]` | The card's speed with a small fixed job after each flip, and an optional load. |
| `python tools/perf/gpu_clock_log.py <seconds> <interval ms> [<csv>]` | An AMD card's clocks and activity, beside a run. Its activity reads higher than the time the card really works. |

### Where the processor's time goes

| Variable or tool | What it does |
| --- | --- |
| `BT2_SAMPLE_PROFILE=<path>` | Samples the game's thread; `BT2_SAMPLE_FROM=<flip>`, `BT2_SAMPLE_TO=<flip>` and `BT2_SAMPLE_INTERVAL_US=<n>` limit it. |
| `BT2_SAMPLE_THREAD=<name>:<path>[;...]` | The same for `gs`, `in-between`, `in-between-gs` or `presenter`; with `BT2_SAMPLE_TIMES=1` also `<path>.times`, each sample with its time. |
| `BT2_SAMPLE_GS_THREADS=<prefix>` | The same for all GS threads at once. |
| `python tools/perf/profile_report.py <profile> build/probe/Release/bt2-entry-probe.map [--top N]` | Lists functions by share of samples. |
| `python tools/perf/profile_lines.py <profile> build/probe/Release/bt2-entry-probe.exe` | Lists source lines. |
| `BT2_IPU_TRACE=<file>:<first flip>:<last flip>`, `BT2_SOFDEC_DIFF=<file>:<calls>` | Trace the film decoder ([plan](../plans/video/NATIVE_PICTURE_DECODE_PLAN.md)). |

### Input lag and showing pictures

**`BT2_LOW_INPUT_LAG=1`** is the setting "Low input lag": outside fights each picture goes out at the end of its field
(`host/early_picture.h`); in fights it is drawn as soon as its display list is built, a game frame early
([run-ahead plan](../plans/ee/RUN_AHEAD_PLAN.md)). Not used online or in fast forward.

**Measuring.** `BT2_LATENCY_LOG=<file>` (with the window) writes `flip`, `shown` (an early picture's due time) and `pad` (when a pad
script step was read) lines, times in microseconds. `<file>.presents` holds a line per picture on screen:
`picture,<presented>,<kind>,<flip called>,<presented for>,<due>,<taken>,<GPU done>`. `<file>.replaced` lists pictures never shown.

| Kind | Picture |
| --- | --- |
| `F` | An ordinary one. |
| `A` | A 30 fps fight's, drawn early. |
| `E`, `B` | An in-between one, early or not. |
| `M` | A 60 fps fight frame's own. |
| `C` | The one before, repeated at a camera cut. |
| `P`, `R` | Predicted; shown again. |

`python tools/perf/latency_report.py <file> [--fights]` prints the time from flip to display by stage; with `--fights`, each 60 fps
fight's uneven gaps. `BT2_EARLY_TIMES_LOG=<file>` writes a CSV line per in-between picture with the time of each step
(`gs/gpu/in_between_frames.cpp`).

**Settings and switches for comparisons:**

| Variable | What it does |
| --- | --- |
| `BT2_VARIABLE_REFRESH=1` | The setting "Variable refresh rate": each picture at once, tearing allowed. |
| `BT2_RUN_AHEAD=0\|1` | Early drawing in fights off, or on by itself. Not set, it follows Low input lag. |
| `BT2_IN_BETWEEN_FIRST=0` | Draws a 60 fps frame's two pictures side by side; by default the in-between one, due first, is drawn first. |
| `BT2_CUT_REPEAT=0` | No repeated picture at camera cuts. |
| `BT2_EARLY_MARGIN_US=<n>` | How long after its usual ready time an in-between picture is shown (default 11,000). |
| `BT2_SIXTY_FPS_EARLY=0`, `BT2_EARLY_FRAMES=0` | No early pictures in 60 fps or 30 fps fights without run-ahead. |
| `BT2_EARLY_CHECK=<folder>` | Compares each early 30 fps fight picture with the one at its flip. |
| `BT2_LATE_KEEPS_GRID=0` | Times a frame's own picture from when the in-between one was really shown. |
| `BT2_PICTURE_AT_DEADLINE=1` | Shows every picture at its field's deadline. |
| `BT2_PRESENT_WAIT=1` | Presents wait for the display's refresh. With it, `BT2_REFRESH_SLOTS=1` and `BT2_REFRESH_PHASE=<0 to 1>` (an experiment) choose the refresh. |
| `BT2_PRESENT_PREPARED=0`, `BT2_PRESENT_QUEUE_NORMAL=1` | Present in one step; at normal queue priority. |
| `BT2_EARLY_ON_GAME_THREAD=1` | Scans early pictures out on the game's thread. |
| `BT2_GAME_CORE=off` | Does not keep a processor core for the game's thread. |
| `BT2_PACER_SPIN_US=<n>`, `BT2_PACER_SLEEP=1` | How long the pacer stays awake before a deadline (default 6 ms), or not at all. |
| `BT2_GPU_MEMORY_RESERVE=0` | Makes no GPU memory ahead for fights. |
| `BT2_GPU_MEMORY_LIMIT=<MB>` | The renderer plans as if the card had this much video memory (tests); nothing stops it from using more. |
| `BT2_SYNC_READBACKS=1` | Answers the game's GS readbacks at once ([plan](../plans/graphics/GS_READBACK_PLAN.md)). |

### Fast forward and loading

`BT2_FAST_LOADING=1` (the setting "Fast loading") runs silent loading at full speed; `BT2_FAST_FORWARD=1` runs everything so, as Tab does.
Both need the window or the audio device.

## Finding a bug in the game's logic

These follow a wrong value backwards without changing the game: who stored it, with which arguments, from which calls.

| Variable | What it does |
| --- | --- |
| `BT2_EE_CALL_TRACE=<file>:<from flip>:<hex address>[,...]` | One line per call of those functions: caller, `a0` to `a3`, `f12`, `f13`, the last results and the floats the arguments point at. `a0=<hex>` instead traces every call with that argument. |
| `BT2_EE_WATCH_QUADWORD=<file>:<from flip>:<hex address>` | Every 128-bit store to the address, with where it came from. |
| `BT2_EE_WATCH_WORD=<file>:<hex address>[,...]` | Each change of a word, seen at game calls. |
| `BT2_EE_WATCH_FLOAT=<hex address>:<limit>` | Stops at the first call that finds the float invalid or above the limit. Below 32, the address is a VU0 register. |
| `BT2_EE_CALL_SUMS=<file>:<hex call address>[,...]:<hex word>[:<start>-<end>...]` | Checksums of memory ranges at those calls. |
| `BT2_EE_CALL_RAM=<file>:<hex call address>:<n>` | All 32 MB of memory before the n-th call. |
| `BT2_EE_CALL_SET=%<hex function>:<n>:<reg>=<value>,...[;...]` | Changes the arguments of the n-th call. |
| `BT2_REPLAY_CALL` | Runs one call from PCSX2's state (below). |

## Comparing with PCSX2

The port runs the same game code from PCSX2's own state, and the results are compared byte for byte
([plan and record](../plans/validation/PCSX2_COMPARISON_PLAN.md)). You need your own PCSX2 and BIOS. The tools are in
`tools/pcsx2_compare/`.

### Sessions

A session is one PCSX2 run that stops at chosen calls (checkpoints) while the tool copies memory and registers out.

```powershell
python tools/pcsx2_compare/session.py --pcsx2 <pcsx2.exe> --bios <bios> --disc <iso> --card <Mcd001.ps2 with a BT2 save> --session <name> --site NAME:FIRST:COUNT:STRIDE[:after] ...
```

- **A site** is a name from `config/pcsx2_compare_sites.json`, `@<hex call address>` or `%<hex function>`. COUNT calls are taken from
  FIRST on, every STRIDE; `:after` also takes the state after the call.
- **Output:** `work/pcsx2-compare/<name>/`, a folder per checkpoint.

| Option | What it does |
| --- | --- |
| `--callees-of FUNC:...` | Takes every call inside a function. |
| `--idle S`, `--until <site>` | End the run S seconds after the last checkpoint, or at a site. |
| `--edit SITE:REG=VALUE[/VALUE...]` | Changes registers at that site's checkpoints. |
| `--set %FUNC:CALL:REG=VALUE[,...]` | Changes a call's arguments without stopping, as `BT2_EE_CALL_SET` does in the port. |
| `--pad-script <script or @file>` | Presses buttons, counted in pad updates. `config/pcsx2_pad_main_menu.txt` and `config/pcsx2_pad_character_select.txt` reach those screens. |
| `--log NAME:COUNT[,word=ADDR][,sum=START-END][,press=FIRST/HOLD/ADDR/VALUE]` | Records words, checksums and times at a site without stopping, or presses a button there. |
| `--realtime` | Runs as a player sees it. Writes `ready` in the session's folder; ends when a file `stop` appears there. |
| `--vu1-interpreter` | Uses PCSX2's VU1 interpreter. |
| `--save-state SITE` | Also keeps a save state (needed to compare GS memory). |
| `--rpc-log COUNT` | Logs the game's service requests and replies. |

### Comparing the results

Start the port with the same save (`BT2_CARD_FOLDER`), or the game takes another route.

| Tool | What it compares |
| --- | --- |
| `compare_calls.py --disc <iso> --session <name> [--quiet]` | Replays every before/after pair in the port and lists the words and registers that differ. |
| `loaded_data.py --pcsx2 <checkpoint folder> --port <file> [--out <json>]` | A checkpoint's memory with a `BT2_EE_CALL_RAM` file. Explained differences are in `config/pcsx2_compare_regions.json`; others are findings. |
| `gs_compare.py --disc <iso> --session <name> --call <checkpoint> --settled <later checkpoint>` | GS memory and the picture. Take the settled one at the end of the frame. |
| `rpc_compare.py --session <name> --port <file> [--out <json>]` | Service requests in order; `BT2_RPC_LOG=<absolute file>` writes the port's. |
| `input_delay.py --without <session> --with <session>` | The frame at which a button press first shows in the game's data. `--port-without` and `--port-with` take `BT2_EE_CALL_SUMS` files. |
| `press_to_screen.py --program pcsx2\|port --disc <iso> --label NAME [--presses 30] [--port-env BT2_SIXTY_FPS=1 ...]` | The time from a key press to the changed picture on screen. It takes the keyboard focus while it runs. |

One replay by hand:
`BT2_REPLAY_CALL="<RAM in>|<registers in>|<hex function>|<RAM out>[|<VU memory in>|<hardware.bin>|<vu1-regs.bin>|<GIF data>]"`. The last
part comes from `gs_memory.py`; function `0` runs nothing, to check the loading.

## Online battles and controllers

See the [online battle plan](../plans/online/ONLINE_BATTLE_PLAN.md). For two players on one PC, start the host, then the joiner with
`join:127.0.0.1:<port>`, each with its own `--report`. `BT2_PAD_SCRIPT` is then the local player's input.

| Variable | What it does |
| --- | --- |
| `BT2_NET=host:<port>` or `join:<address>:<port>` | Runs an online battle. |
| `BT2_NET_DELAY=<fields>` | The host's input delay, 1 to 8 (0: chosen when connecting). |
| `BT2_NET_UPNP=1`, `BT2_NET_STUN=1` | Open the router's port; ask for the internet address. `BT2_TEST_STUN=1 bt2-net-lockstep-tests` checks the real servers. |
| `BT2_NET_SIM=latency=<ms>,jitter=<ms>,loss=<percent>` | Simulates a worse network at that side. |
| `BT2_UNLOCK_ROSTER=1` | Makes every fighter selectable. |
| `BT2_ONLINE_VIEW=1\|2` | Shows only that player's view of 1P vs 2P, with the online changes to the game. |
| `BT2_PAD2_SCRIPT=<pad script>` | A scripted controller in port 2. |
| `BT2_PAD2_LIVE=gamepad\|keyboard` | Port 2 plays the same input as port 1, or the keyboard. Recorded to `<file>.pad2.txt`. |
| `BT2_PAD_TIMING=1` | Prints how old gamepad input was when the game read it. |
| `BT2_STRUGGLE_BUTTONS=1`, `BT2_TEXTURE_OVERRIDES=<folder>` | The setting "Beam struggles by buttons" and its pictures. `BT2_STRUGGLE_LOG=1` prints each push. |

A scripted beam struggle: `BT2_START_BATTLE=0,1,0`, both sides played, both pads with
`1700:ly=00,1900:-,1910:l2,2270:-,2280:l2,2284:l2+triangle,2292:l2,2298:-`; the beams meet at flip 987
([plan](../plans/input/BEAM_STRUGGLE_PLAN.md)).

## The player's programs, saves and the release

```powershell
python tools/build/msvc.py cmake --build build/probe --config Release --target bt2-game bt2-launcher bt2-entry-probe
```

Start `build\probe\Release\bt2-game.exe` (the launcher opens the first time) or `bt2-launcher.exe`. Settings are in `user/settings`, the
last run's messages in `user/last-run.log`.

**When a run stops**, the game explains it in plain words (`host/stop_reasons.h`). A crash writes a dump to the user folder, in a test run to
`BT2_CRASH_DUMPS=<folder>`. Exit codes: 6 back to the title, 9 an internal error, 10 a lost graphics device, 11 a stall.
`BT2_STALL_SECONDS=<n>` sets the stall limit (0: off). "Make a report" in the launcher collects all of it without personal names.

| Variable | What it does |
| --- | --- |
| `BT2_TEST_DEVICE_LOST=<flip>`, `BT2_TEST_STALL=<field>` | Cause those stops on purpose. |
| `BT2_QUICK_START=1` | The setting "Quick start": to the main menu by the game's own skips (`probe/quick_start.h`). |
| `BT2_QUICK_TITLE=1` | Runs the startup fast until the title. |
| `BT2_PLAYER_SETTINGS` | Set by the game: marks a player's run. |
| `BT2_PAUSE_TEST=<field>:<ms>[:<picture file>]` | In a player's run, opens the in-game menu at that field for that time. |
| `BT2_MENU_PICTURES=<folder>` | Makes `bt2-menu-tests.exe` save each launcher screen. |

**Saves.** A memory card is a folder; `BT2_CARD_FOLDER=<folder>` gives a test run one ([saves guide](release/SAVES.md),
[plan](../plans/memory-card/MEMORY_CARD_PLAN.md)).

```powershell
python tools/saves/import_save.py SAVE.cbs "<game folder>/saves/Card 1"
python tools/saves/card_image.py IMAGE [SAVE CARD_FOLDER]
```

The first unpacks a CodeBreaker save, the second lists or copies the saves on a PCSX2 card image.

**The release** ([plan](../plans/launcher/RELEASE_PLAN.md)). Nothing is published until the project owner decides to.

```powershell
python tools/build/package.py [--config Release] [--out dist]
python tools/build/smoke_package.py --package dist/BT2-Recomp-<version> --disc <iso> [--seconds 40] [--settings <older settings file>] [--keep]
```

`package.py` makes the folder and zip and refuses game files. `smoke_package.py` starts a copy outside the repository, closes it as a
player would and fails on an early end or an error in the log. Artwork: `python tools/build/make_icons.py [--preview <png>]` draws the
icons, `python tools/launcher/cut_logo.py` cuts the logo from the README banner.

The tools of the first startup captures (`tools/capture_ee/`) are described in the
[startup capture record](../reference/STARTUP_CAPTURE_RECORD.md); everyday work does not need them.
