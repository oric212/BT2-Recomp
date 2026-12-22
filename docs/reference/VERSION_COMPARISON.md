# Versions compared: dropped frames, late frames, input lag

How each release plays, from what was measured on the user's PC (Core i9-10900K, Radeon RX 9070 XT, Windows 11). There was no v0.4. "Next" is the
unreleased code of 2026-12-22. Other PCs were not measured.

## At a glance

| Version | Date | Uneven pictures in 60 fps fights, a minute | Input lag, 60 fps | Input lag, 30 fps |
| --- | --- | --- | --- | --- |
| v0.1, v0.2, v0.3 | 11-13, 11-17, 12-08 | not measured | 111 ms | 104 ms |
| v0.5 | 12-10 | worse than v0.6 (below) | 69 ms | 104 ms |
| v0.6 | 12-14 | 26, 27 | 69 ms | 77 ms |
| v1.0 | 12-21 | 7, 14 | about as v0.6 | about as v0.6 |
| **Next** | | **0.2** | **about 24 ms less than v1.0** | **31 ms less than v1.0** |

PCSX2, measured the same way as v0.1 to v0.6: 108 ms at 30 fps.

- **Two numbers** in a cell are two runs. Runs of one version differ this much, so small differences mean nothing.
- **Input lag** is from a button press to the first changed picture, with "Low input lag" on. Without it v0.1 had 133 ms.
- v0.2 and v0.3 list v0.1's lag; it was not measured again for them. Neither was it for v1.0, whose fight pictures go out by the same way as v0.6's,
  about 4 ms later for evenness.

## Dropped and late frames

The first three of the user's recorded fights at 60 fps, every setting on (16x, HD textures, widescreen), in a window. All versions are counted over the
same moments: 4.2 minutes, about 15,050 pictures.

| | v0.6 (two runs) | v1.0 (two runs) | Next (one run) |
| --- | --- | --- | --- |
| Pictures within 1 ms of their time | 98.80%, 98.69% | 99.55%, 99.39% | **99.97%** |
| Uneven: more than 2 ms off | 106, 110 | 29, 58 | **1** |
| Dropped: a gap longer than one and a half pictures | 18, 10 | 2, 5 | **1**, a camera cut |
| Longest gap (16.7 ms is even) | 66.9, 66.7 ms | 35.4, 36.0 ms | 33.1 ms, a camera cut; **18.1 ms** without it |
| Time spent at 30 fps instead of 60 | 5.7, 5.8 s | none | none |
| Game frames late by over 1 ms, in fights, of 14,932 | 17, 25 | 1, 19 | **0** |

- The seconds at 30 fps are left out of v0.6's other rows.
- **All seven fights, Next only** (10.1 minutes): 2 uneven of 36,333: a camera cut in fight 3, where v1.0 had its longest too, and a gap in fight 2 that was too short; no late
  game frame of 35,992. The longest gap between regular pictures is **18.2 ms**. v0.6 and v1.0 were never recorded on fights 4 to 7.
- Scene changes at a fight's start and end are not counted for any version.

**30 fps fights** (the first recorded fight, 3,291 pictures):

| | v1.0 | Next |
| --- | --- | --- |
| Uneven: more than 2 ms off | 55 | **4** |
| Late game frames, of 6,687 | 0 | 0 |

**v0.5** was measured against the code of the day v0.6 was released, in another fight (computer against computer, 60 fps, two runs each), so its
numbers do not compare with the tables above:

| | v0.5 | v0.6's day |
| --- | --- | --- |
| Seconds at 59 to 60 fps, of 97 or 98 | 66, 84 | 87, 89 |
| Seconds until a fight reaches 60 fps | 32, 9 | 4, 4 |
| Pictures replaced before they were seen | 1,175, 196 | 2, 0 |
| Late game frames, of about 5,900 | 16, 16 | 11, 11 |

## Input lag, measured the second way

The change after v1.0 was measured with another test, so these columns compare with each other only: from the moment the game reads the press to the
picture leaving for the screen, the mean of 11 presses a rate.

| | v1.0 (calculated) | Next | |
| --- | --- | --- | --- |
| 60 fps fights | 78.8 ms | **about 55 ms** | about 24 ms less |
| 30 fps fights | 61.6 ms | **31.0 ms** | 31 ms less |

Every one of the 22 presses gained. v1.0's side is calculated from its logged picture times and the frame that first shows the press. At 60 fps
Next was measured at 50.7 ms before each picture was held 4 ms longer for evenness; the same pictures then came 3.5 to 4.4 ms later (`lagdiff.py`).

## What was not measured

- v0.1 to v0.3: uneven, dropped and late frames.
- v1.0's input lag, directly; fights 4 to 7 on v0.6 and v1.0.
- Fullscreen: all of this was in a window.
- Next at 30 fps after its last changes, beyond fight 1's first 20 seconds. Its 60 fps numbers are one run.

## Sources

Runs in `work/perf/v06-v10/` and `work/perf/v10-runahead/` (`versions.py`, `seven.py`). The older numbers: [November](../progress/2026-11.md)
(2026-11-12) and [December](../progress/2026-12.md) (2026-12-09, 12-13, 12-14, 12-21, 12-22).
