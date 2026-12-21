# Native fight rendering for 60 fps

Decided by the user on 2026-11-01, as a revision of the [60 fps plan](HIGH_FRAME_RATE_PLAN.md)'s way of drawing: with 60 fps on, a fight's 3D scene is drawn natively by the GPU's own rasterizer and from the game's own scene data, in place of paraLLEl-GS emulating it twice a frame. This is step 5 of the [hybrid rendering plan](HYBRID_RENDERING_PLAN.md) ("whole native fights"), begun in its third form: native 3D under paraLLEl-GS's post-processing and HUD.

## Revision of 2026-12-20: the half clock withdrawn

The revision below rests on the card running at half clock at every fight's start. Measured again on 2026-12-20 with
the card's own clock ([60 fps plan](HIGH_FRAME_RATE_PLAN.md), "The GPU's load measured"), it does not: the clock is
high throughout, fight 4's start costs 11 to 12.5 ms a frame, and the GPU works 44% of each frame with both renderers.
Two thirds of the remaining late pictures are the in-between picture's processor work, a fifth GPU work queued late.
So native fights are no longer the first way to fewer stutters; their steps stay as a way to cut measured GPU costs
(the native passes' 3.7 ms, the small full-screen passes' 4.0), taken only where a step's measurement shows the cut.
The `screen-layers` and compute `fighters` work of 2026-12-15 is kept as measured below.

## Revision of 2026-12-15: native fights for cheap frames on any graphics card

The user's request (2026-12-15): 60 fps must hold without driver settings, on any vendor's card, and the earlier
native-fights work is to be taken up again, written in full and its ways compared. The sections after this one are
the November plan, kept as history: their numbers predate about 190 commits (per-sample effects, the masked-samples
patch, the native HUD placement, early in-between pictures, deferred readbacks, the GPU memory reserve).

### Why

