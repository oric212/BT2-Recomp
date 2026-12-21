<p align="center">
  <img src="assets/BT2%20Recomp%20Banner.png" alt="BT2 Recomp banner" width="100%">
</p>

<h1 align="center">Dragon Ball Z: Budokai Tenkaichi 2: PC Port</h1>

<p align="center">
  The 2006 PlayStation 2 fighting game as a native Windows game.
</p>

<p align="center">
  <a href="https://github.com/oric212/BT2-Recomp/releases/download/v0.6/BT2-Recomp-v0.6.zip"><img src="https://img.shields.io/badge/Download-v0.6%20for%20Windows-2b7bd6?style=for-the-badge&logo=windows&logoColor=white" alt="Download BT2 Recomp v0.6 for Windows" height="56"></a>
  &nbsp;
  <a href="https://github.com/oric212/BT2-Recomp/releases"><img src="https://img.shields.io/github/downloads/oric212/BT2-Recomp/total?style=for-the-badge&label=downloads&color=444" alt="Total downloads" height="56"></a>
</p>

<p align="center">
  <a href="https://github.com/oric212/BT2-Recomp/releases"><img src="https://img.shields.io/github/v/release/oric212/BT2-Recomp?label=version" alt="Latest version"></a>
  <img src="https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-blue" alt="Windows 10 and 11">
  <img src="https://img.shields.io/badge/license-GPL--3.0-green" alt="GPL-3.0">
</p>

> **The download contains no game.** You need your own copy of *Dragon Ball Z: Budokai Tenkaichi 2* for the PS2,
> **USA version (SLUS-21441)**, as an `.iso` disc image. Other versions do not work.

<p align="center">
  <img src="docs/images/fight-ocean.jpg" alt="Goku and Frieza fight over the ocean by Kame House" width="49%">
  <img src="docs/images/galaxy-dynamite.jpg" alt="Ginyu's Galaxy Dynamite in the Rocky Area" width="49%">
  <img src="docs/images/ps2-and-pc.jpg" alt="Goku punches Frieza on Namek: the PS2's picture (left) and every enhancement (right)" width="98%"><br>
  <sub>The same moment on the PS2 (left) and in the port with HD textures, 16x super-sampling and widescreen (right).</sub>
</p>

## The game, and what the port adds

This is the original game: its own code runs as a Windows program, not in an emulator. Fights play frame for frame as on
the PS2, every mode is there, and your PS2 saves work.

On top of that, each of these is a setting you can turn on or leave off:

| Setting | What it does |
| --- | --- |
| Super-sampling | A sharper picture, up to 16x the PS2's resolution. |
| HD textures | Uses a texture pack made for PCSX2 (not included). |
| Widescreen | 16:9 fights, cut-scenes and story map. |
| 60 fps fights | Draws a picture between each two of the game's 30. The fight's speed and rules stay the same. |
| Low input lag | Buttons reach the screen sooner than in PCSX2: about 70 ms at 60 fps against 108. |
| Beam struggles by buttons | Win beam struggles by mashing buttons. |
| Fast loading, quick start | Less waiting. |

You can also fight a friend **online**, joined with a code.

## Get started

1. **Download** the zip above and **unzip it** to a normal folder, such as Documents or Games (not "Program Files" or
   OneDrive).
2. **Put your `.iso`** in the `data` folder.
3. **Open `bt2-launcher.exe`,** look through Settings if you like, and choose Play.

After the first time, `bt2-game.exe` starts the game straight away with your settings. That is the one to add to Steam.

- **HD textures:** put [Sal9im's texture pack](https://gbatemp.net/threads/dragon-ball-z-tenkaichi-budokai-2-slus-21441-ai-upscaled-texture-pack.658938/)
  in its own folder inside `data\textures`, then turn on HD textures in Settings > Picture.
- **Online:** one player hosts, the other joins with the host's code ([online setup](docs/guides/release/ONLINE_SETUP.md)).
- **Saves:** they are in the `saves` folder; copy it to back them up. To bring yours from PCSX2 or a PS2, see the
  [saves guide](docs/guides/release/SAVES.md).
- **Updating:** unzip the new version and copy your `saves` folder and `user\settings` into it.

Never share your `data` folder: it holds your game.

## Will it run on my PC?

Windows 10 or 11 (64-bit), and a graphics card with Vulkan and current drivers.

| | Original picture | Every setting on |
| --- | --- | --- |
| **Processor** | Core i5-6500, Ryzen 3 1200 | Core i7-7700, Core i3-12100, Ryzen 5 2600 |
| **Graphics** | GeForce GTX 1050 Ti, Radeon RX 570, Arc A380 | GeForce RTX 3070, Radeon RX 6700 XT |
| **Video memory** | 2 GB | 4 GB |
| **Memory** | 4 GB | 8 GB |
| **Storage** | 3.2 GB | 12 GB with the texture pack |

These are estimates, not tests on those parts. If fights are not smooth, lower the super-sampling first: at 4x, a GeForce RTX 3060 or
Radeon RX 6600 XT should do.

## Controls

A controller and the keyboard work at the same time. Xbox controllers, DualSense, DualShock 4 and most other gamepads
are supported, and every button can be changed in Settings > Controls.

| PS2 | Xbox | Keyboard |
|---|---|---|
| Cross / Circle / Square / Triangle | A / B / X / Y | Z / X / A / S |
| L1 / R1 | LB / RB | Q / W |
| L2 / R2 | LT / RT | E / R |
| D-pad | D-pad | Arrow keys |
| Start / Select | Menu / View | Enter / Backspace |
| L3 / R3 | Stick clicks | C / V |

- **Escape,** the PS button or both stick clicks: the in-game menu.
- **Tab,** held: fast-forward.

## When something goes wrong

- **The game stopped?** It says why in plain words, and what to try.
- **A glitch?** Press **F8** right after it: that saves a record of the last 20 seconds.
- **Reporting it:** in the launcher, **Settings > Game > Make a report** writes a text file with your PC's details, your settings and
  the last run (no name, no address). Attach it, and the F8 record, to an [issue](https://github.com/oric212/BT2-Recomp/issues).
  Never attach your disc image or anything from `data`.
- **Already known:** the [list of known problems](docs/PROG.md#known-problems).

## For developers

The game's PS2 program is translated to C++ ahead of time with [PS2Recomp](https://github.com/ran-j/PS2Recomp) and
built into a Windows program. A small hand-written layer answers for the console, and
[paraLLEl-GS](https://github.com/Arntzen-Software/parallel-gs) draws the graphics chip's commands on your graphics card. Results are
compared with the original running in PCSX2.

- [Build from source](docs/guides/BUILDING.md): needs Visual Studio 2022, CMake and your own disc image
- [Progress](docs/PROG.md) and the [implementation plan](docs/project/IMPLEMENTATION_PLAN.md)
- [Runtime layout](docs/guides/RUNTIME_LAYOUT.md), [tools](docs/guides/TOOLS.md) and
  [reference architecture](docs/reference/REFERENCE_ARCHITECTURE.md)
- [Content and licenses](docs/project/LEGAL.md)

This repository holds no game data and no code generated from the game. AI tools are used for coding, investigation and
documentation; changes are checked with automated tests and comparisons with the original game.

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

The code in this repository is licensed under the GNU General Public License v3.0; see [LICENSE](LICENSE).

This is an unofficial fan project, not affiliated with or endorsed by Spike or Bandai Namco.
*Dragon Ball Z: Budokai Tenkaichi 2* © Spike / Bandai Namco. It exists for preservation and interoperability and
distributes no game content: the game code is recompiled from the user's own disc image.
