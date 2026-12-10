# BT2 Recomp v0.5

*Dragon Ball Z: Budokai Tenkaichi 2* (PS2, USA) running natively on Windows. This is not an emulator: the game's own code has been rebuilt for the PC.

**You need your own copy of the game.** Nothing from the game is included. Put your USA disc image (`.iso`) in the `data` folder.

## What's new

### Fights feel faster at 60 fps

- **Buttons answer sooner:** at 60 fps, a button press reaches the screen in about 70 ms instead of about 110 ms.
- **Smoother motion:** the in-between pictures now come right on time, so the jerky moments some players saw are gone.
- **Even pictures on high refresh rate screens:** pictures no longer wait for the screen's refresh (as other games do), so Windows shows the game's fullscreen picture directly. On a 144 Hz screen this removed the dropped pictures and halved the time a picture takes to reach the screen.
- **Every press counts:** fast button mashing in beam struggles and Dragon Rushes no longer loses presses. A quick tap between two frames still reaches the game. This works for player 2 too.

### Sharper, cleaner fights

- **Full detail everywhere:** with super-sampling on, an effect the game runs every frame used to drop the whole picture back to the PS2's resolution. Now beams, ki blasts, ki charging, glows, fighters and stages all keep their HD detail.
- **Smooth HD outline:** the black outline around fighters is now thin and even instead of stepped. The dark double outline around fighters far away is gone.
- **HD textures follow color changes:** fighters whose colors change during a fight (power-ups, hits) keep their HD textures. Fighters like Burter keep the lines on their bodies.
- **Edge filter:** a new optional setting, **Edge smoothing** (Graphics, More), smooths the edges the game draws itself, like the menus and the HUD.
- The settings now show the actual resolution each super-sampling choice draws at.

### Films

- The logo and story films are decoded faster, and their first pictures no longer stutter.

### More reliable

- If the graphics card resets or the game stops responding, the game now closes cleanly and says what happened, instead of hanging.
- **F8 saves a record** of the last 20 seconds of play. Press it right after a stutter or glitch and send us the file from the `user` folder.

## Updating from v0.3

Unzip v0.5 into a new folder. Then copy these from your old folder: `saves` (your progress), `user\settings` (your settings) and `data` (your disc image and texture packs).

For online battles, both players need v0.5.

## How to play

1. Download `BT2-Recomp-v0.5.zip` and unzip it anywhere except inside Program Files.
2. Put your game's `.iso` in the `data` folder.
3. Open `bt2-launcher.exe`, check Settings if you like, and choose **Play**.

You need Windows 10 or 11 (64-bit) and a graphics card with Vulkan support (almost any card from the last ten years). With 16x super-sampling and 60 fps, a recent mid-range card or better is best. `README.txt` has more details, and `ONLINE-SETUP.txt` explains online battles.

## Known problems

- Story mode hasn't been fully tested yet.
- At 60 fps, the destroyed Namek stage can flicker when the camera moves fast.
- In widescreen, some glow effects (like a guard break) look bigger than on the PS2.
- Online, the "Press O to recover" message sometimes doesn't show up.
- Effects that have no HD textures (beams, ki blasts) are sharper now, but their textures are still the original ones.

Found something else? Use **Make a report** in the launcher and send us the file.
