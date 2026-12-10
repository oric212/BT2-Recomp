# Beam struggle by buttons

The user's request (2026-11-02): in a beam struggle, mash Square or Cross instead of rotating the sticks, with the
on-screen prompt showing Square/Cross; a setting, on by default. The original controls stay available.

**Built 2026-11-03:** the setting "Beam struggles by buttons" (Enhancements, on by default, from the next start; the
user's choices the same day: one button, Square, or X with the Xbox button art, the same button;
`struggle_buttons` in the settings file, `BT2_STRUGGLE_BUTTONS=1` and `BT2_TEXTURE_OVERRIDES` for tool runs). Not yet
seen by the user in play.

## How the game measures a struggle (found 2026-11-03)

- **Input to the fighter.** Each frame 0x207630 fills a fighter's input: for a fighter a controller plays, the
  buttons from that port's record of the pad library (`0x3B0B00 + 0x180 × port`, buttons at `+0x12C`) into fighter
  `+0x20` (the previous frame's into `+0x44`), and the four sticks (through 0x28C520 and 0x28C598, dead zone 50) as
  floats at fighter `+0x08` to `+0x14`; the previous frame's values move to `+0x24` to `+0x43`. For a CPU fighter
  the AI (0x1214F8) gives both. Whether the CPU plays a side is the byte the side setter writes (system structure,
  pointer at 0x3876A0, `+0xE0 + 0x1D0 × side + 0x1C4`).
- **The push.** The struggle's state (0x22FFC8) calls 0x217E58 once a frame for each fighter: for each stick whose
  current and previous positions are both longer than 0.5, the angle between them (dot product, arccosine), counted
  only below 90 degrees; the result is the larger of the two sticks' angles in radians. The state stores it at
  fighter `+0xA38` and scales it by its modifiers. Spinning either stick pushes.
- **The prompt** is an animation of six 64 x 64 frames of a turning stick inside a starburst (texture names in
  `tools/graphics/textures/make_struggle_button_art.py`), found by naming every texture drawn before and during a
  scripted struggle.

## What the setting does

- `ee/struggle_buttons.*` wraps 0x217E58 (installed only when its code hashes as expected): the generated function
  runs as always; for a fighter a controller plays, its result is raised to what new presses of Square give.
  A press is worth 5.0 radians of stick turn, paid out at most 2.0 radians a frame, since 2026-12-10 (2.4 and 1.5, the
  stick's largest, before; below, "Repeated presses checked"). CPU fighters
  and the sticks are unchanged. Tests: `struggle_buttons_tests.cpp`.
- The prompt: the port's own art (one face button, Square, or X with the Xbox button art, pressed and released in
  turn), drawn by `tools/graphics/textures/make_struggle_button_art.py` into `assets/struggle-buttons/`, copied next
  to the programs by the build. The game program passes the folder as `BT2_TEXTURE_OVERRIDES`: with an HD pack its
  files replace the pack's of the same names; without one they are the only replacements (texture naming then runs
  for them). The six files are loaded at the start, so the art is there at the prompt's first draw.
- Measured on a scripted struggle (both fighters Goku, both fire at once, player 1 pressing Cross every 8 fields; Cross counted then, Square only since):
  with the setting player 1 pushes 93.6 radians over 78 of 159 frames and wins; without it the same input pushes
  nothing and the other fighter wins.

## Against the CPU (2026-11-03)

The scripted struggle with side 1 handed to the CPU as it starts (`BT2_START_BATTLE_STRUGGLE_CPU=1`, CPU level 2), the
player pressing Square at different rates: no input, player 0 against the CPU's 22.4 radians, the CPU wins; a press a
second, 9.6 against 23.0, the CPU wins; 4 a second, 43.2 against 24.7, the player wins; 7.5 a second, 98.4 against
17.8, the player wins (who took the hit seen in the pictures after the struggle). The CPU pushes about 5 radians a
second, a stick turned 0.8 times a second; the even rate by presses is about 2 a second. Higher CPU levels not
measured.

## Test tools made for it (tool runs only; refused in a player's session)

