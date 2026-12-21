# 60 fps battles

**Fight frames only from the fight's frame functions (2026-12-13).** The user saw in-between pictures outside fights. The 400-line wait (`0x28C790`, through the frame end `0x2711E8`) is not the fight's alone: the frame end is also called from the story map's loop (`0x2ABF30`, return address `0x2AC158`; the whole of episode 0's map, 8,000 flips) and from other screens (`0x24BE18`, `0x299608`, `0x2998D8`, DBZP's `0x3BC000` and `0x3BC5A8`), so those frames were drawn with in-between pictures. Now a wait counts only while one of the fight's frame functions runs (`0x102F30`, `0x102E80`, both called from the fight loop `0x103000`; `EeRuntime::fight_step`). The story map with 60 fps: 1,200 flips, 0 in-between pictures, 1,200 other frames; the CPU fight: 3,300 in-between pictures in 3,402 flips, as before. An earlier attempt hooked the battle's start and end, which leaves the frames between them (the results) in, and was removed unmerged.

Requested by the user on 2026-10-20 (the second of two enhancements; [HD textures](HD_TEXTURES_PLAN.md) come first): battles at 60 pictures per second, although the game shows 30, as an optional toggle in the in-game overlay's Display entry ([launcher plan](../launcher/LAUNCHER_PLAN.md), Overlay).

**Requirement** (the user, 2026-10-20): the fight's behavior stays exactly as at 30: the same game speed, the same physics, the same results. 60 fps may only add pictures between the game's steps, never make the game step faster or differently. The check is the same CPU-vs-CPU fight at 30 and 60: equal results and battle times, equal positions and health at the same moments.

## What is known (2026-10-20)

- **Where the 30 comes from.** The fight's main loop (`0x102E80`, `0x102F30`) starts Timer 1 at the top of a frame, and before waiting for the vertical blank calls `0x28C790`, which spins until the timer has counted 400 lines (about 1.5 fields) and stops it. So a fight frame takes two fields. The menus' loops have no such wait and run at 60 ([performance plan](../ee/PERFORMANCE_PLAN.md), finding 3; the user confirmed 30 in fights on the original).
- **Nobody has patched it.** PCSX2's patch database has only widescreen patches for the Tenkaichi games (BT2's PAL release among them), none for frame rate, and requests for a BT2 60 fps code on the PCSX2 forums went unanswered. That suggests what the code also suggests: the fight advances a fixed step per frame, so removing the wait alone would run the fight at double speed.
- **The port's own budget.** A fight frame currently takes 18 to 27 ms of work in most stretches and up to 31.5 ms in the heaviest on this machine (performance plan, finding 7). 60 needs every frame under 16.7 ms. Whatever the method, the fight has to get about twice as fast first, or the toggle only gives an uneven rate.

- **The frame end** (read 2026-10-20): the fight's loop (`0x102F30`) ends each frame in `0x2711E8`, which six functions call: a flush (`0x284B40`), `0x310548`, the 400-line wait (`0x28C790`, Timer 1's count against 0x190), the vertical-blank wait (`0x3104B0`), and then it counts the game's frames (`0x3B0A84`). So the game steps once per 30 fps frame.

- **The engine steps by a fixed amount** (measured 2026-10-20, `BT2_FIGHT_UNCAPPED=<flip>`, which lifts the 400-line wait from that flip on): uncapped from flip 900 of a versus fight, flips 1,000 and 1,200 are reached at fields 2,285 and 2,485 instead of 2,385 and 2,785, and their pictures are pixel-equal to the capped run's. The fight goes through the same steps, one per field: 60 steps per second is the fight at double speed. The engine does not scale by the time passed, so a 60 at the engine level needs every per-step quantity (speeds, animation steps, frame counts of moves, hit-stun, timers, the CPU's reaction counts) halved or doubled, and would not reproduce the 30 fps fight exactly (the user's requirement). Way 4 stays the way: its delay is half a game frame (the in-between picture is shown when the newer frame could have been, the newer frame 16.7 ms later).

## Ways to get there

1. **Half steps.** Run the fight's frame twice as often with each frame advancing half as far. That needs every speed, timer and animation step of the fight to be scaled. Fighting games often have one place for this: slow motion (BT2 slows the action for some finishes) usually means a global time scale that the fight's systems read. If that scale exists and is honoured everywhere, 60 fps is: the 400-line wait skipped, the scale halved, and the step counters that are integers (frame counts) checked.
2. **Generated in-between pictures.** Leave the game at 30 and make a picture between each two from the rendered images (motion estimation, as frame generation does). It does not touch the game, but it adds a frame of latency, which matters in a fighting game, and the HUD and fast effects smear. A fallback only.
4. **In-between pictures drawn from the game's own commands (preferred since 2026-10-20).** The user's requirement (the fight's behavior exactly as at 30) rules out changing the game's step: half steps change the arithmetic of every movement and collision, so results and the CPU's decisions could differ. Drawn in-between pictures leave the game's step untouched, so the fight is identical by construction. The game sends each frame's 3D work as VIF1 lists with the camera and the bones' matrices for VU1; two successive frames of a fight have the same structure. An in-between picture is the frame's command stream sent again with each matrix halfway between its value in the frame before and in this one (the HUD and 2D drawn as in this frame). It costs one frame of delay like way 2 but has no smearing. Needs: telling the matrices apart in the VIF1 data (the programs' input layout is known from the hand-written VU1 programs), pairing them between frames (same position in the same list), and a rule for what does not pair (an object appearing or leaving: drawn as in the newer frame).
3. **Scaling each system by hand.** If there is no common time scale: find each per-frame step (movement, animation playback, effects, camera, timers, AI) and halve it. This is a large reverse-engineering effort with a long tail of things that run twice as fast.

## Even pictures on the display (2026-12-10)

The user: the counter shows 60 but play is not smooth, and movement is off at 30 fps too. Measured fullscreen at
their settings (CPU fight, 16x, HD, widescreen, VRR, Low input lag), 3,000 flips, with `BT2_LATENCY_LOG` (each
present's kind and flip time, DXGI's frame statistics), `BT2_PRESENT_DUMP` (the presented pictures) and optical flow
between them:

- **What is shown is right.** The in-between pictures lie at 0.52 of the way between their frames (p10 to p90 0.50
  to 0.55), every frame has its pair, presents go out a field apart (97% within 1 ms). The BT3 decompilation's port
  (read for the approach only) does the same: blend the previous and current tick, show the blend, the tick's own
  half a tick later, repeat a picture when a tick cannot be blended; it does nothing special about presenting.
- **When it reaches the display was not.** Through DXGI the in-between picture's present queued its GPU part (the
  Vulkan release and DXGI's copy into the backbuffer) behind the next frame's work on the graphics queue: present to
  display 20.5 ms (p90 25.7) against 16.9 for the frame's own picture, display intervals 15.4 ms (p10 9.0) and 20.5
  (p90 25). Now the present is prepared when the picture is (`granite_dxgi_prepared_present.patch`: `prepare` at
  once, `flip` at the picture's time, the presenter waits for DXGI's copy too) and the D3D12 present queue has high
  priority: intervals 16.5 (p10 15.8, p90 19.2) and 17.0 (p90 18.7), present to display 17.3; with the normal
  priority 18.2 (p90 22.7). `BT2_PRESENT_PREPARED=0` and `BT2_PRESENT_QUEUE_NORMAL=1` turn the two off.
- **Then, on the presenter.** A frame ready a frame early made a third waiting picture, which replaced the next
  in-between picture (45 times: a field without a new picture); three scheduled pictures may now wait. The frame's
  picture was presented a field after the in-between picture's actual flip (0.1 to 0.6 ms late each time) and is now
  set a field after its time; the usual moments (when to present, and the presenter's completion allowance) rose and
  fell with the 99th percentile of 120 and dropped up to 3.5 ms at once when a slow picture left the window: now
  they fall a quarter millisecond a picture. Presents more than 1 ms off a field: main to in-between 4.9% to 2.6%,
  in-between to main 0.1% to 0.5%; the shortest 1% 14.1 to 16.0 ms.
- **Left:** in-between pictures finished later than their usual moment (about 1.5% of fight frames, the longest
  interval p99 20.5 ms). DXGI's statistics on this display showed three behaviours between runs (continuous
  intervals, VRR engaged; a 144 Hz grid; 0 or 33 ms with negative times), so whether VRR engages is not settled from
  here: the monitor's own refresh display, or PresentMon, would tell.

## Smooth on a 144 Hz display without VRR (2026-12-10, planned)

The user: still judder and slowdowns at 60 and 30 fps on their 144 Hz monitor (4K, HDR on, FreeSync on), and the
game must be smooth there out of the box, without setting the monitor to 120 Hz and without relying on VRR: other
games they play are. Measured fullscreen at their settings (CPU fight, 16x, HD, widescreen, 90 s each), our presents
from `BT2_LATENCY_LOG` and the display's side with PresentMon (elevated, so its present modes are right):

- **Our presents are even:** 98.2 to 98.4% within 1 ms of their field at 60 fps, 97.7 to 98.3% at 30. Left on our
  side at 60: about 30 to 37 in-between pictures late per 90 s (in-between to main 20 to 42 ms), most because their
  GPU part waits behind the main renderer on the graphics queue (handover to GPU done: median 7.3 ms, p99 11.3); about
  20 frames held for a camera cut or an unpaired list.
- **The display's side is not.** Every way we presented was composed by DWM ("Composed: Flip"), never independent
  flip: DXGI flip-discard as now, FP16 and HDR10 swapchains, Vulkan with exclusive fullscreen acquired, sync interval
  1. 13 to 29% of presents were never displayed (880 of 5,276 as now; 1x super-sampling 13%, vsync 29%), 34 to 75% of
  displayed intervals within 1 ms, display latency about 34 ms. The GPU is busy 55% of the time in pieces of up to
  17 to 19 ms. Nothing visible lies above the window; overlays running: AMD's, Discord, SteelSeries, Wallpaper Engine,
  Steam, Nahimic. VRR did not engage in any run.
- **The user's eyes:** exclusive fullscreen at 144 Hz "better, not perfect" once, then judder throughout at 60 and 30;
  the monitor set to 120 Hz with FIFO: occasional hitches at both. Exclusive fullscreen is therefore not kept.
- **Why 144 Hz judders by construction.** Without VRR a picture is shown for whole refreshes of 6.94 ms: 60 pictures
  a second alternate 2 and 3 refreshes (13.9 and 20.8 ms), 30 alternate 4 and 5, and our pictures are blended for
  times a field apart, not for the refresh they land on, while a free-running timer drifts against the refreshes (two
  presents in one refresh: one is dropped). The BT3 decompilation's port (read for the approach only) draws 2, 4 or 8
  pictures a game tick spaced evenly over it, presents with mailbox (immediate as fallback) and paces at the display's
  vertical blank, not a timer of its own.

Order of work:

1. **Present at the display's refreshes.** The presenter learns the output's refresh period and the time of its last
   refresh (DXGI's frame statistics or the output's vertical blank), and each picture is given the refresh it is to
   be shown on, presented just before it; no two pictures in one refresh. Check: PresentMon shows no dropped presents
   at 60 and 30 on 144 Hz.
2. **Blend for the refresh shown.** An in-between picture's weight is the time of its refresh between the two game
   frames (the weight is already a parameter of the blend), so each picture is in the right place when it is seen; a
   refresh held 3 times instead of 2 then only holds the right picture longer.
3. **As many pictures as the display shows evenly.** At 144 Hz, 72 pictures a second (each 2 refreshes: 2.4 a game
   frame, at their own weights); at 120 and 60 Hz, 60. Costs up to two in-between pictures more a game frame (about
   13 ms of the in-between thread each at 16x): fits at lower super-sampling, so it needs the cost measured and the
   number chosen by what the PC keeps up with.
4. **The present's GPU part first.** The in-between pictures' work on a queue of higher priority than the main
   renderer's (Granite's queue selection; the GPU offers 8 graphics queues and `VK_KHR_global_priority`), for the
   late in-between pictures above.

Each step checked with PresentMon at the user's settings and by the user's look at 60 and 30.

**Step 1 tried (2026-12-10): built, measured, left off by default.** The presenter asks DWM for the refresh period
and a recent refresh (`DwmGetCompositionTimingInfo`) and presents each picture in the middle of the first refresh
interval at or after its time, never two in one interval (`host/refresh_slots.h`, `BT2_REFRESH_SLOTS=1`; tests
`refresh-slots`). PresentMon (not elevated, started once the game runs; a stale ETW session from a killed PresentMon
blocks the next capture: `logman stop <name> -ets`) on the CPU fight, 60 fps, 60 s each:

| Run | Mode | Slots | Dropped | Held 2 / 3 refreshes | Others |
| --- | --- | --- | --- | --- | --- |
| Fullscreen, user's settings (VRR setting off) | Independent flip | off | 0% | (FreeSync: 86% within 1 ms of a field) | |
| Fullscreen, same | Independent flip | on | 0% | 1,713 / 630 | 1,246 held 1 or 4+ (uneven) |
| Fullscreen, same (three runs) | Composed | off, on, on | 34.4%, 21.6%, 22.3% | | many held 5 |
| Window, 16x, HD | Composed | off | 13.3% | 1,052 / 1,138 | 917 |
| Window, 16x, HD | Composed | on | 0.5% | 1,329 / 1,133 | 1,106 |
| Window, 1x, no HD | Composed | off | 0.5% | 2,114 / 1,425 | 30 (the ideal 2.4 rhythm) |
| Window, 1x, no HD | Composed | on | 5.5% | 1,510 / 1,150 | 731 |

Findings: (a) whether fullscreen is flipped directly or composed changes between runs of the same build (the game's
window in the foreground throughout the one checked), and decides nearly everything: directly flipped it is smooth,
composed it drops a quarter of its pictures; (b) composed with a light GPU load, presenting at the picture's time
already gives the even rhythm; heavy load breaks it (DWM's composition waits behind our long GPU work, the GPU busy
in pieces up to 17 to 19 ms); (c) the slots' grid does not match DWM's own deadlines (the light run got worse), and
under VRR they quantize what should stay free. DXGI's frame statistics give no refresh-aligned display times in
either mode, so the presenter cannot tell the modes apart from them. The user (same day): windowed runs look smoother
to them. Next: why Windows composes the fullscreen window in some runs (overlays, focus, the second display), and the
GPU work in shorter pieces or below DWM (step 4) for the composed case; steps 2 and 3 wait for that.

**Why fullscreen is composed, first look (2026-12-10, later; 30 s captures).** The run now names the screen it fills
("Viewer: fullscreen on ..."). Five fullscreen runs at the user's settings, all on the main screen (3840 x 2160,
144 Hz; the second screen, 1440 x 2560, is also 144 Hz), the game in the foreground and on top of every window (the
taskbar pushed below it, nothing layered above it): all composed, 29 to 31% dropped. The two directly flipped runs
of earlier that day were the exception. Fullscreen composed drops as much at 1x without HD (31.4%) and at 4x
(32.8%) as at 16x with HD, unlike the window (0.5% light): so in fullscreen the GPU load is not the cause. A window
one pixel short of the screen: 33.6% light, 8.0% heavy, the reverse of the load's order. Runs of the same setup
differ more than any change tried, so something outside the game decides it. Not yet checked, needing the user: HDR
on the main screen (an SDR swapchain on an HDR screen), what else was running at the two directly flipped runs
(about 10:10 and 10:32), overlays (AMD, Discord, Steam, SteelSeries, Nahimic, Wallpaper Engine).
The user then saw the taskbar on top of the game in those runs: the fullscreen window is now always on top while it
is in front (`host/viewer_window.h`, `WM_ACTIVATE`), checked mid-run (the game's window topmost, the taskbar below
it). Four runs with it: still composed, 28.3 to 29.7% dropped. So the taskbar was not what made Windows compose.

