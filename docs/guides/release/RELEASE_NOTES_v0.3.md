# BT2 Recomp v0.3

*Dragon Ball Z: Budokai Tenkaichi 2* (PS2, USA) running natively on Windows. This is not an emulator: the game's own code has been rebuilt for the PC.

**You need your own copy of the game.** Nothing from the game is included. Put your USA disc image (`.iso`) in the `data` folder.

## What's new

### Much less stuttering: shader compilation fixed

Before, the game compiled its shaders in the middle of play, so it could freeze for a moment the first time it showed a new effect. This happened mostly in your first fights, after a graphics driver update or after a new version. Now it compiles the shaders it needs when it starts (about a second), so the fights themselves stay smooth.

In our test fight:

- **Empty shader cache** (first time playing): the freezes added up to almost 9 seconds before. Now they add up to less than a tenth of a second.
- **Warm shader cache** (every time after that): practically no freezes.

### Smoother 60 fps fights

- **No more tearing:** fighters no longer get split or torn in 60 fps fights.
- **Fewer drops to 30 fps:** the fight stays at 60 fps much more of the time.
- **No more stretched fighters** during fast moves.

### Fixes

- **HD textures:** fighters no longer lose the lines and stripes on their bodies (Frieza's tail, for example). This happened with several characters.
- **No speakers or headphones?** The game used to close by itself. Now it starts and plays without sound.

### Easier to report problems

- If the game crashes, it now tells you what happened and what you can try.
- In the launcher, **Settings > Help > Make a report** creates one file with everything we need to look into a problem. Please attach it when you report a bug.

## Updating from v0.2

Unzip v0.3 into a new folder. Then copy these from your old folder: `saves` (your progress), `user\settings` (your settings) and `data` (your disc image and texture packs).

For online battles, both players need v0.3.

## How to play

1. Download `BT2-Recomp-v0.3.zip` and unzip it anywhere except inside Program Files.
2. Put your game's `.iso` in the `data` folder.
3. Open `bt2-launcher.exe`, check Settings if you like, and choose **Play**.

You need Windows 10 or 11 (64-bit) and a graphics card with Vulkan support (almost any card from the last ten years). `README.txt` has more details, and `ONLINE-SETUP.txt` explains online battles.

## Known problems

- Story mode hasn't been fully tested yet.
- At 60 fps, the destroyed Namek stage can flicker when the camera moves fast.
- With HD textures, fighters under water don't use the HD textures.
- In widescreen, some glow effects (like a guard break) look bigger than on the PS2.
- Online, the "Press O to recover" message sometimes doesn't show up.

Found something else? Use **Make a report** in the launcher and send us the file.
