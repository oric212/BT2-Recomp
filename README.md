<p align="center">
  <img src="assets/BT2%20Recomp%20Banner.png" alt="BT2 Recomp banner" width="100%">
</p>

<h1 align="center">Dragon Ball Z: Budokai Tenkaichi 2: PC Port</h1>

<p align="center">
  The 2006 PlayStation 2 fighting game <i>Dragon Ball Z: Budokai Tenkaichi 2</i> (USA, SLUS-21441),
  recompiled into a native Windows game.
</p>

<p align="center">
  <a href="https://github.com/oric212/BT2-Recomp/releases/download/v0.5/BT2-Recomp-v0.5.zip"><img src="https://img.shields.io/badge/Download-v0.5%20for%20Windows-2b7bd6?style=for-the-badge&logo=windows&logoColor=white" alt="Download BT2 Recomp v0.5 for Windows" height="56"></a>
  &nbsp;
  <a href="https://github.com/oric212/BT2-Recomp/releases"><img src="https://img.shields.io/github/downloads/oric212/BT2-Recomp/total?style=for-the-badge&label=downloads&color=444" alt="Total downloads" height="56"></a>
</p>

<p align="center">
  <b>The download contains no game.</b> You need your own copy of <b>Dragon Ball Z: Budokai Tenkaichi 2 (USA,
  SLUS-21441)</b> as an <code>.iso</code> disc image. Other versions do not work, and the game tells you if yours
  is not the right one.
</p>

<p align="center">
  <a href="https://github.com/oric212/BT2-Recomp/releases"><img src="https://img.shields.io/github/v/release/oric212/BT2-Recomp?label=version" alt="Latest version"></a>
  <img src="https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-blue" alt="Windows 10 and 11">
  <img src="https://img.shields.io/badge/renderer-Vulkan%20(paraLLEl--GS)-purple" alt="Vulkan, paraLLEl-GS">
  <img src="https://img.shields.io/badge/license-GPL--3.0-green" alt="GPL-3.0">
</p>

---

<p align="center">
  <img src="docs/images/fight-ocean.jpg" alt="Goku and Frieza fight over the ocean by Kame House, every enhancement on" width="98%">
</p>

## What you get

- **A native PC game.** The game's own code runs as a Windows program. No emulator to set up.
- **The original game, exactly.** Fights run at the original speed and come out frame for frame as in PCSX2; saves
  are byte for byte the original's ([how it was compared](docs/plans/validation/PCSX2_COMPARISON_PLAN.md)).
- **Every mode.** Versus battles, story mode, the Dueling menu and the rest all play.
- **Sharper pictures:** super-sampling up to 16x, with full detail on beams, ki blasts and every effect, and
  **HD textures** from a PCSX2 texture pack.
- **Widescreen** fights, cut-scenes and story map in 16:9.
- **60 fps battles:** a picture between each two of the game's 30 a second, smooth on high refresh rate screens. The
  fight itself still runs exactly as on the PS2.
- **Quick to answer:** a button press reaches the screen in about 70 ms at 60 fps, faster than on the PS2.
- **Online battles** against a friend on another PC, joined with a code.
- **Xbox controllers, DualSense, DualShock 4, most other gamepads and the keyboard,** with every button changeable.
- **Fast loading, quick start, beam struggles by buttons**, fast-forward (hold Tab), and an in-game menu (Escape).
- **Crash reports in plain words** and a **Make a report** button for bug reports.

None of the extras changes how the game plays. If your PC can't keep up with one, it steps back instead of slowing
the game down.

### New in v0.5

