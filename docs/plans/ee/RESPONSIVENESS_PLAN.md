# Responsiveness and loading

Opened 2026-10-27 at the user's request: the game should feel more responsive and load a bit faster; more native code where it improves either. Builds on the [performance plan](PERFORMANCE_PLAN.md), whose rate targets are met (30 flips per second in fights, 60 in menus).

## Requirements

- **Nothing the game computes changes.** Every step keeps the game's state per field identical (the gate's battle hash and comparisons): only when a picture reaches the screen, and how long the waits take on the wall clock, may change.
- **Even pictures:** a cut in latency must not make the pictures uneven (judder) at the display's rate.
- **Choices that change the look are the user's** (tearing, loading screens flashing by): such a step comes as a setting, with its measurement, and the user decides its default.

## What was measured (2026-10-27)

Release, headless, the gate's path (films, title, menus, character and map select, a 1P-vs-COM fight; 6,534 fields), with `BT2_FIELD_LOG` (one line per field: its time, flips, disc and file requests, load-wait idle points, the audio's peak).

- **The work is small:** a field takes 0.9 ms of the game's thread (median), 10.7 ms at the 99th percentile, against 16.7 ms. Only 4 fields went over a field period: 70 ms entering the fight (field 5,063), 60 ms after a menu confirm (1,702), 37 ms at a menu change (1,038), 21 ms at boot (118). These are the hitches at screen changes ([performance plan](PERFORMANCE_PLAN.md) item 6).
- **Loading is the game's pacing:** disc reads complete when asked; the stretches with disc or file activity add up to about 10 s of the 109, mostly fades and loading screens timed in fields as on the console. The boot's black wait is 2.1 s (silent, 3 pictures), the fight's load about 1.6 s (mostly silent).
- **Presentation** (from the code, not yet measured): the game flips early in a field; the port then waits for the field's deadline (`FramePacer::wait`) and presents; Windows shows the picture at the display's next refresh after that, in a window through the compositor. On the console the flipped picture is scanned out from that VBlank. With 60 fps a fight's picture is shown a field later (the in-between picture needs the next frame).

