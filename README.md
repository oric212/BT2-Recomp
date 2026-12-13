<p align="center">
  <img src="assets/BT2%20Recomp%20Banner.png" alt="BT2 Recomp banner" width="100%">
</p>

<h1 align="center">Dragon Ball Z: Budokai Tenkaichi 2: PC Port</h1>

<p align="center">
  The 2006 PlayStation 2 fighting game, recompiled into a native Windows game.
</p>

<p align="center">
  <a href="https://github.com/oric212/BT2-Recomp/releases/download/v0.5/BT2-Recomp-v0.5.zip"><img src="https://img.shields.io/badge/Download-v0.5%20for%20Windows-2b7bd6?style=for-the-badge&logo=windows&logoColor=white" alt="Download BT2 Recomp v0.5 for Windows" height="56"></a>
  &nbsp;
  <a href="https://github.com/oric212/BT2-Recomp/releases"><img src="https://img.shields.io/github/downloads/oric212/BT2-Recomp/total?style=for-the-badge&label=downloads&color=444" alt="Total downloads" height="56"></a>
</p>

<p align="center">
  <a href="https://github.com/oric212/BT2-Recomp/releases"><img src="https://img.shields.io/github/v/release/oric212/BT2-Recomp?label=version" alt="Latest version"></a>
  <img src="https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-blue" alt="Windows 10 and 11">
  <img src="https://img.shields.io/badge/renderer-Vulkan%20(paraLLEl--GS)-purple" alt="Vulkan, paraLLEl-GS">
  <img src="https://img.shields.io/badge/license-GPL--3.0-green" alt="GPL-3.0">
</p>

> **The download contains no game.** You need your own copy of *Dragon Ball Z: Budokai Tenkaichi 2* for the PS2,
> **USA version (SLUS-21441)**, as an `.iso` disc image. Other versions do not work; the game tells you if yours is
> not the right one.

<p align="center">
  <img src="docs/images/fight-ocean.jpg" alt="Goku and Frieza fight over the ocean by Kame House" width="49%">
  <img src="docs/images/galaxy-dynamite.jpg" alt="Ginyu's Galaxy Dynamite in the Rocky Area" width="49%">
  <img src="docs/images/ps2-and-pc.jpg" alt="Goku punches Frieza on Namek: the PS2's picture (left) and every enhancement (right)" width="98%"><br>
  <sub>The same moment on the PS2 (left) and in the port with HD textures, 16x super-sampling and widescreen (right).</sub>
</p>

## Why play it here

**It is the original game.** Its own code runs as a Windows program: fights play frame for frame as on the PS2
([how that was checked](docs/plans/validation/PCSX2_COMPARISON_PLAN.md)), and saves are byte for byte the PS2's.
Every mode works: versus battles, story mode, the Dueling menu and the rest.

**It can look and feel better,** and every extra is a setting you can leave off:

| Extra | What it does |
| --- | --- |
| Super-sampling | Up to 16x the PS2's resolution, effects included. |
| HD textures | Uses a PCSX2 texture pack (not included). |
| Widescreen | 16:9 fights, cut-scenes and story map. |
| 60 fps fights | A picture between each two of the game's 30; the fight itself runs exactly as on the PS2. |
| Low input lag | About 70 ms from a button to the screen at 60 fps; the original in PCSX2 takes about 108. |
| Online battles | Against a friend on another PC, joined with a code. |
| Convenience | Fast loading, quick start, fast-forward (hold Tab), beam struggles by buttons, an in-game menu (Escape). |

None of them changes how the game plays. If your PC can't keep up with one, it steps back instead of slowing the
game down.