**It is the system, not the port (2026-12-10, later).** A minimal program (a D3D11 borderless window filling the main
screen, flip-discard, sync interval 1, clearing 40 times a second; nothing of the port) is composed too: 2 or 3
buffers, RGBA, BGRA or FP16, always on top or not, seven runs, every one "Composed: Flip" with displayed times as
uneven as the game's. So while it lasts, Windows composes every fullscreen program on that screen; the game was
flipped directly twice that morning, so the cause changes over time. Read from the system (not changed):
`HKLM\SOFTWARE\Microsoft\Windows\Dwm\OverlayTestMode = 5` (multiplane overlays turned off, often set against
flicker), hardware-accelerated GPU scheduling on, the second screen 1440 x 2560 at 144 Hz beside the 4K one. Open
windows at the time: AMD Software, Windows Settings, Discord, Firefox, Claude. Next: with the user, which of these
decides it (closing the open programs one at a time with the minimal program as the check; `OverlayTestMode` is the
user's setting), then whether the port's fullscreen must cope with composition at all.

**Then it went away (2026-12-10, later).** The user: other games are fine on that PC. The BT3 port (Tenkaichi3Decomp,
`port/src/gs/gs_gpu.c`, `gs_draw.c`, `plat_stub.c`, read for the approach) presents with MAILBOX by default
(IMMEDIATE as the fallback, the display's refresh only with its "V-sync" setting), paces the game on a timer grid of
its own (a high resolution waitable timer, then spinning), and its "Smooth motion" shows 1, 3 or 7 in-between
pictures a game tick (60, 120, 240), each due at even distances from when the tick's first was shown. Measured right
after: the game presenting without waiting (`BT2_VARIABLE_REFRESH=1`: sync interval 0, tearing allowed) flipped
directly in both runs, nothing dropped, 66 to 77% of pictures a field apart, display latency 17 ms (34 composed);
and the minimal program flipped directly too, waiting for the refresh or not (three runs), where an hour before it was
composed seven times. The one difference among the open windows: AMD Software (Adrenalin) was open during every
composed run checked and closed now. To confirm with the user: AMD Software open again, the minimal program composed?

**Presenting without waiting, as the BT3 port: the default since 2026-12-10** (the user: the no-wait run looked better;
"adjust the game to fit this rendering strategy"). Through DXGI a picture is presented at the pacer's time with sync
interval 0 and without the tearing flag (`granite_dxgi_no_tearing.patch`: Granite's `UnlockedNoTearing` mode, the
newest picture shown at the next refresh as Vulkan's MAILBOX); "Variable refresh rate" keeps tearing allowed;
`BT2_PRESENT_WAIT=1` waits for the refresh as before. Measured (PresentMon, CPU fight at the user's settings, 25 s
each):

| Run | Mode | Dropped | Display intervals | Display latency |
| --- | --- | --- | --- | --- |
| Fullscreen 60 fps (three runs) | Independent flip, sync 0, no tearing | 0% | 66.7 to 82.3% within 1 ms of a field | 17.3 to 17.5 ms |
| Fullscreen 30 fps | Independent flip | 0% | p10 32.9, p90 33.7 ms | 33.8 ms |
| Window 60 fps, 16x, HD | Composed | 0.7% (13.3% waiting) | held 1 to 4 refreshes | 24.6 ms |

The fullscreen runs' even intervals are the screen's FreeSync following the pictures. Left: a display without
variable refresh (the pictures then round to whole refreshes: steps 2 and 3 above), the window's rhythm, the user's
look in play.

## 120 fps (the user's question, 2026-12-09)

Possible in principle by the same way: three in-between pictures a fight frame (a quarter, half and three quarters of
the way, the blend's weight already a parameter of the pairing), shown on a 120 Hz screen with the presenter pacing
quarter frames. Not at the user's settings on their card: one in-between picture takes 11.5 ms on its renderer's
thread and about the main picture's GPU time (10.4 ms a fight frame at 16x), so three a frame need about 35 ms of
thread time and 40 ms of GPU time inside a 33 ms frame. At 4x super-sampling it might fit; menus and films run at the
game's 60 and have no in-between pictures at all. Not started; worth it only after the user's look at 60.

**Again after the frame time work (2026-12-14, the user's question).** An in-between picture now takes 10.8 ms on
its thread (12.7 in v0.5), of which 6.4 ms waiting for its GS thread (8.4), whose work is 8.2 ms a frame (10.3). Three
a frame: about 32 ms of thread time, which fits a 33 ms frame only on threads of their own (a renderer each, or
the three pictures as one renderer's work in turn on a faster GS thread); the GPU, not re-measured, would still
need about four main pictures' time a frame, too much at 16x. **Latency:** each in-between picture needs both
frames, as now. With Low input lag the quarter picture would go out when today's halfway one does, so the first sign
of a press comes as soon as now, a quarter of the way instead of halfway; the newer frame's own picture comes three
quarters of a frame after it instead of half, 8.3 ms later than now. On the user's 144 Hz screen with FreeSync
120 lies in its variable range; without variable refresh 120 pictures on 144 refreshes judder. Not started.
Asked for again the same day: still not started, for the same numbers. It needs the user's choice of a lower
super-sampling for 120 fps (at 4x the GS work is about a quarter), or first the BT3 port's cheaper in-between pictures
(the main renderer's processed draws replayed with blended vertices: native fight rendering plan).

**Built (2026-12-14, the user's decision: experimental, at 4x).** The setting "Battle frame rate" (30, 60 or
120 (experimental); `fights_120_fps` with `sixty_fps`) sets `BT2_IN_BETWEEN_PICTURES=3` and starts the game at
4x when more is chosen (`Settings::gameSuperSampling`). The in-between thread draws the first picture (weight 1/4)
as the list comes, as at 60; once the frame is complete it draws it twice again from its start (`drawAgain`: the
main renderer's kept state taken again, the VIF1/VU1 copy of the frame's start, the pairings found for the first
picture) at 1/2 and 3/4. Early path (Low input lag): the three go out a quarter frame apart from the first's moment,
a later one drawn more than half a quarter frame after its time left out, then the frame's own picture three quarters
of a frame after the first (camera cuts: repeated at each quarter). Direct path: each a quarter frame after the one
before. The presenter holds up to five scheduled pictures (three before). The second renderer's GS registers are
not taken again: they stay as the first picture left them (the frame's end).
- **Checked:** `BT2_SIXTY_FPS=check` with three pictures (each drawn all the way): the third, redrawn from the start,
  pixel-equal to the main picture at flips 900, 1200 and 1500 of the CPU fight (4x); 3,828 later pictures drawn.
- **Measured** (CPU fight, fullscreen, the user's settings at 4x: HD, widescreen, light depth of field, edge
  smoothing, Low input lag, VRR; `BT2_LATENCY_LOG`, two runs): 118.8 pictures a second over 64 s of fight, 60 of
  63 seconds at 115 or more; 92.1% of intervals within 1 ms of a quarter frame (8.34 ms), 95.1% within 2 ms; the
  later pictures 9.8 ms each on the in-between thread (5.2 headless), 3,661 of 3,734 on time (3,636 of 3,726 in the
  second run), the first 1,867 shown and 46 late; the game waited 0.5 ms in all. The second renderer's GS thread
  works 23.7 ms a frame. PresentMon in the second run: Windows composed the fullscreen window (AMD Software was
  open), 6.3% of presents dropped, display latency 17.1 ms median: on the display's side not yet seen directly
  flipped.
- **Left:** the user's look on their screen; a directly flipped capture; above 4x (the GPU and the GS thread's time
  at 8x and 16x not measured).

**Even pictures (2026-12-14, later; the user after two fights: "really inconsistent", the frame rate display
flickering).** Their run: 206 of 5,448 later pictures too late. By kind in our run, the 1/2 and 3/4 pictures came up to
2.2 ms after their moment (each takes 9.8 ms and is due 8.3 ms after the one before), the frame's own picture then too
soon. Now the first picture waits until the later ones are usually ready: its moment is no sooner than when the later
pictures were drawn after their field's end, less their distance from it (`later_moment_`, a `UsualMoment`). The same
CPU fight, fullscreen at the user's settings at 4x: later pictures too late 3 of 3,720 (73 of 3,734 before), 96.9% of
intervals within 1 ms of a quarter frame (92.1%), the 1/2 to 3/4 interval's 95th percentile 8.7 ms (10.6), 119.8
pictures a second (118.8), 62 of 63 seconds at 115 or more; flip to screen 1.3 ms later (median -0.4 ms). The frame
rate display counts the presenter's presents between the first and the last of each half second
(`WindowPresenter::presents`), not the pictures handed over: at 120 a frame's four came at once, a field after it.

**Removed (2026-12-14, the user's decision: "there are visual artifacting, i think we should scrap this 120 fps
mode"; never released).** After the pictures were evened out (and, unreleased, the 1/2 and 3/4 pictures moved to a
renderer of their own: 119.9 pictures a second, no fight field late), the user found "movement feels off", super
attacks too. Consecutive presents showed why: what the blend does not move (effects, auras, hit sparks, colours and
texture coordinates of the game's own GS packets, a fighter held whole, the HUD) took the newer frame at the first
in-between picture, a quarter of the way, and then stood still for three pictures, three quarters of a frame ahead of
the blended bodies; at 60 the step falls at halfway, where it lines up. A nearer-frame rule (the older frame's data
before halfway) was written and unit-tested but not seen in play before the removal. Taken out: the setting value
(`fights_120_fps`), `BT2_IN_BETWEEN_PICTURES`, the redraws (`drawAgain`), the presenter's five scheduled pictures.
If it is ever tried again: the nearer-frame rule first, and a renderer of its own for the later pictures.

## Compared with v0.5 (2026-12-14)

The user's question: is 60 fps held more often than in v0.5? The same CPU fight at the user's settings (16x, HD,
widescreen, 60 fps, light depth of field, edge smoothing, Low input lag), windowed, 3,000 flips, v0.5's packaged
probe against the current Release probe, two runs each (`BT2_LATENCY_LOG`; pictures counted when on the panel):

| | v0.5 run 1 | v0.5 run 2 | now run 1 | now run 2 |
| --- | --- | --- | --- | --- |
| Seconds at 59 to 60 pictures, from the third second | 66 of 98 | 84 of 97 | 87 of 97 | 89 of 97 |
| Seconds under 50 pictures | 29 | 6 | 1 | 1 |
| Seconds until 60 pictures a second | 32 | 9 | 4 | 4 |
| Pictures replaced by a newer one before shown | 1,175 | 196 | 2 | 0 |
| Flip to the refresh that showed it, median (p90) | 135 ms (196) | 2.8 ms (69) | 0.3 ms (5.6) | -0.7 ms (5.1) |
| In-between picture drawn in / its GS thread per frame | 12.7 / 10.4 ms | 12.6 / 10.3 ms | 10.8 / 8.2 ms | 10.7 / 8.1 ms |
| Late fields (over 1 ms) in the fight | 16 of 5,932 | 16 of 5,932 | 11 of 5,803 | 11 of 5,803 |

v0.5 began each fight at 15 to 30 pictures a second, for 9 to 32 seconds, with its pictures held up to 200 ms: the
presenter's usual completion learnt from the run's first picture (95 ms) and fell slowly (responsiveness plan,
"The fight intro was slow"). Now 60 from the fourth second. Once both are at 60 they are alike: the seconds at 55
to 58 (in both, early in the fight and at heavy moments) remain. Run-to-run variation of v0.5 is large; the median
flip-to-screen of v0.5's run 1 is the held pictures. Negative medians: the early pictures reach the screen before
the game's flip of the same frame (Low input lag).

### The seconds at 55 to 58, per picture (2026-12-14)

The same fight and settings, each gap between two pictures on the panel joined to its flips and to the unpaired log.
After the intro, every second under 59 pictures was a burst of two or three fight frames without an in-between
picture; never the game late or a picture not ready.

| Cause | Frames a fight | Now |
| --- | --- | --- |
| Transfer counts differ: four small transfers (28, 4, 28, 4 words: an image upload's GIF tags by PATH3, MSKPATH3) after a frame's list, about every 100 flips early in the fight | 9 | 0: a small transfer past the other frame's last needs no partner (`vif1SpareTransfer`) |
| Lists too different: camera cuts the alignment cannot name (the cameras that pair turn to cosines of -0.47 to -0.99; the stage's strips in view differ by up to 7,900 unpacks) | 6 | kept: no in-between picture across a cut |
| Camera cuts named | 10 | kept |

**Cuts held longer than a frame (the user's super-attack fight, 2026-12-14):** at about ten of its 25 cuts the next
picture came 50 to 75 ms after the last: pairing a cut's lists before its camera check took 6 to 41 ms on the
in-between thread. The scene's first camera block is now compared first (`firstCameraTurn`): in the CPU fight every
gap after the intro is 25 to 34 ms (up to 54 before), and the "lists too different" frames above are named cuts.

Two runs: seconds at 59 to 60 from the third second 92 of 96 (89 before), the 4 others camera cuts; 2,905
in-between pictures shown (2,894). What is left of the 55 to 58 seconds in this fight is the game's own cuts; heavy
moments (super attacks) are measured with D8's scripted stretch ([robustness and speed
plan](../launcher/ROBUSTNESS_AND_SPEED_PLAN.md)).

## Late in-between pictures (2026-12-14)

The user, after a session with 60 fps fights: "it looked uneven". Their run's log showed the game on time (3,139
in-between pictures shown, 4 late fields of 7,106, no GPU picture over a field) but has no present times, and their
fight was not the scripted one. Measured on the CPU fight (`BT2_START_BATTLE=0,1,0`) at their settings (16x, HD,
widescreen, 60 fps, Low input lag, variable refresh), windowed, 3,000 flips, `BT2_LATENCY_LOG`; each gap between
presents by the kinds around it:

| Run | Gaps within 1 ms of a field | Frame's picture to in-between, off by over 2 ms | Worst | Gaps over 1.5 fields | Under half a field |
| --- | --- | --- | --- | --- | --- |
| Before | 98.6% | 38 of 2,895 | 29.9 ms | 7 | 3 |
| Both changes below | 98.9% | 27 of 2,895 | 26.0 ms | 2 | 0 |

- **What was uneven:** about once every 1.5 s an early in-between picture was drawn 4 to 13 ms after its usual
  moment and presented then. The frame's own picture followed a field after the late one, so it was late too, and
  the next in-between picture, on time, came that much less than a field after it: 16.9, **29.9**, 16.7, **7.4** ms.
- **The frame's picture keeps its moment:** a field after the in-between picture's planned moment, at least half a
  field after the late picture (`finishEarly` reports both; `BT2_LATE_KEEPS_GRID=0` as before). Now 24.8, **9.0**,
  16.9: one picture moved instead of two.
- **The in-between threads at normal priority** when the game has a core of its own (`giveWayToTheGameIfSharing`,
  `host/thread_priority.h`); below normal still with fewer than 6 cores. In-between pictures not ready 15 in both runs;
  the game's late fight fields 7 and 9 (late fields of the whole run 11 and 15, most at the start).
- **Why they were late** (`BT2_EARLY_TIMES_LOG`, each early in-between picture's parts): in 15 of 19 the pairing
  of the two frames' lists took 9 to 19 ms (0.28 ms usually). Those frames are a fighter drawn a second time or no
  longer (44 pieces become 91 or the reverse: an afterimage): its pieces have no partner, so their unpacks, with the
  drawing's other unpacks, were aligned one by one, 2,200 to 3,100 edits, and Myers' search costs about the edits
  squared (1,000 edits 2.4 ms, 2,600 edits 14.7 ms). The other 4: the in-between renderer's submit waiting 14 to 21 ms.
- **The pairing now** (`vu/vif1_blend.cpp`): (a) a piece without a partner is one unit of the alignment (its codes and
  sizes), the unpacks of units that differ between two aligned ones are aligned one by one; (b) Myers' trace is one
  reused buffer of 32-bit entries (a vector a step allocated about 14 MB for 1,900 edits); (c) a list wholly inside
  the other pairs by a linear pass. On the 21 list pairs dumped around the late pictures (`BT2_LIST_DUMP`) every
  pairing and every blended list is word for word the old one; the slow ones 20.5, 15.3, 14.3 and 16.3 ms became 0.3,
  1.5, 0.4 and 1.8 ms. Tests in `vif1_blend_tests`.
- **The fight again:** in-between pictures over 3 ms past their moment 19 to 8, pairings over 3 ms 21 to 5; present
  gaps more than 2 ms late 27 to 23 (38 at first), within 2 ms of a field 99.4% (table in [PROG.md](../../PROG.md),
  "How even 60 fps is").
- **The user's own fights** (fullscreen at their settings, 5.4 minutes, `BT2_LATENCY_LOG` and `BT2_EARLY_TIMES_LOG`,
  `work/perf/user-fight-20261214-193913/`): fight gaps within 1 ms of a field 98.9%, more than 2 ms off 15 a minute
  (the CPU fight 22, 30 before), 7 longer than 1.5 fields, the longest 49.8 ms (the frame's own picture twice in a
  row; not yet looked at). 21 of 9,685 in-between pictures over 3 ms past their moment: 2 from pairing (the slowest
  7.6 ms), 4 the submit (up to 24.8 ms), the rest after fields the game finished late (flips 2,594 to 2,595, 6,213,
  6,279, 6,347 to 6,348, 9,773: their finishing task began 4 to 15 ms after the field's end). 85 camera cuts. No
  measurement of their fights before the changes.
- **Left:** one pairing still slow (14.1 ms at flip 1,209, 2,250 edits: not one list inside the other); the in-between
  renderer's submit waiting 14 to 20 ms (flips 920 and 1,008: its command buffers behind the main renderer's frame
  change); a few pictures 4 to 7 ms late with ordinary parts (the usual moment's margin).

## Memory grown mid-fight (2026-12-15)

The benchmark's replays (the user's 7 recorded fights, windowed and silent) were searched for what makes in-between
pictures late, by each picture's parts (`BT2_EARLY_TIMES_LOG` with the GS thread's busy, processor and paused times;
the presenter's picture line with due, taken and GPU done). Of 165 gaps more than 2 ms off in one replay: 66 early
in-between pictures late because their work was slow (the in-between renderer's GS thread 8 to 15 ms instead of
about 6), 47 pictures whose GPU work or copy finished late, 19 the usual moment's margin.

- **Found:** the slow frames repeat at the same flips in every replay (fight 1: 2,220, 2,353, 2,509, 2,832). At each,
  a renderer's GS thread got a new 64 MB block of GPU memory from the driver: Granite calls `vkAllocateMemory` (2 to
  6 ms) under the device's memory lock, so every thread allocating or freeing GPU memory waited too. Freed blocks are
  only recycled at the same size and kind, and memory only grows during a run.
- **Kept** (`gs/gpu/gpu_memory_reserve.*`, Granite patch `granite_memory_reserve.patch`): Granite counts each kind
  of block (size, memory type, allocation mode) and the most of each in use during a fight. At the game's load before
  a fight (its loading waits come about 4 flips before the first fight frame) a thread of its own makes the blocks
  ahead, outside the memory lock, up to what fights used so far plus a spare of each kind; the game's thread waits for
  it at that load (up to 0.25 s; without the wait the fight's first frames still grew 17 blocks). A spare taken
  mid-fight is made again at once. Five seconds after a fight's last frame the free blocks go back to the driver; the
  reserve made at a menu's load is held until a fight has been. Before a session's first fight the start is the most
  the user's 7 fights used at 16x with HD (in 64 MB blocks: render targets 21 plus 2 of 68 MB, buffers 18, textures
  12, host-visible 6 and 7, 2 more), the super-sampled kinds scaled to the setting; about 4 GB. The user: aim at
  about 6 GB of video memory in use, more only where needed (`reserve_max_bytes`, never past three quarters of the
  budget). Only with 60 fps fights on. `BT2_GPU_MEMORY_RESERVE=0` turns it off.
- **Measured:** blocks grown mid-fight in a full replay from about 12 to 17 in fight 1's start alone to 2 over all 7
  fights (272 made ahead, none capped by the aim). Fight 1's first 40 s (flips 1,918 to 3,150), alternating runs: more
  than 2 ms off 28 and 30 without, 17 and 22 with; gaps over 1.5 fields 3 and 3 against 1 and 2. At the four slow
  flips the in-between GS thread's work dropped by about 5 ms (2,509 15 to 9 ms), but 2,220, 2,353 and 2,832 stay
  slow (20 to 33 ms): heavy frames, not memory. The fights' load before the fight takes about 0.2 s longer. All 7
  fights: 99.17% within 1 ms of a field, 17.0 a minute more than 2 ms off, 12 longer than 1.5 fields: within the
  replays' spread (99.10 to 99.27%, 13.3 to 18.0 a minute, 6 to 16).
- **Left:** the slow in-between work at heavy frames (the second renderer's GS thread; 103 of the replay's late
  pictures), GPU work or copies finishing late (about 45), fight 4's first 0.3 s.

## GPU memory calls without waits (2026-12-15)

- **Found:** the longest gap of nearly every fight in the benchmark (29 to 37 ms; fight 1's flips 2,830 and 3,744,
  fight 2's 6,288, fight 3's 8,545, fight 6's 17,142, fight 7's 22,531, the same flips in every replay) was a GS thread
  holding Granite's memory lock for 19 to 21 ms while the other renderer waited on it. Timing every hold of the lock
  showed what: not a new block (the reserve covers those) but a recycled 64 MB host-visible block mapped again. Granite
  unmapped such a block when it was freed and mapped it at its next use (`vkMapMemory`, 19 to 21 ms here), and the
  reserve's blocks were never mapped ahead. Freeing (`vkFreeMemory`, up to 150 ms for many blocks) also ran under the
  lock.
- **Kept** (Granite patch `granite_memory_without_waits.patch`, the user: a wider fix rather than the one map): no
  driver memory call that can take milliseconds runs under the memory lock on a renderer's thread. A host-visible block
  is mapped once, from its making to its freeing: kept mapped while recycled, and the reserve's blocks mapped on the
  reserve's thread as they are made. Memory freed under the lock is only queued; the lock's holder frees it after
  letting the lock go. Only a new block a fight did not have ahead still gets memory under the lock.
- **Measured** (full windowed silent replays of the 7 fights, diagnostic lock timing on): no hold of the memory lock
  over 2 ms during any fight (before: 2 in fight 1's first 60 s alone, 18 to 21 ms); the three left are in menus.
  All fights, two runs: 99.25% and 99.30% within 1 ms of a field (baseline run 99.04%), 13.9 and 12.5 a minute
  more than 2 ms off (20.2), late in-between pictures with slow work 68 and 69 (106). Long gaps (over 1.5 fields) left: fight 4's first 0.3 s (11 and 14) and 5 at
  fights' first seconds or now and then.
- **Left:** fight 4's first 0.3 s; the in-between renderer's GS thread at heavy frames (its time follows the frame's
  draw data, about 4.3 ms a MB of non-texture GS data, texture uploads about 1.1 ms a frame: no single hot spot in its
  profile); GPU work or copies finishing late.

## Fight starts: the graphics card slow for a while (2026-12-15)

- **Found** (the benchmark's windowed silent replays to flip 10,700 with `BT2_GPU_PASS_TIMES`; the presents log of a
  full replay): fight 4's first 0.3 s at 30 pictures a second is not late in-between work. Its in-between pictures
  (flips 10,641 to 10,652) were drawn 2 to 4 ms before their fields; each picture's GPU work and copy then finished 25
  to 33 ms after it was handed over (a few ms usually), the presenter's queue of three filled, and the in-between
  pictures were replaced by the frames' own (`latency.log.replaced`): an even 33 ms between pictures. The main
  renderer's GPU time is 20 to 27 ms a frame from flip 10,634 to 10,653, then 12 to 14 ms for the same shot.
- **Not the content:** the same tiny passes (one primitive, frame buffers `1f6`/`1f8`) take 0.009 ms at every fight's
  start and 0.005 ms later: two levels, a factor of 1.8, as the whole frame. The slow level lasts 0.7 s at fight 4's
  heavy start (20 ms a frame), about 11 s at fight 1's light one (7 to 13 ms), 1 to 13 s at the others. A PS2 frame at
  16x should take about 12 ms on this card, not 20 to 27 (the user: "it should not be GPU bound, this is a PS2 game").
- **Ruled out** (the same replay to flip 10,700, one change each): HD textures off, the GPU memory reserve off
  (`BT2_GPU_MEMORY_RESERVE=0`), a light constant GPU load from another program (`vkcube` uncapped): the same 0.009 ms
  level, the same 20 ms frames and 11 to 14 long gaps.
- **Likely:** the card's clocks. After a light stretch (a menu, a load, the fight's intro at about 4 ms of GPU work a
  frame) the driver lowers them, and the card's own measure of load at 60 fps (short bursts, two renderers) raises them
  late. Not confirmed: no clock reading here (the AMD PresentMon has none) and no heavy load from outside the game.
- **Confirmed** (`BT2_GPU_BUSY`, the same replays): a fixed shader chain run alone on the GPU after each flip takes
  0.87 ms in every menu, load and fight intro and 0.44 to 0.50 ms in fights: the card's shader clock has two levels,
  half and full. Each fight starts at half; full clock comes 10.9 s into fight 1 (frames about 10 ms), 2.1 s into fight
  2, 3.7 s into fight 3, 0.5 s into fight 4 (frames 20 ms at half clock, 12 ms at full). Fight 4's 20 to 27 ms frames are
  exactly the half-clock ones; the clock then ramps over about 0.5 s.
- **What raises it** (a load of the same chain over the flips just before fight 4's first frame): about 10 ms of load a
  flip (some 40% busy) for 2.3 s raised nothing; a saturating load (24 ms a flip, the GPU about 85% busy) started the
  ramp after 0.45 s and reached 1.5 times the full-clock time at the fight's first frame after 1.1 s; full clock 0.5 s
  into the fight (as without it: no gain). The driver raises the clock only near full load, and slowly; once up, fight
  loads (10 to 13 ms a frame) keep it up, menus (about 1 ms) let it fall.
- **What the start frames cost** (2026-12-15, the same replay to flip 10,700 with `BT2_GPU_PASS_TIMES` and
  `BT2_GPU_BUSY`): fight 4's flips 10,634 to 10,653 (meter 0.93 ms, half clock) 21.0 ms of shading and native passes
  a frame in 109 to 137 render passes; flips 10,680 to 10,699 (meter 0.46, full) 12.2 ms in 122 to 138. Most kinds
  are about 2 times slower, as the clock; a few are heavier content in the first second: a 4,096+ primitive pass into
  the frame 3.5 to 4.0 ms (0.24 later, 7.8 times) and large blended passes of 8 to 64 primitives 1.5 to 2.2 ms each.
  The whole run's average: 10.2 ms of GPU a frame (shading 5.7, native passes 2.0, palettes 0.9, texture uploads 0.7,
  VRAM copies 0.5, binning 0.2). With two renderers at 60 fps each picture has about 16 ms of GPU: at half clock the
  start frames would need to be 25 to 35% cheaper across the board, not one pass.
- **The BT3 port's lessons** (`work/references/bt3r`, read 2026-12-15): its GPU frame fell from about 17 to 6 ms when
  its shaders were compiled with optimisation (`glslc -O`); its other GPU savings were native post-chain passes (here
  since 2026-10/11, and full-screen layers once per pixel tried and left out, [hybrid plan](HYBRID_RENDERING_PLAN.md)
  4b) and a live change of the super-sampling rate from its menu; nothing on clocks. Here every paraLLEl-GS shader is
  built with `-O` except `vram_copy` (`parallel_gs_ct24_upload.patch`: its SPIR-V is identical to a build without
  `-O`), which the VRAM copies use.
- **`vram_copy` with `-O`: no gain, not kept** (2026-12-15, the same replay twice): VRAM copies 0.490 ms a frame
  against 0.467 without, fight 4's start the same (24 against 25 gaps over 1.5 fields, longest 46.6 against 47.9 ms).
  The driver optimises the shader itself; the BT3 port's gain does not carry over to this card.
- **Dropping in-between pictures early, measured and not taken** (2026-12-15; the Tenkaichi3Decomp port's way: it
  measures each picture's cost and draws only as many in-between pictures a tick as fit in 70% of it): the same
  replay with the in-between pictures rested from fight 4's first frame (`BT2_SIXTY_FPS_SLOW=10630:10633:40`). The
  clock rose as without (the meter from flip about 10,650, full at 10,668), so the lower load does not delay it; but
  the start was no better: 22 gaps over 1.5 fields against 25, the longest 48.8 ms against 47.9. At half clock the
  frames' own pictures (21 to 29 ms of shading and native passes, with palettes, uploads and copies on top) miss
  even 30 a second twice. Dropping in-between pictures cannot help there; only the clock or cheaper frames can.
- **Other ports' in-between pictures** (read 2026-12-15): RT64 (Zelda64Recomp and the other N64 recomps) records each
  frame's draws, matches them between frames, interpolates their transforms by components and replays the list;
  Ship of Harkinian (the Ocarina decomp port) records its matrix operations as a tree and matches them between frames.
  Both are this plan's way 4: an in-between picture costs a whole replay, which their native renderers make cheap.
  The other family is screen-space frame generation from two finished pictures (AMD FSR 3.1's frame generation,
  MIT, Vulkan; inputs: depth, motion vectors, optionally a picture without the HUD; optical flow from AMD's Fluid
  Motion Frames): a few ms at 4K on mid cards instead of a second 16x render. A possible fallback for stretches where
  the card cannot afford the replay (half clock), not a replacement: its pictures are guessed, the replay's exact.
  It would not remove the two frames at fight 4's start whose own pictures take over 33 ms.
- **RT64 on a slow card** (its source, read 2026-12-15): its in-between frames are whole replays as here; before each
  one it checks the time left in the game frame against the average of the frames already drawn and leaves the rest
  out, and a present with a newer one queued behind it is skipped (as this port's rests and presenter). For drivers
  that lower the clock too eagerly it has an idle thread: one 1 x 1 x 1 compute dispatch a millisecond, never
  waiting for the renderer. **Tried here and not kept** (2026-12-15, a prototype thread on the main renderer's device,
  the dispatch sent at once with a fence, the same replay to flip 10,720): the meter stayed at half clock through the
  menus, loads and intros (0.87 to 1.0 ms, as without) and fight 4's clock rose as without (from flip about 10,650);
  its start the same (24 gaps over 1.5 fields against 25, the longest 47.7 ms against 47.9); at full clock the meter
  read about 0.57 ms against 0.46. Fights 1 to 3 had 7.5 pictures a minute over 2 ms off against 20; the user, watching,
  found it smoother. Four more runs of the same build through fights 1 to 3, alternating without and with it: 9.5,
  12.3, 11.8 and 11.0 pictures a minute over 2 ms off, 2, 2, 2 and 4 gaps over 1.5 fields, full clock 59, 56, 59 and
  58% of the fight flips: no difference; the first baseline's 20 was the outlier. This card's driver keeps the low clock until
  the load is near full (40% raised nothing, about 85% did).
- **The BT3 projects on clocks:** neither BT3-Recomp nor Tenkaichi3Decomp's port touches the graphics card's clocks
  or asks the system for GPU resources; their GPU savings are native renderers whose cost follows the resolution
  multiplier (the port: copies cut to the region a draw reads, 96 to 117 pictures a second at 2x), and BT3-Recomp
  runs the fight logic at half steps (ruled out here on 2026-10-20: the fight must stay as at 30).
- **The user (2026-12-15):** 60 fps must work without changing driver settings; the game itself asks the system and
  the drivers for what it needs. What exists for that:
  - Windows: nothing for a GPU's clock. D3D12's `SetStablePowerState` needs developer mode and fixes the base clock;
    power plans and power throttling are the processor's.
  - AMD: ADLX (`amdadlx64.dll`, installed with the driver; its SDK is MIT on GPUOpen) has manual graphics tuning
    with a minimum clock, a setting of the whole card: set while a fight runs and restored after, and restored at the
    next start if the game ended without it. Its GPU metrics also read the clock, a better meter than `BT2_GPU_BUSY`.
  - NVIDIA: NVAPI's driver profile for the game's executable ("prefer maximum performance"), a setting of the game
    alone; no NVIDIA card here to test it.
  - The game's own load: saturating the card for 1.1 s before fight 4 did not reach full clock by its first frame.
- **Chosen (the user, 2026-12-15):** cheaper frames by native fights, written in full with the ways compared in the
  [native fight rendering plan](NATIVE_FIGHT_RENDERING_PLAN.md), "Revision of 2026-12-15".
- **Earlier, the user's decision then:** keeping the clock up by busy work would mean saturating the card for 1 to 2 s before
  each fight (power, and late intro pictures on the same queue) and keeping it busy enough through intros; the other
  ways are the card's minimum clock set in its driver (the player's own setting), or making the fight-start frames
  cheap enough at half clock (fight 4's start: 20 ms of main renderer work).

## The GPU's load measured; the half-clock reading withdrawn (2026-12-20)

The user (2026-12-20), from their overlay and their own fights: the card's clock is steady and high from a fight's
first frame, its load about 90%, and fights still stutter; 90% is not reasonable for a PS2 game on this card. Measured
the same day on the benchmark's windowed silent replay (to flip 10,800, the build of 2026-12-15 evening with
`screen-layers` on), with the card's own clock and activity from its driver (`tools/perf/gpu_clock_log.py`, every
50 ms) beside `BT2_GPU_BUSY`, `BT2_GPU_PASS_TIMES` and, in a second replay of fight 1, both renderers' raw GPU
timestamps (a local diagnostic, not kept):

- **The clock is not the cause.** The shader clock stays at 2,400 to 3,300 MHz through menus, loads, intros and
  fights; the memory clock at 2,505. The meter reads 0.53 to 0.55 ms in menus and 0.45 to 0.47 in fights (the clock's
  ratio), never the 0.87 of 2026-12-15. Fight 4's start costs the main renderer 11 to 12.5 ms a frame from its first
  frame (20 to 27 on 2026-12-15). Why the card held a low clock on 2026-12-15 is not known (another program, a driver
  state); it does not come back, so "Fight starts: the graphics card slow for a while" above no longer describes the
  user's PC and the revision of the native fight plan it led to loses its reason (that plan, "Revision of
  2026-12-20").
- **The card is not full.** Fight 1, flips 3,000 to 3,800 (33.3 ms a frame): the main renderer's GPU work 13.2 ms a
  frame on the graphics queue, the in-between renderer's 10.8 ms on the async compute queue, running at the same time:
  the GPU works on either for 14.8 ms of every 33.3 (44%). Windows counts the two queues apart (3D about 50%, compute
  about 40% for the game's process), and the driver's activity (85 to 100%) counts any engine busy: an overlay's 90%
  is the two queues added, not a full card.
- **Where the main renderer's 13.2 ms go:** small blended full-screen passes (under 64 primitives, 48 a frame) 4.0 ms;
  native passes (outline, glow, depth-of-field weight, screen layers; 13.5 a frame) 3.7; palette updates (52 a frame)
  1.5; the 3D passes (64 primitives and more) 1.9; texture uploads 0.9; VRAM copies 0.55; binning and triangle setup
  0.27. The in-between renderer repeats nearly all of it (10.8 ms).
- **What the stutters were in this replay** (fights 1 to 3, 99 pictures more than 2 ms off a field, about 25 a minute,
  by the picture line and the early-times log): 65 early in-between pictures whose processor-side work finished late
  (their blend 3.2 ms median, 10.5 at the 90th percentile, against 2.1 and 4.2 for those on time; the second GS
  thread's processor time 9.7 and 15.9 against 7.9 and 9.5); 18 pictures whose GPU work or copy finished late; 11
  with a usual completion already high; 5 lists streamed late. The longest gaps (26 to 28 ms, fight 1) are main
  pictures with a high usual completion.

**The revised way to fewer stutters** (decided by these numbers; the user's decision on it is open):

1. **The in-between picture's processor work first** (two thirds of the late pictures): find why its blend and its
   GS thread take 2 to 5 times their usual time on the late frames (heavier lists, the threads' below-normal priority
   under the PC's other work, page faults), then make that work cheaper or earlier: the threads' priority while a
   fight runs with free cores, the blend begun as the list streams, the repeated 1.95 MB of texture uploads a frame
   kept from the second renderer.
2. **GPU work finishing late** (a fifth): the card has room, so a late picture is one queued behind the other
   renderer's work, not one the card cannot do. The in-between renderer's work and the pictures' copies ordered by
   when each is due (queue priority, submission order), measured by the same timestamps.
3. **GPU efficiency for headroom** (the user's point, and weaker cards): the native passes (3.7 ms, more than the 3D)
   measured one by one and made cheaper; palette updates (52 a frame, 1.5 ms); the in-between renderer's duplicated
   uploads and palettes. Native fights (the native plan's steps) continue only where they cut these measured costs.
4. **Every step measured the same way:** the benchmark replay with `gpu_clock_log.py`, the picture line and the
   early-times log, by cause; and in the user's own play, which is fullscreen at 4K where this replay was windowed.

### Step 1 looked into (2026-12-20): the in-between picture's processor work

- **The budget:** each fight frame's list comes 15.3 to 15.6 ms before its field's end; the early in-between
  picture's processor work then takes 7.5 to 14.3 ms on frames shown on time (10th to 90th percentile), 10 to 21 ms on
  late ones. The moment pictures are shown already follows the 99th percentile of the last 120
  (`host/usual_moment.h`), so the late ones are its tail.
- **Its critical path is the second renderer's GS thread:** the in-between thread blends (about 2 ms) and runs VIF1/VU1
  (2 ms), then waits for that thread to drain (about 6.5 ms; 22% of its time). That thread works about 8.5 ms a
  picture: paraLLEl-GS's intake 39% of it, the texture names and HD lookups 20%, Vulkan recording and the driver
  20%, the sink's packet check 8%, the palette painter 4% (sampled, fight 1). The main renderer's GS thread is as busy
  (33% of its time against 29%), so the second renderer's dropped texture cache is no large part.
- **Late frames carry the same data:** GS bytes sent (about 3.9 MB), list length and edits as on time; the GS
  thread's processor time does not follow the bytes (correlation 0.04).
- **Not scheduling:** the in-between thread and its GS thread at above-normal priority (four alternating runs of
  fights 1 and 2): 18.0 and 10.8 pictures a minute more than 2 ms off at normal, 15.1 and 11.5 above; within the runs'
  spread. Not kept. In those runs the late frames' GS thread was off the processor 0.1 ms (median).
- **Kept:** the early-times log's `processor` (the in-between thread's processor time for the frame) and `sent_kb`
  (GS data handed to the second renderer).
- **Less work does not mean fewer late pictures.** The bound of the largest cut (the second renderer without its
  texture names, an experiment: wrong textures, right timing; fights 1 and 2): the picture's processor work 10.6 to
  7.8 ms (median), 14.7 to 11.7 (99th percentile), its GS thread 8.3 to 5.5 ms; yet 26 early pictures late against
  34 and 22, 12.6 pictures a minute more than 2 ms off against 18.0 and 10.8. The moment pictures are shown follows
  the recent 99th percentile plus a margin (`host/usual_moment.h`), so a faster pipeline only shows them earlier
  (1.2 ms); about 1% stay late whatever the speed. Splitting the GS thread in two stages (sink and names ahead,
  paraLLEl-GS behind; the names' answers queued per piece, since the sink already hands paraLLEl-GS pieces that end
  before every change the names follow) would buy about 1 ms of input lag, not fewer stutters: not built.
- **Done: the early moment's margin 3 ms** (1 ms before; `gs/gpu/in_between_frames.h`, `BT2_EARLY_MARGIN_US` for
  comparisons). Two replays of fights 1 and 2 each way: early pictures late 34 and 22 against 11 and 13; gaps more
  than 2 ms off a field 18.0 and 10.8 a minute against 8.7 and 8.7 (fight 1: 17.0 and 12.8 against 4.8 and 5.8); by
  cause, in-between work late 59 against 21 in all, the other causes about as before. Cost: fight pictures shown 2.2 ms
  later (the moment's median -1.5 and -1.9 ms against +0.3 and +0.8 after the field's end). **2 ms tried** (the
  user's request, two replays): early pictures late 19 and 19, gaps over 2 ms 13.7 and 11.2 a minute, in-between work
  late 28 in all, the moment's median +0.2 and -0.5 ms: most of 3 ms's lag for under half its gain; 3 ms kept. Left:
  fight 2's gaps (about 15 a minute either way: GPU or copies late, usual completion high), and the longest gaps.

### Further ways, surveyed (2026-12-20)

What is left after the 3 ms margin (fights 1 and 2 replayed, two runs: about 24 gaps more than 2 ms off a field each),
measured the same day with one replay each (pipeline compiles logged with their flips, native passes timed by name; both
local diagnostics, not kept):

- **Pipelines compiled while drawing:** 8 or 9 a session; in the replay three at fight 1's first frame (flip 1,915), one
  at 1,997, one at 2,459, all the native passes' own (with their specialisation constants), which the warm-up list does
  not hold. A few ms each on a warm driver cache, far more after a driver update.
- **The game's GS readbacks at fight starts:** flip 2,216 (the readback at 2,215) leaves a 25 to 27 ms gap in nearly
  every replay; the other readback moments now and then (fight 2's 6,389).
- **GPU work late:** 3 to 7 pictures a run; every queue is made at the same priority (Granite, 0.5).
- **The main renderer's GPU, 10.4 ms a frame** (the in-between renderer about as much): 74 small textured full-screen
  passes 4.2 ms, the 3D 1.4 (4,096+ primitives) and 0.8 (64 to 511), glow 1.4 (1.5 a frame, effects and super
  attacks), the outline's ink-band 1.0 and ink-edges 0.7 (once a frame each: 3.4 ms of GPU a frame with both
  renderers), screen layers 0.27, depth-of-field weight 0.15. The GPU works 44% of the time: these matter for weaker
  cards and for power, little for this PC's stutters.

The ways, by gain against effort:

| Way | Removes | Effort |
| --- | --- | --- |
| 1. The native passes' pipelines compiled ahead (in the warm-up list or at their programs' preparation) | the compiles at a fight's first frames; long ones after driver updates | small |
| 2. The readback moments' main pictures (what the picture at a readback flip still waits for) | the 25 ms gap at flip 2,216 and its kind (19 readback moments in the benchmark) | medium |
| 3. The in-between renderer's queue at a higher priority (Granite patch) | some of the late GPU work | small; its effect on this driver unknown |
| 4. The outline passes made cheaper (1.7 ms a frame a renderer) | GPU load, weaker cards | medium |
| 5. The effect chains native ([native fight plan](NATIVE_FIGHT_RENDERING_PLAN.md), B) | GPU load (4.2 ms a frame a renderer) | large |
| 6. The GS thread in two stages | about 1 ms of input lag | large |

### The ways tried (2026-12-20, the user: "do all of them now")

Each on replays of fights 1 and 2 at the user's settings, windowed and silent.

1. **Done: the pipelines the list lacked, recorded** over the whole benchmark (`BT2_PIPELINE_RECORD`): 10 new lines in
   `gs/gpu/pipeline_list.inc`, the native passes' among them. Compiled while drawing: 2 a session (both at the start's
   first frame) against 8 or 9, of which 5 in fight 1's first seconds.
2. **The gap at flip 2,216 is a camera cut, not the readback.** At a cut the frame's own picture goes out at the
   in-between picture's moment and again a field later (`entry_probe.cpp`, "presentMain"); that frame is the one that
   puts the game's whole-screen copy back (the fade after the readback), and its main picture finished 3.7 to 4 ms after
   that moment in three replays (25.7, 27.2, 21.7 ms; then the repeat 7.7, 6.2, 11.8 ms later). A late GPU picture, so
   way 3's; nothing changed.
3. **Tried, no change: the in-between renderer's queue at priority 1.0** (Granite's are all 0.5): 7.6 and 7.6 gaps more
   than 2 ms off a minute against 8.6 and 7.6 at 0.5 (four alternating replays, with ways 1 and the 3 ms margin); GPU
   or copies late 7 and 4 against 6 and 3. Reverted.
4. **Tried, no gain: ink-band reading each edge sample once** (36 reads a pixel at 16x instead of 144, the GS memory
   identical in its unit test): 1.13 ms a frame against 0.99 in a run where every pass was 5 to 10% slower; no gain
   beyond that. Its array indexed at run time likely spills to memory. Reverted; the pass's cost is elsewhere (its 16
   sample writes and resolve per pixel; a fast path for pixels without edges near them is the next try).
5. **Looked into: what the native layers refuse** (`screen-layers`, which runs a layer for about 0.04 ms where the
   renderer takes 0.2 to 0.7 at 16x; a refusal log by rule, weighted by area, fights 1 and 2, both renderers): filtered
   or replaced textures 11.2 G pixels (the blur and bloom chains), passes reading the frame they write or with more
   than one frame 7.6 G, super-sampled textures read resolved 6.9 G, passes under a screen 4.2 G. The costly passes a
   frame: two at 0.72 ms (a layer over frame 0x70, one of 8 into 0xE0), then 0.33, 0.32, 0.27, 0.21. Each kind needs
   the renderer's choice of how a sprite reads a super-sampled texture, which triangle_setup.comp makes on the GPU by
   a blur heuristic: the native fight plan's step B at full size, not a quick rule.
6. **Not started: the GS thread in two stages.** Its bound (above) is about 1 ms of input lag and no fewer late
   pictures.

**Ways 5 and 6 bounded (2026-12-20, the user: "check 5 and 6").** With the 3 ms margin and the completed pipeline
list, two replays of fights 1 and 2 each, gaps more than 2 ms off a field a minute:

| Run | Gaps a minute | In-between work late | GPU or copies late | Shown (median after the field's end) |
| --- | --- | --- | --- | --- |
| As is (16x) | 8.6, 7.6 | 11, 10 | 6, 3 | +1.5, +0.6 ms |
| 4x super-sampling: way 5's bound (the GPU's shading a quarter) | 13.7, 10.1 | 19, 9 | 12, 4 | +2.1, +1.6 ms |
| Second renderer without texture names: way 6's bound | 8.3, 11.2 | 12, 10 | 3, 9 | -1.6, -0.5 ms |

Neither bound has fewer gaps: less GPU work does not make the GPU's late pictures fewer (they follow the queues'
timing, not their load), and a faster GS thread moves the shown moment about 2 ms earlier with as many late. So way
5 is worth it for GPU load and power (weaker cards), not for this PC's stutters; way 6 for about 2 ms of input lag
only. Neither is started; the stutters left are the timing tail of both renderers, for the margin and the presenting.

### The native passes' GPU cost (2026-12-20, evening; the user: "they should not cost this much")

Fight 1, flips 3,000 to 3,700, the main renderer at 16x (before, after): native passes 3.85 and 2.64 ms a frame; the
whole frame 9.88 and 8.71 ms.

| Pass | Before | After | What it was |
| --- | --- | --- | --- |
| ink-band | 1.00 ms | 0.07 ms | the sample count read at run time: per-sample arrays in memory; 9 neighbour reads per sample |
| ink-edges | 0.73 ms | 0.43 ms | the resolve's samples at run time; the scratch buffer written 16 words apart per lane |
| glow | 0.80 ms a call | 0.54 ms a call | texture reads per sample: now shaded per 2 x 2 samples at 16x (the user: "looks fine") |
| screen layers | 0.28 ms | 0.27 ms | |

Output unchanged (GS memory compared at every flip with synchronous readbacks). Late pictures unchanged within the
runs' spread. Left for GPU load: glow's shading per sample (a cheaper rate would change its look: the user's eye), the
blur and bloom chains' full-screen passes at 16x (about 2.7 ms a frame: the native fight plan's step B), and about 23
small passes a frame of which most go to small buffers at blocks 0x1F6 to 0x1FC (about 0.5 ms; which of them, if any,
are the HUD's is not measured: the HUD draws into the frames among other layers).

**Then glow and the HUD (the user: "do both"; "most of the stutters happen when the glow pass is active").**
- **The HUD costs nothing measurable:** its pieces collapsed to points (a local experiment at the widescreen HUD's
  hook) took about 1.2 passes a frame away and no GPU time beyond run noise (7.71 against 7.45 ms a frame).
- **Glow, per call in fight 1 (16x):** 0.80 ms; without its texture reads 0.50; culling triangles per tile, loading
  the samples otherwise or unrolling its loops no gain; reorganised to shade after the depth test 0.77 (exact);
  shaded per 2 x 2 samples 0.54; once per pixel 0.48 (game-pixel blocks). The heaviest super-attack frames (fight
  3, flips 9,945 to 10,317) spend 5.5 ms a renderer in glow. Kept: per 2 x 2 samples at 16x, per sample at 4x
  (`shaders/glow.comp`); pictures of flips 9,945, 10,009 and 10,310 both ways at 4x the output resolution in
  `work/frames/glow-quad/` differ in the water's shimmer, slightly blockier up close; the user: "looks fine".
- **Late pictures against glow:** over all 7 fights, 0.24% of frames without glow had a late picture, 0.33% with
  glow under 1 ms, 0.36% with 1 to 2 ms and 0.30% with more. With the cheaper glow, all 7 fights: 7.8 late
  pictures a minute against 11.1, but fights 3 and 4 repeated gave 15.2 and 11.4 against 12.5 and 10.1: the
  runs' spread, no gain. Glow frames are not where the replay's stutters are; the user sees them in fullscreen
  play at 4K, which the windowed replay may not reproduce.

### The glow stutter found (2026-12-21; the user: "the most noticeable ones")

- **The cause is processor work.** In fight 3's super attack (flips 9,709 to 9,741) the in-between picture's blend
  took 8 to 10 ms a frame (2 to 2.7 usually) and its picture was ready 1.5 to 3.8 ms after its field's end; from
  flip 10,453 it took 47 to 51 ms, 60 fps rested twice (90 flips each) and the fight showed 30 pictures a second for
  6.2 s. Same in the replays of 2026-12-15 and 2026-12-20 and in this one. Sampled (in-between thread, flips 9,700 to
  10,460): about half its processor work was `blendGsPackets` and the `std::max` of its inner loop.
- **Why:** a glow's layer is one DIRECT block of about 1,720 triangles of one kind. Each newer triangle was tried
  against every older one of its kind whose first vertex lay within the 128-pixel limit across (about 236; half
  already taken), re-reading the packet words each time: 430,000 tries a frame. The frames from 10,453 have no
  unpacks at all, 9,547 blended vertices.
- **Done:** positions read once per block; candidates taken outward from the triangle's x, stopped where the x alone
  is farther than the best found; the same choice and tie rule (`vu/gs_packet_blend.cpp`). Byte-identical output on
  the 19 dumped pairs (`BT2_VIF1_DUMP`, flips 9,710 to 9,717 and 10,449 to 10,460); 8.2 to 1.5 ms and 47 to 2.1 ms.
  Replay of fights 1 to 3: fight 3 at 60 fps throughout, glow frames' blend 7.8 to 2.3 ms (mean, flips 9,700 to
  9,745), their pictures ready 4.0 ms early instead of 0.8 ms late.
- **Why it was missed:** `latency_report.py --fights` splits fights at breaks of in-between pictures over 3 s, so the
  6 s at 30 lay between "fight 3" and "fight 4"; and a frame without an in-between picture is shown twice, so its
  gaps look even. The report now lists such pauses; the unpaired log (`BT2_UNPAIRED_LOG`, "older frame not drawn as
  it came") counts the frames.

### The destroyed Namek's flicker found (2026-12-21; the user: "fix the namek flicker")

Reproduced in the CPU fight on stage 15 at 1x (flips 700 to 920, main and in-between pictures snapshotted; the
benchmark's fights 2 and 4 are on this stage): some in-between pictures showed whole bands of glowing lava over
the ground where neither frame around them has lava (flip 912: bands 20 to 80 pixels tall across half the screen).

- **Where:** GS memory of the in-between renderer peeked before each transfer (`BT2_IN_BETWEEN_GS_PEEK`): equal in
  kind to the main renderer's after the ground's two passes, the depth and bloom chain and the cooling map's overlay;
  the bands appear at one VIF1 DIRECT block the game builds itself (about 900 GS units a frame, 91 KB: lava decals,
  sparks, the fountains, and the lava plane: about 260 triangles of a tiled lava texture, up to 190 pixels wide,
  depth-tested against the ground without writing depth, so it shows only where it lies in front of the ground).
- **Cause:** the GS packet blend (`vu/gs_packet_blend.cpp`) left the lava plane at the newer frame's place while the
  ground, drawn by VU1, moved halfway: wherever the halfway ground lay behind the unmoved plane, lava showed. Two
  reasons: (a) units sharing a vertex position moved together or not at all, and some 85 of the plane's triangles
  are clipped anew each frame (no partner), so the whole plane stayed; (b) the pairing by nearness took a
  neighbour for about 40% of the block's units when the camera moved more than half their spacing.
- **Done:** each unit also records its vertices' places on the texture (S/Q, T/Q in 1/128 of the texture, or UV in
  2-texel steps); a unit is paired first with the nearest alike unit at the same place (within one step), then by
  nearness as before. A mesh (units sharing positions, across blocks) moves when at least half its units have a
  partner and one of them was paired at its texture place (geometry the game projects again); a shared position
  moves as its best-paired unit's vertex there, a vertex no paired unit has as the mean of its unit's others or of
  its mesh's, so a clipped triangle follows its mesh without a crack. Where paired units share a position but came
  from different older positions, the minority loses its partner (the plane's tiles repeat their texture places
  175 pixels apart). Effects paired by nearness alone move only whole, as before.
- **Tried and left:** places as a hash in 1/32 steps (a coordinate's float rounding crossed steps: no change); a
  match at the texture place without the corners-alike check (a hit's sparks share one sprite's place and took
  each other's: flip 829).
- **Measured** (the scored pixels of each in-between picture unlike both neighbouring frames within 12 pixels'
  move, flips 700 to 918, the committed build against this one): 75,711 against about 72,000 in all; flip 912
  1,262 to 286 (the bands gone), 725 993 to 59, 853 7,338 to 3,530, 789 392 to 32; small increases of 100 to 200
  at 718, 747, 758, 777 and 854: thin slivers of lava at the screen's left edge. Flips 704 to 716 score as before
  (about 1,000 to 2,500 each, in both builds): a fast camera move where the lava plane's thin slivers and the
  fighters' poses differ; not taken further. The blend's cost on the heaviest glow frames (`work/vif1-glow/`) 1.25
  to 1.54 and 2.13 to 2.56 ms a picture. **Seen by the user the same day: slightly better, not fixed.** Open.

### The destroyed Namek's fountains, and what stands still in the world (2026-12-21; the user: "also fix the namek flicker now")

Reproduced in the benchmark's fight 2 (flips 6,450 on, the destroyed Namek) at the user's settings, main and in-between
pictures side by side. Single in-between pictures drew the lava fountains wrong: at flip 6,452 one split in two and joined
to the next by a slanted band, at 7,294 one standing as a hard-edged column beside its place.

- **Cause:** the GS packet blend still paired by nearness on the screen what has no texture place of its own. A fountain
  grows a new top segment, whose nearest free older unit is the next fountain's, 90 pixels away; a puff of smoke that
  appears took one that went. And the sky's polygons are each in a block of their own: one more of them (clipped
  anew) shifted the blocks' pairing and left the whole sky at the newer frame's place (7,291, 7,292).
- **Done** (`vu/gs_packet_blend.cpp`): the lists hold both frames' cameras (the camera block's matrix takes the world to the
  screen, depth included), so where the older frame had a point that stands still is known: within 0.05 pixels
  for the lava plane. Units are paired first where they were on the screen, then where the older camera puts them,
  then as before (texture place, nearness; the nearest pairs first, in the world or on the screen, whichever is less).
  What stands still goes through the in-between camera itself, as the stage does, also units without a partner of a kind
  that keeps to the world. A partner more than four times the usual distance for its kind and 16 pixels off is refused. A
  mesh moves by its units that have a say: those without a partner or only clipped anew have none.
- **Measured** (pixels of the in-between picture unlike both neighbours): 6,452 652 to 1, 7,294 1,740 to 0. 7,053 (1,753) and
  7,291 (3,075) are as before and correct: a leg and an arm swung far in a frame, caught halfway.
- **Cost:** the first version took 25 to 45% longer than the committed blend (the user: optimize it). With packed corners in
  a radix sort, candidates by kind, rounding by casts and no division a register it takes less than before, the output of
  the first version byte for byte: 1.36 to 1.90 ms a picture on six Namek lists (1.44 to 1.97 before), 2.30 to 2.60 on
  three of the heaviest glow (2.40 to 2.80).
- **A fault of it, seen by the user in the test window the same day ("the top row of pixels flickered in the first fight"):** the game
  cuts the sky's and the ground's polygons just outside the frame (y -26 and 473.94, x -29.75 and 541.69). Moved with the camera
  such a cut came into the frame: 23 in-between pictures of the benchmark's first fight without sky along the top. A corner on a cut
  line now stays on it. Flips 3,680 and 3,681: the whole top row wrong before, right now; at 3,680, a camera jump in a
  blast, the committed build tore the sky and the ground, this one does not.
- **Tests** (`vif1_blend_tests`): a row standing still under a moving camera with one more in view; a backdrop with one more
  polygon; a backdrop cut above the frame.
- **The CPU fight on stage 15** (flips 704 to 716 and 905 to 916, the committed build against this one): 712 4,276 to 585, 711 3,260 to
  1,252, 912 1,120 to 15, 911 407 to 31; 714 (2,487), 715 and 910 (2,962) about as before, not looked at. **Not yet seen by the user.**

### Next for a whole frame's GPU cost (2026-12-21, the user: a broader GS work for performance)

Fight 1 at 16x, the main renderer's passes (8.1 ms of the 8.7): the game's blur, bloom and depth-of-field chains on
the frame (blended full-screen passes under 64 primitives) about 2.9 ms; native passes 2.0; the 3D 1.8; beside them
palette updates, uploads and copies (about 3 ms, 2026-12-20). The in-between renderer does nearly all of it again.
The two larger ways, each a plan of its own before work: the effect chains native at whole pixels (the native fight
plan's step B), and the in-between renderer reusing the main renderer's uploads and palettes.

**The effect chains examined (2026-12-21; the user: "examine this").** Corrected the same day: the source is per
pixel for the shrinking sprites only ("The effect chains native", below). How paraLLEl-GS reads the game's own
buffers in those passes (`triangle_setup.comp`, from line 678): a sprite that shrinks its texture (a downscale) or
reads it as a blur kernel (additive, no depth test, the render pass marked as a blur) is demoted to the texture's
base layer, one value per pixel; an enlarging sprite (the blend back) reads the resolved layer. So in the blur and
bloom chains every sample of a pixel already reads the same source value, and what costs at 16x is the ubershader
run once per sample (16 times the same texture read and filter) to blend into samples that differ only at edges.
A native chain would read and filter once per pixel and blend that value into each sample's own destination:
the same arithmetic where the source is per pixel, so exact by the outline passes' check (GS memory at 1x after
every flip). What it saves: up to the chains' 2.9 ms a frame a renderer at 16x, less the pass's own cost (the
`screen-layers` pass does an unfiltered layer in 0.04 ms against 0.2 to 0.7). What it does not: the bounds of
2026-12-20 (above, "Ways 5 and 6 bounded") showed a quarter of the shading (4x) gives no fewer late pictures on this
PC; the gain is GPU load (weaker cards, power, heat), not stutters or input lag. Not built in this pass; the native
fight plan's step B is the plan, now with this narrower form: per-pixel sources, per-sample blends, the chains
recognised by the demotion rules above rather than by draw counts.

### The effect chains native (2026-12-21; the user: "build a fix for input lag or the effect chains")

The effect chains were built; the input lag (run-ahead) is untouched.

- **Yesterday's shape was wrong for the costly half.** "Every sample of a pixel reads the same source value" holds
  for the shrinking sprites only. For an enlarging one (the blends back, which cost the most) `triangle_setup.comp`
  clears STATE_BIT_SNAP_ATTRIBUTE: each sample filters at its own coordinate, from the resolved layer when enlarged at
  least twice on both axes, through the renderer's phase table otherwise. Once per pixel would have changed the
  picture. What a native pass saves is the binning and the general shader, not the filtering.
- **`filtered-layers`** (new, on by default; `gs/gpu/native/filtered_layers.cpp`): one bilinear picture from a smaller
  CT32 buffer over at least 448 x 448 pixels of the frame, without depth, at 4x and 16x: filtered per sample from the
  renderer's own texture image, samplers and phase table.
- **`screen-layers`** also takes the 1:1 copies of super-sampled buffers, which the renderer maps sample to sample; its
  smallest area is 448 x 448 (was 512 x 448). Both share `layer_state.h` and `shaders/layer_shading.glsl`. The
  resolve's sums are `precise`: fused multiply-adds moved it by one level.
- **An older fault of every native pass, found by the new test:** when a native pass took a render pass, a texture
  first cached in it never got its texels uploaded, and later draws reused it so. Fixed in the hook
  (`tools/graphics/gpu/parallel_gs_native_pass_textures.patch`). It may be behind "glow without its texture"
  (2026-12-20); not shown.
- **Exactness.** Unit tests (`nativeScreenCopies`, `nativeFilteredLayers`): GS memory with its samples the same as the
  renderer's. CPU fight at 16x, 1,300 flips, both passes on against off: the same after every flip (12,390 and 3,890
  passes ran). The benchmark's fight 1 without HD textures, 3,040 flips: `filtered-layers` the same at every flip;
  `screen-layers` differs at 13 flips (2,991 to 3,001, 3,033, 3,034), as the committed build already does. With the pass
  only splitting the render passes and drawing nothing, memory equals the full pass's at every flip: the difference is
  the renderer's own result changing with where its render passes break. At flip 2,996 20,152 pixels by up to 25
  levels, faint, in a beam's light on the ground. With HD textures two runs of one build differ, so nothing exact can
  be said there.
- **GPU time**, main renderer at 16x and the user's settings, fight 1's flips 3,000 to 3,700, headless, two alternating
  pairs: 7.36 and 7.39 ms a frame before, 5.98 and 5.59 after (21% less). The in-between renderer draws nearly the same
  again; not measured.
- **Pictures in a window** (fight 1 to flip 4,000, silent, in the order before, after, after, before): gaps more than 2 ms
  off a field 25.9 and 22.5 a minute before, 19.9 and 19.0 after; within 1 ms of a field 98.8 and 98.9% against 99.1
  and 99.1%. No regression; two runs each of one fight are too few to call it a gain (the runs of one build spread as much
  on other days).
- **Left to the renderer:** the small blur buffers (about 0.4 ms) and the depth-tested copy into the depth buffer's
  memory (about 0.17 ms). 2x and 8x super-sampling keep the renderer's way for the filtered layers.

### The margin at 5 ms, and what the slow pictures share (2026-12-21)

- **The margin** of the early moment over the recent 99th percentile (`BT2_EARLY_MARGIN_US`), 3, 5 and 7 ms on the
  whole benchmark in a silent window, two runs each, in the order 3, 5, 7, 7, 5, 3:

  | Margin | More than 2 ms off a field, a minute | Over 1.5 fields | Late by over 1 ms (of 18,006) | Usual moment, median |
  | --- | --- | --- | --- | --- |
  | 3 ms | 12.7, 13.2 | 7, 4 | 49, 38 | 0.39, 0.46 ms |
  | 5 ms | 4.7, 8.9 | 2, 3 | 9, 8 | 2.59, 2.82 ms |
  | 7 ms | 6.3, 7.7 | 5, 9 | 6, 15 | 4.79, 4.72 ms |

  **5 ms is the default:** four fifths of the late pictures gone, pictures shown about 2.3 ms later; 7 ms gives nothing
  more. The gain is there in every fight, so the margin does not adapt. At 5 ms what is left is GPU work or copies
  finishing late.
- **The port's threads do not share cores** (the user asked). A trace of each thread's logical processor (fights 1 and 2):
  the two GS threads ran on the two halves of one core for 0.9% of the time both worked, the in-between thread with
  either for 0.2 and 0.9%. Where one shared a core for a third of a picture its work took about a fifth longer (40 of
  4,900 pictures). The slowest 2% of pictures spent 5% of their time so. Nothing to fix.
- **The slow pictures** (work in the top 2%): the blend, the VIF1/VU1 run and both GS threads all take about 1.3 to 1.5
  times as long at once, in processor time, the main renderer's thread too; they carry about 15% more GS data and come in
  groups in the heaviest passages (fight 2's last 30 s). Fixed pieces of work timed in the same threads (a multiply
  chain, loads, reads over 64 MB) ran at the same speed in slow pictures and others: not the clock, not memory. They
  are not the same pictures from run to run, but for a few (flips 7,292 to 7,302). No single cause to fix; with 5 ms
  they are rarely late.

## Glow between two frames (2026-12-21)

In-between pictures had an effect's place halfway but the newer frame's brightness. Now (`runtime/vu/gs_packet_blend.*`):

- **Colour:** textured, blended triangles get their vertex colours halfway. One that changes by more than 64 of 128 stays the newer
  frame's: a flash the game means.
- **Debris:** in a kind of 8 units and more, a colour found once in each frame pairs the two; when half the kind pairs so, the rest
  are new pieces.
- **Moved textures:** a layer of 8 units and more pairs with one that differs only in its texture's address.
- **The cut frame's corners join nothing.** The game cuts polygons to a frame just outside the screen, so a full-screen flash and the sky
  share its corner. Taken as one mesh, the flash moved with the sky and off the screen for one picture (fight 3, flip 9,895).

## Shadows and the HUD between two frames (2026-12-21, the user's play)

The user: shadows at 30 fps look weird, flickering while dashing, the ki gauge looks wrong as it fills. Reproduced in the benchmark's
fight 1 (flips 2,555 to 2,745: a ki charge, then a dash).

- **Shadows.** The game draws a fighter's shadow into a small map through a light's camera that follows the fighter (a 19-quadword
  block, the matrix twice in its last eight), then lays the map on the ground with a rigid matrix (quadwords 12 to 15 of a 17-quadword
  block). The bones and the second matrix were halfway, the light's camera was not: the shadow lay half a frame's move off its place in
  every in-between picture (6.5 world units in the dash), to and fro at 60 Hz. The light's position now goes halfway too (`vu/vif1_blend.cpp`).
  **Not always, until later that day** (the user: shadows still weird while moving): the light's turn and scale had to be equal bit for bit
  in both frames, but the game works the matrix out anew each frame and its last bits change (-455.00952 to -455.00955). In 3 of 8
  in-between pictures of the dash the light stayed at the newer frame, the shadow 52 map texels off. Now equal within a hundred-thousandth;
  the shadow's place in its map is steady over all eight (31.7 to 31.9 texels from the top).
- **The ki gauge.** Its growing piece moves by a pixel; within a pixel of where the camera would have had it, it was taken for
  something standing in the world and went through the in-between camera: 0.4 pixels down at flip 2,610, its top row gone in that
  picture. Art drawn on the screen (untextured or its texture in texels, all at one depth: in the lists looked at, all of
  the HUD and nothing of the world) no longer goes with the camera or joins a mesh of the world (`vu/gs_packet_blend.cpp`).
- **Three more dashes looked at** (flips 2,945 to 3,000, 3,305 to 3,345, 3,388 to 3,420): the pictures least like their neighbours show the
  fighter caught halfway in a fast move and speed lines the game draws anew each frame. The charge's lightning and arcs change shape
  each frame and stay the newer frame's.

## Order of work

1. **The command stream of a fight frame — done 2026-10-20** (`BT2_VIF1_DUMP`, versus fight, flips 1,000 to 1,003): two successive frames' VIF1 streams have the same structure, all 12,382 VIF codes in the same order (4,292 unpacks, 879 DIRECT blocks, 2,664 program starts, all at address 0). Their data is equal except in about 100 unpacks: 95 blocks of 34 quadwords and 5 of 12, and 150 of the 879 DIRECT blocks. A 34-quadword block holds GIF tags and integer data (quadwords 0 to 21), two 4 × 4 matrices (22 to 25 and 26 to 29: a rotation and a world position each, the two bones of the skinned-vertex program) and constants; between the frames the rotations turn a little and the positions move. The vertex data does not change. So an in-between picture is: the frame's VIF1 stream with each changing bone matrix halfway (rotation by quaternion, position linearly), the 12-quadword blocks (probably the camera) likewise, the DIRECT blocks as in the newer frame (or their positions halfway where they pair). Open: drawing it without disturbing the real frame's GS memory (a second renderer fed with a copy of GS memory at the frame's start, or the frame drawn into spare memory), and the PATH3 data and texture uploads of the frame.
2. **An in-between picture offline — done 2026-10-20.** `BT2_VIF1_REPLACE=<flip>:<file>` swaps a flip's VIF1 list (a copy: VU1 and the GS get it, guest memory does not) for one in which every float that differs between two recorded frames' V4-32 unpacks is set halfway (6,457 words; the k-th unpack of one frame paired with the k-th of the other, since DIRECT lengths differ). The whole 3D frame is one list per flip, shown two flips later (the list sent during flip 1,001 is the picture at 1,003). Result (`work/sixty/between.png`): a clean picture between the real flips 1,002 and 1,003, camera and both fighters' poses halfway, no broken geometry. The game is untouched: game memory equal page for page at field 2,400 with and without it, flip 1,100 pixel-equal. Plain blending of the matrices' components was enough at this motion; fast turns may need the rotations re-normalized.
3. **Live in-between pictures — built 2026-10-21** (`runtime/gs/gpu/in_between_frames.*`, the setting "60 fps battles"). Each frame's GS input is recorded in order (VIF1 transfers with the GS data their run produced, through the runtime's `vif1_running` flag and the sink's `on_input`; all other GIF data). A second paraLLEl-GS renderer on the main one's device draws, on a worker thread from the end of flip F's work, the in-between picture of frames F - 1 and F: the main renderer keeps its GPU state (GS memory with super-samples, and the CLUT) after each flip in one of two slots (`GpuGsBackend::keepState`), the second renderer takes the state from flip F - 1 (`takeState`, cached textures dropped) and runs frame F's input with its VIF1 lists blended halfway on a copy of VIF1/VU1 at frame F's start; a frame without an in-between picture is replayed instead. The probe shows the picture one field after flip F (the frame recorded up to flip F appears at flip F + 1, checked pixel for pixel), so no delay is added. Lists are aligned unpack by unpack (Myers' diff on the codes), because a few pieces of geometry change or come and go each frame; unaligned unpacks are drawn from the newer frame. paraLLEl-GS patches: `parallel_gs_frame_boundaries.patch` (the second renderer's flushes leave the device's frame to the main one, so it can flush from its thread) and `parallel_gs_vram_backup.patch` (the GS memory and CLUT buffers, and invalidating all pages). Checked: `BT2_SIXTY_FPS=check` draws the "in-between" all the way to the newer frame, pixel-equal to the main picture (three moments of a versus fight); in the window a fight holds 30 flips and 60 pictures per second (1,474 of 1,499 fight frames with an in-between picture, the game's thread waiting 28 to 36 ms in all for the worker), plain and with 16x, HD textures and widescreen (work per flip about 24 ms plain, about 30 ms with those of 33). Found on the way: drawing the in-between picture into the state the next frame continues from made the replays drift (the motion blur's copies took it in twice: artifacts the user saw); a host-side save and restore was exact but cost 9 ms a frame, hence the GPU copies. Left: things that appear in a frame (a hit flash, smoke) show one picture early; the user's look in play.
   **Stability, 2026-10-21 (the user: "not stable and causes slight artifacts"; Tenkaichi3Decomp's ways checked):** the bone matrices (34-quadword unpacks, quadwords 22 to 24 and 26 to 28) and the camera's axes (12-quadword unpacks, quadwords 0 to 2 and 4 to 6) are blended as turning, each axis keeping the blended length of its two originals (a plain average shrinks them: the fighters' "2D" look Tenkaichi3Decomp's players reported); no in-between picture across a camera cut (a view axis turning by more than 25 degrees between the two frames; `cameraTurn`); and the in-between picture is never waited for: one not ready at its field is left out. Measured (window, stage 8 versus fight, 1,500 flips): plain 30 flips and about 60 pictures per second, 1,269 in-between pictures shown, 188 camera cuts, 22 not ready; with HD textures the game's thread needs 33 to 40 ms a flip at 4x to 16x (27 to 22 flips per second): HD textures and 60 fps together do not fit on this PC yet (each alone does). Left: the cost of HD textures with 60 fps (both renderers name textures and the HD lookups), the camera-cut threshold (188 cuts in 1,500 flips may be too many), the user's look.
4. **Performance — measured 2026-10-21** (above): on a worker thread; the second renderer replaced by a state copy.
   **2026-10-25: the crash and the threads.** Unpaced (headless) runs with 60 fps crashed with heap corruption within 9 to 20 s, with and without HD textures: AddressSanitizer and a lock check found Granite dropping a used staging block larger than its pool's size without keeping it until its frame ends, so paraLLEl-GS's pending copies held the last reference and freed the buffer and its memory without the device lock, on the second renderer's thread while the main one used the same lists (`tools/graphics/gpu/granite_retired_blocks.patch`; with it, 2,500 flips under ASan with no unlocked free). Each renderer now has a GS thread of its own (`gs/gpu/gs_render_thread.*`, [performance plan](../ee/PERFORMANCE_PLAN.md) item 3): the in-between pictures' thread runs the blended VIF1 lists and checks the GS data while the second renderer's GS thread names textures and draws. Checked: the game state with 60 fps on equals the run without it on all 6,534 fields (state hash), and the main picture is pixel-equal with it on. Measured in the window (CPU vs CPU, Release, 16x): without HD a fight holds 30 flips and shows 2,067 of 2,181 in-between pictures (7.6 ms each); with HD the fight holds 30 flips but an in-between picture takes 15 to 18 ms in that battle (7.5 ms in the gate's fight), longer than the field it has, so almost none is shown: the second renderer's naming of textures is most of it (next: it takes the main renderer's names).
4b. **Flicker and glitches fixed — 2026-10-25** (seen by the user): the blend mixed unrelated data (the game's V4-32 data is streamed in chunks that shift between frames; objects carry copies of the camera's screen matrices), the in-between picture came 9.7 ms after the main one, and the fighters' HD variant could differ. Now rigid transforms and cameras only, with every camera copy blended alike; shown at the next field's deadline while the in-between pictures keep up; drawn palettes reach the second renderer's names one flip late ([vif1_blend.h](../../../runtime/vu/vif1_blend.h), October history). Left: transforms cut in two at chunk edges stay the newer frame's, the user's look.
4c. **HD and 60 fps together — 2026-10-26.** A fight frame's VIF1 list (one transfer of about 600,000 words) comes right after the flip before it, about 33 ms before its own flip, and nothing follows it. The in-between picture of the last two frames is therefore drawn as the newer frame comes: each VIF1 transfer goes, with the input before it, to the in-between thread, which blends and runs it while the game goes on; at the flip only the check that the lists paired and the scanout are left (`InBetweenFrames::hand`, `drawEvents`). Each list is walked once (kept for its turn as the older frame) and the blend's quadword compares are inline (blend 2.65 ms to about 1.3). Making it hold with HD needed the device's frame changes untangled ([performance plan](../ee/PERFORMANCE_PLAN.md) item 3): a frame change (Granite's next frame context) waits for every open command buffer and, under the device's lock, for older GPU work, so (a) the main renderer's paraLLEl-GS flushes no longer change the frame (only our flip, a readback and a picture shown do), (b) the GPU work a frame change waits for is waited for before it, outside the lock (`awaitFrameChange`), (c) the GS threads stand still with their work submitted while the frame changes (`GsRenderThread::whilePaused`) instead of being drained, and (d) pictures are presented on a thread of their own: in a window the driver's present waited about 4 ms for the compositor with 60 pictures a second, holding the device's lock (Granite patch `granite_wsi_end_frame_context.patch`: the frame context ends while the threads stand still, the present after). Measured in the window (CPU vs CPU, Release, 16x, widescreen): with HD the fight holds 29.97 flips per second throughout and 1,941 of 2,335 in-between pictures are shown (before: 30 flips with about a third shown, then 23.6 to 28 flips per second at the first streamed version); without HD 2,079 of 2,335 at 29.96 to 29.98. The GPU is not the limit (the main renderer's picture 9.0 ms with and without HD; the wait before frame changes 0.01 ms). Checked: check mode and replay mode exact with and without HD (5 flips each; replay with HD differs by under 100 bytes at flips 400 and 401 also before this change). Left: an HD in-between picture takes about 18 ms of the in-between thread and the game's thread waits about 4 ms a flip for it at flips (within the frame's slack on this PC); the user's look.
4d. **Slower processors — 2026-10-26** ([performance plan](../ee/PERFORMANCE_PLAN.md) item 4c): the in-between threads run below normal priority; the in-between thread may run up to a frame behind the game (finished frames queue for it; the main renderer keeps three state slots), and a picture finished after its field is left out, so the game's thread no longer waits for it (8.3 s in a fight on 4 cores with 8 threads before, 0.4 ms after); when the game would still wait at more than a quarter of the last 64 flips, 60 fps turns itself off for the run. Check mode with HD still exact. **Heavy stretches rest instead (2026-11-10):** the user's online fight lost 60 fps for the rest of the session after a super attack that destroyed the stage (their log: the game waited at 17 of 64 flips, all in that scene; 17 waits in the whole session, the longest picture 51 ms against 10.8 on average). Now 3 waits in the last 8 flips rest the in-between pictures for 90 flips: those frames are replayed (the recorded GS data only, no VIF1/VU1 run), a steady 30 is shown, and the pictures resume after it; 60 fps turns off only when they rested at over half of the last 1,024 flips (a processor too slow for them). `BT2_SIXTY_FPS_SLOW=<from flip>:<to flip>:<ms>` slows the in-between pictures of those flips to check it: a windowed CPU fight slowed by 40 ms over flips 1,500 to 1,700 rested 3 times, the game waited at 15 flips (0.41 s), and 60 fps stayed on (2,279 pictures drawn in 2,600 flips). Also fixed: a second renderer's names stayed in the main renderer's palette list after it was stopped.
4e. **A flat 60 in fights, and the fighters' blend faults — 2026-10-26** (the user: dips during combat; then a fighter's body texture flickering where it should not be in fast moves). (a) Delayed fights: in a fight every picture is shown a field later, the flip's own held for the next field (`GpuGsBackend::holdPicture`, `showHeld`) and the in-between picture of the job started at the flip before shown at the flip's deadline, each job's picture held in its own slot; an in-between picture has a field more (16.7 ms more input delay in fights only; `BT2_SIXTY_FPS_DELAY=0` the old timing). In the window at 16x with HD, widescreen and the 4x scanout: 3,472 of 3,545 shown (2,999 before), one not ready in time; the pictures' order checked by a log (one picture a field, main and in-between in turn). (b) With nearly every in-between picture shown, its faults were seen: found by scoring 60 in-between pictures of a CPU fight against the two main pictures around them (pixels the two agree on but the in-between picture does not). Three kinds: a piece of a fighter put elsewhere (a transform paired with another bone through the shift search for moved data), the skin torn in fast moves (bones turning past the 45-degree limit left at the newer pose beside blended ones), and a camera cut blended as two far poses. Now: bones may turn up to 150 degrees, and moved data is not searched for (it stays the newer frame's); the score fell from 68,105 to 52,295 misplaced pixels, and what remains above the noise is outlines that really move. (c) The scanout's 4x choice is now made at every flip for both renderers alike (it was skipped at flips without a picture headless). Left: the game's own frames in heavy moments (flip 3360 of the CPU fight: 27.8 frames per second, the game's thread waiting for the main GS thread, which spends about 9% of its time getting command buffers under the device's lock the second renderer also takes, and about 15% naming textures); camera cuts that turn by less than 25 degrees but move far; the user's look.
4f. **Stretched fighters in fast moves — fixed 2026-10-26** (the user: stretching in fast movement, around flip 3,000 of the CPU fight). The in-between picture of flip 2,990 paired the teleporting opponent's afterimage (a translucent silhouette, drawn another way) with the real fighter of the next frame: a huge torn fighter between them. Bone movements in a fight are under 50 units or jumps of 250 to 650 (refused), nothing between, so the bones' rule was not the cause; but about 1,400 of 13,000 aligned unpacks changed without transforms to blend there, against under 1% in other frames. A list where more than 5% did (`sameScene`, `vu/vif1_blend.h`) gives no in-between picture (34 in the 6,000-flip fight, a held frame each). Checked: in-between pictures of flips 2,980 to 3,020 against the main pictures around them, the unit tests.
4g. **Not a flat 60 in the user's play at 16x — open, 2026-10-27** (the user: "60 fps with 16x super-sampling is not 60 fps flat"). The user's last run (`user/last-run.log`, 14:56; fullscreen at window scale 4, so the 4x scanout, 16x, HD textures, widescreen, the HD outline, 60 fps; 125 scene changes and 3,718 other frames, so story or menu-heavy play, not one fight): 3,610 in-between pictures drawn, **3,016 shown (84%)**, 208 fight frames unpaired; **14.5 ms per in-between picture drawn, the longest 44.7 ms**; 1 reported not ready in time, so the others were left out by `keepsUp` (in-between pictures shown only while at least 29 of the last 32 were ready): stretches at 30. The in-between renderer named 115,677 of 298,464 textures itself (the rest taken from the main renderer's names). Against the developer's measurements at the same settings (a CPU-vs-CPU fight `BT2_START_BATTLE=0,1,0`, 3,600 flips, in a window 896 lines high with `BT2_SCANOUT_QUAD=1`, and in fullscreen): about 4 ms per in-between picture, 3,505 of 3,541 shown (99%), 98.5% of pictures a field apart in fullscreen. Those runs did not cover the user's case: claims of a flat 60 at 16x hold for that fight only. That run was made with a stale game program (`bt2-entry-probe.exe` built at 14:45 with an experiment that had been reverted, rebuilt to the committed source at 14:57; the experiment kept the delayed fights, so the 60 fps path was nearly the same). **Next:** reproduce the user's settings in fullscreen with the current build on the content the user played (ask which), find what makes an in-between picture 3.5 times slower there (the screen size and the 4x scanout, the scene, the in-between renderer's own texture naming), fix it or make the cadence fall back to 30 less often. **2026-11-01:** reproduced at the user's settings in fullscreen on a story fight (episode 0's first): 98% of in-between pictures shown, 14.7 ms each, flat 29.97 flips per second; the cost is processor time (blend, VU1 again, the second renderer's GS thread), split in the run's 60 fps line. The user then decided to revise the approach: [native fight rendering](NATIVE_FIGHT_RENDERING_PLAN.md), which also records the flicker the user saw in that run (open).
4h. **Fewer frames without an in-between picture — 2026-12-08; one tear open.** The user still saw drops in fights after
   the shader fix. The presents' log of their fights showed about 150 pictures a minute held for two fields, none late:
   fight frames without an in-between picture by design, which the drop log did not count. Counted by reason
   (`BT2_UNPAIRED_LOG`; the run's 60 fps line): in the user's fight 200 of 3,194 fight frames, 137 scene changes, 51
   lists too different to line up, 9 different transfer counts, 2 camera cuts. **Scene changes:** nearly all refused
   pairs carry no transform at all (stage and effect data reordered between frames, auras), so 4f's 5% is a weak sign;
   with the test off, in-between pictures of a CPU fight's frames refused at 5.0, 5.2, 6.9 and 9.7% were clean by eye (a
   kick exchange, a dash, an aura, a rush), one at 17% tore a fighter's arm (a fighter appearing out of an afterimage),
   4f's case was 10.7%. The limit is 9% now. **Lists too different:** most of them need 2,048 to 4,096 insertions and
   deletions; the limit is 4,096 (`vif1_pair_max_edits`; the search's trace up to 67 MB for a moment). CPU fight
   (`BT2_START_BATTLE=0,1,0`, 3,800 flips): 49 fight frames without an in-between picture (86 before), 24 of them camera
   cuts; the frames that came back clean by eye; pairing and blending 1.63 ms per picture (1.42). **The user's fight
   after it:** 137 of 4,213 fight frames (3.3%; 112 scene changes, 8 lists too different, 14 camera cuts), "feels
   better", **one instance of tearing** (open: not located; next, a fight of the user's with `BT2_SCENE_CHANGE_DUMP` and
   the frames around the tear, then a per-fighter test in place of the list-wide share, so a teleport refuses only
   that fighter's pairs: planned in the [per-piece plan](PER_PIECE_BLEND_PLAN.md), after the BT3 port's approach). The drop log now counts these frames ("not made"). **Per piece, 2026-12-08:** the CPU fight's tear at 3,585 was the game drawing the two fighters in the other order (the alignment by codes paired 78 of 91 constant blocks with the other fighter's); the fighters' meshes now pair by signature and the 9% rule is gone: 41 fight frames without an in-between picture, no scene changes, the former ones clean by eye ([per-piece plan](PER_PIECE_BLEND_PLAN.md), results).
5. **The toggle — built 2026-10-21:** "60 fps battles" on the Display page of the launcher and the in-game menu, off by default, from the next start. The check that the fight is unchanged with it on was done 2026-10-25 (state hash, above). Left: the user's look.

## The user's play report (2026-11-03): flicker, late input, uneven motion

The user played a story fight with 60 fps at their settings: flicker in fights during fast movement (on the fighters or the stage), input that feels late, motion that looks wrong and uneven. Found so far (CPU fight `BT2_START_BATTLE=0,1,0`, headless, pictures in `work/frames/sixty-flicker/`):

- **A flicker found: the Super Saiyan aura over the body.** Every in-between picture showed the far fighter washed over by the aura (the shirt's colour and shading lost), every main picture not; the same without HD, without the `fighters`, `glow` or `dof-weight` passes. It grows with the distance from the newer frame (blend 0.9 and 0.99 look like the newer frame), it comes with the camera's blend alone (bones alone: clean). The aura is drawn from GS packets the game builds itself in screen space (a DIRECT block of separate textured quads: PRIM, TEX0, four RGBAQ/ST/XYZF2), which the blend never changes: it stays where the newer frame has it while the body is halfway. Its depth against the body flips: main picture body 36,764 and aura 35,588 (median; the aura behind), in-between body 31,209 and aura 31,578 (in front). The block has no partner in the older frame (the number of flames changes each frame) and the flames' order is not stable between frames, so pairing them would take a diff by texture and position.
- **Bones left at the newer pose:** about 274 bones a picture, 27 (10%) not blended because the older frame has no rigid transform at the same place; 219 in the whole run turned too far, none moved too far. Most of the 27 have no counterpart (things that appear for a frame or two: at flips 1,004 and 1,005 the fighters' stream has twice as many bones); about 8 a picture have one counterpart at a shifted place within ±32 quadwords (records slide inside the 34-quadword chunks when one before them changes length), about 7 several.
- **Late input is the method's own:** an in-between picture needs the newer frame, so the picture is one field later than without 60 fps (24.5 to 26.5 against 10 ms flip to screen, measured 2026-11-02).
- **Unevenness:** 84% of a fight's presents a field apart (16.7 ± 4 ms) at the user's settings (2026-11-02).
- **Load since the AI pass:** the game's thread spends about 8% of its samples in the rounding helpers (`addTowardZero`, `ps2_fpu_mul`, `ps2_fpu_add`; 3.6% for the FPU before).

**Fixed (2026-11-03): the game's own GS packets blended** (`runtime/vu/gs_packet_blend.*`): DIRECT blocks aligned by their opening tag; each primitive paired with the nearest older one of its kind (tag, PRIM, TEX0, vertex count) whose vertices all moved alike within 128 pixels, its screen position and depth set halfway; primitives that share a vertex anywhere in the list move only all together (the sky's polygons, clipped anew each frame and one block each, broke into shards and then cracks before). Colours, texture coordinates and fog stay the newer frame's. The aura now stays behind the body in every in-between picture (with and without HD); dust and the radar move halfway too. 0.31 ms of processor time per in-between picture. Not yet seen by the user in play.

**How 60 fps feels: measured (2026-11-03, later; fullscreen, the story fight at the user's settings, the game's and the presenter's own timestamps):**

- **No added delay:** a 30 fps fight measures the same flip to screen (26.6 ms median) as a 60 fps one (24.4 to 25.7). The in-between picture goes out a field after the flip's own, before the next flip; the flip's picture is not held for it. (The 10 ms of the responsiveness plan is menus, not fights.)
- **The display:** the user's display runs at 144 Hz (3840 x 2160; it also offers 119.88 and 120 Hz, and VRR). 59.94 pictures a second cannot be shown evenly at 144 Hz: each stays 2 or 3 refreshes (13.9 or 20.8 ms) in an irregular pattern, the unevenness the user saw, and pictures queue in the swapchain (present to refresh 14 to 26 ms). **Built: the setting "Variable refresh rate"** (Display, off by default; `BT2_VARIABLE_REFRESH=1`): pictures presented at once with tearing allowed, so a VRR display refreshes when each comes and holds it exactly its time. Not yet seen by the user; DXGI's frame statistics do not report a VRR display's refreshes reliably, so the user's eyes are the check.
- **Late flips, found and fixed:** the pacer shows every picture at the moment 99% of the last 120 were ready, and in a 60 fps fight 12 to 15% of flips came more than 4 ms into their field (2 to 3% at 30 fps), so every picture waited about 15 ms. Before a late flip one VIF1 transfer took 13 ms instead of 3 for the same data; the same frames at 30 fps took 3.3 ms; the game's thread was running (its user time doubled, no kernel time, no page faults), on one processor, not waiting for the GS threads, and pinning it to a core of its own changed nothing. With an idle-priority process keeping the processor busy the slow transfers vanished (187 to 0 of 1,500 flips): under Windows' Balanced plan the game's core slept between its bursts and started the next one slowly. **Built:** the pacer's wait keeps the game's core awake (spinning instead of sleeping; with 8 logical processors or more, `BT2_PACER_SLEEP=1` the sleeping wait): no slow transfers, the flip's picture handed over 2 ms after the flip instead of 15.
- **The in-between picture's timing, found and fixed:** it is drawn from the next frame's commands and ready about 17 ms after its flip, while the game's thread works on the next field; handed over by the game's thread after that work (25 ms after the flip) it went out 7 ms late and the next flip's picture followed 9 ms after it. **Built:** it goes to the presenter from its own thread the moment it is drawn (`InBetweenFrames::on_picture`, `GpuWindowPresenter::showPicture`, never after a later flip's picture), prepared first and presented exactly a field after its flip's picture as presented; the flip's picture waits until its partner can follow a field later (99% of recent pictures' readiness after their flip). In fullscreen at the user's settings with VRR: 96.7 to 97.3% of all picture intervals within 1 ms of a field (46.8% before), 98.8% within 2 ms; 2,786 of 2,826 in-between pictures shown; 29.97 flips per second. Without VRR the same even presents; flip to screen 11.3 ms median (about 25 before).
- **Tried and left out:** the in-between picture handed to the presenter at the end of the flip's field, scheduled a field after the flip's picture (no gain while late flips set the moment; 9% fewer in-between pictures shown, 2,554 against 2,798 of 2,826); a physical core kept for the game's thread (late flips 13.3 to 12.3%); the game's thread above normal priority (one run without late flips, three with: not the cause); the display at 119.88 Hz (DXGI's statistics inconclusive).

**Fixed later the same day:** the keep-up check counted frames without an in-between picture by design (unpaired lists, camera cuts, scene changes) as late, so a few in a row turned 60 fps off for about 30 frames (the user's recorded session: 8% of fight flips without their in-between picture, in runs up to 45 flips); it counts only pictures still being drawn at their deadline now: 2,826 of 2,826 shown on the story fight.

**The steady judder the user still feels (2026-11-03, end of the pass): GPU completion.** The user, with VRR active (the monitor showing about 60 Hz in a fight): steady judder and input that feels late. Not the pictures: a 60 fps video of six seconds of the CPU fight made from the main and in-between pictures (`work/frames/sixty-video/fight-60fps.mp4`) looks smooth to the user, and the camera's motion splits 50/50 between them (phase correlation, middle half 49 to 51%). Not the present calls: they are even within 1 ms (the user's sessions). But a VRR panel shows a picture when its GPU work is done, not when it is presented: a main picture completes on the GPU **8.5 ms** after the present call (16x, HD; its frame was just drawn), an in-between picture **1.4 ms** after (drawn well before its slot). So the panel shows them about 10 and 24 ms apart: the judder, and the main picture 8.5 ms later than the log says. Tried (not kept): the presenter waiting for each picture's copy fence before presenting; the in-between pictures then a field after the main ones as completed, but the main pictures' completion varies, so in-between to main ranged 7 to 27 ms (57% within 1 ms).

**Built (2026-11-03, the next pass): pictures timed by GPU completion.** The presenter waits for each picture's copy fence before presenting it (`GpuWindowPresenter::run`). A picture shown on its own (a flip's) is presented a steady time after it was handed over: when 99% of the last 120 such pictures were done on the GPU, plus 0.5 ms (`usualCompletion`), their GPU time counted from when the presenter took them (counted from the handover, a picture waiting behind another raised the hold for the ones after it, and the run's start kept about 50 ms of latency until it recovered). The in-between picture goes a field after the main one as presented. Measured in fullscreen at the user's settings with VRR, the story fight, the second half of 3,000 flips, with each picture's GPU end now before its present: 97.1% of intervals within 1 ms of a field (both kinds, MI and IM medians 16.7 ms), 2,826 of 2,826 in-between pictures shown. The cost: a main picture's GPU work ends 7.6 to 16.8 ms after its flip (median 10.4), and it is now held to the slow end, so it reaches the panel 16.6 ms after its flip (median; 10.4 before, unevenly). **Next:** less GPU time per main picture, and less spread, which lowers that hold (the user's settings: 16x, HD, the native passes; the in-between picture's drawing shares the GPU in the same field).

**The presenter's wake-up (2026-12-09, the user's "jerky at times"):** on the user's 144 Hz display at their settings (fullscreen, VRR, the CPU fight), 6.2% of in-between-to-flip gaps and 1.8% of flip-to-in-between gaps in the fight's steady state were off a field by over 1 ms: the in-between picture, handed over about 30 ms and done on the GPU about 11 ms ahead, went out 0.5 to 1.2 ms late, because the presenter's condition-variable wait (ended 1 ms early) woke past its time. Now the stoppable wait ends 3 ms early, a high resolution waitable timer waits to 0.2 ms before, then yielding: 1.7% and 0.4%.

**The user's session with it (2026-11-03): "it feels smoother".** Their recording (`play-with-stats.cmd`, 3,998 flips): in the 60 fps stretches 97.2% of intervals within 1 ms of a field as the panel shows them (99.2% within 2 ms), 2,658 in-between pictures each a field after their main picture, a main picture on the panel 16.7 ms after its flip (median). Outside the fights it showed a flaw: fast loading saturates the GPU (pictures about 60 ms), and those pictures filled the learned hold, so menus after a load waited about 16 ms more for 2 to 4 s. **Built:** pictures handed over in a free run (fast loading, fast forward; `WindowPresenter::freeRun`) are presented when done and are not learned from.

**Latency, found (2026-11-03): the fighters pass shared the graphics queue.** Without 60 fps a main picture is done on the GPU 3.5 ms after its flip; with 60 fps 9.7. The native fighters pass ([native fight rendering plan](NATIVE_FIGHT_RENDERING_PLAN.md)) needs the graphics queue and so kept the in-between renderer there, ahead of the main picture's work on a GPU with one graphics queue. With it off (the user's decision): in fullscreen at the user's settings with VRR, the story fight, the second half of 3,000 flips: a main picture done on the GPU 9.7 ms after its flip with the pass (4.4 without; 3.5 without 60 fps), on the panel 16.7 ms after it (6.9 without); the in-between renderer's GS thread 7.08 ms a frame (6.07 without); 29.97 flips per second and all 2,826 in-between pictures shown either way; 96 to 97% of intervals within 1 ms of a field either way. Fast forward confirmed working by the user.

**The user's match with the fighters pass off (2026-11-03): "the match did feel smooth".** Recorded: 7.5 ms flip to panel in the fight, 96.9% of intervals within 1 ms of a field. In-between pictures are no longer drawn while the game runs free (fast forward, fast loading): its frames go to the in-between thread as other frames, replayed for its renderer's state without a picture (the user's session had drawn 724 there for nothing). Fast forward held through 3,000 flips: none drawn; with fast loading on the story fight: 2,705 drawn and 2,705 shown, 96.5% within 1 ms.

**The bones left at the newer pose, explained (2026-11-03):** in 39 frame pairs of the CPU fight (flips 1,000 to 1,039, VIF1 dumps) 1,281 rigid transforms had no counterpart at their place; 1,218 of them (95%) lie at quadwords 24 to 33 of the fighters' 34-quadword constant blocks. As the BT3 port's notes describe the engine (`work/references/bt3r/docs/NATIVE-RENDER-SEAM.md`: per mesh a constant block of two bone matrices, pivots, light basis, projection and camera, then a DMA CALL into the mesh's prebuilt list), BT2's builder writes 24 quadwords and the unpack of 34 reads on into the packet buffer: the next packet's header and a copy of the next mesh's bones from two frames before. VU1 never reads them: with those ten quadwords of every block set to the largest float (`BT2_VIF1_REPLACE`) the pictures stay byte-identical, while the same with each block's first bone changes the picture. The rest (1.6 a picture) are things in one frame only. Matching bones by their rotation was measured and left out: 2% of its confident choices took the neighbouring bone of a chain. Nothing visible to fix.

**Processor load (2026-11-03):** the EE rounding helpers took about a fifth of the game thread's work in a fight: `std::fabs` had become a call under `fenv_access`, and results near zero and overflows went through the rounding-mode switch though they need none (a product with a zero operand is an exact signed zero; a sum up to the smallest normal number is exact; an overflow ends at the largest magnitude either way). Now 30% less helper time (785 against 1,138 samples in 1,000 flips), the results bit-identical (the FPU tests, with new pairs at both ends of the range, and the gate's battle run). The pacer spins only the last 6 ms of a wait: in fullscreen at the user's settings the game's thread 0.67 of a core instead of 0.98, the process 1.32 cores instead of 1.62, no late flips (sleeping throughout: 9.5% late by over 4 ms; a 3 ms window 0.9%).

**Frames without an in-between picture, looked at (2026-11-03):** the story fight headless at the user's settings, 3,000 flips: 43 fight frames without an in-between picture, of them 6 camera cuts, 12 scene changes, 2 not streamed and 23 whose VIF1 lists do not pair (`pairVif1`, at most 1,024 unpack insertions and deletions). Of those 23: 6 where one list has no unpacks (a list of another kind, at transitions), 10 where 1,759 to 7,707 unpacks appear or vanish, 7 just over the limit (1,115 to 1,574). The last could pair (unmatched unpacks stay the newer frame's), but the alignment (Myers) takes time with the lists' length times the edits and keeps a trace growing with the edits squared, and the slowest in-between pictures already take 20 to 27 ms; not changed, since the user has not reported these single frames since the timing fixes.

**Still open:** nothing reported by the user.

The BT3 decompilation's port (`work/references/t3d/port/src/gs/gs_draw.c`, read for the approach only) pairs a piece by its mesh (model-space vertices, the same every frame wherever it stands in the list), nearest bones among equals, and leaves what the game transforms itself (effects, HUD, 2D) as the newer picture has it, at the same one-field cost.

**The destroyed Namek's lava in the in-between pictures (fixed 2026-11-12; the cause and the fix after this paragraph; 2026-11-11's search first).** On stage 15, with both sides played (`BT2_START_BATTLE=30,0,15` with `BT2_START_BATTLE_PLAYER=2` and both pads scripted), the in-between pictures show bright lava over the near ground that neither frame has (flip 944: 1,935 such pixels); a CPU-against-CPU fight there showed none in 60 flips. Measured: check mode (t = 1) is exact; with the bones and the GS packets not blended and the camera alone blended the lava is there (948 pixels; none blended: 0); with only the camera block before the stage's ground (unpack 40 of the list) blended it is larger (1,990); at t = 0 the picture is not the older frame either (the ground's dark overlay layer, drawn with destination alpha test, TEST 0x4000, lands outside both frames' positions: y 376 against 283 and 239). The stage's unpacks are the same in both lists except the cameras, one header word and the pieces the game culls per camera (the older list had one ground piece the newer did not; putting it back changed nothing measurable, so it was left out). Not found yet: what besides the list's data the overlay's VU1 program reads (VU1 memory kept from an earlier run, or GS memory from the previous frame, since the in-between run starts from the state at the newer frame's start). Tools for it: the probe's `BT2_VIF1_DUMP` of flips 944 and 945 of that run (`work/vif1-namek/`), and the scripts' measure of lava pixels in neither frame.

**The cause (2026-11-12):** the backdrop's polygons are cut at the guard band the game clips to (x 541.69 and -29.75, y -26): a corner on that edge has the same coordinate in both frames while the others move about 34 pixels. The GS packet blend paired a polygon only when all its corners moved alike (within a quarter of the limit of the first corner's move), so these polygons were refused and left at the newer frame's place, and the lava behind them showed where neither frame has it. Now a coordinate the same in both frames is not compared (`vu/gs_packet_blend.cpp`), and such a polygon moves halfway, its corners on the edge staying there (test in `vif1_blend_tests.cpp`). Measured on the run of 2026-11-11 (stage 15, both sides played): the in-between pictures' lava now lies between the two frames' (flip 944: 3,336 pixels, the frames 3,344 and 3,127; before, 1,935 pixels in neither frame); what is left in neither frame is smoke that moves between frames (tens to a few hundred pixels). Waiting for the user's look in play.

**Still present for the user (2026-11-12, after the fix above).** The user reports the flicker on the destroyed Namek is still there, in a build that has the fix (the package `BT2-Recomp-e020708` and later). Open; not investigated again yet. The fix's measurement covered the lava in one run (stage 15, both sides played, flip 944): what the user still sees may be another layer or another case. Not known: what flickers now (sky, ground, lava, fighters), when (constantly, after the planet's destruction, in a super attack), with 60 fps only or also at 30, and the user's settings for it. First checks when taken up: the user's description or a picture, then the 60 fps check mode and in-between pictures on stage 15 at the user's settings (16x, HD, widescreen, light depth of field), single player against the CPU as well as both sides played.

**Reproduced and narrowed (2026-12-08).** A CPU fight on stage 15 at the user's settings (`BT2_START_BATTLE=0,1,15`,
16x, widescreen, light depth of field; also at 1x) shows it in a fast camera swing, flips 909 to 915: in the
in-between pictures whole ground polygons come out as lava, with sharp polygon edges, where neither frame has any
(flip 912: 4,017 pixels at 1x; `work/frames/namek60/`, `row-912.png`, `zoom-912.png`: main F, in-between, main F + 1).
How the ground is drawn: textured pieces with an alpha test (TEST 0x507fb: texels of alpha 0x7F or more, the lava
cracks, write alpha), then a dark layer over the whole screen with a destination alpha test (TEST 0x4000), which
skips pixels whose alpha is set; so the patches are pixels with alpha set over whole polygons. Measured:
- It follows the camera blend alone: blended at t = 0.9 it is 285 pixels, 0.7: 2,254, 0.3: 5,883, 0.1: 7,474
  (check mode, t = 1: none). Near t = 0 the camera is nearly the older frame's, yet the patches are largest.
- The stage's list data is the same in both lists apart from the camera blocks (by content, before the first
  fighter piece: flip 912 older-only 4 unpacks, all camera blocks); its 97 copies of the camera are replaced; no
  other projective matrix shares the camera's view axis.
- Unchanged by: the GS packet blend off or unlimited, transforms blended only in fighter blocks, the stage's
  per-frame lit pieces (vertex colours) taken from the older frame, and a camera blended as a camera (view turned by
  quaternions, place and lens blended; the matrices split exactly into an orthonormal view and the same lens in both
  frames, but for turns this small that equals the number-by-number blend). Not kept: no effect measured
  (`work/namek60/camera_blend.*`).
- The ground draws over a patch use the same CLUTs in all three pictures.
Next: read the framebuffer's alpha just before the dark layer's first draw in the in-between picture and in the
main one (a GS readback at a GIF position, as `BT2_GS_PEEK` does for the main renderer, for the second renderer), to
see which draw sets alpha in the patch. Note for the comparison: the in-between picture of flip F draws into the
buffer of the main dump's flip F - 1 (FRAME 0x0 at 912), so its newer frame is that one.

**Put back (2026-12-09, the user: not important).** Left for a later pass. Checked first: the ground draws' registers in
the in-between and the main lists are the same (draw counts by state equal; TEXA's apparent difference was only where
each dump starts reading registers).
