BT2 Recomp
==========

BT2 Recomp lets you play Dragon Ball Z: Budokai Tenkaichi 2 as a normal
Linux program. It is not an emulator: the game's own code has been turned
into a PC program.

This is the first Linux version. It has been tested much less than the
Windows one.

The game itself is not included. You need your own copy.


What you need
-------------
- A 64-bit Linux system on an Intel or AMD processor, not older than about
  2022: Ubuntu 22.04, Debian 12, Fedora 36, or newer; Arch and its kin.
- A graphics card with an up-to-date Vulkan driver: Mesa for AMD and Intel,
  NVIDIA's own driver for NVIDIA. Most desktops have it already. On Ubuntu
  and Debian the packages are libvulkan1 and mesa-vulkan-drivers.
- FreeType and fontconfig, which every desktop has.
- A disc image (.iso file) of your own copy of the game. It must be the USA
  version, SLUS-21441. Other versions do not work; the game tells you if
  yours is not the right one.


Setting up
----------
1. Unpack this folder wherever you like in your home folder, for example in
   Games. In a terminal: tar xf BT2-Recomp-v1.0-linux-x64.tar.gz
   Don't put it in a folder you cannot write to, such as /opt.
2. Put your game's .iso file into the "data" folder.

That's all.


Playing
-------
1. Open bt2-launcher. If your file manager doesn't start it, open a terminal
   in this folder and type ./bt2-launcher
2. If you like, look through Settings first. Then choose Play.

After the first time, you can open bt2-game instead. It skips the
launcher and starts the game straight away with your settings.

Keys to know:
- Escape opens the menu during the game. On a PlayStation controller, the
  PS button does the same.
- Hold Tab to fast-forward.

Controllers that work: Xbox controllers, DualSense, DualShock 4, and most
USB or Bluetooth gamepads. If a pad is not seen, your system may need the
udev rules for it (the package is often called steam-devices or
game-devices-udev).

To change the buttons, open the launcher and go to Settings > Controls.

To play against a friend on the same PC, plug in a second controller.

To change the volume, go to Settings > Sound. Music, voices and effects each
have their own slider.


Your saves
----------
Your saves are kept in the "saves" folder.

When you update to a new version, copy the "saves" folder into the new
version's folder, and your saves come with you.

To bring over saves from PCSX2 or a PS2, read SAVES.txt.


Extras
------
You find all of these in the launcher's Settings. None of them changes how
the game plays.

- HD textures: put a PCSX2 texture pack for this game in its own folder
  inside "data/textures". Then switch on HD textures in Settings >
  Picture.
- A sharper picture (super-sampling), widescreen, and 60 fps battles.
- Quick start: skips the logos, the opening film and the title screen, and
  goes straight to the main menu with your save loaded.
- Online battles against a friend on another Linux PC: read
  ONLINE-SETUP.txt.


Known problems
--------------
Versus battles, the menus and saving have been tested the most, on Windows.
The rest has been played less.

- Online battles work only between two Linux PCs with this same version, not
  between Linux and Windows.
- The router's port is not opened by itself on Linux (UPnP). Most players
  connect without it.

- Story mode has only been partly tested. Please tell us if something goes
  wrong in it.
- With 60 fps battles on, a small stutter can still happen now and then. On
  the destroyed Namek, thin slivers of lava can show at the edge of the screen
  when the camera moves fast.
- With widescreen on, some glows (a guard break, for example) are drawn
  larger than on the PS2.
- In online battles, the "press O to recover" message sometimes does not
  appear.


If something goes wrong
-----------------------
When the game stops by itself, it tells you why and what to try. To report a
problem, open the launcher and choose Settings, Game, Make a report. It writes
a text file in the "user" folder and shows it. Please attach that file. It
describes your PC, your settings and the last run, and leaves out your name
and your online address.

If nothing opens at all, start ./bt2-launcher from a terminal: it says there
what is missing.

If something looks or feels wrong while you play (a stutter, a glitch), press
F8 right after it. The game saves a record of the last 20 seconds (how long
each frame took and the buttons pressed) in the "user" folder, and the
corner of the window says "Record saved". Make a report includes the newest
record.

If you see "This disc image is not Dragon Ball Z: Budokai Tenkaichi 2 (USA,
SLUS-21441)", your .iso is a different version of the game, or it is
damaged.


What is in this folder
----------------------
- bt2-launcher: opens the launcher (settings, online battles, play).
- bt2-game: starts the game straight away.
- bt2-entry-probe: the game itself. The two programs above start it;
  you don't need to open it yourself.
- data: your game's .iso file and HD texture packs go here.
- saves: your memory cards.
- user: your settings and the log of the last run.
- assets: pictures the programs use.
- lib: SDL3, which the programs need. Keep it next to them.
- README.txt, SAVES.txt, ONLINE-SETUP.txt: these guides.
- LICENSE.txt, THIRD-PARTY-NOTICES.txt, SOURCE.txt: license details.
