# BT2 Recomp v1.0

*Dragon Ball Z: Budokai Tenkaichi 2* (PS2, USA) running natively on Windows. This is not an emulator: the game's own code has been rebuilt for the PC.

**You need your own copy of the game.** Nothing from the game is included. Put your USA disc image (`.iso`) in the `data` folder.

Why 1.0: every mode of the game plays, fights match the PS2 frame for frame where they were compared, and 60 fps fights are now smooth enough to be the way to play.

## What's new since v0.6

### Much smoother 60 fps fights

- **The long stutter near the start of most fights is gone.**
- **Super attacks and glows** cause far fewer stutters, and a fight no longer drops to 30 pictures a second for some seconds after a super attack.
- **Far fewer late pictures:** the pictures drawn between the game's own are ready on time much more often.
- **Less work for your graphics card:** outlines, glows and depth of field cost much less, most of all at 16x super-sampling.

### A cleaner picture at 60 fps

- **Shadows** move evenly with the fighter and no longer jitter in a dash.
- **Glows and auras** brighten and fade evenly, debris flies evenly, and a super attack's flash no longer flickers.
- **The destroyed Namek:** the lava, ground and sky no longer jump when the camera moves.
- The ki gauge fills without flickering.

### A sharper picture

- **Fighters' shadows** have smooth, sharp edges with super-sampling on. They used to look blocky at any setting.
- **Smoke and dust** are softer and finer, without hard cuts where they meet the ground.
- **The widescreen fight HUD** now sits at the edges of the screen.

### HD textures

- Kaio-ken has its red body again.
- The HUD's bars and digits are in HD on Planet Namek too.
- Text has a clean black border, equally wide on every side.

### Settings and more

- **Settings are simpler:** one screen with five tabs (Display, Picture, Controls, Sound, Game).
- **The FPS counter** shows steady whole numbers.
- **Goku's win lines** (Super Saiyan 2, English voices) fit the opponent he beat. This was a mistake on the original disc.

## Updating from an older version

Unzip v1.0 into a new folder. Then copy these from your old folder: `saves` (your progress), `user\settings` (your settings) and `data` (your disc image and texture packs).

For online battles, both players need v1.0.

## How to play

1. Download `BT2-Recomp-v1.0.zip` and unzip it anywhere except inside Program Files.
2. Put your game's `.iso` in the `data` folder.
3. Open `bt2-launcher.exe`, check Settings if you like, and choose **Play**.

You need Windows 10 or 11 (64-bit) and a graphics card with Vulkan support (almost any card from the last ten years). For 16x super-sampling at 60 fps, a recent mid-range card or better is recommended. `README.txt` has more details, and `ONLINE-SETUP.txt` explains online battles.

## Known problems

- Story mode: every part starts and runs, but it has not been played all the way through yet.
- At 60 fps, a small stutter can still happen now and then.
- On the destroyed Namek at 60 fps, thin slivers of lava can show at the screen's edge when the camera moves fast.
- In widescreen, a guard break's glow is larger than on the PS2.
- Fighters far from the camera look blurry (the game draws them small).
- Menus pause briefly when a new entry loads while you scroll (the game's own loading).
- Online, the "Press O to recover" message sometimes doesn't show up.

Found something else? In the launcher, use **Settings > Game > Make a report** and attach the file to an [issue](https://github.com/oric212/BT2-Recomp/issues).

## Linux

There is now a Linux version too: **`BT2-Recomp-v1.0-linux-x64.tar.gz`**, with the same game code and features. It is new and has been tested much less than the Windows version: it was checked on Ubuntu 22.04 with a software graphics driver, not yet on a real graphics card, with sound or with controllers. Reports are very welcome.

1. Unpack it in your home folder: `tar xf BT2-Recomp-v1.0-linux-x64.tar.gz`
2. Put your game's `.iso` in the `data` folder.
3. Start `./bt2-launcher` and choose **Play**.

You need a 64-bit system from about 2022 or newer (Ubuntu 22.04, Debian 12, Fedora 36, Arch and similar) and an up-to-date Vulkan driver (Mesa for AMD and Intel, NVIDIA's own for NVIDIA). Your saves, settings and texture packs from Windows work here.

- Online battles work between two Linux PCs, not between Linux and Windows.
- The router's port is not opened by itself (UPnP), and a crash leaves no crash file.

The Linux window, input, sound and menu text come from [Nicolás Gabrielli's Linux port](https://github.com/nicolasgabrielli/BT2-Recomp-Linux) (GPL-3.0), adapted to v1.0. The source of this version is the branch [`linux`](https://github.com/oric212/BT2-Recomp/tree/linux).