**New in v0.5:** faster buttons and fluid motion at 60 fps, full HD detail on every effect, a clean outline around the
fighters, no lost button presses, smoother films, and F8 to save a record of the last 20 seconds for bug reports
([release notes](https://github.com/oric212/BT2-Recomp/releases/tag/v0.5)).

## What you need

- Windows 10 or 11, 64-bit, and a graphics card with Vulkan and current drivers.
- Your own `.iso` of **Dragon Ball Z: Budokai Tenkaichi 2 (USA)**, `SLUS-21441`.

| | Original picture | Every extra |
| --- | --- | --- |
| **Processor** | 4 cores: Core i5-6500, Ryzen 3 1200 | 4 cores, 8 threads: Core i7-7700, Core i3-12100, Ryzen 5 2600 |
| **Memory** | 4 GB | 8 GB |
| **Graphics** | GeForce GTX 1050 Ti, Radeon RX 570, Arc A380 | GeForce RTX 3070, Radeon RX 6700 XT (at 4x instead of 16x: RTX 3060, RX 6600 XT) |
| **Video memory** | 2 GB | 4 GB |
| **Storage** | 3.2 GB | 12 GB (with the 8.3 GB texture pack) |

Estimates from one PC (Core i9-10900K, Radeon RX 6800 XT and RX 9070 XT) with slower processors simulated by turning
cores off. A single core's speed matters most; on a weaker graphics card, lower the super-sampling.

## Get started

1. **Download** the zip above and **unzip it** anywhere you like, such as Documents or a Games folder (not
   "Program Files", not a OneDrive folder).
2. **Put your `.iso`** in the `data` folder.
3. **Open `bt2-launcher.exe`,** look through Settings if you like, and choose Play. Afterwards `bt2-game.exe` starts
   the game straight away with your settings: that is the program to add to Steam or another launcher.

**Updating:** unzip the new version and copy your `saves` folder (and `user\settings` to keep your settings) into it.

**HD textures:** put [Sal9im's AI-upscaled pack](https://gbatemp.net/threads/dragon-ball-z-tenkaichi-budokai-2-slus-21441-ai-upscaled-texture-pack.658938/)
in its own folder inside `data\textures`, then turn on HD textures in Settings > Graphics.

**Online:** one player hosts, the other joins with the host's code ([online setup](docs/guides/release/ONLINE_SETUP.md)).

## Controls

A controller and the keyboard work at the same time; the sticks are the controller's.

| PS2 | Xbox | Keyboard |
|---|---|---|
| Cross / Circle / Square / Triangle | A / B / X / Y | Z / X / A / S |
| L1 / R1 | LB / RB | Q / W |
| L2 / R2 | LT / RT | E / R |
| D-pad | D-pad | Arrow keys |
| Start / Select | Menu / View | Enter / Backspace |
| L3 / R3 | Stick clicks | C / V |

Xbox controllers, DualSense, DualShock 4 and most other gamepads work. **Escape** (or the PS button, or both stick
clicks) opens the in-game menu; hold **Tab** to fast-forward. Every button can be changed in Settings > Controls.

## The folder

| What | Is |
|---|---|
| **`bt2-launcher.exe`** | Settings, online battles, play. |
| **`bt2-game.exe`** | Starts the game straight away; the one to give to Steam. |
| **`data\`** | Your `.iso`, and texture packs in `data\textures`. Never share this folder. |
| **`saves\`** | Your memory cards; copy it to back them up. Bringing saves from PCSX2 or a PS2: the [saves guide](docs/guides/release/SAVES.md). |
| **`user\`** | Your settings, the last run's messages (`last-run.log`), reports and crash files. |
| `bt2-entry-probe.exe` | The game itself; the two programs above start it. |

## When something goes wrong

- **The game stopped?** It says why in plain words (a missing driver, Smart App Control, a wrong disc, a folder it
  cannot write in) and what to try.
- **Report a bug:** in the launcher, **Settings > Help > Make a report** writes one text file with your PC's details,
  your settings and the last run (no name, no address). Attach it to an [issue](https://github.com/oric212/BT2-Recomp/issues).
  Pressing **F8** in the game right after a glitch saves a record of the last 20 seconds to attach too. Never attach
  disc images or anything from `data`.
- **Known problems:** in the player guide that comes with the download ([README.txt](docs/guides/release/README.md))
  and on the [progress page](docs/PROG.md#known-problems).

## How it works

The game's PS2 program is translated to C++ ahead of time with [PS2Recomp](https://github.com/ran-j/PS2Recomp) and
built into a Windows program. A small hand-written layer stands in for the console:

- The PS2's **second processor is not emulated:** the game's requests for the disc, files, controllers, memory card,
  sound and its middleware are answered directly on the PC.
- The **graphics chip's commands** are drawn on your graphics card by [paraLLEl-GS](https://github.com/Arntzen-Software/parallel-gs) (Vulkan).
- Only what the game drives directly is emulated: memory transfers, the vector unit that prepares 3D, the video
  decoder, the system calls.
- Anything not supported stops at a checked point that names it, instead of guessing.

Results are compared with the original game running in PCSX2: memory, files, replies, frames and sound. Where things
stand: [progress](docs/PROG.md).

## Build it yourself

Windows 10 or 11 (64-bit), Visual Studio 2022 with its C++ tools, and CMake. The [build guide](docs/guides/BUILDING.md)
prepares the game files from your disc image, turns the game's code into C++ and builds the programs.

| Document | Contents |
| --- | --- |
| [Build from source](docs/guides/BUILDING.md) | Tools, game files, generating the code, building and checking |
| [Progress](docs/PROG.md) | What works, current work, known problems, numbers |
| [Implementation plan](docs/project/IMPLEMENTATION_PLAN.md) | Goal, direction, rules and what comes next |
| [Runtime layout](docs/guides/RUNTIME_LAYOUT.md) · [Tools](docs/guides/TOOLS.md) | Where code lives; local tooling |
| [Reference architecture](docs/reference/REFERENCE_ARCHITECTURE.md) | Reference projects and how they are used |
| [Content and licenses](docs/project/LEGAL.md) | Game-file policy and dependency licenses |

**No game data is in this repository:** no disc images, no executables from the disc, no extracted files and no code
generated from the game. Everything is built from your own copy. AI tools are used for coding, investigation and
documentation; changes are checked with automated tests and comparisons against the original game, and unverified
work is labeled as such in the progress records.

## Credits

- **[oric212](https://github.com/oric212):** the PC port; owner and maintainer.
- **[PS2Recomp](https://github.com/ran-j/PS2Recomp)** by ran-j and contributors: the static recompiler (GPL-3.0).
- **[BT3-Recomp](https://github.com/z3xox/BT3-Recomp)** and **[Tenkaichi3Decomp](https://github.com/z3xox/Tenkaichi3Decomp)**
  by z3xox and contributors: architecture, tooling and netplay references; the native-layer approach.
- **[paraLLEl-GS](https://github.com/Arntzen-Software/parallel-gs)** by Arntzen Software: the GPU GS renderer (LGPL-3.0).
- **[PCSX2](https://github.com/PCSX2/pcsx2)** and **[PS2SDK](https://github.com/ps2dev/ps2sdk)**: behaviour references and
  the comparisons with the original game.
- **[Ghidra](https://github.com/NationalSecurityAgency/ghidra):** function discovery.
- **mymc** by Ross Ridge: memory card and save formats (public domain).
- **[xxHash](https://github.com/Cyan4973/xxHash)** by Yann Collet: XXH3, for PCSX2-compatible texture names (BSD-2-Clause).
- **[PCSX2 patches](https://github.com/PCSX2/pcsx2_patches):** the widescreen patch's values for SLUS-21441.
- **[Sal9im](https://gbatemp.net/threads/dragon-ball-z-tenkaichi-budokai-2-slus-21441-ai-upscaled-texture-pack.658938/):**
  the supported HD texture pack (not included).

## Licence

The code in this repository is licensed under the GNU General Public License v3.0, like PS2Recomp; see
[LICENSE](LICENSE).

This is an unofficial fan project, not affiliated with or endorsed by Spike or Bandai Namco.
*Dragon Ball Z: Budokai Tenkaichi 2* © Spike / Bandai Namco. It exists for preservation and interoperability and
distributes no game content: the game code is recompiled from the user's own disc image.