**Step 1 measured (2026-10-27, `BT2_LATENCY_LOG`, `tools/perf/latency_report.py`; the gate's path at 1x, Release):**

| From the game's flip | Window (5,099 flips) | Fullscreen (2,499 flips) |
| --- | --- | --- |
| Pacer hold to the handover (the game's own field, as on the console) | 15.4 ms median | 15.3 ms |
| Handover to present (the presenter's thread) | 0.6 ms (p90 1.6) | 0.6 ms (p90 2.2) |
| Present to the refresh that showed it (DXGI frame statistics) | 11.4 ms (p90 13.9) | 4.3 ms (p90 7.1) |
| Whole | 27.2 ms | 20.1 ms |

The pad is read at a field's deadline and the flipped picture is handed over at the next deadline, one field as on the console, so the port adds the last two rows: about 12 ms in a window (the desktop compositor) and about 5 ms in fullscreen (Windows flips it directly). Step 2's options are worth about 3 to 4 ms more; fullscreen is the setting that cuts latency.

**The hitches (step 3) are loading work:** each of the three slow fields makes 75,000 to 130,000 guest calls (a field's median is 3,200), main polling a worker with GetThreadId, ReferThreadStatus and ChangeThreadPriority (the wrappers at `0x32EB50`, `0x32EB60`, `0x32EAF0`, about 4,000 to 6,500 times each) while the worker loads the next screen (`0x31A6C8`, `0x31A338`); logical time does not advance meanwhile, so the load lands in one field. Spreading it over fields would change the game's timing; making the code faster does not. In a profile of the whole path about a third of the game thread is the runtime's own overhead per call (dispatch, function bookkeeping, overlay checks: about 17%) and per memory access (about 17%).

## Steps

1. **Measure the latency the port adds.** For each picture: when the game flipped it, when it was handed to the swapchain, and when the display showed it (DXGI's frame statistics: the refresh at which each present appeared). Report the distribution of flip-to-display in a window and in fullscreen, with and without 60 fps. The input side needs no measurement: the pad is read at the field's deadline, where the console samples it.
2. **Cut presentation latency.** In order of expected gain, each measured with step 1 and its pictures checked for evenness:
   a. **Present when the picture is ready, timed to the display:** the pacer's deadline waits for the display's refresh instead of a clock of its own, so a picture is not held for a deadline and then for a refresh (up to a refresh saved, about 8 ms on average).
   b. **Fullscreen without the compositor** (independent flip): check that fullscreen gets it and that the window's size and the swapchain's do not block it.
   c. **A "low latency / variable refresh" setting:** present at once with tearing allowed; on a variable-refresh display the picture appears when presented, without tearing. The user's choice.
   d. **60 fps:** the field of delay stays (the in-between picture needs the next frame); measure and report it.
3. **Remove the hitches at screen changes.** Profile the four slow fields (`BT2_SAMPLE_PROFILE` from the field before), find whether the work is the game's (a decompression, a copy), a service's or the renderer's (uploads, pipeline creation), and move it off the game's thread or spread it over fields. Target: no field of the path over a field period.
4. **Faster loading (the user's choice of default).** Automatic fast forward through loading stretches: fields where a disc or file request is pending or the game waits in a load idle point, its audio is silent and no input is held, run without waiting for their deadlines (the existing fast forward, which keeps the game's state per field). Saves the boot's 2 s and most of each load's silent part; the loading screens' animations pass faster.
5. **Native code where it pays:** only where step 3's profiles show recompiled game code doing the work of a hitch (for example a decompression or a large copy as a native function).
6. **Each picture shown when the game has drawn it ("Low input lag"; done 2026-11-11, below).** The game draws the next picture right after a flip and displays it at the following flip; it goes out when drawn instead, and the field's deadline is waited for at its end (the BT3 decompilation port's "Low input lag" moves its waits the same way).
7. **A frame's lists drawn when the game has built them (built 2026-12-09 at 30 fps, opt-in; below).** The game builds a frame's display lists in one game frame and kicks them to the GS after the next flip; the picture could be drawn from the finished lists a frame sooner (about 30 ms), as the in-between renderer already replays lists. First check that a list never changes between its last write and its kick.
8. **Run-ahead ([its plan](RUN_AHEAD_PLAN.md), started 2026-12-14).** Save states of the whole game (guest memory, every guest thread's stack, every native service) at a frame boundary, the next frame run with the current input and its picture shown, then the state put back: a game frame (33 ms) less per frame run ahead, the game's own start-up frames included. The BT3 recompilation's rollback (guest threads on stacks of its own, saved with the memory and the kernel records) and the BT3 decompilation port's write-tracked save (0.08 ms) show the way; online rollback would use the same saves.

## Results

**Steps 3 and 5, first part (2026-10-27): the game's code faster.** Measured on the headless Release path (4,400 flips, 5,137 fields) with `BT2_FIELD_LOG`; every change keeps the guest calls per field and the guest memories of every field (`BT2_STATE_HASH`) identical.

| | Before | Dispatch cache | + native memcpy | + inline RAM accesses |
| --- | --- | --- | --- | --- |
| The path's time on the game's thread | 6.03 s | 5.80 s | 5.66 s | 4.41 s (−27%) |
| A field's median | 914 µs | 869 µs | 854 µs | 693 µs |
| Hitch entering the fight | 69.5 ms | 70.7 ms | 58.7 ms | 49.8 ms |
| Hitch after a menu confirm | 59.8 ms | 59.6 ms | 51.2 ms | 43.0 ms |
| Hitch at a menu change | 35.2 ms | 35.3 ms | 30.3 ms | 26.0 ms |

- **Dispatch cache** (`ps2_runtime_dispatch.cpp`): a direct-mapped table in front of the function maps; the overlay and kernel binding checks only for addresses they cover.
- **Native memcpy** (`ee/native_functions.cpp`): the C library's memcpy copied bytes one at a time when either address was not 16-byte aligned, each through the runtime's checked accessors. The host version copies the same chunks in the same order, leaves the same registers (all 128 bits) and takes the same checkpoints (`EeRuntime::takeCheckpoints`); it runs the generated code for addresses outside main RAM and where its checkpoints would stop the run or deliver main's busy-field VBlank. Installed only when the code at its address hashes as expected. A unit test runs it against an instruction-by-instruction model of the guest function.
- **Inline RAM accesses** (`ps2_runtime_macros.h`): generated code reads and writes aligned main RAM directly; every other address and every unaligned access goes through the checked accessors as before (halfword stores always, which a startup check counts).

Left in the hitches (a profile at 20,000 samples a second): the IPU's picture decoding about 22%, the loop guard (`eeCheckpointDue`, one call per loop iteration) about 6%, the game's start-code scan (`0x2DCFE8`, byte by byte) about 5%.

**Step 2, pictures ahead of their deadline (2026-10-27):** a picture was ready about 1 ms into its field and then held to the field's deadline (15 ms); the game read its input at the field's start, so that hold was delay the console does not have in it. Now the picture goes out at the same moment in every field, when 99% of the last 120 pictures were ready plus 1 ms (`FramePacer::waitToShow`), and the deadline is waited for after it: the game's pace, input and state are unchanged. With 60 fps outside fights the in-between pictures go out at the deadlines, so pictures keep the deadline there; fights with 60 fps below. `BT2_PICTURE_AT_DEADLINE=1` keeps the deadline everywhere.

| From the game's flip to the refresh that shows it (the gate's path, 1x) | Window | Fullscreen |
| --- | --- | --- |
| At the deadline | 27.2 ms median (p90 30.4) | 20.1 ms (p90 23.4) |
| Ahead of it | 17.0 ms (p90 23.4) | 10.3 ms (p90 18.7) |

Evenness, from the presents' times (5,097 intervals in a window): the median distance from a whole number of fields 0.19 ms (0.26 at the deadline); 24 intervals off by more than 4 ms (4 at the deadline), late pictures at screen changes. The rates per 120 flips are the same (60 in menus, 30 in the fight). A unit test checks the pacer (`frame_pacer_tests.cpp`).

**Step 2, with 60 fps (2026-10-27):** a fight frame's commands come a frame ahead, so its in-between picture is usually drawn before the flip. At the flip the game's thread (which waits for the field's deadline anyway) waits for the in-between picture, shows it when such pictures are usually ready, and hands the flip's own picture to the presenter scheduled exactly a field later (`WindowPresenter::presentAt`; the presenter keeps two pictures and waits for a scheduled one on its thread). Measured in a window at 1x on the gate's path with 60 fps, the fight's flips: flip to screen 44.8 to 35.3 ms median (p90 49.3 to 42.3); the same pictures shown (1,125 in-between of 1,221 drawn); presents off a whole field by more than 4 ms 57 to 25. The field the in-between picture needs before the flip's own stays.

**Step 2, a field less with 60 fps: tried and left (2026-10-27).** The delayed fights cost a field: the flip's picture waits behind its in-between picture. Without the delay (`BT2_SIXTY_FPS_DELAY=0`, the flip's picture ahead in its own field, the in-between picture handed over at the field's end and scheduled a field after it) a fight at every enhancement (16x, HD, widescreen, 4x scanout) went from 50.1 to 21.0 ms flip to screen in fullscreen, with the same pictures shown, but the cadence broke: 91.6% of pictures a field apart instead of 98.5%, nearly all an in-between picture handed over after it was due. Its scanout needs the flip's display registers, so it is done only after the flip, 12 to 16 ms into the field at 1x and at 16x (the delayed path's hand-over waits for it: 29 and 33 ms from the flip). A choice per fight (undelayed while in-between pictures could be handed over in time) chose delayed in every run, at 1x too, so it was not kept. What would gain the field: an in-between picture finished early in the flip's field, for example its scanout prepared before the flip.

**Step 2, a field less with 60 fps: done 2026-11-02.** With the in-between pictures cheaper (the [native fight rendering plan](../graphics/NATIVE_FIGHT_RENDERING_PLAN.md) step 2's load work: 13.5 ms a picture in fullscreen at every enhancement, was 18 to 19), the undelayed path showed the same pictures as the delayed one (4,692 and 4,693 of 4,782) at 26.5 against 49.2 ms flip to screen, and nearly the same evenness (83.7% and 85.0% of the fight's presents a field apart by a stricter measure than October's). Undelayed is the default; `BT2_SIXTY_FPS_DELAY=1` restores the delayed fights.

**Step 2, 60 fps fights' pictures ahead of their deadlines (2026-11-02, later).** Undelayed 60 fps fights still showed both pictures at their deadlines. Now the flip's picture and, a field later, the in-between picture go out at the same moment in their fields (`FramePacer::waitToShow`, which learns from both kinds; an in-between picture not ready yet still has until the deadline). Fullscreen, the story fight at the user's settings (16x, HD, widescreen, Light depth of field, 60 fps), 5,000 flips, two runs each: flip to screen 27.3 and 26.5 ms median before, 24.5 and 24.6 after (p90 38.4 to 31.9 and 37.7); 4,690 and 4,692 of 4,782 in-between pictures shown (4,692 before); presents a field apart 84.3% before, 93.7% and 82.3% after (run-to-run variation, not a change). In-between pictures 11.0 to 12.4 ms each in fullscreen (13.5 that morning). What is left: the flip's picture is still handed over about 15.6 ms after the flip (median), as the usual moment pictures are ready (99% of the last 120) lies near the field's end in a fight. **Why** (measured the same day, fullscreen): the game flips 0.9 ms into its field and the flip's picture is ready 0.1 ms later, but the in-between picture is handed over at the end of the game's work in the next field (8.7 ms in, median; fights do a frame's work there), and both kinds share the usual moment. **Tried and left out:** handing the in-between picture over at its field's start instead (waiting for it up to half the field): it is often not finished then (it is drawn in 11 to 12 ms from the flip, so it completes around the field boundary), so 4,604 instead of 4,692 were shown and flip to screen did not improve (25.2 ms). What would gain the rest of the field: an in-between picture finished a few milliseconds sooner after the flip (its thread waits about 7 ms of its 11 for the second renderer's GS thread).

**Step 4, fast loading: built 2026-11-02, off by default (the user's choice); on by default and among the Enhancements since the same day (the user: not part of fast forward).** A field that read the disc, asked for a file or waited at a load-wait idle point, was silent and had no button held starts a stretch run free, as fast forward runs (`host/loading_skip.h`, the pacer's `loading_run`); it lasts while fields stay silent without a button and the last loading field is at most 30 fields back. The setting "Fast loading" (Enhancements, in the launcher and the in-game menu, `fast_loading` in the settings file, `BT2_FAST_LOADING=1` for tool runs; from the next start). On the gate's path in the window: 109.1 s to 102.0 s (575 fields run free), the game's state identical on all 6,534 fields. Besides the boot's black wait (1.9 s) the stretches include the silent Atari logo, the Funimation logo's fade-in and the NOW LOADING screen before a fight, which then pass quickly (`work/frames/fast-loading/`); the user chose all silent loading, off by default, over black screens only. A unit test of the rule.

**Step 3 measured again (2026-11-02):** the four slow fields on the gate's path headless are now 22, 25, 41 and 47 ms (were 21, 37, 60 and 70 before the October work): loading work landing in one field (75,000 to 129,000 guest calls each); left as they are.

**Where a button's delay goes (2026-11-11, the user: "the game feels a bit sluggish").** A scripted press in a played CPU fight (side 1 idle; Release, headless), compared picture by picture with a run without it: a stick push, Cross or Circle first changes the picture 7 fields after the field whose pad read saw it (8 when it falls in a fight frame's second field, which the game does not read), about 117 ms; Square acts on its release (a tap of 2 or 4 fields: 7 fields after the release; held 20 fields: a held move about 19 fields after the press). Inside those fields (per-page memory hashes): the game's state and its display-list buffer (0x430000 to 0x457000) change in the field the pad was read, VU1's memory a frame later, and the first changed picture comes a frame after that: the motion starts a frame after the press, and each frame's lists are kicked after the next flip and shown at the one after. All of that is the game's own; the pad is read at the start of each field, right before the game's code that reads it. In the user's session of 2026-11-11 (fullscreen, VRR, 60 fps) a fight's picture was handed over 7.8 ms after its flip (median).

**Step 6, "Low input lag" (2026-11-11).** Found with a scanout of the other buffer at every field's end (the display registers of the flip before): on the gate's path (films, menus, the select screens, the fight; 5,100 flips) and a story fight (3,000 flips) every flip's picture was complete at the end of the field of the flip before, and the GS received nothing between that field's end and the next flip; the display alternated between two register sets at all but 4 of 5,086 flips. The flip itself waited for the field's deadline, and the next picture was drawn only after that wait: measured in a paced window (the CPU fight, 30 fps), a drawn picture waited 11.2 ms for its flip, and the flip waited for the deadline before drawing it. Now (`host/early_picture.h`, the setting "Low input lag", on by default, `BT2_LOW_INPUT_LAG=1` for tool runs): at the end of a field that flipped, the next picture goes out (at the moment such pictures are usually ready, `FramePacer::waitToShow`) before the field's deadline is waited for; the flip waits for nothing and, when its registers are the predicted ones and no GS data came since, presents nothing. A flip that does not match presents its own picture as before. Not in fast forward, not in an online session, and not in fights with 60 fps (their in-between picture is drawn from the same finished frame, so it already takes that time). The pad is still read at the start of each field after its deadline, and the game reads the pad in the flip's field, so the gain reaches a button.

| Paced window, Release, 1,500 flips of the CPU fight at 16x, HD, widescreen, VRR | Off | On |
| --- | --- | --- |
| Flip to present, median (handover + presenter) | +4.8 ms | −13.9 ms (18.7 ms sooner) |
| Pictures shown before their flip | — | 1,496 of 1,500 |
| Picture intervals within 1 / 2 ms of a field | 95.6% / 99.7% | 95.3% / 98.0% |

The gate's path in the window (5,100 flips): 4,994 pictures before their flip, flip to present −9.1 against +2.8 ms (median), the game's state identical on all 6,534 fields; intervals within 1 ms of a field 96.8% against 98.5%, the extra uneven ones mostly in the boot's first 250 flips (54 against 7) while the moment pictures are ready is still being learned. With 60 fps too: menus' pictures early (3,754), the fight unchanged (all 1,221 in-between pictures shown), 96.0% within 1 ms. A unit test of the rule (`early_picture_tests.cpp`) and of the setting.

**Fixed the same day: the early picture submits the frame's work before its scanout.** Scanned out over GPU work not yet submitted (the flip's own path submits first, in its frame change), it spoiled the pictures where the light depth of field rewrites the frame's alpha: a green band around Frieza charging the Death Ball (the user's screenshot). Measured with the scripted Death Ball at the user's settings: the windowed picture with Low input lag now byte-identical to the one without; flip to present −15.9 ms (median) in the 30 fps fight.

**Step 7 checked (2026-11-11): a fight frame's list is finished a frame before it is sent.** Each kicked DMA chain compared, tag by tag and byte by byte, with copies of main RAM from the last four field ends (a temporary diagnostic; Release, headless). A fight frame sends one VIF1 chain (about 1,700 tags, 3 MB of data with the models it references); at the end of the field before its kick and of the field before that (the field in which the previous frame was sent), every tag and every data byte is already what is sent except the last tag, which the game turns into END (`70000000 00000000`) just before the kick; three field ends back the list differs. The address of that last tag lies, two field ends back, in the word at `0x387EAC` (the game's write pointer), and the lists start alternately at `0x430600` and `0x530680`. Held at 1,098 of 1,099 frames of the CPU fight, 2,866 of 2,869 of the story fight and the gate's fight; menus, which flip every field, build their list in the field before its kick and are not covered.

So at the end of the field in which a fight frame was sent, the next frame's list can be read (from the other start to the write pointer, with an END tag there) without touching the game: its picture, and with 60 fps the in-between picture before it, could be drawn a game frame (33 ms) sooner, at 30 and at 60 fps. Design:

- **When:** at the end of the field of a fight frame's kick, when the last kicks started alternately at the two starts and each ended where the write pointer pointed two field ends before.
- **What:** the chain from the start of the kick before last up to the write pointer, read from guest memory (nothing written), an END tag in place of the last tag.
- **Where:** on the second renderer, which already replays the game's lists from the main renderer's kept state with a VIF1 and VU1 of its own (`gs/gpu/in_between_frames.*`); with 60 fps the in-between picture of the previous and the predicted frame and the predicted picture itself (a second picture a frame for that renderer), without 60 fps the predicted picture.
- **Checked at the kick:** the kicked words equal to the predicted ones; otherwise the pictures from that frame on come from the kick as now and the prediction rests until the pattern holds again. The game's state, its GS memory and the main renderer are untouched.
- **Cost:** the second renderer draws a picture more a frame (about 6 to 11 ms of GPU time at 16x); without 60 fps it starts to draw at all.
- **Open:** a wrong prediction would show a wrong picture for one frame before the check catches it (not seen in the runs above, where the prediction only failed with the pattern already broken).

**Step 7 built (2026-12-09), at 30 fps, opt-in (`BT2_PREDICTED_FRAMES=1` with Low input lag; not with 60 fps).**
`host/list_prediction.h` learns the pattern from the kicks themselves (two fields apart, alternating starts, each ending
at the tag the write pointer named at the end of the last kick's field; three in a row before a prediction);
`gs/gpu/predicted_frames.*` draws the list on a second renderer (thread index 4) from the main renderer's GS memory
kept at the field's end and a copy of VIF1/VU1, and presents it from its own thread. Found while building it: between
the field's end and the kick the game sends one more GS transfer, an A+D packet that points FRAME, ZBUF, XYOFFSET and
SCISSOR at the buffer to draw and alternates with the buffers; it is predicted as the one sent two kicks before and
checked byte for byte with the list.

| Release, windowed, 1,500 flips of the CPU fight | Result |
| --- | --- |
| Predictions as the game then sent them | 1,490 of 1,492 (one differed in its list's length; the rule then paused) |
| Predicted pictures equal to the main renderer's picture of that flip (`BT2_PREDICTED_CHECK`) | 1,490 of 1,490, at 1x and at 16x with HD, widescreen and light depth of field |
| Drawing a predicted picture | 4.2 ms at 1x, 6.9 ms at 16x with HD (median 15 to 19 ms after the field's start) |
| Press to screen (`press_to_screen.py`, the demo fight, 30 unpauses) | 104.2 ms with Low input lag; 77.4 ms with the first version (the game's thread waited for the picture and showed it at once); 95 ms with the picture presented by its thread at the moment 99% of recent ones were drawn |

**The long tail and the late fields found (2026-12-09, the user's fights and scripted reruns):** in the user's played
fights (fullscreen, 16x, HD, widescreen, light depth of field) prediction gave 128 fight fields late by over 1 ms and
21 by a whole field, against 8 and none with their usual 60 fps. Timed on the game's thread (temporary diagnostics,
the demo fight at those settings, 75 s): no renderer call waited; the late fields were the game's own busiest fields
(the frame's build, about 14 ms) running 25 to 35 ms, the thread on the processor all along. Skipping the second
renderer's drawing removed them (74 late), and so did giving the game's thread a core of its own (11): Windows put the
renderers' threads on the game's core or moved the game's thread while they drew. **Fixed for every paced run**
(`reserveCoreForTheGame`, `host/thread_priority.h`): the game's thread on the last core (both of its logical
processors), every other thread of the port on the others, with 6 cores or more; `BT2_GAME_CORE=off` turns it off.

| Demo fight at the user's settings, 75 s, Release, windowed | Fight fields late (by a whole field) | Predicted pictures shown | Drawn after the field's start (median, 99%) |
| --- | --- | --- | --- |
| Without prediction, before | 33 to 87 (5 to 19) | | |
| Without prediction, own core | 7 (4) | | |
| Prediction, before | 303 to 456 (48 to 99) | 1,953 to 2,576 of about 2,250 | 15 to 18 ms, 28 to 30 ms |
| Prediction, own core | 11 (5) | 2,246 of 2,248 | 17.0 ms, 20.1 ms |

Press to screen with the core fix (30 unpauses each, Low input lag, 1x): **75.7 ms with prediction** (p10 69.2, p90
90.3) against 108.4 without (PCSX2 108). Every predicted picture still equal to the main renderer's (2,246 of 2,246 at
the user's settings). **Left before it becomes the default:** the user's play with it, and 60 fps (the in-between
renderer drawing the predicted frame and the in-between picture before it).

**Fixed the same day:** with prediction on, the game's thread handed no picture to the window in a fight, and the
window's messages were handled only there: the window stopped answering ("the window is stuck but still playing
music", the user's report during a measurement). The game's thread now keeps the window's title, layout and messages
up to date for each predicted picture (`ViewerWindow::presentedElsewhere`).

**Step 7 at 60 fps (designed 2026-12-09; the user plays at 60 fps and finds the buttons late there).** Without
prediction, a 60 fps fight shows the in-between picture of frames K and K + 1 a field after flip K's picture and K + 1's
own at its flip, about 101 ms from press to screen; Low input lag does not apply. With prediction both come a game
frame (two fields) sooner:

- **When and from what:** at the end of the field in which list K was sent, list K + 1 is predicted (as at 30 fps).
  The in-between renderer's picture of K and K + 1 starts from the main renderer's GS memory and VIF1/VU1 as frame
  K + 1 starts, at K's flip; nothing reaches the GS between that field's end and the flip (the prologue follows the
  flip), so the state kept at the field's end serves both pictures.
- **What is drawn, on the prediction's renderer:** first the in-between picture (the predicted prologue, then list K
  blended with list K + 1 at a half, `vu/vif1_blend.h`, no picture across a camera cut), then the state taken again
  and the predicted prologue and list K + 1 as they are. Both scanned out with the registers that will show K + 1.
- **When shown:** the in-between picture at the moment predicted pictures are usually drawn after the field's start
  (as at 30 fps), the predicted frame exactly a field after it (or, with no in-between picture, a field after that
  moment). The flip's own picture is then not presented (Low input lag's rule, as at 30 fps).
- **The in-between renderer is not made** in this mode: the GPU draws three pictures a fight frame (the game's, the
  in-between, the predicted), as it draws two now plus the one prediction adds. Outside predicted stretches (menus, a
  broken pattern) the pictures are Low input lag's at 30.
- **Never waiting:** a prediction still being drawn at the next field's end is not waited for: that frame gets the
  usual early picture (at 30 and 60 fps).
- **Checked:** with `BT2_SIXTY_FPS=check` the in-between picture is blended all the way (t = 1) and must equal the
  predicted one; the predicted ones equal the main renderer's (`BT2_PREDICTED_CHECK`). Measured: press to screen, the
  cadence on the user's display (`BT2_LATENCY_LOG`), late fields, and the share of fight frames with both pictures.

**Built the same day and taken back the same evening** (`PredictedFrames` with `in_between`; it was on by default with
60 fps and Low input lag for a few hours). Checked (CPU fight, 1,800 flips, windowed, no HD): with
`BT2_SIXTY_FPS=check` every in-between picture equal to the predicted one (582 of 582; the others were too late under
the check's readbacks), every predicted picture equal to the main renderer's (1,790 of 1,790). Press to screen at 60
fps (`press_to_screen.py`, 40 presses, Low input lag): **75.7 ms** (p10 62.8, p90 90.2) against 111.1 without
prediction. At the user's settings (fullscreen, 16x, HD, VRR; 3,000 flips): the gaps between pictures as before (1.1%
off a field by over 1 ms against 1.0%), 22 late fight fields. **The user saw it jitter:** in-between and predicted
pictures drawn past their limit were left out (25 and 20 in 1,500 flips; drawn about 27 ms after the field's start
against a limit of 32), each holding a picture two fields. Now a late picture goes out as soon as drawn and the
predicted one a field after it (the next frame's are drawn after them on the same thread): 0 and 3. Left: about one
frame in 90 whose prediction cannot start because the last is still being drawn (10 to 17 in 1,500 flips; waiting up
to 3 ms for it halved those but added half again to the game's late fields, so not done), and the GPU draws three
pictures a fight frame (the main renderer's only for its state).

**Why it was taken back.** The user played it with live logs (2026-12-09): "the fight felt really bad, character
movement and animations". The pictures were evenly spaced (96% of gaps a field), so their content was checked: with
`BT2_PREDICTED_DUMP` (since removed) every in-between picture was identical to the predicted one after it (mean
difference 0.00 over 11 frames), so each game frame was shown twice: 30 fps motion. The cause: the predicted list (the
chain at `ListPrediction::end_pointer`, 26,412 words in the demo fight) holds almost nothing that moves (54 words
blended, the camera); the fighters come in the frame's earlier VIF1 transfers, which the game sends before the kick
field ends and which reach the predicted renderer only as GS output in the prologue. The in-between renderer blends
every transfer of the frame (about 13,000 words a frame). The check with `BT2_SIXTY_FPS=check` could not see it: blended
all the way, a list that does not move equals the newer frame either way. **Lesson:** a check of an in-between picture
must compare it with both neighbours, not only at t = 1.

**What was really going on (measured the same night).** A fight frame has one VIF1 list (695,106 words in the demo
fight; the 26,412-word lists of the first debug lines were before the fight), and the blend worked (3,738 pairs, about
8,400 words blended a frame). But the predicted renderer's pictures did not depend on what it drew: its in-between and
predicted pictures were equal although their lists differed, and the predicted picture of flip N equalled the main
renderer's at flip N. **At the end of the field a fight frame's list is sent in, the main renderer has already drawn
the picture the game shows two flips later** (the game keeps a frame of buffering); scanning the main renderer out
then with the registers of the flip after next gives it. The predicted renderer's own drawing went into a buffer not
shown; the 30 fps gain of predicted frames came from showing that finished picture.

**Built instead (2026-12-09): early pictures at 60 fps** (`sixty_fps::early`, on with 60 fps battles and Low input
lag; `BT2_SIXTY_FPS_EARLY=0` turns it off). At the end of the field in which a fight frame's list was sent (found as
for predicted frames, `host/list_prediction.h`), the in-between renderer, which blended the list against the last
frame's as it came, finishes its picture then (`InBetweenFrames::finishEarly`; scanned out with the registers of the
flip after next) and presents it at the moment such pictures are usually done after the field's end; the main
renderer's picture of that frame is scanned out by its own GS thread after the list's packets
(`GpuGsMirror::queue`; on the game's thread that scanout waited about 4 ms for them, every frame, and made 90 late
fields in 1,500 flips) and held; whichever is done second presents it a field after the in-between picture. The flip's
own picture is then not presented (Low input lag's rule).

| CPU fight at the user's settings, 3,000 flips | Before | Early pictures |
| --- | --- | --- |
| Press to screen (median of about 40) | 111.1 ms | **69.4 ms** (p10 56.3, p90 90.1) |
| In-between pictures shown | 2,972 | 2,964 (4 too late, 24 unpaired) |
| Late fight fields | 22 | 18 |
| Gaps off a field by over 1 ms (steady state) | 1.0% | 1.5% |

**Checked against both neighbours** (CPU fight, 1x, flips 598 to 606, `BT2_SIXTY_FPS_SNAPSHOT` and
`BT2_GPU_GS_SNAPSHOT`): each in-between picture lies between two consecutive frames and equals neither (for example
4.73 and 3.32 from frames whose own difference is 5.57; the taken-back form gave 0.00). **Follow-up:** predicted frames
at 30 fps can be replaced by the same early scanout of the main renderer, without the second renderer.

**Even pictures (2026-12-10; the user: "not smooth" at 60 and at 30 fps).** Fullscreen at the user's settings, CPU
fight, 3,000 flips. At 30 fps Low input lag's early picture was scanned out on the game's thread, which then waited
for the list's packets: 78 late fields, intervals p1 to p99 26 to 41 ms. Now the GS thread scans it out after the
packets and presents it at the usual moment (`BT2_EARLY_ON_GAME_THREAD=1` restores the old path): 4 late fields,
32.4 to 36.6 ms. At 60 fps the frame's picture is scheduled a field after the in-between picture's time (it was a
field after its actual flip, 0.1 to 0.6 ms late each time), the presenter keeps three scheduled pictures (a frame
ready early had replaced the next in-between picture), and the usual moments fall slowly (`host/usual_moment.h`).
The display side is in the [60 fps plan](../graphics/HIGH_FRAME_RATE_PLAN.md).

**Early fight frames at 30 fps (2026-12-13), replacing predicted frames.** The follow-up above: at the end of the
field a fight frame's list was sent in (the pattern of `host/list_prediction.h`), the main renderer's picture is
scanned out with the registers of the flip after next by its own GS thread and presented at the usual moment
(Low input lag's `show_early_picture`); the flips that follow present nothing (Low input lag's rule). No second
renderer, no list read. On with Low input lag outside 60 fps fights (the story map with 60 fps on, too);
`BT2_EARLY_FRAMES=0` turns it off. `gs/gpu/predicted_frames.*`, `BT2_PREDICTED_FRAMES`, `BT2_PREDICTED_CHECK` and the
DMA walk's `end_at` were removed.

| Release, windowed, the user's settings without 60 fps unless named | Result |
| --- | --- |
| Early pictures equal to the picture at their flip (`BT2_EARLY_CHECK`), CPU fight, 2,000 flips, 16x, HD, widescreen | 1,991 of 1,991 |
| The same, story map and its fight with 60 fps, 3,000 flips (the map at 30 fps early, the fight at 60) | 679 of 679; the fight's 2,159 early in-between pictures unchanged |
| Press to screen (`press_to_screen.py`, 30 presses, demo fight, 1x, Low input lag) | **76.7 ms** (p10 62.8, p90 90.3) against 104.3 with `BT2_EARLY_FRAMES=0` (PCSX2 108) |

**The fight intro was slow, then caught up (2026-12-14, the user).** The GPU presenter waits for a picture's GPU
work up to its usual completion (`UsualMoment`: the 99th percentile of the last 120 plus a margin; it rose at once
and fell 0.25 ms a picture). A run's first picture took 95 ms on the GPU (its pipelines), so for about 12 s every
picture was held near 100 ms: the intro, the first 60 fps fight frames, showed 30 presents a second, 20 to 30 a
second of its in-between pictures replaced by the frame after them, each 100 to 128 ms after its time
(`BT2_FLIGHT_RECORD`, `BT2_LATENCY_LOG`; the same at 4x, so not the GPU's load). Now the single slowest of the
window is left out from the second picture on, and a moment more than 4 ms above its target falls an eighth of
the gap a picture (`host/usual_moment.h`; `usual_moment_tests.cpp`: a 95 ms first picture is forgotten within 60
pictures). The intro: 0 replaced, 30 frames and 30 in-between pictures a second from its third second, presents
13 to 32 ms after their time.

**The GS thread's work in a 60 fps fight (2026-12-14).** Profiled at the user's settings (16x, HD, widescreen, light
depth of field, edge smoothing, Low input lag; CPU fight, 3,000 flips, `BT2_SAMPLE_PROFILE`): the GS thread worked
10.36 ms a frame before this pass. The native HUD placement (no GS packets parsed; image quality plan step 12)
9.43 ms; a constant-colour fast path in the palette painter (about 95% of its pixels were untextured fills: a
blended clear to the source colour, unblended fills; `texture_names_tests.cpp`) 8.89 ms; the painter's
already-known check per covered block from a list in visit order instead of a search 8.29 ms. The in-between
picture's wait for its GS thread 7.87 to 6.42 ms; VIF1 and VU1 per in-between picture 4.75 to 2.27 ms; late fields
14 to 10. Pictures at flips 600 to 1,700, main and in-between, pixel-equal before and after each step.

**Menu pauses when an entry changes (2026-12-14, the user: "scrolling down constantly and stopping causes the fps to
drop", in the main menu and other screens).** Reproduced: quick start to the main menu, down held from field 1500,
windowed at the user's settings (`BT2_LATENCY_LOG`, `BT2_RPC_LOG`, `BT2_FLIGHT_RECORD`, `BT2_EE_CALL_SUMS`). Every
field kept its deadline and the presents were even (p1 to p99 15.8 to 17.5 ms) except one: the game did not flip for
9 fields (1627 to 1635; the same in every run). In those fields it frees two IOP heap blocks, asks SOUNDS (function
0x30), reads the disc twice (25 and 161 sectors at fields 1628 and 1630, call 0x320148), decodes with its byte-pair
decoder (0x2B24C8, from 0x24BF18) at field 1634 in well under a field, and flips again at 1635; the pad is not read
(0x3140A8). The game's calls a field drop from about 3,000 to 750 to 1,900: its loader is idle, stepping once a field.
The port answers the reads at once and runs the decoder in a fraction of a field, so the 9 fields are the game's own
loader steps; a console's drive only adds to them (the original's length in PCSX2 not yet measured: logging sites
on the pad call ran, but the record's ring wrapped). The user's own last run: 0 late fields in 1,772 menu fields.
The ways around it each change something: running those fields free (the same game, shorter wall time) queues their
sound ahead (up to about 150 ms of lag after each pause), and fewer fields for the loader's steps is a change of the
game's timing. The user asked for an approach without such a compromise; open.

## Verification

Each step: the gate (game state unchanged), step 1's numbers before and after, `BT2_FIELD_LOG` for hitches and loading, and the user's feel in play.
