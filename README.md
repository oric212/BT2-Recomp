<p align="center">
  <img src="assets/BT2%20Recomp%20Banner.png" alt="BT2 Recomp banner" width="100%">
</p>

<h1 align="center">Dragon Ball Z: Budokai Tenkaichi 2: PC Port</h1>

<p align="center">
  The 2006 PlayStation 2 fighting game as a native PC game, for Windows and Linux.
</p>

<p align="center">
  <a href="https://github.com/oric212/BT2-Recomp/releases/download/v1.0/BT2-Recomp-v1.0.zip"><img src="https://img.shields.io/badge/Download-v1.0%20for%20Windows-2b7bd6?style=for-the-badge&logo=windows&logoColor=white" alt="Download BT2 Recomp v1.0 for Windows" height="56"></a>
  &nbsp;
  <a href="https://github.com/oric212/BT2-Recomp/releases/download/v1.0/BT2-Recomp-v1.0-linux-x64.tar.gz"><img src="https://img.shields.io/badge/Download-v1.0%20for%20Linux-e08a1e?style=for-the-badge&logo=linux&logoColor=white" alt="Download BT2 Recomp v1.0 for Linux" height="56"></a>
</p>

<p align="center">
  <a href="https://github.com/oric212/BT2-Recomp/releases"><img src="https://img.shields.io/github/downloads/oric212/BT2-Recomp/total?label=downloads&color=444" alt="Total downloads"></a>
  <a href="https://github.com/oric212/BT2-Recomp/releases"><img src="https://img.shields.io/github/v/release/oric212/BT2-Recomp?label=version" alt="Latest version"></a>
  <img src="https://img.shields.io/badge/platform-Windows%20%7C%20Linux-blue" alt="Windows and Linux">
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

This is the original game: its own code runs as a PC program, not in an emulator. Fights play frame for frame as on
the PS2, every mode is there, and your PS2 saves work.

On top of that, each of these is a setting you can turn on or leave off:

| Setting | What it does |
| --- | --- |
| Super-sampling | A sharper picture, up to 16x: 2560 x 1792 in place of the PS2's 640 x 448. Outlines and shadows get smooth edges too. |
| HD textures | Uses a texture pack made for PCSX2 (not included). |
| Widescreen | 16:9 fights, cut-scenes and story map, with the fight HUD at the screen's edges. |
| 60 fps fights | Draws a picture between each two of the game's 30. The fight's speed and rules stay the same. |
| Low input lag | Buttons reach the screen sooner than in PCSX2: about 70 ms at 60 fps against 108. |
| Edge smoothing, lighter depth of field | Softer edges, and less blur in the distance. |
| Beam struggles by buttons | Win beam struggles by mashing buttons. |
| Fast loading, quick start | Less waiting. |

You can also fight a friend **online**, joined with a code.

### New in v1.0

- **Smoother 60 fps fights:** in replays of the same fights, fewer than half as many uneven pictures as v0.6 on average, and
  no more seconds at 30 fps after a super attack.
- **A steadier picture at 60 fps:** shadows, glows, debris and the destroyed Namek's lava move evenly.
- **Sharper shadows, softer smoke,** and the fight HUD's bars in HD on Namek.
- **Simpler settings:** one screen with five tabs.
- **A Linux version,** new and still little tested.

Everything that changed: the [v1.0 release notes](https://github.com/oric212/BT2-Recomp/releases/tag/v1.0).

## Get started

### Windows

1. **Download** the Windows zip above and **unzip it** to a normal folder, such as Documents or Games (not "Program Files" or
   OneDrive).
2. **Put your `.iso`** in the `data` folder.
3. **Open `bt2-launcher.exe`,** look through Settings if you like, and choose Play.

### Linux

1. **Download** the Linux file above and **unpack it** in your home folder: `tar xf BT2-Recomp-v1.0-linux-x64.tar.gz`
2. **Put your `.iso`** in the `data` folder.
3. **Start `./bt2-launcher`** and choose Play.

> **The Linux version is new.** So far it has only been tried with a software graphics driver, not on a real graphics card, or with
> sound or controllers. Please [report](#when-something-goes-wrong) how it runs for you, good or bad.

### Good to know

After the first time, `bt2-game` starts the game straight away with your settings. That is the one to add to Steam.

- **HD textures:** put [Sal9im's texture pack](https://gbatemp.net/threads/dragon-ball-z-tenkaichi-budokai-2-slus-21441-ai-upscaled-texture-pack.658938/)
  in its own folder inside `data/textures`, then turn on HD textures in Settings > Picture.
- **Online:** one player hosts, the other joins with the host's code ([online setup](docs/guides/release/ONLINE_SETUP.md)). Both need
  the same version and the same system: Windows and Linux can't play each other yet.
- **Saves:** they are in the `saves` folder; copy it to back them up. To bring yours from PCSX2 or a PS2, see the
  saves guide ([Windows](docs/guides/release/SAVES.md), [Linux](docs/guides/release/linux/SAVES.md)). The same saves work on both.
- **Updating:** unpack the new version into a new folder and copy your `saves` folder, `user/settings` and `data` into it.

Never share your `data` folder: it holds your game.

## Will it run on my PC?

- **Windows** 10 or 11 (64-bit), or **Linux** (64-bit) from about 2022 or newer: Ubuntu 22.04, Debian 12, Fedora 36, Arch and similar.
- **A graphics card with Vulkan** and current drivers. On Linux: Mesa for AMD and Intel, NVIDIA's own for NVIDIA.

| | Original picture | Every setting on |
| --- | --- | --- |
| **Processor** | Core i5-6500, Ryzen 3 1200 | Core i7-7700, Core i3-12100, Ryzen 5 2600 |
| **Graphics** | GeForce GTX 1050 Ti, Radeon RX 570, Arc A380 | GeForce RTX 3070, Radeon RX 6700 XT |
| **Video memory** | 2 GB | 8 GB |
| **Memory** | 4 GB | 8 GB |
| **Storage** | 3.2 GB | 12 GB with the texture pack |

The memory figures come from measurements on one PC: 1 GB of video memory in use with the original picture, 5.4 GB with every setting on. With 4 GB,
use 4x super-sampling at most: with HD textures and 60 fps it needs 3 GB. The processors and graphics cards are estimates for Windows, not tests on those parts. If fights are not smooth, lower the super-sampling first: at 4x, a
GeForce RTX 3060 or Radeon RX 6600 XT should do.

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
built into a program for Windows or Linux. A small hand-written layer answers for the console, and
[paraLLEl-GS](https://github.com/Arntzen-Software/parallel-gs) draws the graphics chip's commands on your graphics card. Results are
compared with the original running in PCSX2.

- [Build from source](docs/guides/BUILDING.md): needs your own disc image, CMake, and Visual Studio 2022 on Windows or GCC or Clang on Linux
- [Progress](docs/PROG.md) and the [implementation plan](docs/project/IMPLEMENTATION_PLAN.md)
- [Runtime layout](docs/guides/RUNTIME_LAYOUT.md), [tools](docs/guides/TOOLS.md) and
  [reference architecture](docs/reference/REFERENCE_ARCHITECTURE.md)
- [Linux port](docs/plans/linux/LINUX_PORT_PLAN.md): how it differs, and what was checked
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
- **[SDL](https://github.com/libsdl-org/SDL)** and **[FreeType](https://freetype.org)**: the window, input, sound and menu text on Linux.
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
