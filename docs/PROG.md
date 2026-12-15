# Progress

*Dragon Ball Z: Budokai Tenkaichi 2* (USA, SLUS-21441) as a native Windows program: the game's own code compiled to
C++, on a small layer that answers for the PS2. Not an emulator. How and why: the
[implementation plan](project/IMPLEMENTATION_PLAN.md).

**In one line:** the whole game plays and matches the original where it was compared. The work now is how it feels:
fights without stutters at 60 fps, then quicker buttons.

- **Release:** [v0.6](https://github.com/oric212/BT2-Recomp/releases/tag/v0.6), 2026-12-14. Work since then is on
  `master` and not released.
- **Focus** (the user, 2026-12-09): frame times, input lag and even pictures at 60 and 30 fps; then the glitches
  players reported.
- **Gate:** passed 2026-12-15 17:22 on the committed code (31 of 31 comparisons with the original, the scripted fight
  on its recorded hash `aeff76be1011da3b`).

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

1. **Stutters in 60 fps fights** (the user, 2026-12-15: "still stutters, but fewer than before"). Measured on the
   user's 7 recorded fights (Numbers, below). Three kinds are left:
   - **Fight starts:** 2 or 3 gaps of 25 to 34 ms 1 to 3 s into every fight. Fixed 2026-12-15, not yet played by
     the user: the game copies the shown picture back from the GS (2 to 4 times a fight, for a fade it draws a frame
     later), and answering that copy waited for all the graphics work queued before it. The copy is now answered when
     the game first uses it; exact (memory of 10,657 fields and all copied bytes equal). On the benchmark's replay, of
     the 19 copies' moments 4 have a gap over 20 ms instead of 15 (live 14).
   - **Fight 4's first 0.3 s** at 30 pictures a second: its in-between pictures were not ready.
   - **Mid-fight:** an in-between picture 2 to 5 ms late, about 13 a minute. GPU memory grown mid-fight was one
     cause (fixed 2026-12-15, not yet played); left are heavy frames' in-between work and GPU work finishing late.
2. **Input lag.** 69 ms from press to screen at 60 fps, 77 ms at 30 fps with Low input lag, on by default (PCSX2:
   108 ms). Next: run-ahead, one game frame (about 33 ms) less; planned and measured, not built.
3. **Screens without variable refresh:** 60 pictures a second on a 144 Hz screen are held 2 or 3 refreshes each;
   planned, not built.

The full order is in the [implementation plan](project/IMPLEMENTATION_PLAN.md#next).

## Recent changes

| Date | Change |
| --- | --- |
| 2026-12-15 | 60 fps fights: the GPU memory a fight needs is made at the load before it and given back after it, so the renderers no longer stop 2 to 6 ms to grow mid-fight (fight 1's first 40 s: 17 and 22 gaps more than 2 ms off instead of 28 and 30). |
| 2026-12-15 | Fight starts: the game's copies of the picture back from the GS no longer wait for the graphics card (most of the 2 or 3 gaps of 25 to 34 ms a fight). Fast loading no longer runs fields with sound free when the volume is 0 (silent replays now time like live play). |
| 2026-12-15 | The user's 7 recorded fights became the 60 fps benchmark, replayable exactly (`bt2-game` passes `BT2_PAD_RECORD` on). |
| 2026-12-14 | 60 fps fights: an afterimage no longer makes its in-between picture late (pairing 1.6 to 4 ms instead of 14 to 20); a late in-between picture no longer delays the frame's picture after it. |
| 2026-12-14 | 120 fps tried and removed (never released): effects and the HUD moved out of step. Fights offer 30 or 60. |
| 2026-12-14 | The frame rate display holds its number; settings as five tabs. |
| 2026-12-14 | Release v0.6. |
| 2026-12-14 | Camera cuts repeat their picture at the in-between moment; in-between pictures pause at the first sign of falling behind; cuts in super attacks hold one frame, not two to four. |
| 2026-12-14 | 60 fps from a fight's start (v0.5: 15 to 30 pictures a second for up to half a minute); graphics work 10.4 to 8.2 ms a frame; no dips to 55 to 58 early in fights. |
| 2026-12-13 | Early fight frames at 30 fps with Low input lag (77 ms instead of 104); the fight HUD at 4:3 in widescreen. |
| 2026-12-10 | Release v0.5. Pictures no longer wait for the screen's refresh (17 ms to the screen instead of 34). |

Everything else: [December](progress/2026-12.md), [November](progress/2026-11.md), [October](progress/2026-10.md).

## Known problems

Reported by players and not fixed:

- **Stutters at fights' starts and now and then mid-fight** at 60 fps (Now, item 1).
- **Fighters look blurry from far away.** The game draws them with the same model and textures as near, without
  mip levels: they are only small. More samples than 16x would help (the user's decision).
- **The destroyed Namek** stage flickers at 60 fps.
- **Widescreen:** a guard break's glow is drawn a third too large.
- **Online:** "Press O to recover" sometimes does not appear; no fault found in the port yet.
- **Seen once:** base Goku stretched for a moment as he kicked.

Fixed and waiting for the user's look: camera cuts in super attacks, the health bar on hits, the radar as a fight
starts, Burter's lines, Frieza's red dome and Turles' face with HD textures. Not yet tried by a player: the DualShock 4
and 8BitDo pads, a second controller, online with the release download.

## Numbers

One PC (Core i9-10900K, Radeon RX 9070 XT, 4K 144 Hz FreeSync), Release build, every enhancement on (16x, HD
textures, widescreen, 60 fps, light depth of field, edge smoothing, Low input lag). More:
[performance findings](reference/PERFORMANCE_FINDINGS.md).

### The 60 fps benchmark: the user's recorded fights (2026-12-15)

The user played 7 fights fullscreen at their settings (11.5 minutes, 10.0 of them fighting) with their input recorded
and every flip and present logged: `work/perf/bench60-20261215-115121/` (local, not committed).

| What (fights only, `latency_report.py --fights`) | The user's 7 fights |
| --- | --- |
| Gaps within 1 ms of a field | 99.07% (98.72 to 99.28% per fight) |
| Gaps more than 2 ms off | 13.0 a minute (10.0 to 20.3 per fight) |
| Gaps longer than 1.5 fields | 24: 2 or 3 in each fight's first 1 to 3 s (25 to 34 ms), 8 in fight 4's first 0.3 s |
| The longest gap | 33.5 ms |
| Usual hitch | an in-between picture 2 to 5 ms late |
| In-between pictures shown / not ready in time | 17,824 / 168 |
| Fight fields late by over 1 ms (the game) | 34 of 35,980; the worst 8.0 ms, the 10 worst all 1 to 3 s into a fight |
| Graphics card over a field for a picture | 23 of 40,569 pictures, the slowest 33.0 ms |

**Replays:** headless, the replay gives the same game output as the live session (HUD pieces, texture uploads,
palette loads, native passes all equal). A silent windowed replay (`BT2_MASTER_VOLUME=0`) times like the live session
since 2026-12-15 (fast loading had run the fight starts free at a volume of 0). Windowed replays of 2026-12-15, all
fights:

| | Live | Replay, copies answered at once | Replay, copies answered later (kept) |
| --- | --- | --- | --- |
| Gaps within 1 ms of a field | 99.05% | 99.09% | 99.14% |
| Gaps more than 2 ms off | 13.5 a minute | 16.3 | 14.1 |
| Gaps longer than 1.5 fields | 24 | 14 | 16 (11 in fight 4's first 0.3 s) |
| Copies' moments with a gap over 20 ms | 14 of 19 | 15 | 4 |

Fight 4's start varies between runs (live 11, at once 3, later 11): not the copies (item 3 of the plan).

### Even 60 fps on the CPU fight (2026-12-14)

The scripted CPU fight, windowed, 3,000 flips: gaps within 1 ms of a field 98.6% to 98.9% over the 2026-12-14 changes,
in-between pictures more than 2 ms late 38 to 23, the longest gap 29.9 to 26.1 ms. Details:
[60 fps plan](plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Late in-between pictures".

### Against v0.5 (2026-12-14, the CPU fight, windowed)

| What | Now | v0.5 |
| --- | --- | --- |
| Game speed | 29.97 frames a second, the PS2's own | the same |
| Seconds of the fight at a full 60 pictures | 87 and 89 of 97 (two runs) | 66 of 98, 84 of 97 |
| Seconds until 60 pictures a second | 4 | 32 and 9 |
| Graphics work on the game's GS thread | 8.2 ms a frame | 10.4 ms |
| One in-between picture (60 fps) | 10.8 ms | 12.7 ms |
| Press to screen (PCSX2: 108 ms) | 69 ms at 60 fps, 77 ms at 30 fps | 69 ms, 104 ms |
| Memory (2026-12-09) | 0.7 to 0.85 GB RAM, 0.8 to 1.2 GB video memory | |

Method: [60 fps plan](plans/graphics/HIGH_FRAME_RATE_PLAN.md), "Compared with v0.5".

## How the port stands in for the PS2

| PS2 part | Checked | How |
| --- | --- | --- |
| EE CPU and kernel | played | Every function compiled to native code; rounding and register sizes checked against PCSX2; threads, semaphores and interrupts native. |
| IOP services | compared | No IOP code runs: disc, file, pad, memory card, sound and CRI requests are answered on the PC, identical to PCSX2's answers up to the title demo ([plan](plans/iop/NATIVE_SERVICES_PLAN.md)). |
| GS and display | played | Drawn on the GPU by paraLLEl-GS on threads of its own; the outline, glow and depth of field have native passes; the game's copies back from the GS answered exactly ([plan](plans/graphics/GS_READBACK_PLAN.md)). |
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