- **The cause:** the graphics card runs at half clock when a fight starts (menus, loads and intros let it fall; it
  rises only near full load, 0.5 to 11 s into a fight). Nothing the game can ask Windows or Vulkan raises it; the
  vendors' interfaces (AMD's ADLX, NVIDIA's NVAPI, Intel's control library) are per vendor, and RT64's idle work and
  dropping in-between pictures did not change it ([60 fps plan](HIGH_FRAME_RATE_PLAN.md), "Fight starts: the
  graphics card slow for a while"). So the frames themselves must be cheap enough at half clock.
- **The budget:** at 60 fps each picture has about 16 ms of GPU (the main and the in-between renderer take turns on
  one card). Fight 4's start, the benchmark's worst, takes about 21 ms of shading and native passes a frame at half
  clock (about 24 with palettes, uploads and copies); 12 at full clock. Target: **at most 14 ms a frame at half clock
  in the main renderer** (7 at full), the same saving in the in-between renderer, so both fit with room for the GS
  threads' work.
- **Where the time is** (fight 4's flips 10,634 to 10,653 at half clock and 10,680 to 10,699 at full, the
  benchmark's replay of 2026-12-15, main renderer):

  | Render passes | Half clock (start) | Full clock (later) |
  | --- | --- | --- |
  | 3D scene (512+ primitives: stage, fighters) | 5.1 ms | 2.2 ms |
  | 64 to 511 primitives (fighters' pieces, shadow, effects) | 2.3 ms | 0.9 ms |
  | Full-screen effects and HUD (under 64 primitives) | 10.6 ms | 6.7 ms |
  | Native passes today (outline, band, glow, depth-of-field weight) | 2.9 ms | 2.5 ms |
  | **Total** (shading and native, 110 to 140 render passes) | **21.0 ms** | **12.2 ms** |

  Half of every frame is the small full-screen passes: the depth of field's and the bloom's chains, the shadow's
  projection, the sky's layers, the HUD, each shaded for all 16 samples of every pixel. The 3D scene is a quarter.

### What the port draws today (the code of 2026-12-15)

- **paraLLEl-GS draws every frame**, twice with 60 fps: the main renderer, and the in-between renderer replaying the
  frame's GS data from the blended VIF1 lists (VU1 run again; `gs/gpu/in_between_frames.*`, 10.8 ms of processor
  time a picture), on the async compute queue while no native pass needs the graphics queue
  (`gpu_gs_backend.cpp`: `options.compute_queue` is off when `fighters` is on).
- **Native passes inside it** (`runtime/gs/gpu/native/`, [hybrid rendering plan](HYBRID_RENDERING_PLAN.md)), each
  recognised by GS state, writing paraLLEl-GS's sample planes, run in both renderers: `ink-edges` and `ink-band` (the
  outline), `glow` (blended 3D layers without depth writes, a compute rasterizer per sample), `underwater`,
  `dof-weight` (with Light depth of field); `fighters` (the GPU's rasterizer, built 2026-11-02) off since 2026-11-03
  because it needs the graphics queue; `alpha-fill` a test pass.
- **The game reads the GS back** at fight starts (copies of the shown picture, answered exactly since the deferred
  readbacks, [readback plan](GS_READBACK_PLAN.md)): whatever is drawn natively must leave GS memory as the game would
  read it.
- **Tried and left out:** the full-screen layers shaded once per pixel one by one (hybrid plan 4b: their per-sample
  alpha is data for the next layer, averaging it broke the depth of field and the outline); redrawing only what moves
  (the camera moves every frame).

### The ways compared

Savings are estimates from the table above and from what the native passes built so far cost against the passes
they replaced (the fighters pass: about half; `glow` at the beam: 16.4 to 10.0 ms; `ink-band`: 0.2 ms more but
sharper); they are not measured.

| Way | Fight 4's start at half clock (main renderer) | Any vendor | Picture | Queues and latency | Size and risk |
| --- | --- | --- | --- | --- | --- |
| **A. Native 3D only** (this plan of November: fighters, then stage, drawn into paraLLEl-GS's samples) | about 21 to 17 or 18 ms | yes | as today within a few levels (checked at 16x in November) | the GPU's rasterizer needs the graphics queue: the in-between renderer leaves async compute (16.7 ms flip to panel against 6.9 in November) unless the 3D is rasterized in compute like `glow` | medium: skinned meshes and the stage's clipped strips, copy-in and copy-out of 16 sample planes per pass |
| **B. Native effect chains** (each chain recognised whole: depth of field, bloom, shadow projection, sky layers) | about 21 to 14 ms | yes | the chain's result per sample; blurs at the game's own resolution as the game makes them; alpha data written per sample where the next pass reads it | compute passes: either queue, no latency change | medium: one chain at a time; 1x GS memory comparable exactly as for the outline |
| **C. A and B** | about 21 to 10 or 11 ms (full clock about 6) | yes | as A and B | as A (compute rasterization keeps async compute) | large, in steps that each stand alone |
| **D. A whole native fight renderer** (the BT3 projects' way: the game's meshes and effects drawn at a chosen resolution, paraLLEl-GS beside it) | lowest (both BT3 renderers are bound by resolution, not by the PS2's passes) | yes | a new picture, checked only by looking | free to design | largest; paraLLEl-GS must keep running for the game's readbacks, and AGENTS.md's rule (paraLLEl-GS the only renderer) changes: the user's decision |
| **E. Cheaper paraLLEl-GS** (fewer render passes, cheaper palette updates: 0.9 ms a frame) | a few ms at most, not known | yes | exact | none | patches to maintain in a renderer we do not own; no known large lever |
| **F. The vendors' clock interfaces** | the clock, not the cost: full speed from the first frame | no: one piece per vendor, NVIDIA's and Intel's not testable here | exact | none | small per vendor; the user's objection: not every card |
| **G. Fewer samples while the card is behind** (BT3-Recomp's live change of super-sampling) | down to the 4x cost | yes | visibly softer for seconds at each fight's start | a renderer re-made mid-fight | small; a visible change, against the user's look |

**Recommended: C, in the order B then A.** B takes the largest share (half of each frame) with compute passes that
need no queue change, and alone nearly reaches the target; A then gives the margin, and the in-between renderer's
processor work falls with it (its fighters' vertices no longer through the second GS thread, the November plan's
step 2 bound: 14.6 to 8.0 ms a picture). D stays the later option the hybrid plan names (its step 5), only if B and A
leave too little. Every step is useful on its own: cheaper frames help every fight, every weaker card, and the
in-between pictures mid-fight (the implementation plan's item 3).

### How the effect chains work (B)

- **A chain, not a layer.** Hybrid plan 4b failed because each full-screen layer was shaded once per pixel while
  the next layer read its alpha per sample. A chain pass takes the whole sequence the game draws for one effect (its
  intermediate buffers, palettes and blends), recognised by GS state from its first draw to its last, and leaves
  every buffer the game reads afterwards as the emulated chain would; intermediate buffers that nothing reads
  afterwards need not be written at all.
- **The game's own parameters:** blur weights, palettes (the depth of field's alpha per depth, the Light depth of
  field's scale), offsets and blend factors from the GS state and the uploaded palettes, never constants; the passes
  `ink-edges`, `ink-band` and `dof-weight` already work this way.
- **Resolution:** the game's half- and quarter-size buffers are computed at their own size from the frame's resolved
  samples, as paraLLEl-GS reads them today; the blends back into the frame per sample, so edges keep their samples.
- **Fallback:** a chain that differs anywhere (another buffer, a draw too many) is left to paraLLEl-GS whole.

### How the 3D works (A)

As the November plan ("How it works" below): the samples on paraLLEl-GS's regular grid, the GS's depth test and
blends, textures and palettes from paraLLEl-GS's own images (HD replacements and lit variants included). New: drawn
by a compute rasterizer as `glow` (8 x 8 tiles, coverage per sample with the GS's rules), so both renderers stay on
their queues; the GPU's rasterizer only if the compute form is too slow for the fighters' 1,200+ strips, and then with
the in-between renderer kept off the main renderer's way (decided with the user then).

### Order of work

Each step: built behind its own `BT2_NATIVE_PASSES` name; the checks below; the gate; on by default once the user
has seen it. No step waits for a later one.

1. **Decode the chains** of a fight frame and a fight's first frames from one GIF dump at the user's settings
   (`BT2_GIF_DUMP`, `gif_dump_draws.py`): each full-screen render pass named to its chain, its buffers, palettes and
   blends. The November list (flip 1,000 of the CPU fight) is the starting point.
2. **The depth of field** (two chains a frame; `dof-weight` is its first step): the depth's top byte into the frame's
   alpha, the 2:1 and 4:1 downscales, the ping-pong blur, the blends back.
3. **The bloom** (its downscales and blend back).
4. **The shadow:** the shadow map's projection onto the stage (the map itself is part of step 7).
5. **The sky's layers** and the remaining full-screen passes the decoding finds, by cost.
6. **The 3D in compute: the fighters** (base and cel shading in one draw, as the fighters pass does now), replacing
   the rasterizer pass `fighters`.
7. **The stage and the shadow map.**
8. **The benchmark:** fight 4's start and all 7 fights replayed; the target reached or the next step chosen with the
   user (D, or E's patches).

**Step 5 begun 2026-12-15: whole-pixel layers (`screen-layers`, on by default: the user's decision of 2026-12-15,
the fastest version measured).** Flip 1,000 of the CPU fight decoded
(about 20 full-screen layers, each 32 strips of 16 or 32 pixels: the depth's tint through palettes, alpha clears, the
fight's fade, 1:1 copies). The pass takes render passes of untextured sprites and of CT32 or T8H sprites read one
texel per pixel without filtering, without depth test or writes, and runs each pixel's samples through the layers with
the ubershader's arithmetic (`runtime/gs/gpu/native/screen_layers.cpp`, `shaders/screen_layers.comp`; unit test
`nativeScreenLayers`). Measured:
- **Exactness:** GS memory the same as paraLLEl-GS's after each of the CPU fight's 1,300 flips at 1x; at 16x the
  same except the fade at the fight's start (flips 76 to 106, one level in some pixels). There paraLLEl-GS's own
  result changes with where its render passes break: with the pass on but taking nothing (its draw kind only splitting
  the render passes) the renderer's memory already differs in the same flips.
- **GPU time** (`BT2_GPU_PASS_TIMES`, headless): the CPU fight from flip 300 at full clock 5.18 to 5.06 ms a flip
  (the pass 0.21 ms, the renderer 0.33 ms less, 60 to 70 render passes a flip); fight 4's first 20 flips at half
  clock 20.5 to 19.1 ms, two seconds later 12.2 to 12.0.
- **In a window at the user's settings** (the benchmark replayed to flip 10,800): fight 4's start 10 against 8 gaps
  over 1.5 fields, the longest 46.7 against 45.4 ms, within run-to-run variation; the card at half clock for 24 against
  74 of the meter's flips in fight 4's first seconds (lighter frames, the clock raised later).
- **Not taken yet:** the filtered layers (the bloom's and the depth of field's blends back, bilinear), the layers
  with depth writes, the 3D. The renderer's passes into the two frames still cost about 1.1 ms a flip each.

**The blends back and the super-sampled copies taken 2026-12-21** (`filtered-layers`, and `screen-layers` extended): about
21% less GPU time a fight frame in the main renderer at 16x, the same GS memory ([60 fps plan](HIGH_FRAME_RATE_PLAN.md), "The effect chains native"). Left of step B: the small blur buffers and
the depth-tested copy into the depth buffer's memory, about 0.6 ms together.

**Step 6 tried 2026-12-15: the fighters in compute (`fighters`, off by default).** The pass's GPU rasterizer replaced
by a compute rasterizer on the model of `glow`: the triangles and a list per 8 x 8 pixel tile made on the processor,
one lane a game pixel, coverage, the depth test and depth writes per sample, the base and its cel shading in one
triangle, runs of at most 16 textures (a fighter's render pass uses more). Either queue, so the in-between renderer
keeps async compute with it. A unit test against the renderer at 16x and 1x: the depth buffer the same, the frame
the same at 1x and within 8 levels at 16x.

- **Shaded once per game pixel** (centroid), the fighters' textures came out in game-pixel steps at 16x (a close-up of
  flip 800 of the CPU fight): against the look. **Shaded per sample**, flip 800 within 12 levels of the renderer's,
  no pixel over 24.
- **Cost, CPU fight at 16x from flip 300, full clock:** the renderer spends about 0.5 ms a flip on the render passes
  the pass takes (shading 5.29 to 4.80 ms a flip without them); the pass per sample costs 11 ms. A lane serialises its
  16 samples with their colours and depths in registers, where the renderer spreads them.
- **What this means for the plan:** the fighters are about a tenth of a frame's GPU time at full clock, so even a
  native pass at no cost saves about 0.5 ms a flip (about 1 ms at half clock, against fight 4's 21 ms). The 3D is not
  the lever the comparison above estimated for the CPU fight; the effects (passes of 8 to 63 primitives, about 1.9 ms)
  and the existing native passes (1.5 ms) are larger.

### Checks

As below ("Checks"): the fight's state hash unchanged; at 1x GS memory against the emulated chain after every flip
(exact for B, counted differences for A); at 16x pictures beside paraLLEl-GS's, scored and looked at; 60 fps check
mode exact; the gate's battle run; the user's look. Each step records the main renderer's GPU time over the
benchmark's fight 4 start (`BT2_GPU_PASS_TIMES`), the one timing kept per step.

### The user's decisions needed

- Whether the in-between renderer may ever leave the async compute queue (only if step 6's compute form is too slow).
- D, a whole native renderer, stays out unless steps 1 to 7 fall short.

## The user's decisions (2026-11-01)

- **Level: the native 3D scene.** Meshes, bone matrices and cameras are taken from the VIF1 lists before VU1, skinned and rasterized on the GPU. The game's post chain (depth of field, ink outline, glow) and the HUD stay with paraLLEl-GS and run over the native 3D as before.
- **Interpolation stays** (the user, 2026-11-02): the game keeps stepping 30 times a second (its fixed per-step movement, 60 fps plan "What is known"), and every second picture stays an in-between picture drawn from its blended scene data; native rendering changes how the pictures are drawn, not that.
- **Only with 60 fps.** At 30 fps nothing changes. With 60 fps both pictures of every fight frame (the flip's own and the in-between one) are native, so they look alike.
- **The GPU's rasterizer,** on the graphics queue. The in-between renderer moves back from the async compute queue (that helped only while emulated shading filled the GPU).
- **Fighters first:** the skinned fighters and their shadow map. The stage, effects and HUD keep today's path until later steps.
- **Input delay back to the 30 fps one** if 60 stays even: today 60 fps fights are shown a field later (16.7 ms) so the in-between picture has time; with fast native pictures that field is removed, if pictures stay a field apart at the user's settings.
- **The fighters' textures in the in-between picture** (the user, 2026-11-01, of three ways): the texture images the main renderer already holds for the same frame, its HD replacements and lit variants included; the fighters' draws are matched in order, and the in-between picture's native draw waits until the main renderer has taken that frame's fighters. (The others: a texture cache of the native renderer's own; first making today's path cheaper, its GS thread being paused 29% of its time and naming per vertex.) **Revised by the user on 2026-11-02:** the second renderer's own paraLLEl-GS texture cache, per batch from its own GS memory (which holds every upload): no coupling between the renderers; the in-between picture uses its own blended lighting palettes.
- **The fighters' vertices in the in-between picture** (the user, 2026-11-02, after the measurement in "Step 2 measured" below): VU1's output, as the in-between thread already runs it, taken to the fighters pass without per-vertex work on the GS thread; skinning on the GPU only if it is ever needed (it would save 0.5 ms more and needs the registers each kick inherits from the program before it, so VU1 would run anyway to stay exact).
- **The original feel:** the fight looks as paraLLEl-GS draws it (the same textures and palettes, the cel shading, the outline, the effects over it), with the same pacing and no added delay. Nothing native touches the game's state: the fight is the same by construction, checked by the state hash.
- **The order:** the rasterizer first (step 1), then the scene data (step 2); after the GPU measurement below showed step 1 alone gains little, the user chose to split the in-between picture's processor time first (below), then step 2. The drops the user saw (60 fps plan, step 4g) were in story fights and super attacks; episode 0's first fight is the story content measured.

## The fighters pass off by default (the user's decision, 2026-11-03)

The pass draws with the GPU's rasterizer, which only the graphics queue has, so with it on the in-between renderer stayed on the graphics queue; the user's GPU (an RX 6800 XT) has one, so the in-between picture's work went ahead of every main picture's. Measured in fullscreen at the user's settings with VRR, the story fight, the second half of 3,000 flips: a main picture done on the GPU 9.7 ms after its flip with the pass (4.4 without; 3.5 without 60 fps), on the panel 16.7 ms after it (6.9 without); the in-between renderer's GS thread 7.08 ms a frame (6.07 without); 29.97 flips per second and all 2,826 in-between pictures shown either way; 96 to 97% of intervals within 1 ms of a field either way. Its gain was about 1 ms of the main renderer's GPU time a picture. **Decided:** off by default (`BT2_NATIVE_PASSES=fighters` turns it on); a native pass must not take the in-between renderer off the async compute queue. 60 fps check mode is exact without it (flips 1,000 and 1,600 of the CPU fight at 16x with HD). The later steps of this plan are open again only with a way that keeps the queues apart.

## Where an in-between picture's time goes (measured 2026-11-01)

The CPU fight (`BT2_START_BATTLE=0,1,0`), Release, headless, at the settings of the 60 fps plan's step 4g (16x, the 4x scanout, HD, widescreen, the HD outline, 60 fps):

- **GPU** (`BT2_GPU_PASS_TIMES`, main renderer, flips 1,000 to 1,300): 7.9 ms a picture in about 52 render passes. The fighters' render passes are about 0.4 to 1 ms of it; the stage 0.75; the depth of field's and the effects' full-screen blended passes 0.4 to 0.85 each; the outline pass 1.2. Drawing the fighters with the rasterizer alone (step 1) saves under 1 ms of GPU time a picture.
- **CPU** (the split the 60 fps summary line now prints, 3,541 in-between pictures): 12.4 ms per in-between picture on the in-between thread (the user's run: 14.5): 2.2 pairing and blending the lists, 3.0 running VIF1/VU1 again and handing the GS data on, 6.9 waiting for the second renderer's GS thread; the thread's processor time 5.7 ms. That GS thread works 9.9 ms a frame (8.3 on the processor).
- **Sampled** (`BT2_SAMPLE_GS_THREADS`, 2,000 flips): the second renderer's GS thread stands paused for the main renderer's frame changes 29% of its time; of its work, the texture names about 13% (per vertex: `GsTextureNames::vertex`, `writeBytes`, `loadClut`), paraLLEl-GS's intake of the packets about 7%, the packet check about 4%. The in-between thread waits for it 34% of its time, blends about 8%, runs VIF1/VU1 about 8%.

So the 60 fps cost is on the processor, and nearly all of it grows with the fighters' primitives (most of a frame's vertices): their blend, their VU1 runs, and their GS data checked, named and taken in by the second renderer. The gain comes from step 2, the fighters' in-between geometry from the GPU with their GS data kept out of the second renderer; step 1's rasterizer is what draws them there.

## Measured at the user's settings in a story fight (2026-11-01)

Episode 0's first fight (`BT2_START_EPISODE=0,0,marker:14`, a map marker leads to it), Release, fullscreen, 16x, widescreen, 60 fps, without HD (the pack's path was given one folder too high: `data\textures` holds the pack in a subfolder): 29.97 flips per second throughout, 4,840 of 4,929 in-between pictures shown (98%), 1 not ready, the game waiting 2 ms in all; 14.7 ms per in-between picture (2.8 pairing and blending, 4.1 VIF1/VU1 and handing on, 7.5 waiting for the GS thread; that thread 10.4 ms a frame). The 84% of the user's run of 2026-10-27 (a stale program) did not come back. The in-between picture fits only because fights are shown a field later; a field less needs it well under a field.

## Step 2 measured (2026-11-02)

The CPU fight, Release, headless, 2,000 flips at 16x, the 4x scanout, HD, widescreen and 60 fps (the same frames in every run: 25,701,632 words blended):

- **The bound:** with the skinned programs' GS output kept away from the second renderer (an experiment, taken out again), an in-between picture took 8.0 ms instead of 14.6, and the second renderer's GS thread 5.5 ms a frame instead of 12.0. The skinned programs themselves run 0.52 ms per picture. So the gain is in keeping the fighters' vertices away from the GS thread's per-vertex work, not in where they are skinned.
- **Where the fighters' 6.5 ms go on that GS thread** (`BT2_SAMPLE_GS_THREADS`, 1% of its samples about 0.25 ms a frame): our layers (the GS thread's second parse of the packets with the texture names, and the names' per-vertex page tracking) about 8%; paraLLEl-GS's intake (its packed parse, the vertex kicks, the triangle append) about 6.5%; the fighters pass's processor side (vertices from the primitives, a draw per batch with its pipeline and descriptors) about 7.5%. Besides: standing still for the main renderer's frame changes 12%.
- **Done, exact by construction (both renderers, every vertex run):** a PACKED run of ST, RGBAQ and XYZ2 (or XYZF2) is decoded in one loop, and the texture names track its pages once over its area, per vertex only when that area reaches a watched palette page (`GsCommandSink::vertexRun`, `GsTextureNames::vertexRun`; tested against the same writes taken one by one). An in-between picture 14.6 to 12.8 ms, its GS thread 12.0 to 10.6 ms a frame. In fullscreen on the story fight with HD (below) no difference beyond noise: 18.1 ms per picture before, 19.0 after, 29.97 flips per second and 4,693 of 4,782 pictures shown in both; there the in-between renderer's texture names take fewer hashes from the main renderer's when its GS thread is ahead (102,000 against 125,000 hashed itself), so a faster thread may hash more.
- **Done:** the device's frame change waited 3 ms at each flip of headless runs while every other renderer stood still: the end of a frame's work was marked before the pause, so the other renderers' later work in the same frame context was not waited for beforehand. Marked now right before the change, inside the pause (`GpuGsBackend::markFrameChange`): 0.12 ms. In the paced window run the whole flip cost 0.28 ms already, so this is no gain in play.
- **The story fight in fullscreen with HD** (`BT2_START_EPISODE=0,0,marker:14`, 16x, HD, widescreen, 60 fps, 5,000 flips): 18 to 19 ms per in-between picture (2.6 to 2.8 pairing and blending, 3.9 VIF1/VU1 and handing on, 11 to 11.6 waiting for the GS thread, which works 13.1 to 13.3 ms a frame); 98% shown. The 14.7 ms of 2026-11-01 was without HD.
- **Done: a piece's two layers in one draw.** In the CPU fight every base batch followed by its cel-shading batch had the same triangles (4,063,590 pairs, all matching, paraLLEl-GS's parallelograms included), so the fighters pass draws them as one: the base's texture and the ramp's, the base's depth test and writes, RGB max(base - ramp x FIX / 128, 0) and the base's alpha (`fighters.cpp`, `fighters.frag`, FLAG_LAYERED); pairs that do not match stay two draws. Against two draws at 16x: 6 to 13 of 1,146,880 pixels differ (at most 17 levels: triangles of one piece overlapping at equal depth); 60 fps check mode exact at flips 1,000, 1,600 and 3,340. Headless: 12.1 to 12.7 ms per in-between picture (12.8 to 13.0 before), the second renderer's GS thread 9.8 to 10.4 ms a frame (10.6); the driver's draw cost there from 2.5% to 0.4% of the samples. The same draws are saved in the main renderer.
- **Where the time is now** (headless, sampled): the second renderer's GS thread is idle 55% of its time, and the in-between thread waits for it 31% of its own: the GS thread's last work of a picture is the critical path. Its work: paraLLEl-GS's intake about 8% of its samples, the texture names following uploads and palette loads about 6%, the fighters pass about 5%, our sink about 4%. On the in-between thread: the blend 2.1 ms, VIF1/VU1 and handing on 3.0 ms.
- **Tried and left out: the fighters' triangles into paraLLEl-GS in bulk** (2026-11-02). After a run's first triangle took paraLLEl-GS's full path with no state changed since, the others were appended with their bounding box only (a patch with a mask of native kinds). Pictures identical to the two-layer draw at three flips, check mode exact; but the fighters' triangles are only a small part of paraLLEl-GS's intake (the stage's and effects' triangles take most of it), so the second renderer's GS thread saved about 0.05 ms of processor time a frame (8.71 to 8.73 against 8.77) and the picture time did not move. Not worth a patch to maintain.
- **What counts** (the user, 2026-11-02): less load on the system is an improvement too, not only a faster picture; measurements give processor time beside picture times.
- **Done (load): repeated uploads told by blocks.** The texture names (both renderers') write an upload into their copy of GS memory only when it differs from the last one to the same place or something wrote there since. By pages, 4% of uploads counted as repeated: the game uploads many small pieces into the same pages each frame, and 84% of the rest were the same data to the same place. Checked by the GS's 256-byte blocks now (`GsTextureNames::block_written_`): 68% repeated. Headless CPU fight: the main renderer's GS thread 44.8 to 43.2 s over 2,000 flips, the second's processor time 8.66 to 8.41 ms a frame, the in-between thread's 5.66 to 5.44 ms a picture. HD: 1,396,904 draws replaced against 1,396,533, lit variants 2,392 against 2,320. The naming log (1,500 flips) has the same namings per texture; an alternate used-entries palette hash (`48b2c926…`) that the page check gave about 1,200 of them per texture now comes 1 to 17 times.
- **Tried and left out (load): palette loads that change nothing** (27% of them, 92% of all loads read the fighters' drawn lit palettes) kept from moving the names' generation: the same 484 names, 0.2% fewer namings, no measurable load (a different TEX0 names the draw again anyway).
- **Done (load): the blended list in a buffer kept from picture to picture** (`blendVif1` into `InBetweenFrames::blended_`; a fight frame's list is about 2.4 MB, written to fresh pages each time before): pairing and blending 2.1 to 1.8 ms a picture, the in-between thread's processor time 5.44 to about 4.95 ms a picture; the same words blended.
- **Done (load): VIF1's V4-32 unpacks copied whole** (`vif1.cpp`; the vertices and matrices, most of a fight's data, went element by element): the game's thread 0.45 ms a flip less in VIF1 (1.97 s against 2.85 to 2.97 over the CPU fight's 2,000 flips, with or without 60 fps), the in-between thread's VIF1/VU1 part 3.0 to 2.6 ms and its processor time about 4.95 to 4.53 ms a picture; the battle hash and VU1 verification unchanged.
- **Done (load): the cameras' copies found in one walk, the packet hash only for the gate** (2026-11-02): the blend looked for the copies of each camera's screen matrices with a walk over the whole list per camera and half; one walk now, the copies written in the same order. VU1's packet hash (a diagnostic) is kept only with `BT2_VU1_KICK_HASH=1` (the gate's battle run) and never in the in-between renderer. Headless CPU fight with 60 fps at 4x without HD: pairing and blending 1.69 to 1.23 ms a picture, VIF1/VU1 2.48 to 2.21, the in-between thread's processor time 4.25 to 3.55 ms a picture (at 16x with HD 4.35 to 3.85); the game's thread's VU1 0.22 ms a flip less. In-between pictures byte-identical at three flips, the same words blended.
- **Done (load): the texture names' 32-bit uploads and palette loads** (2026-11-02): nearly all uploads written are 32-bit transfers of texture data (128 x 128 to 512 x 128); a block's row of 8 pixels copied as four pairs, and a 256-entry palette read in place when its pages come from one source. Headless with HD and 60 fps at 16x, two runs each: the main GS thread about 0.7 ms a flip less, the second renderer's GS thread about 0.45 ms of processor time a frame less (8.5 to 8.6 against 8.0 to 8.2); the naming log identical.
- **Done (load): the VIF1 list recorded without a copy and the EE FPU without MXCSR loads** (2026-11-02): the in-between recording takes the gathered list's buffer (about 3% of the game thread's work); add, subtract and multiply round toward zero from the round-to-nearest result and its exact error (the FPU's share of the game thread 7.2% to 3.6%). Both exact (pictures, guest state, a unit test against the MXCSR reference).
- **Done (load): the fighters pass without allocations, the names' vertex runs named once** (2026-11-02, for the in-between picture's critical path, the second renderer's GS thread): the pass keeps its vertex, batch and draw buffers per thread and writes vertices in place; a vertex run that reaches no palette page calls the names' kick at most twice instead of per vertex (exactly what the calls did). Headless CPU fight with 60 fps at 16x: that thread's processor time 4.92 to 4.52 to 4.69 ms a frame (three runs); pictures (main and in-between, two flips) and the naming log identical. Measured and dropped: the sink's vertex runs decoding ST and colour once (no gain beyond the noise of a busy PC).
- **Done (load): the second renderer never waits for readbacks** (2026-11-02): timing paraLLEl-GS's waits for the GPU per call site showed one kind on that renderer's GS thread: at the start of the game's local->host transfers (`init_transfer`), 24 waits of about 59 ms each over 2,000 flips (1.42 s). The second renderer replays those transfers but nothing reads its data, so it runs with paraLLEl-GS's `unsynced_readbacks` (`GpuGsBackend::initShared`); the main renderer still answers the game exactly. Headless CPU fight with HD and 60 fps at 16x: that GS thread 9.54 to 8.92 ms working a frame, in-between pictures 11.49 to 11.12 ms (the longest 39.3 to 35.6); 60 fps check mode exact at two flips.
- **Measured, nothing to change: the game's own readbacks** (2026-11-02): the CPU fight's opening reads 344 KB back from the GS five times (flips 173 to 507, about 100 flips apart). Headless and unpaced at 16x each read stalls the game 60 to 90 ms (140 to 160 with 60 fps; 1x and 4x 1 to 6 ms), because the processor runs frames ahead of the GPU and the read waits for all of them; paced in fullscreen at the user's settings each takes 11 to 16 ms, inside its field. Headless timings of readbacks at 16x are not what the player sees.
- **Fullscreen after these** (2026-11-02, the story fight at the 60 fps settings with HD, 5,000 flips, the same frames): 13.5 ms per in-between picture (18.1 to 19.0 before them), 4,693 of 4,782 shown, 29.9 to 30.0 flips per second; the game's thread works 9.8 to 14 ms a flip (12 to 19 before). An in-between picture now fits in a field: step 3 can be tried.
- **Step 3 measured again** (2026-11-02, fullscreen, the story fight at the 60 fps settings with HD, `BT2_LATENCY_LOG`, `latency_report.py`): delayed fights 49.3 ms from flip to screen (median), 4,693 of 4,782 in-between pictures shown; without the delay (`BT2_SIXTY_FPS_DELAY=0`) 26.2 ms, but only 3,453 in-between pictures drawn and 3,337 shown. Not met yet: why the undelayed path draws fewer in-between pictures is the next question (the October trial found the in-between picture's scanout waits for the flip's display registers). **Repeated the same day:** that run's shortfall did not come back (all 4,782 drawn in two more undelayed runs; it is not known what happened in the first). Side by side with Light depth of field on (`BT2_DOF_STRENGTH=25`): delayed 49.2 ms flip to screen, 4,693 shown, 85.0% of the fight half's presents a field apart (16.7 ± 4 ms; 419 gaps over 20.7 ms); undelayed 26.5 ms, 4,692 shown, 83.7% (470). This presents-gap measure is stricter than October's (98.5 against 91.6); the difference between the two paths fell from about 7 points to 1.3. **Done 2026-11-02:** the user left the choice to these measurements (having seen the runs); 60 fps fights are no longer delayed by default (`BT2_SIXTY_FPS_DELAY=1` keeps the field for comparisons).
- **Next:** step 3's question above, or further load work: VIF1/VU1 run again (3.0 ms a picture) and the GS data handed to the second renderer's thread.

## The flicker the user saw (2026-11-01 and 02; found and fixed)

The user, watching that run: slight flicker in fights, on the fighters' bodies and in the lower half of the screen, only with 60 fps; in a slow animation of 30 flips (main and in-between pictures in turn, HD on) "seams or patches" of the ground jumping. Ruled out, each by a test: the second renderer's state (60 fps check mode pixel-exact with HD at three flips); the game's own motion blur (no draw reads the picture shown before); bones the blend leaves alone (all bones of the stage's and fighters' setups pass its rigid test; the 94 transform-like values left at the newer frame's in a frame draw nothing when collapsed, `BT2_VIF1_REPLACE`); two blend rules, tried and taken out again because the user saw no difference: values that moved a little in an object's setup (an effect's projected anchor, as first read), and camera-facing particles (three axis rows from the camera and a projected position with w -750, found by bisecting a list's changes with `BT2_VIF1_REPLACE`). At draw level (`BT2_IN_BETWEEN_GIF_DUMP` against `BT2_GIF_DUMP`, flips 3,004 to 3,006 of that fight): every draw that moves between the two frames is blended in the in-between picture (3,233 to 3,593 a picture, none at the newer frame's place); the draws without a partner are the clipper's triangle fans at the screen's edges, which differ with the camera by nature. **Found (2026-11-02, from the user's screenshot):** not the 60 fps path but a thin light line across the ground at 16x, in the real and the in-between pictures alike and in older builds: the depth of field's depth view read per sample; fixed in paraLLEl-GS ([image quality plan](IMAGE_QUALITY_PLAN.md) step 4).

## A fight frame (flip 1,000 of the CPU fight, `BT2_GIF_DUMP`)

About 4,570 draws and 324 uploads, in this order:

1. **The stage:** the sky and far layers without depth writes, about 470 depth-tested strips (the clipped-strip VU1 program), translucent pieces.
2. **A depth-of-field chain** over the stage: the depth into the frame's alpha, 2:1 and 4:1 downscales (`0x2a00`, `0x2e00`), a ping-pong blur (`0x3ec0`, `0x3f00`), blended back.
3. **The fighters:** about 224 uploads, small 64 x 64 passes that rebuild the lighting palettes (`0x3c00`, `0x3ac0`), then 1,192 and 1,368 skinned strips. Per piece two layers at the same positions: the **base** (T4 textures through palettes, ALPHA (Cs - Cd) x FIX + Cd with FIX 0x80, so the source; depth test greater-or-equal with writes; alpha written: the material ids) and the **cel shading** (a T8 256 x 256 ramp, DECAL, RGB only, ALPHA (0 - Cs) x FIX + Cd with FIX 0x80: subtracted). Both lists come from one kick of the two-list skinned program (`runtime/vu/vu1_skinned_vertex_programs.cpp`): per vertex a position blended from two bones, a normal through two direction matrices (the ramp's coordinate), each output vertex one input vertex.
4. **The ink outline** (native pass `ink-edges`) and a **second depth-of-field chain**.
5. **The shadow map:** the fighters drawn again untextured into a 256 x 256 buffer (`0x2a00`, 1,060 draws, ALPHA (Cs - Cd) x FIX + Cd), projected onto the stage (ALPHA (Cd - Cs) x FIX).
6. **Effects** (the glow pass's kind among them), then the **HUD** (2D sprites).

So the 3D comes in pieces with the game's own passes reading the frame, its depth and alpha in between. The native 3D therefore writes into paraLLEl-GS's GS memory at the place of each piece, through the native-pass hook (`parallel_gs_native_passes.patch`), and everything after it reads what the emulated draws would have left.

## Redraw only what moves (measured 2026-12-14; not viable)

The implementation plan's item 3 proposed drawing an in-between picture as the older frame's picture with only what
moves redrawn. Measured on the CPU fight (`BT2_START_BATTLE=0,1,0`, 16x, HD, widescreen, 60 fps, headless, flips 600
to 3,600) with `BT2_SAME_OUTPUT_LOG` (`gs/gpu/same_output.*`: each fight frame's GS transfers matched by content with
the frame before's; the box around the changed transfers' vertices against the box around all):

| Per fight frame (median) | Bytes | Same as the frame before |
| --- | --- | --- |
| All GS data | 4.54 MB | 46% |
| Texture uploads (IMAGE data) | 1.95 MB | 99.9% |
| Drawing data | 2.60 MB | 0.13 MB (5%) |

The changed drawing covers the whole box in 2,951 of 3,001 frames (the other 50 are under half of it): the camera
moves every fight frame, so the stage and everything in view move with it. There is no part of the older frame's
picture to keep; the idea is dropped. On five dumped list pairs (`work/per-piece/dumps`) about 90% of the VU1 batches
(the codes from one program start to the next) have unchanged input, 50 to 65% of the list's words, yet their output
changes, because the camera they draw with lies in VU1 memory set elsewhere: reusing VU1 output for unchanged batches
(the robustness plan's P2) would save almost nothing either.

What the second renderer's GS thread spends (sampled over flips 1,000 to 3,000, `BT2_SAMPLE_GS_THREADS`): about
half its time idle; of its work, texture naming (`loadClut`, `textureHash`, `writeBytes`, XXH3) about 6% of its
time, paraLLEl-GS's intake (`drawing_kick_append`, `packed_STQRGBAXYZ`, `vertex_kick_xyzf`) about 8%, the palette
painter 2%. Two native passes read the environment on every render pass (`inkBand`, `dofWeight`: about 2% of each GS
thread); now read once as the passes start (`NativeContext`), and the samples are gone. Left as candidates: the
repeated texture uploads (each frame uploads the same 1.95 MB; whether GS memory already holds them cannot be told
without the main renderer's history), and the in-between thread's vector copies (`_Assign_counted_range`, about
1.6% of it).

## How it works

- **Samples without MSAA.** paraLLEl-GS's 16x samples lie on a regular 4 x 4 grid in each game pixel (offsets 0, 1/4, 2/4 and 3/4; `compute_sample_points` in `gs_renderer.cpp`), 4x on a 2 x 2 grid. A single-sampled image four (two) times the game's size in each direction, its projection shifted by half a fine pixel, puts every fine pixel exactly on one of paraLLEl-GS's samples. No sample-location extension is needed, and each sample's colour, depth and alpha are copied to and from paraLLEl-GS's sample planes one to one. At 1x the image is the game's size.
- **A native 3D pass** inside paraLLEl-GS, like the glow pass: recognised by the GS state of the render pass (depth-tested textured strips into the PSMCT32 frame with the Z24 depth buffer, the blends above), never by guest PCs. Copy-in: the frame's colour and alpha and the depth's samples from paraLLEl-GS's planes into the fine colour (RGBA8) and depth (D32, holding the 24-bit integers exactly) images. Draw: one Vulkan pipeline per blend kind, the GS's depth test greater-or-equal, textures and palettes from paraLLEl-GS's own images (HD replacements included, as the glow pass reads them), perspective coordinates from S, T and Q, colour clamped by the unsigned format (COLCLAMP). Copy-out into the sample planes, and the resolved plane as the renderer resolves it. Ordered blending in the draws' order is the rasterizer's own guarantee.
- **The scene's data** (fighters; as planned on 2026-11-01, replaced by the user's revision of step 2 on 2026-11-02: VU1's output is the vertex source): for each kick of the skinned programs, the kick's input as VU1 receives it (its bone matrices, origins, output and clip matrices, the header's GIF tags with the draw state, and the vertex inputs) is recorded on the game's thread beside the GS data. Vertex inputs do not change between frames (60 fps plan step 1), so they are kept on the GPU by content hash; per frame only the matrices go up. A vertex shader does what the program does (two bones blended by weight, the normal's ramp coordinate, the divide by w, the 12.4 fixed point positions, the clip test's marker as a dropped triangle).
- **The in-between picture** (as planned on 2026-11-01; with the revision VU1 still runs, the fighters' vertices only skip the GS thread's per-vertex work): the fighters' kicks are not run again on VU1 with blended lists; their matrices are blended (the rules of `vu/vif1_blend.*`: rigid transforms turned, cameras with every copy alike, no picture across a cut) and the GPU skins the same vertices again. Their GS data never reaches the second renderer: the native work is recorded at their place in its stream (`record_native_work`), so neither its GS thread (packet check, texture names, paraLLEl-GS's intake) nor the in-between thread (blend, VU1) handles their vertices. The rest of the frame (the stage until its step, effects, HUD, post chain) is still replayed by the in-between renderer as today.
- **Fallback:** a render pass the native pass does not recognise, or a kick of an unknown program, is left to paraLLEl-GS exactly as now; the frame is still drawn whole.

## Order of work

Each step ends with its checks (below), the gate and a window measurement at the user's settings (fullscreen, the 4x scanout, 16x, HD, widescreen, HD outline, 60 fps) on a story fight and a super attack.

1. **The rasterizer pass for the fighters' primitives — built 2026-11-02** (`runtime/gs/gpu/native/fighters.cpp`, `shaders/fighters*.{vert,frag,comp}`, the native pass `fighters`, on with 60 fps). Recognised by the GS state of the two layers (the opaque base with FIX 0x80 and the subtracted cel shading, depth-tested into a PSMCT32 frame over a 24-bit depth buffer, no alpha test); the samples loaded into a colour and a depth image with one pixel per super-sample, the batches drawn with the GS's depth test and blends, the samples stored back as the renderer leaves them. Checked on the CPU fight: about 2,500 render passes in 1,600 flips in both renderers; pictures against the renderer's at 1x 1,220 pixels different (2 by more than 16 levels), at 16x 18,000 to 25,000 of 4.6 million (4 by more than 16, none by more than 64); 60 fps check mode pixel-exact at flips 1,000, 1,600 and 3,340 (the super attack); the validation layer with synchronization validation silent; the main renderer's GPU time 9.55 to 8.56 ms a picture at 16x. In fullscreen at the user's settings (16x, HD, widescreen, 60 fps): first 29.49 flips per second (a vertex buffer made per render pass under the graphics device's lock stalled the other renderer: 362 flips over 40 ms), then with the vertices in the command buffer's own memory 29.75 (28 over 40 ms, the game waiting 2.5 ms a flip), against 29.91 without the pass on the graphics queue and 29.97 on the compute queue; the super attack 30.0 both. Left: that last 0.16 flips per second, the shadow map.
   As planned: the native 3D pass draws the fighters' render passes (base, cel shading, the shadow map) from the primitives paraLLEl-GS already holds (VU1's output), in both renderers when 60 fps is on. The in-between renderer back on the graphics queue. This is the GPU half of the native scene and shows the look and the GPU gain before the data path changes. Measure: the GPU time of both renderers and the in-between pictures shown, against today's.
2. **The fighters' vertices without per-vertex work on the GS thread** (revised by the user 2026-11-02, "Step 2 measured" above; first planned as the kicks' inputs recorded and skinned in a vertex shader). In order: vertex runs decoded once and named per run (done 2026-11-02); the fighters pass drawing both layers of a piece in one draw (done 2026-11-02); the fighters' vertex runs into paraLLEl-GS in bulk (tried, left out: 0.05 ms). Each in both renderers with 60 fps, checked by pictures against today's and 60 fps check mode. Measure: the in-between thread's time per picture headless and at the user's settings in fullscreen.
3. **A field less — done 2026-11-02** ("Step 3 measured again" above: 26.5 against 49.2 ms flip to screen, the same pictures shown). With in-between pictures early in the flip's field, the delayed fights turned off for the native path when 98% of pictures stay a field apart at the user's settings ([responsiveness plan](../ee/RESPONSIVENESS_PLAN.md) step 2 has the earlier trial); else kept, and the result recorded.
4. **The stage** (the clipped-strip program: static geometry under the camera), then **effects** whose programs are known, each as its own step with the same checks. What stays emulated is decided by measurement.
   **Measured 2026-11-02** (CPU fight, 16x, HD, widescreen, Light depth of field, 60 fps, headless, flips 1,000 to 1,300, `BT2_GPU_PASS_TIMES`): the main renderer's GPU 7.2 ms a picture; the native passes 1.65; the emulated passes into the frame about 4.1, of which the stage (the one pass of 8,192+ primitives) 0.83 and passes of 2,048+ primitives 0.56, while the small passes (8 to 128 primitives: the depth of field's and the bloom's full-screen sprites, 512 x 448 each, `BT2_GIF_DUMP` at flip 1,000) take about 2.5 ms: paraLLEl-GS shades all 16 samples of every pixel for them. The processor side of the stage (its VU1 program, paraLLEl-GS's intake) would stay with a native rasterizer pass. **Decided by that:** the stage stays emulated for now (a few tenths of a millisecond of GPU against more processor work); next by load were the full-screen effect sprites shaded once per pixel ([hybrid rendering plan](HYBRID_RENDERING_PLAN.md) step 4b: built and left out the same day, their per-sample alpha is data).

## Checks

- **The fight unchanged:** the state hash with the native path on equals the run without it on every field.
- **Pictures:** each step's pictures at 16x beside paraLLEl-GS's (`BT2_NATIVE_PASSES` with and without the pass), differences scored by pixels and looked at; the outline and depth of field, which read the native alpha and depth, compared in the same pictures. At 1x GS memory is compared too, and the differences (rasterization rules, interpolation) are counted and recorded, not required to be zero.
- **60 fps check mode** (`BT2_SIXTY_FPS=check`) exact: the in-between path drawn all the way to the newer frame equals the main picture.
- **The user's look in play,** recorded apart from the comparisons.

## References

paraLLEl-GS's sampling (`gs/gs_renderer.cpp`, `compute_sample_points`) and the hook's existing passes (`runtime/gs/gpu/native/`); the BT3 port's native seams (`work/references/bt3r/docs/NATIVE-RENDER-SEAM.md`), read for the approach only.
