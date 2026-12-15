# Progress

*Dragon Ball Z: Budokai Tenkaichi 2* (USA, SLUS-21441) as a native Windows program: the game's own code compiled to
C++, on a small layer that answers for the PS2. Not an emulator. How and why: the
[implementation plan](project/IMPLEMENTATION_PLAN.md).

**In one line:** the whole game plays and matches the original where it was compared. The work now is how it feels:
smooth pictures and quick buttons.

- **Release:** [v0.6](https://github.com/oric212/BT2-Recomp/releases/tag/v0.6), 2026-12-14. Work since then is on
  `master` and not released.
- **Focus** (the user, 2026-12-09): frame times, input lag and even pictures at 60 and 30 fps; then the glitches
  players reported.
- **Gate:** passed 2026-12-14 (31 of 31 comparisons with the original, the scripted fight on its recorded hash).

## What works

How each part was checked: **compared** means against the original game in PCSX2 (or byte for byte with what it
writes); **played** means by the user, on several PCs, not compared; **automated** means reached only by test runs.
The details are in the [validation record](progress/VALIDATION.md).

| Part | Checked | Notes |
| --- | --- | --- |
| Startup, controller and card checks | compared | Same state as PCSX2 at the key moments; the "no memory card" message as on the PS2. |
| Films | compared | Both films decoded with PCSX2's arithmetic, with sound. |
| Title and menus | compared | Main menu, Dueling menu, character selection identical; every mode played. |
| Versus battles | compared | Frame for frame as in PCSX2; all 130 fighters and 16 stages run. |
| Story mode | played | All 200 parts and 73 towns run; partly played through. |
| Sound | played | Mixed as the game's own driver mixes; judged by listening. |
| Saves | compared | Byte for byte the original's. |
| Enhancements | played | HD textures, super-sampling to 16x, widescreen, 60 fps fights, edge smoothing, fast loading, quick start. |
| Online battles | played | Two PCs in different homes, joined by a code. |

**Code:** all 11,139 functions of the main program and the 494 of `DBZP.BIN` are compiled to native code; the gate's
runs interpret nothing.

## Now

1. **Frame times at 60 fps.** Done this week: the widescreen HUD is placed where the game builds it instead of
   reading every graphics packet, solid fills skip per-pixel work, and the window no longer holds pictures through a
   fight's intro; the dips to 55 to 58 pictures a second early in a fight are gone; a camera cut now repeats its
   picture at the in-between moment, so the screen keeps 60 a second. In heavy moments the in-between pictures pause
   at the first sign of falling behind instead of after three late frames. Redrawing only what moves was measured and
   dropped (the camera moves the whole scene every frame). A late in-between picture no longer delays the frame's
   picture after it, and a fighter drawn a second time (an afterimage) no longer makes its in-between picture late:
   gaps more than 2 ms late 38 to 23 in a fight (Numbers, below). Next: the in-between renderer's submit stalls.
2. **Input lag.** 69 ms from press to screen at 60 fps, 77 ms at 30 fps with Low input lag, on by default (PCSX2:
   108 ms). Next: run-ahead, which shows each fight frame one game frame sooner (about 33 ms less); planned and
   measured (a save costs about 1 MiB of copying a frame), not built.
3. **Screens without variable refresh:** 60 pictures a second on a 144 Hz screen are held 2 or 3 refreshes each;
   planned, not built.
4. **120 fps:** tried as an experimental setting and removed (2026-12-14, never released): effects and the HUD moved
   out of step with the blended bodies, and heavy fights strained the GPU. Fights offer 30 or 60
   ([60 fps plan](plans/graphics/HIGH_FRAME_RATE_PLAN.md), "120 fps").

The full order is in the [implementation plan](project/IMPLEMENTATION_PLAN.md#next).

## Recent changes

| Date | Change |
| --- | --- |
| 2026-12-14 | 60 fps fights: lining up two frames' graphics lists takes 1.6 to 4 ms instead of 14 to 20 when a fighter is drawn a second time (an afterimage), with the same result, so those in-between pictures are no longer late. |
| 2026-12-14 | 60 fps fights: an in-between picture that comes late no longer delays the frame's picture after it, and the in-between pictures' threads no longer give way to other programs when the game has its own core: fewer and shorter hitches. |
| 2026-12-14 | The frame rate display holds its number (one second averaged, a new number every quarter second; it changes only when the rate really moves), and its black box is solid (seen by the user). Settings as five tabs. |
| 2026-12-14 | Release v0.6. |
| 2026-12-14 | 120 fps fights, experimental: three pictures between the fight's frames, at most 4x super-sampling while on. |
| 2026-12-14 | Camera cuts in 60 fps fights repeat their picture at the in-between moment (as the BT3 port does) instead of leaving a two-field gap. In-between pictures pause at the first sign of falling behind (one long wait, or two slow pictures in a row) instead of after three late frames. The in-between thread copies only the parts of a frame's graphics list it changes instead of the whole 2.4 MB. |
| 2026-12-14 | Each GS thread about 2% less busy (two effect passes no longer read settings on every pass). Redrawing only what moves in in-between pictures measured and dropped. |
| 2026-12-14 | Camera cuts in super attacks hold one frame, not two to four. |
| 2026-12-14 | No more dips to 55 to 58 pictures a second early in fights: frames with a small image upload after their graphics list now get their in-between picture. |
| 2026-12-14 | 60 fps from a fight's start (v0.5 began fights at 15 to 30 pictures a second for up to half a minute); graphics work 10.4 to 8.2 ms a frame; the health bar no longer warps on hits; the radar no longer flashes blue as a fight starts. |
| 2026-12-13 | Early fight frames at 30 fps with Low input lag (77 ms instead of 104); the fight HUD at 4:3 in widescreen; 60 fps only in fights; a sharper radar. |
| 2026-12-10 | Effects at full detail; Alt+F4 closes at once; beam struggles winnable against the strongest CPU. |
| 2026-12-10 | Release v0.5. Pictures no longer wait for the screen's refresh (17 ms to the screen instead of 34, nothing dropped). |
| 2026-12-09 | Buttons answer sooner at 60 fps (69 ms instead of 111); the ink outline per sample; no lost presses; HD detail kept in fights. |

Everything else: [December](progress/2026-12.md), [November](progress/2026-11.md), [October](progress/2026-10.md).

## Known problems

Reported by players and not fixed:

- **Fighters look blurry from far away.** The game draws them with the same model and textures as near, without
  mip levels: they are only small. More samples than 16x would help (the user's decision).
- **The destroyed Namek** stage flickers at 60 fps.
- **Super attacks** hitched at 60 fps: in the user's fight of 2026-12-14 at the game's camera cuts, each held 50 to
  75 ms instead of one frame. Fixed the same day (cuts found from the camera first); waiting for the user's next
  super-attack fight.
- **Widescreen:** a guard break's glow is drawn a third too large.
- **Online:** "Press O to recover" sometimes does not appear; no fault found in the port yet.
- **Seen once:** base Goku stretched for a moment as he kicked.

Fixed and waiting for the user's look: the health bar on hits, the radar as a fight starts, the fight intro at 60 fps,
Burter's lines, Frieza's red dome and Turles' face with HD textures, mashing in beam struggles. Not yet tried by a
player: the DualShock 4 and 8BitDo pads, a second controller, online with the release download.

## Numbers

One PC (Core i9-10900K, Radeon RX 9070 XT, 4K 144 Hz FreeSync), Release build, a CPU fight with every enhancement on
(16x, HD textures, widescreen, 60 fps, light depth of field, edge smoothing, Low input lag), windowed, measured
2026-12-14 unless dated. More: [performance findings](reference/PERFORMANCE_FINDINGS.md).

| What | Now | v0.5 |
| --- | --- | --- |
| Game speed | 29.97 frames a second, the PS2's own | the same |
| Seconds of the fight at a full 60 pictures | 87 and 89 of 97 (two runs) | 66 of 98, 84 of 97 |
| Seconds until 60 pictures a second | 4 | 32 and 9 |
| Pictures lost (replaced before shown) | 2 and 0 | 1,175 and 196 |
| Graphics work on the game's GS thread | 8.2 ms a frame | 10.4 ms |
| One in-between picture (60 fps) | 10.8 ms | 12.7 ms |
| Press to screen (PCSX2: 108 ms) | 69 ms at 60 fps, 77 ms at 30 fps | 69 ms, 104 ms |
| Graphics card (2026-12-09) | about 10 ms a frame at these settings, 6 ms with none | |
| Memory (2026-12-09) | 0.7 to 0.85 GB RAM, 0.8 to 1.2 GB video memory | |

Method and the full table: [60 fps plan](plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Compared with v0.5".

### How even 60 fps is (2026-12-14)

The same CPU fight and settings, with variable refresh, 3,000 flips (97.5 s of fight, 5,846 pictures), each gap
between two presents measured (`BT2_LATENCY_LOG`); a field is 16.68 ms. Three runs, each with the change before it:

| What | Before | The frame's picture kept on time, threads at normal priority | Then the faster pairing |
| --- | --- | --- | --- |
| Gaps within 1 ms of a field | 98.6% | 98.9% | 98.9% |
| Gaps within 2 ms of a field | 99.2% | 99.3% | 99.4% |
| In-between picture more than 2 ms late (gap before it) | 38 | 27 | 23 |
| Frame's picture more than 2 ms off (gap before it) | 9 | 11 | 13 |
| The longest gap | 29.9 ms | 26.0 ms | 26.1 ms |
| Gaps longer than 1.5 fields / shorter than half a field | 7 / 3 | 2 / 0 | 2 / 0 |
| In-between pictures shown / not ready in time | 2,908 / 15 | 2,908 / 15 | 2,908 / 15 |
| Fight fields late by over 1 ms (the game) | 7 | 9 | 11 |
| In-between pictures drawn over 3 ms past their usual moment | not logged | 13 and 19 (two runs) | 8 |
| Pairing a frame's lists over 3 ms (the slowest) | not logged | 21 (19.1 ms) | 5 (14.1 ms) |

The frame's picture "off" rises by design: after a late in-between picture it keeps its own moment, so the short gap
falls before it instead of after it. The game's late fields (7 to 11 of about 5,850) are within the variation
between runs. What is left: one pairing case still slow (a frame that is not one list inside the other), the
in-between renderer's submit waiting 14 to 20 ms twice a fight, and a few pictures 4 to 7 ms late. Measured in a
window; the user's fullscreen play is not measured. Details: [60 fps plan](plans/graphics/HIGH_FRAME_RATE_PLAN.md),
"Late in-between pictures".

**The user's own play, measured (2026-12-14, 19:39).** Fullscreen at their settings, 5.4 minutes of fights of their
choice, with the code above. Gaps between fight pictures only (in-between, the frame's own, cut repeats):

| What | CPU fight before | CPU fight now | The user's fights now |
| --- | --- | --- | --- |
| Fight time measured | 1.6 min | 1.6 min | 5.4 min |
| Gaps within 1 ms of a field | 98.6% | 98.9% | 98.9% |
| Gaps more than 2 ms off | 30 a minute | 22 a minute | 15 a minute |
| Gaps longer than 1.5 fields | 7 | 2 | 7 |
| The longest gap | 29.9 ms | 26.1 ms | 49.8 ms (the frame's picture twice; not yet looked at) |
| In-between pictures over 3 ms past their moment | not logged | 8 of 2,908 | 21 of 9,685 (0.2%) |
| Pairings over 3 ms (the slowest) | not logged | 5 (14.1 ms) | 13 (7.6 ms), 2 of them late pictures |
| Camera cuts (no in-between picture) | 15 | 15 | 85 |
| Fight fields late by over 1 ms (the game) | 7 | 11 | 14 of 19,345 |

No measurement of the user's fights exists from before the changes, so the change in their play is not known. Most of
the late pictures in their fights follow fields the game itself finished late (flips 2,594 and 2,595, 6,213, 6,279,
6,347 and 6,348, 9,773); one was the in-between renderer's submit waiting 24.8 ms. Their 85 camera cuts each show a
30 fps step by design, as the original.

### The 60 fps benchmark: the user's recorded fights (2026-12-15)

The user played 7 fights (fullscreen, their settings, 11.5 minutes in all, 10.0 of them fighting) with their input
recorded (`BT2_PAD_RECORD`) and every flip and present logged (`BT2_LATENCY_LOG`):
`work/perf/bench60-20261215-115121/` (local, not committed). The user: still stutters, but fewer than before. This
session is the benchmark for input delay and frame times at 60 fps.

| What (fights only, `latency_report.py --fights`) | The user's 7 fights, 2026-12-15 |
| --- | --- |
| Gaps within 1 ms of a field | 99.07% (98.72 to 99.28% per fight) |
| Gaps more than 2 ms off | 13.0 a minute (10.0 to 20.3 per fight) |
| Gaps longer than 1.5 fields | 24: 2 or 3 in each fight's first 1 to 3 s (25 to 34 ms), and 8 in fight 4's first 0.3 s (33 ms each, 30 pictures a second) |
| The longest gap | 33.5 ms |
| Usual hitch | an in-between picture 2 to 5 ms late (gap 19 to 22 ms, then 11 to 14 ms) |
| In-between pictures shown / not ready in time | 17,824 / 168 |
| Fight fields late by over 1 ms (the game) | 34 of 35,980; the worst 8.0 ms, all of the 10 worst 1 to 3 s into a fight |
| Flip to the display's refresh (whole session) | median -12.7 ms, p90 -5.3 ms (early pictures with Low input lag), max 94.0 ms |

**The replay is exact:** the recording, replayed headless at the same settings from a copy of the same memory card
(`replay.py` in that folder, about 5 minutes, no window and no sound), gives the same quick start fields (586, 1,325)
and the same game output as the live session: 1,405,047 fight HUD pieces, 5,496,516 texture uploads of 8,400,760,544
pixels, 52,086,437 palette loads, the same native passes. Timing-dependent numbers (pairings, camera cuts 164 against
163) differ, as headless runs are not paced. The rhythm on the display needs the window, so a cadence rerun is a
windowed replay.

## How the port stands in for the PS2

| PS2 part | Checked | How |
| --- | --- | --- |
| EE CPU and kernel | played | Every function compiled to native code; rounding and register sizes checked against PCSX2; threads, semaphores and interrupts native. |
| IOP services | compared | No IOP code runs: disc, file, pad, memory card, sound and CRI requests are answered on the PC, identical to PCSX2's answers up to the title demo ([plan](plans/iop/NATIVE_SERVICES_PLAN.md)). |
| GS and display | played | Drawn on the GPU by paraLLEl-GS on threads of its own; the outline, glow and depth of field have native passes. |
| GIF, VIF, VU1 | compared | VU1 programs native; VU1 memory equals PCSX2's in fight frames, checked by the gate. |
| IPU and video | compared | Films decoded with PCSX2's arithmetic; Sofdec's picture decoding native. |
| Sound | played | ADX streams mixed as the game's CRI driver does; a native player for effects; 48 kHz stereo ([plan](plans/sound/SOUND_OUTPUT_PLAN.md)). |
| Input | played | Keyboard, XInput, and DualSense, DualShock 4 and other HID pads; every button changeable. |
| Memory card | compared | A folder per card; saves byte for byte the original's ([plan](plans/memory-card/MEMORY_CARD_PLAN.md)). |
| Disc and files | compared | Read from the user's image; the archive table and `DBZP.BIN` load byte for byte. |

## The comparison with PCSX2

PCSX2 runs the original and pauses at a chosen moment; the port loads that exact state, runs the same code, and the
results are compared byte for byte. Closed 2026-11-16: the fight's logic (300 frames and a whole battle), VU1 memory,
textures, the data loaded for a fight, the first menus and every service answer up to the title demo are identical or
the difference is explained. It found eight faults, all fixed. Record: [comparison plan](plans/validation/PCSX2_COMPARISON_PLAN.md).

---

[Handoff](progress/ACTIVE_PASS.md) · [Validation record](progress/VALIDATION.md) · [Reference architecture](reference/REFERENCE_ARCHITECTURE.md) · [Runtime layout](guides/RUNTIME_LAYOUT.md) · [Tools](guides/TOOLS.md)