Faster buttons and fluid motion at 60 fps, full HD detail on every effect, a clean outline around the fighters, no
lost button presses, smoother films, and F8 to save a record of the last 20 seconds for bug reports. The full list is
in the [release notes](https://github.com/oric212/BT2-Recomp/releases/tag/v0.5).

## Screenshots

Every enhancement on: HD textures (Sal9im's pack), 16x super-sampling, widescreen, the HD outline and light depth of
field.

<p align="center">
  <img src="docs/images/galaxy-dynamite.jpg" alt="Ginyu's Galaxy Dynamite in the Rocky Area" width="49%">
  <img src="docs/images/kaioken.jpg" alt="Goku powers up with the Kaio-ken over the ocean" width="49%"><br>
  <img src="docs/images/ginyu-recoome.jpg" alt="Recoome and Ginyu trade blows in the Rocky Area" width="49%">
  <img src="docs/images/fight-counter.jpg" alt="Goku and Super Saiyan Goku trade blows by a tree" width="49%"><br>
  <sub>Super attacks, power-ups and close combat.</sub>
</p>

<p align="center">
  <img src="docs/images/ps2-and-pc.jpg" alt="The same moment with the PS2's picture (left) and every enhancement (right)" width="98%"><br>
  <sub>The same moment: the PS2's own picture (left) and the PC port with every enhancement (right).</sub>
</p>

<p align="center">
  <img src="docs/images/main-menu.jpg" alt="The game's main menu in widescreen with HD textures" width="49%">
  <img src="docs/images/launcher.jpg" alt="The launcher: Play, Online battle, Settings" width="49%"><br>
  <sub>The game's main menu, and the launcher.</sub>
</p>

## Requirements

- Windows 10 or 11, 64-bit.
- A graphics card with Vulkan and up-to-date drivers.
- Your own disc image of **Dragon Ball Z: Budokai Tenkaichi 2 (USA)**, `SLUS-21441`, as an `.iso` file.

These are estimates, measured on one PC (Core i9-10900K, Radeon RX 6800 XT and RX 9070 XT), with slower processors
simulated by turning off cores. The speed of a single processor core matters most. On a weaker graphics card,
choose a lower super-sampling setting.

| | Minimum (original picture) | Recommended (every extra) |
| --- | --- | --- |
| **Processor** | 4 cores: Core i5-6500, Ryzen 3 1200 | 4 cores, 8 threads: Core i7-7700, Core i3-12100, Ryzen 5 2600 |
| **Memory** | 4 GB | 8 GB |
| **Graphics** | GeForce GTX 1050 Ti, Radeon RX 570, Arc A380 | GeForce RTX 3070, Radeon RX 6700 XT (with 4x instead of 16x: RTX 3060, RX 6600 XT) |
| **Video memory** | 2 GB | 4 GB |
| **Storage** | 3.2 GB | 12 GB (with the 8.3 GB texture pack) |

## Install

1. **Download** the zip with the button above and **unzip it** wherever you like, for example in Documents or a
   Games folder. Not in "Program Files", and not in a OneDrive folder.
2. **Put your `.iso`** into the `data` folder.
3. **Play:** open `bt2-launcher.exe`, look through Settings if you like, and choose Play. After the first time,
   `bt2-game.exe` starts the game straight away with your settings. That is the program to give to Steam or any
   other launcher.

To update, unzip the new version and copy your `saves` folder (and `user\settings` if you want to keep your
settings) into it.

**HD textures:** put [Sal9im's AI-upscaled pack](https://gbatemp.net/threads/dragon-ball-z-tenkaichi-budokai-2-slus-21441-ai-upscaled-texture-pack.658938/)
(not included) in its own folder inside `data\textures`, then turn on HD textures in Settings > Graphics.

**Online:** one of you hosts and the other joins with the host's code: see the
[online setup guide](docs/guides/release/ONLINE_SETUP.md).

## Controls

A controller and the keyboard work at the same time; the sticks are the controller's.

| PS2 button | Xbox | Keyboard |
|---|---|---|
| Cross / Circle / Square / Triangle | A / B / X / Y | Z / X / A / S |
| L1 / R1 | LB / RB | Q / W |
| L2 / R2 | LT / RT | E / R |
| D-pad | D-pad | Arrow keys |
| Start / Select | Menu / View | Enter / Backspace |
| L3 / R3 | Stick clicks | C / V |

**Escape** (or the PS button, or both stick buttons) opens the in-game menu. Hold **Tab** to fast-forward. Every
button can be changed in the launcher's Settings > Controls.

## Where things are

Everything is in the folder you unzipped:

| What | Where |
|---|---|
| **`bt2-launcher.exe`** | The launcher: settings, online battles, play. |
| **`bt2-game.exe`** | Starts the game straight away. Give this one to Steam or any other launcher. |
| **`data\`** | Your `.iso`, and HD texture packs in `data\textures`. Never share this folder. |
| **`saves\`** | Your memory cards. Copy this folder to back them up or move them; the [saves guide](docs/guides/release/SAVES.md) covers bringing saves over from PCSX2 or a PS2. |
| **`user\`** | Your settings (`settings`), the last run's messages (`last-run.log`), reports and crash files. |
| `bt2-entry-probe.exe` | The game itself. The two programs above start it. |

## Help

- **The game stopped?** It tells you why in plain words (a missing driver, Smart App Control, a wrong disc, a folder
  it cannot write in) and what to try.
- **Reporting a bug:** in the launcher, **Settings > Help > Make a report** writes one text file with your PC's
  details, your settings and the last run (no name, no online address) and shows it. Attach that file to an
  [issue](https://github.com/oric212/BT2-Recomp/issues). Never attach disc images or anything from the `data`
  folder: they contain game data.
- **Known problems** are listed in the player guide that comes with the download
  ([README.txt](docs/guides/release/README.md)) and in the [open reports](docs/PROG.md#open-reports).

## How it works

The game's PlayStation 2 program (MIPS code for the Emotion Engine) is translated to C++ ahead of time with
[PS2Recomp](https://github.com/ran-j/PS2Recomp) and built into a Windows program. A small hand-written layer stands
in for the console:

- **The main processor's surroundings** (memory, system calls, threads, timers, DMA, the video decoder and the
  vector unit VU1) are emulated only where the game drives them directly.
- **The second processor (the IOP)** is not emulated at all: the game's requests for the disc, files, controllers,
  memory card, sound and the CRI middleware are answered directly on the PC.
- **The graphics chip's commands** are checked and drawn on your graphics card by
  [paraLLEl-GS](https://github.com/Arntzen-Software/parallel-gs) (Vulkan).
- **Anything the port does not support** stops the run at a checked boundary that names it, instead of guessing.

Results are compared with the original game running in PCSX2: memory, files, replies, frames and sound.

```mermaid
flowchart LR
    disc[("Your disc image")] --> tools["tools/<br/>validate · map · generate"]
    tools --> ee["Recompiled game code"]
    subgraph runtime["Native runtime · runtime/"]
        eert["EE runtime<br/>ee/"] --- gs["GS · GIF · VIF1<br/>gs/"]
        eert --- services["Native services<br/>services/"]
    end
    ee --> eert
    disc --> services
    gs --> host["Window<br/>host/"]
```

## Build it yourself

You need Windows 10 or 11 (64-bit), Visual Studio 2022 with its C++ tools, and CMake. The
**[build guide](docs/guides/BUILDING.md)** takes you through it: it prepares the game files from your disc image,
turns the game's code into C++ and builds the programs.

| Document | Contents |
| --- | --- |
| [Build from source](docs/guides/BUILDING.md) | Tools, game files, generating the code, building and checking |
| [Progress](docs/PROG.md) | Status, measurements, next steps |
| [Implementation plan](docs/project/IMPLEMENTATION_PLAN.md) | Goals, direction and working rules |
| [Runtime layout](docs/guides/RUNTIME_LAYOUT.md) · [Tools](docs/guides/TOOLS.md) | Where code lives; local tooling |
| [Reference architecture](docs/reference/REFERENCE_ARCHITECTURE.md) | Reference projects and how they are used |
| [Content and licenses](docs/project/LEGAL.md) | Game-file policy and dependency licenses |

## No game data

This repository contains no game data: no disc images, no executables from the disc, no extracted files and no code
generated from the game. Everything is built from your own copy.

AI tools are used for coding, investigation and documentation. Changes are checked with automated tests and
comparisons against the original game; unverified work is labeled in the progress records.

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

The code in this repository is licensed under the GNU General Public License v3.0, like PS2Recomp. See
[LICENSE](LICENSE).

This is an unofficial fan project. It is not affiliated with or endorsed by Spike or Bandai Namco.
*Dragon Ball Z: Budokai Tenkaichi 2* © Spike / Bandai Namco. It exists for preservation and interoperability and
distributes no game content: the game code is recompiled from the user's own disc image.