- Pad scripts and `BT2_PAD_RECORD` hold stick positions (`lx=HH` and so on).
- A second controller: `BT2_PAD2_SCRIPT` (a pad script for port 2) or `BT2_PAD2_LIVE=gamepad|keyboard` (the same
  gamepad input as port 1, or the gamepad in port 1 and the keyboard in port 2); recorded beside `BT2_PAD_RECORD` as
  `<file>.pad2.txt`. Port 2 then answers as a connected DualShock 2 and the socket table's second word is set at
  detection (what brings the pad library's port 2 record to its ready state).
- `BT2_START_BATTLE_PLAYER=1|2` (side 0, or both sides, played by controllers), `BT2_START_BATTLE_CPU_LEVEL` (side 1's
  CPU level), `BT2_START_BATTLE_STRUGGLE_CPU=1` (side 1 to the CPU when a struggle starts), `BT2_START_SCREEN_PLAYERS=1` (a screen's battles keep the sides the menus chose).
- The call trace prints `v0` and takes `a0=<hex>` (every call with that first argument).

## Two-player supers (2026-11-03)

The user could not fire supers in a two-player fight. Measured: a super needs fighter flag word 0 bit 1, which
0x20DBC0 sets only when the opponent is within lock-on range: the distance (0x210A20; 176 with the fighters apart)
against the fighter's range (0x20DB08: command object `+0xFAC` plus 0x210D50; 72.4 in the measured fight). The HUD
shows the same state ("Lock on!", the radar). The user expects supers from afar. Measured further: at a fight's
start neither side is locked on in one- or two-player fights (the fighters start 176 apart, the radar green); in one
player the flag is first set at flip 670, as the CPU flies in ("Lock on!"). The rule is the game's own code (the
skill check 0x23D4E0 needs the lock flag), so supers beyond lock-on range are not enabled; to be changed only on
evidence from the original (the user's play or PCSX2). With the fighters close, the Kamehameha fires in a two-player fight as in
a one-player one; holding L2 charges ki, and holding it on spends a blast stock on the aura. Not a port fault as far
as measured; not compared with PCSX2.

## Repeated presses checked (2026-12-10)

The user: struggles by buttons "do not work well" with repeated presses. `BT2_STRUGGLE_LOG=1` now prints each push
measure of a fighter a controller plays (field, flip, side, Square now and before, presses owed, push). Measured on
the scripted struggle (both sides played, or side 1 to the CPU at levels 2 and 4), Square pressed 3 fields down and
4 up (8.6 a second) or 2 and 2 (15 a second, the fastest the press latch hands on, `host/press_latch.h`): the game
reads the pad every 2 fields through the struggle (163 and 155 measures), and every press was counted (47 of 47,
77 of 77), pushing 112.8 and 186.3 radians; the same with 60 fps, Low input lag and 16x. No fault found in what the
game is given.

**The user: the push is too weak; "make it beatable, not too easy".** The CPU's own push, measured with the log
(`cpu` lines), was the same at levels 1, 3, 5 and 7: 22.5 radians over the 5.2 s struggle, 4.3 a second (0.7 stick
turns), pushing in 107 of 158 frames; the level does not change it here, and the struggle's other factors (each side's
modifiers in the user's fights) are not reproduced by the even scripted fight. A press is now worth 4.0 radians (was
2.4; 0.64 of a turn), still paid at most 1.5 a frame, the stick's largest: 6 presses a second match spinning a stick
3.8 times a second, and above about 11 a second presses add nothing. The scripted struggle against the CPU (level 2):
4 presses a second 88.0 radians against 18.7, 6 a second 129.5 against 17.0, 8.6 a second 177.5 against 15.5.
The user's next struggle: "unwinnable no matter how hard I pressed". The tool's handover had set side 1's CPU level
only in the side's record, after the fight had started from it: every struggle above was against level 0. The
fighter holds its level at +0x11C0 (the one fighter word that held 0 and 7 in starts at levels 0 and 7); the handover
now sets it there too. The CPU's push then grows with its level: 4.3 radians a second at level 0, 22.4 at 3, 34.1 at 5,
45.3 at 7, at most 0.22, 0.79, 1.17 and 1.55 a frame. At 7 it turns as far as a frame counts, so presses paid at most
the stick's 1.5 a frame could never beat it. **Now a press is worth 5.0 and a frame pays at most 2.0** (60 radians a
second from 12 presses a second): against level 7, 8.6 presses a second pushed 240 radians against 206 (the CPU's
fighter took the hit, seen in the pictures after it), 10 a second 272 against 199, 12 a second 308 against 187. 8
presses a second (40) beat level 5, about 10 (50) are needed for a clear lead over level 7. The game's own scaling
of the push (0x22FFC8): x1.1 for one move, x(0.5 x a ratio of two fighter values + 1.3) under one flag, x0.9 under
another, the same rules for both sides. Left: the user's play.

## Left

- The user's play with the setting: the feel of the press value (2.4 radians), the art.
- A struggle against the CPU in play (the scripted one is two players).
