# Progress

*Dragon Ball Z: Budokai Tenkaichi 2* (USA, SLUS-21441) as a native Windows program: the game's own code compiled to
C++, on a small layer that answers for the PS2. Not an emulator. How and why: the
[implementation plan](project/IMPLEMENTATION_PLAN.md).

**In one line:** the whole game plays and matches the original where it was compared. The work now is how it feels:
even 60 fps fights, then quicker buttons.

- **Release:** [v1.0](https://github.com/oric212/BT2-Recomp/releases/tag/v1.0), 2026-12-21 ([notes](guides/release/RELEASE_NOTES_v1.0.md)), for Windows and Linux.
- **Gate:** passed 2026-12-21 19:11 on the current build: 31 of 31 comparisons with the original, the scripted fight on its
  recorded hash `aeff76be1011da3b`.

## What works

**Compared:** against the original in PCSX2, or byte for byte with what it writes. **Played:** by the user, on several
PCs, not compared. Details: [validation record](progress/VALIDATION.md).

| Part | Checked | Notes |
| --- | --- | --- |
| Startup, controller and card checks | compared | Same state as PCSX2 at the key moments. |
| Films | compared | Both films, with sound. |
| Title and menus | compared | Main menu, Dueling menu and character selection identical; every mode played. |
| Versus battles | compared | Frame for frame as in PCSX2; all 130 fighters and 16 stages run. |
| Story mode | played | All 200 parts and 73 towns run; partly played through. |
| Sound | played | Mixed as the game's own driver mixes; judged by listening. |
| Saves | compared | Byte for byte the original's. |
| Enhancements | played | HD textures, super-sampling to 16x, widescreen, 60 fps fights, edge smoothing, fast loading, quick start. |
| Linux | compared | The scripted fight's hash equals Windows'; seen only on a software graphics driver, no sound or controllers yet ([plan](plans/linux/LINUX_PORT_PLAN.md)). |
| Online battles | played | Two PCs in different homes, joined by a code. |

All 11,139 functions of the main program and the 494 of `DBZP.BIN` are compiled to native code.

## Now

1. **Late pictures in 60 fps fights.** Much rarer, not gone: numbers below. They come no more often with glow on screen than
   without. Left: in-between pictures whose work finishes late, and one or two gaps of 26 to 36 ms in some fights.
2. **Input lag.** 69 ms from press to screen at 60 fps and 77 ms at 30 fps (measured 2026-12-09; PCSX2: 108 ms). 60 fps
   pictures are shown about 4 ms later since, for fewer late ones. Run-ahead works in fights at 30 and 60 fps (2026-12-22,
   opt-in: `BT2_RUN_AHEAD=1`): a scripted press reaches the window in 61.5 ms on average at 60 fps (v1.0, calculated: 78.8)
   and 38.1 ms at 30 fps (61.6). Presses in a game frame's first field gain about 33 ms, most in its last field nothing. Late fight
   fields: 1 of 5,106 at 60 fps, 12 at 30 fps (v1.0: 3 or 4, and none, of 6,687). Not played by the user yet ([plan](plans/ee/RUN_AHEAD_PLAN.md)).
3. **Screens without variable refresh:** 60 pictures a second on a 144 Hz screen are held 2 or 3 refreshes each. Planned.
4. **GPU load,** for weaker cards: the in-between renderer still repeats the main one's uploads and palettes.

The full order is in the [implementation plan](project/IMPLEMENTATION_PLAN.md#next).

## Recent changes

In v1.0, since v0.6:

| Date | Change |
| --- | --- |
| 2026-12-21 | Fighters' shadows with smooth, sharp edges at 2x and above, and steady at 60 fps in every picture of a dash. |
| 2026-12-21 | HD textures: the fight HUD's bars and digits are HD on Planet Namek too. |
| 2026-12-21 | Super Saiyan 2 Goku's English win lines fit the opponent again: a fault of the original disc. |
| 2026-12-21 | 60 fps: fighters' shadows move evenly and no longer jitter in a dash; the HUD's ki gauge fills without flickering. |
| 2026-12-21 | HD textures: the black border around text is wider again, and as wide on every side. |
| 2026-12-21 | 60 fps: glows brighten and fade evenly, debris flies evenly, and a super attack's flash no longer goes out for one picture. |
| 2026-12-21 | 60 fps: no more 6 seconds at 30 fps after a super attack; four fifths fewer late in-between pictures in replays. |
| 2026-12-21 | 60 fps: the destroyed Namek's lava fountains, ground and sky no longer jump. |
| 2026-12-21 | Smoke and dust without flat cuts at the ground, with finer detail. |
| 2026-12-21 | HD textures: Kaio-ken's red body as in the original; clean outlines on text. |
| 2026-12-21 | The fight HUD in widescreen at the screen's edges. |
| 2026-12-21 | Less GPU work for outlines, glow, depth of field and bloom. |
| 2026-12-15 | The longest stutter of nearly every fight is gone. |

Everything, with its measurements: [December](progress/2026-12.md), [November](progress/2026-11.md),
[October](progress/2026-10.md).

## Known problems

- **Late pictures now and then in 60 fps fights** (Now, item 1).
- **The destroyed Namek at 60 fps:** thin slivers of lava at the screen's edge may remain in fast camera moves.
- **Fighters look blurry from far away:** the game draws them small; more than 16x would help.
- **Widescreen:** a guard break's glow is a third too large.
- **Online:** "Press O to recover" sometimes does not appear; no fault found yet.
- **Seen once:** base Goku stretched for a moment as he kicked.

## Numbers

Core i9-10900K, Radeon RX 9070 XT, Release build, every enhancement on (16x, HD textures, widescreen, 60 fps, light depth
of field, edge smoothing, Low input lag). More: [performance findings](reference/PERFORMANCE_FINDINGS.md).

**60 fps fights, v0.6 against v1.0, 2026-12-21:** the first 3 of the user's 7 recorded fights, replayed in a window at the same settings,
two runs a version, alternating. The gaps are over the same 3.9 minutes in all four runs. A field is 16.7 ms.

| | v0.6 | v1.0 |
| --- | --- | --- |
| Gaps between pictures within 1 ms of a field | 98.99%, 98.81% | 99.54%, 99.41% |
| Gaps more than 2 ms off a field, a minute | 20.6, 23.2 | 6.7, 12.6 |
| Gaps longer than 1.5 fields | 6, 3 | 0, 2 |
| The longest gap | 65.8, 57.6 ms | 24.6, 25.4 ms |
| Fight at 30 pictures a second after fight 3's super attack | 6.2 s, 6.2 s | none (two gaps of 34 to 36 ms there) |
| Game fields late by over 1 ms, of about 17,500 | 18, 25 | 1, 19 |
| Pictures longer than a field on the graphics card (the slowest) | 4, 2 (25.5 ms) | 0, 0 (10.5 ms) |
| Main renderer's GPU time a fight picture, mean / p99 (flips 2,100 to 5,000) | 10.15 / 12.78 ms | 6.24 / 8.35 ms |
| An in-between picture on its thread | 10.6, 10.8 ms | 10.4, 10.3 ms |

Runs of one version differ by up to 6 uneven gaps a minute. Not compared: input lag, other PCs.

## How the port stands in for the PS2

| PS2 part | Checked | How |
| --- | --- | --- |
| EE CPU and kernel | played | Every function compiled to native code; threads, semaphores and interrupts native. |
| IOP services | compared | No IOP code runs: disc, file, pad, memory card, sound and CRI requests are answered on the PC ([plan](plans/iop/NATIVE_SERVICES_PLAN.md)). |
| GS and display | played | Drawn on the GPU by paraLLEl-GS; the outline, glow and depth of field have native passes ([plan](plans/graphics/HYBRID_RENDERING_PLAN.md)). |
| GIF, VIF, VU1 | compared | VU1 programs native; VU1 memory equals PCSX2's in fight frames, checked by the gate. |
| IPU and video | compared | Films decoded with PCSX2's arithmetic; Sofdec's picture decoding native. |
| Sound | played | ADX streams mixed as the game's CRI driver does; a native player for effects ([plan](plans/sound/SOUND_OUTPUT_PLAN.md)). |
| Input | played | Keyboard, XInput, DualSense, DualShock 4 and other HID pads. |
| Memory card | compared | A folder per card ([plan](plans/memory-card/MEMORY_CARD_PLAN.md)). |
| Disc and files | compared | Read from the user's image; the archive table and `DBZP.BIN` load byte for byte. |

**The comparison with PCSX2** (closed 2026-11-16): from the same state both run the same code and the results are compared
byte for byte. The fight's logic (300 frames and a whole battle), VU1 memory, textures, a fight's loaded data, the first menus and
every service answer up to the title demo are identical, or the difference is explained
([record](plans/validation/PCSX2_COMPARISON_PLAN.md)).

---

[Handoff](progress/ACTIVE_PASS.md) · [Validation record](progress/VALIDATION.md) · [Reference architecture](reference/REFERENCE_ARCHITECTURE.md) · [Runtime layout](guides/RUNTIME_LAYOUT.md) · [Tools](guides/TOOLS.md)
