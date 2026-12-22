# HD textures

Requested by the user on 2026-10-20 as the more important of two enhancements (the other is [60 fps battles](HIGH_FRAME_RATE_PLAN.md)): load HD replacement textures, made for PCSX2, in place of the game's own. Supersedes the "HD textures" section of the [launcher plan](../launcher/LAUNCHER_PLAN.md), which stays the place for the setting.

## The packs (investigated 2026-10-20)

Two local packs, `work/HD_TEXTURES` (never committed; their threads are credited in the README when the feature ships, as the credits files there ask):

| | Pack 1 | Pack 2 |
| --- | --- | --- |
| Files | 1,244 PNG, 191 MB | 15,097 DDS, 8.3 GB |
| Made for | the "DX Mod" of SLUS-21441 (a modified game, per its thread's title) | the retail SLUS-21441 |
| Layout | one `replacements` folder | `replacements` sorted into Characters (bodies 5.6 GB, fight, select and turn pictures, posters), Stages (768), Others (998), Text (266), Tutorial (186), Buttons (50) |
| Format | PNG, mostly 64 to 1024 pixels a side | BC3 (DXGI 77) with full mip chains, mostly 256 to 1024, up to 2048 |
| Names shared with the other pack | 0 | 0 |

**Pack 2 is the one to use** (the user's preference, and the evidence agrees): it is made for the disc we run, covers characters, stages, text and the tutorial instead of a selection, and is already block-compressed with mips, which the GPU samples directly. Pack 1's textures come from a modified game, so their hashes are not expected to match retail data at all; the name check (step 1) confirms or refutes this with numbers.

Pack 2 details that need a decision:

- Its `replacements/Buttons` are the Xbox button art (byte-identical to its `Xbox Layout` folder); `Original Buttons` holds the same 47 names with PlayStation art. Offer it as a setting (PlayStation by default).
- 159 names appear in two subfolders. Which file wins must be fixed (and reported), not left to directory order.
- Almost all textures are 4-bit (12,743) or 8-bit (2,245) paletted; 12 names have no palette part.

## How a texture gets its name

PCSX2's texture replacement (pinned `GSTextureReplacements.cpp` and `GSTextureCache.cpp`, commit `81526d4d`) is the behavioural reference. The behaviour to reproduce, in our own code:

- File name `<texture hash>-<palette hash>-<format word>` in hexadecimal (`<texture hash>-<format word>` without a palette; `-r<w>x<h>` variants for clamped regions, which pack 2 does not use).
- **Texture hash:** XXH3-64 over the texture's GS memory as the GS stores it: the 256-byte blocks of the TW × TH rectangle in block order. A texture smaller than one block, or one whose format does not fill all 32 bits of a pixel (24-bit, the 8H/4HL/4HH formats), is hashed after reading it out to rows instead (indices for paletted formats, 32-bit pixels otherwise), so neighbouring data in the same blocks does not change the name. Mip levels are hashed into the same state only when mipmapping is on.
- **Palette hash:** XXH3-64 over the palette as the GS has loaded it, expanded to 32 bits per entry (16 entries for 4-bit, 256 for 8-bit, from CSA on).
- **Format word:** PSM (6 bits), TW and TH (4 bits each), one unused bit, and for non-paletted formats with alpha expansion TEXA's TA0 (8), AEM (1) and TA1 (8).

XXH3 is a public hash with a BSD-licensed reference implementation (a single-header library); it would be a new external dependency.

## How to draw with them

The GPU renderer is paraLLEl-GS (snapshot `cc6184af`). It keeps a cache of textures: when a draw needs a texture not in the cache, `create_cached_texture` makes an RGBA image of the texture's rectangle and a compute shader fills it from GS memory, palette applied. The ubershader samples these images with normalised coordinates (texel coordinates times the reciprocal of the texture's size), with clamping and region modes in texel units of the original size. So an image with more pixels, holding the same picture, is sampled correctly by the same coordinates. That is the hook:

1. When a texture is created, compute its PCSX2 name; if the pack has it, bind the HD image instead of uploading. Its size stays the original's in the texture's info, so coordinates and clamps are unchanged.
2. Where paraLLEl-GS caches only a sub-rectangle of the texture (clamp regions), the HD image covers the full TW × TH: the offset and scale go into the texture info.
3. Its exact bilinear path (fetching neighbouring texels with a phase table, for clamped textures) steps one original texel; with an HD image it should use the hardware's linear filter instead.

paraLLEl-GS is a vendored snapshot; the change is carried as a patch in the repository (LGPL-3.0 allows it), kept as small as possible.

**The names need GS memory on the CPU.** paraLLEl-GS holds GS memory on the GPU. Reading it back for each new texture would stall the GPU. The CPU GS model already writes image transfers into its own copy of GS memory; it stopped doing so in GPU-only runs for speed ([performance plan](../ee/PERFORMANCE_PLAN.md), "Done"). With HD textures on, it does so again, and hashes from that copy. Textures the game renders itself (render targets read as textures) are not in the copy, and PCSX2 does not replace those either.

**Video memory (the user, 2026-10-20: at most 8 GB of VRAM in all).** Textures stay BC3-compressed on the GPU (one byte per pixel; a 1,024 × 1,024 texture with its mips is about 1.4 MB, 512 × 512 about 0.35 MB). A scene draws a few hundred distinct textures (437 on the Ultimate Battle Z screens and a fight, 633 in a versus battle), under 1 GB even if all were 1,024 × 1,024. The HD textures get a fixed budget, 2 GB by default and adjustable in the settings, with least-recently-used eviction; the pack is never loaded whole. With the renderer's own memory (a few hundred MB, more at 16× super-sampling) the total stays well under 8 GB at the highest settings; the budget and the renderer's use are measured in step 4.

**Loading:** 8.3 GB cannot be resident. An index of names is built at start (15,000 file names, no reads); a texture is loaded on its first use on a worker thread (the game draws the original until it is ready, as PCSX2 does), into GPU memory with a size budget and least-recently-used eviction.

## What it will look like

paraLLEl-GS does super-sampling (2× to 16×), not free upscaling. With 4× or more and `high_resolution_scanout`, it presents at twice the resolution (1,280 × 896) and samples textures at up to four times the density per axis, so HD textures show real detail there. That is the ceiling: output at 1440p or 4K the way PCSX2's hardware renderer upscales is not something paraLLEl-GS does. How far that can be pushed, and widescreen, are the [image quality plan](IMAGE_QUALITY_PLAN.md). Its notes also warn that a game which copies its frame to the display buffer through a texture loses the super-sampled detail; whether BT2 does is checked in step 4.

## The name check (step 1, run 2026-10-20)

`BT2_TEXTURE_NAMES` runs, compared with both packs by `texture_name_check.py`:

| Scene (2,200 to 3,000 flips) | Names drawn | Pack 2: same name | Pack 2: same texture hash | Pack 1: same name |
| --- | --- | --- | --- | --- |
| Ultimate Battle Z screens and a fight | 437 | 188 (Others 95, Text 51, Stages 27, Select pictures 7, Buttons 3, ...) | 225 | 153 |
| Versus battle (character 4 against 70, stage 22) | 633 | 92 | 146 | 78 |
| Story episode 0 (map) | 97 | 41 (Stages 35) | 58 | 5 |

- **Our names are PCSX2's.** Texture and palette hashes agree with pack 2 bit for bit. Pack 2 was dumped by an older PCSX2 that also wrote TCC into bit 14 of the format word; PCSX2 clears that bit when it reads a pack's names, and so does the tool. A name without a palette part stands for every palette, as in PCSX2.
- **Pack 2 is the pack.** Pack 1 also matches (it is not limited to the modified game), but it is a fraction of pack 2's coverage and has no character bodies.
- **The characters' palettes are drawn by the game, and relit all the time.** Each frame it uploads base palettes (8 × 2 pixels at blocks `0x3C40`, `0x3C80`, `0x3B00`, `0x3B40`, ...) and draws the whole palette pages `0x1E0` and `0x1D6` with two 64 × 64 sprites (the second blended in at a fixed weight), from which the body textures load their CLUT (2026-10-21, a fight on stage 8). Read back exactly as drawn, a body texture takes 103 to 107 different palettes in 2,000 flips; pack 2 holds 4 to 14 per texture, and 2 of ours match. So exact names, PCSX2's way, make the bodies HD only when their lighting matches one the pack's author captured; PCSX2 behaves the same. About 44 % of a fight's draws are a 256 × 256 shading texture pack 2 does not hold.
- **Not named:** 16-bit (PSM 2) and depth-format (PSM 0x32) textures, about 7,300 draws in a battle: frame effects the game renders and reads back as textures; no pack holds them and PCSX2 does not replace render targets.

## Drawing with the replacements (step 3, built 2026-10-20)

- **Names in step with the renderer.** The renderer takes a texture from GS memory when a draw needs it, but the GS sink used to hand it whole transfers after reading them, so the names' copy of GS memory ran up to a transfer ahead (BT2 streams about 340 KB of textures a frame through the same memory). With names attached, the sink hands each transfer on in pieces that end before an upload's data and before a CLUT load (`GsCommandSink::forwardBefore`), so the copy and the renderer agree whenever the renderer asks for a name.
- **The renderer patch** (`tools/graphics/gpu/parallel_gs_texture_replacement.patch`, applied by `fetch_parallel_gs.py`, listed in `config/parallel_gs.lock.json`): `GSInterface::texture_replacement` is asked before a texture is cached from GS memory; a block-compressed image it returns is registered with the page tracker like a texture from GS memory (dropped when the game overwrites that memory), addressed as the whole 2^TW × 2^TH texture at the original size, never put back into the renderer's image pool and never copied as a promoted frame. Textures with super-samples are not replaced. (A detail-over-the-game's-colours method, 2026-10-21, showed artifacts in the menus in play and was dropped at the user's direction: replacements are drawn instead of the originals, as PCSX2 does.)
- **Names as PCSX2's (2026-10-21, from Tenkaichi3Decomp's findings on its pack):** a palette texture is looked up first with the palette hash over the entries from the lowest to the highest index the texture uses (older PCSX2 versions, which made pack 2), then over the whole palette (newer ones), then the pack's name without a palette part. Palettes the game draws on the GPU are taken from a copy of their page made after each frame without waiting (`GsTextureNames::drawnPalettePages`, `takeDrawnPage`, `GpuGsBackend::copyDrawnPalettes`): the pages are redrawn whole each frame and change slowly, so this names as exactly as a read that waits (measured: the same 22.2 % of a fight's draws found, against 4.5 % without drawn palettes; the waiting read cost 15 ms a frame at 16x). **Except a palette overwritten later in the frame (2026-11-11):** where the game uploads another palette into a block of a page it drew over (Frieza's dome: the relit palette for the first pass, the sheen's for the second, both at 0x3C0C), the copy shows the upload; such a block is marked late, and a repeated upload over a drawn page is not skipped. **Copied before the upload (2026-11-11, the user: fighter textures popping in and out):** keeping such palettes original made fighters' HD bodies switch to the original in scattered frames, wherever another palette of their page was drawn; now drawn and late are followed by 8 x 8 blocks, and an upload over a drawn block first asks the renderer for a copy of its page as drawn (`GsTextureNames::on_late_upload`, `takeLatePage`, `GpuGsBackend::copyPageBeforeUpload`), which later loads of that palette read. A palette is not known (`Name::palette_unknown`, original texture) only until that copy has come back. Left (Tenkaichi3Decomp's rules for drawing replacements, if the user's look in play shows the need): always filtered, no mip levels for 2D art, held to the piece's rectangle of its sheet, alpha kept at the original's largest.
- **A paraLLEl-GS fix in the same patch.** Its whole-loop path for PACKED draws (ST or UV, RGBAQ, XYZ2) took the loop count from the size of the whole transfer instead of what is left of it, so a transfer ending inside a draw packet was read past its end and the renderer lost its place in the GIF stream (garbage registers, a lost device). Transfers that end inside a packet were rare before the lockstep; `bt2-gpu-gs-tests` sends a draw in pieces with poison behind each and fails without the fix.
- **Loading between frames** (`runtime/gs/gpu/hd_texture_pack.*`): the index of the pack's 14,830 names (170 duplicates, the first in path order kept; with PlayStation buttons the `Original Buttons` art) is built at start; a replacement asked for is loaded after the renderer's flush at the next frame boundary (creating images while the renderer takes GS data is avoided), and the original is drawn until then. DDS in BC1, BC2, BC3 or BC7 with their mips, read as UNORM; the budget drops the least recently used.
- **Measured** (Release, `BT2_HD_TEXTURES`, Ultimate Battle Z screens and a fight, 2,000 flips): 57,784 draws replaced, 159 replacements loaded, peak 115 MB of the 2 GB budget, no renderer errors, 25 s (12 s without the pack). Pictures at the same moments with and without the pack: `work/frames/hd-textures/` (the stage's grass, rocks and tree and the select screen's portraits sharper at 640 × 448).

## Order of work

1. **Name check (decides everything after it) — done 2026-10-20** (above); left from it: the drawn palettes. A diagnostic in tool runs: for each texture the GPU renderer creates, compute the PCSX2 name and report how many are found in each pack, per screen (title, menus, a battle, story). Expect most of pack 2's matching textures to be found on the screens that use them, and next to none of pack 1's. Compare a few names by hand with PCSX2's own dump of the same screen if the counts are low.
2. **XXH3 and the hasher** as a runtime unit with tests (block order per format, small-texture and partial-format paths, palette expansion, format word), checked against names in pack 2.
3. **The paraLLEl-GS hook — built 2026-10-20** (above); left: the drawn character palettes, the button art setting. (above) with BC3 images and their mips; the button-art choice; the duplicate rule.
4. **Super-sampling setting** (off, 4×, 8×, 16×) and high-resolution output, measured in a battle in Release (GPU and processor time per picture).
5. **The user's inspection:** pictures of the same scenes with and without the pack in `work/frames/`.
6. **Settings — built 2026-10-20** (HD textures and super-sampling under Display, the pack in `data/textures`; the button art choice still to come): the launcher's and the overlay's "HD textures" entry becomes available, with the pack folder `data/textures` next to the programs (like the disc image) and the button art choice.
7. **Names shared with the second renderer — done 2026-10-25** (texture hashes by page content identity, 97% taken; pack lookups by number; no naming log in the second renderer: an HD in-between picture 14.7 to 8.5 ms headless). Was: With 60 fps the in-between pictures' renderer names every texture again, though the frame it replays uploaded the same data in the same order as the main renderer's frame a moment earlier; in a CPU-vs-CPU battle that naming makes an in-between picture take 15 to 18 ms, more than the field it has ([60 fps plan](HIGH_FRAME_RATE_PLAN.md)). Native: the main renderer's GS thread keeps, per frame, the names it gave each texture state; the second renderer takes them instead of hashing again, with a check that falls back to naming when the replayed state differs. Checked by the replacement counts and pictures with and without the share.
8. **Native texture streaming (the user, 2026-10-25: use the machine's RAM, VRAM and cores).** Today a replacement is read and made a GPU image at the next frame boundary after its first use, so the original shows for a frame or more and big loads hitch. Instead: an index of the pack's files read at start; a background thread that reads files ahead into RAM (the textures a stage and its fighters used before, then neighbours by name) and makes the GPU images off the GS threads; a VRAM budget that keeps more (pack 2 is 8.3 GB in 15,097 files; a fight uses about 276 of them, 219 MB, against a default budget of 2 GB of a 16 GB card). Measured by the draws drawn as the original while their replacement loads, and the slowest flips at a stage's start.
   **Built 2026-10-26** (`gs/gpu/hd_texture_pack.*`): a loader thread of its own (Granite thread index 3) reads the files and makes the GPU images, in the order the renderers ask; nothing is loaded on the game's thread at a flip any more. A renderer that first needs a file waits up to 5 ms for it; one not ready by then is drawn as the original without paraLLEl-GS keeping that original (`parallel_gs_replacement_pending.patch`: it is cached for the render pass only), so the replacement shows from the next draw after loading. Before, a texture first drawn while loading kept its original until the game overwrote its pages. Measured (CPU vs CPU fight, Release): before, every file started as the original (596 lookups while loading, headless); now 5 of 99 files not ready at their first draw headless, 26 of 103 in the window with 60 fps (both renderers asking at a stage's start), and 1,107 more draws replaced in the headless fight. No usage record is kept between runs (the user's decision, 2026-10-26: no file of the textures used). Left: the budget sized from the card's free video memory; reading files ahead (by the stage being loaded) if pop-in is still seen.
   **Readers, 2026-11-02 (the user: slight glitches as a fighter's textures first stream in, first fight only).** The user's session that day: 294 of 487 files not ready at their first draw. The loader read each file a byte at a time, alone, and in one queue with the lit variants' colour reads (a fight's start queues hundreds), so files a frame waited for sat behind variants. Now three reader threads read whole files (and variants' colours), files the renderers asked for first, and the loader thread only makes the GPU images (at most 8 files read ahead of it); the run's HD line gives the readers' and the loader's time. Measured headless at the user's settings: the same fight with a warm file cache 30 to 24 files late (213 and 234 loaded, 119 ms reading, 91 ms making images in all); a fight not read before (cold cache) 20 of 70 late, reading 3.8 ms a file. No flicker between the main and the in-between pictures seen headless (each in-between picture lies between its neighbours over the fade-in, flips 372 to 420). What the user saw is not reproduced yet: the user's description or a picture is needed.
9. **Colour-matched variants for the fighters (the HD bodies).** The game relights a fighter's palettes about a hundred times a fight, the pack holds 4 to 14 lit variants per body texture, and a name matches only an exact palette, so the bodies are HD only now and then (as in PCSX2). The lighting stays the game's own; native code compares the palette the game just lit with each variant's colours at the texture's size (a small summary, once per new palette) and draws the closest variant as a normal replacement, no shader change. Only for textures whose palette the game draws (the fighters'); the shading texture pack 2 lacks stays original. If the user sees the variants' captured lighting as wrong in play: a shader that applies the game's current colours to the HD texture, limited to the fighters (the general version made artifacts in the menus, 2026-10-21).
   **Built 2026-10-26.** Evidence first (CPU vs CPU fight, stage 8): 1.23 million of the 3.6 million named draws without a file are of textures the pack holds under other palettes; the relit body textures take 100 to 390 palettes a fight against 2 to 7 variants each. All of pack 2's palette files are BC3 with full mip chains. Built: `gs/textures/texture_colours.*` (a texture's colours averaged in 4 x 4 cells, weighted by alpha; a BC1 to BC3 level read the same way); `GsTextureNames::colours` (the texture with its current CLUT; the pixels of each index in each cell kept by texture hash, so a new palette costs a sum over a few hundred counts); `Name::palette_drawn` (the CLUT came from a page the game drew); `HdTexturePack::closest` (the pack's files by texture and format; each variant's colours read once by the loader thread from its smallest level of at least 16 x 16). A drawn palette without its own file gets the variant with the smallest root mean square difference of the cells' colours, if within 24 of 255, chosen once per palette by each renderer and drawn as a normal replacement. Measured over 1,202 palettes in the fight: half within 9 of a variant, four in five within 24; past about 40 the colours are plainly another lighting. Draws replaced (headless, 4x, 2,200 flips): 389,112 without variants, 562,130 with (+44 %). In the window at 16x with 60 fps: 1,907 palettes by a variant, 501 left original, 29.97 flips per second, 2,131 of 2,330 in-between pictures shown. 60 fps check mode with HD exact at all five compared flips (the two that differed by under 100 bytes before now equal too). Pictures with and without for the user: `work/frames/variants/`. Left: the user's look in play (if the captured lighting looks wrong, the shader above). The limit was raised to 48 the same day (the user: approximate choices are fine): 35 of 947 palettes left original in a fight instead of about one in five. Only drawn palettes take variants: of the other textures the pack holds under other palettes, the ones seen are effects tinted by the stage (the nearest smoke variant 123 from the game's), whose variants are another look.
   **Faces and muscle lines (2026-11-09; the user saw them missing with HD on the RX 9070 XT, not a card fault).** A fighter's face and its muscle lines are textures of their own, whose variants in pack 2 come in two kinds: with the lines, and plain skin (the palette hides them; Goku's face `c31bdfbde06d0bb5`: two of four variants plain, their colours' spread 0 against 52). The few dark pixels hardly move a cell's average, so a plain variant a little nearer in lighting won, and the face went blank. Each cell's summary now also keeps how far its colours spread (`TextureColours::spread`, the standard deviation averaged over R, G and B), added to the distance in quadrature, so equal spreads leave the colour distance and its limit as they were; spreads depend on the scale, so a variant's colours are kept at each level of at least 16 x 16 and compared at the game texture's width. Measured (the CPU fight, 1,210 flips): Goku's two face textures now take lined variants (the plain one only 12 times, at distances falling to 3.6, where the game's own palette fades the lines); 1,145 palettes by a variant and none too far, as before; pictures at flips 700, 1,200, 1,500 and 2,000 show the faces and lines as without HD (`work/frames/hdface/`). Test: a lined cell against a plain one nearer in average.
   **The variant's colours fitted to the game's (2026-12-21; the user: Kaio-ken not as in the original).** Kaio-ken blends the body's
   palettes towards red; the pack has no red files, so the nearest normal variant was drawn (43 to 58 away), and the body stayed
   orange and blue. Now the choice comes with a gain and an offset per channel (`TextureColours::fit`, least squares over the cells,
   held near the ratio of their spreads), and the limit applies to what is left after them. The renderer applies them to the
   replacement as it samples it (`tools/graphics/gpu/parallel_gs_replacement_recolour.patch`, the last in the lock; the native passes `glow`
   and `fighters` too). Measured (CPU fight, flips 3,180 to 3,400): 2,419 choices, median 2.5 left after the fit, at most 21.9, none too
   far; the pictures show the red body as without HD textures. Tests: `texture_names_tests`, `gpu_gs_tests`. The game's normal lighting
   comes nearer to the original too. **Two costs found in paced replays** (0.5 ms a picture on the GS thread) and removed: a table of the
   changes by texture hash, searched for every texture and grown to 20,000 entries in 22 s (the change is kept with the
   cached texture now), and the packed values read back from GPU memory (put together first, written once). Level with the build
   before since: 10.12 against 10.03 ms an in-between picture (three runs each, CPU fight, no window).
10. **Finished 2026-10-26** (the user: HD textures done in this pass). (a) The video memory budget is half of what the card has free when the game starts (VK_EXT_memory_budget; 256 MB to 8 GB; 7.6 GB on this 16 GB card), unless given. (b) Read ahead: a variant's image is made from the bytes its colours were read from, so a relit fighter's next variant is there before its first draw (108 to 126 in a menu walk and fight). (c) The button art: a setting (PlayStation or Xbox, `BT2_HD_BUTTONS`). (d) Coverage measured: in the menus (title to stage select, the gate's walk) 97.6 % of the named draws are replaced; `BT2_HD_SHOW_MISSING=1` draws every texture without a replacement in magenta, and the pictures show none in the dialogs, title, main menu, mode menus and character select. Left original there: the Map Select stage preview (a moving picture, a new texture every frame), the publisher logos and the opening film, a 32 x 32 character piece the pack has only in other characters' colours, and a 128 x 256 texture it has only in another shape. In a fight about 45 % of the renderer's lookups are replaced; 44 % of the draws are one 256 x 256 texture drawn over the whole screen (a full-screen pass, magenta over everything with the diagnostic) and most others missing are 512 x 512 screen effects read from the frame buffer: no pack holds those. The HUD is replaced (frames, portraits, bars, numbers).
11. **Sharp replacements and smooth first loads (2026-10-26).** (a) The replacements' detail shows: 2D art takes its texture coordinates per sample and the scanout goes to 4× with 16x ([image quality plan](IMAGE_QUALITY_PLAN.md), step 3). (b) A file's first use no longer holds the GS thread 5 ms each: the first uses of a frame share 4 ms (`HdTexturePack::startFrame` at each flip). On Map Select a new stage's art made one wait of up to 90 ms, longer than the sound device's 50 ms queue, and the music lagged (the user); a file not ready shows as the original for a frame or two (153 such first draws in the Map Select walk against 89). (c) Coverage of a whole CPU-vs-CPU battle with `BT2_TEXTURE_DUMP`: no HUD art without a file; the radar's inside is drawn by the game each frame; the rest are effects (ki blasts, glows, explosions, lightning), single-colour shading textures, the game's own buffers and three stage textures, none in pack 2.
12. **Loaded ahead from the game's own loads — built 2026-12-22** (the user: smarter than a list of what earlier sessions drew). Ten files first
    drawn in one frame held the renderer 4 ms, an uneven picture at the same place in every replay.
    - **Evidence:** the game's files hold each texture as the GIF packet it later sends unchanged: a tag with TRXPOS, TRXREG and TRXDIR, then the
      IMAGE data, always as a 32-bit transfer. Its size leaves few texture sizes and formats, and the pack uses only 33 format words. Of the 65 HD
      textures first drawn in the user's first fight, all 65 were found in the game's memory before its first frame.
    - **How:** while the game loads, a thread of its own scans its memory for those packets (`gs/textures/loaded_textures.*`), names what each could
      hold as a drawn texture is named, and keeps what the pack knows: a 64-bit hash does not match by accident. No address of the game is needed.
      The files, all lit variants included, are read behind everything a renderer asks for (`HdTexturePack::expect`), half the budget at most.
    - **Cost:** about 3 ms a scan, up to 10 a second while loading; in a fight, where the music is read all the time, one every 2 seconds.
    - **Left:** 40 to 55 files a session are still not ready at their first draw (113 before), 26 of them before the first fight; which ones was not
      looked into. No regular picture was late for them over seven fights.

## Drop shadows of replaced 2D art (2026-11-02)

The user: the story dialogue's text unreadable with HD textures (their PCSX2 picture, without the pack, shows the game's bold pixel font). The pack replaces the dialogue font (`34fa811594a154e6-55c6e47b50da12a2`, a thin typeface at 4x); the game draws each letter twice, first a grey copy at half strength one game pixel right and two down (vertex colour `40404040`, blended), then the black letter: with the thin HD letters that offset reads as a second letter. The user chose the pack's font with the shadow fixed. `tools/graphics/gpu/parallel_gs_replacement_shadow.patch`: when a sprite drawn with a replacement follows a sprite with the same replacement, texture coordinates and size, in another colour, at most two pixels away, that first sprite is moved toward it to the offset divided by the replacement's scale (one HD texel step for each original one), its edges per sample. Only with super-sampling and a replacement; without HD nothing changes. Checked: the dialogue at 16x with pack 2 (`work/frames/dialogue/tight-compare.png`), the gate; the series applied to a clean archive of the pinned revision. Not yet seen by the user.

## Outlines and edges of replaced 2D art (2026-12-21)

The user: text slightly blurry with a bad shadow, white cubes at the bottom of letters, artifacts in menu text. Two causes, both in how a replacement was drawn; `tools/graphics/gpu/parallel_gs_replacement_edges.patch`:

- **Outlines.** Menu text and a super attack's name are drawn as eight copies in another colour, a pixel across and two up and down, then the letter. The shadow fix above took one copy; around the HD font's thin strokes the others showed as stepped, doubled edges. Now all the copies before a letter move in, to a third of their offset (halves left gaps beside thin strokes, quarters are thin), with per-sample edges that reach as far as the letter's whole-pixel ones.
- **Cut edges.** A replaced sprite was held inside the middles of its original edge texels: half an original texel (two HD rows) was lost at each end and the last row before it drawn on to the sprite's end, square feet under round letters and at the health bars' slanted ends. The sprite's texture entry now counts in the replacement's texels, so it is held at its own edge texels, and a last texel the original does show is kept. Art starts where the sprite's coordinates start: the pack has specks in the half texel before some letters. The native passes `glow` and `fighters` take the size from that entry; with the original's size they drew wrong glows (seen by the user in a test window, never committed).

Checked: the CPU fight at five flips, the same picture as before outside the HUD; the benchmark's fight 1 at twelve flips and seven in-between pictures, differences only at text and HUD edges (up to 0.16% of a fight picture); before and after in `work/frames/text-edges/`. Without HD textures nothing changes. Edge smoothing's effect on text was not measured.

**The border wider again** (2026-12-21, the user: "a slight black border like it had before"). At a third of its offset the outline was a
third of a game pixel wide at the letters' sides. Now the copies at the corners go to two thirds across and half down (about 1.6 screen
pixels each way at 1280 x 720 widescreen) and those between them to a third, so no gap opens beside thin strokes
(`tools/graphics/gpu/parallel_gs_outline_width.patch`; `work/frames/shadow-hud-text/text-before-after.png`).

## The texture names' load (2026-11-02)

With HD textures the main renderer's GS thread spent about 11% of its time in the texture names. Line by line (`profile_lines.py`): CLUT loads of 256 entries (each entry's address computed through the page tables, and whether to read a drawn page's copy decided per entry) and the scan of a 4-bit texture's indices while hashing (per byte, through `std::min` of an initializer list). Now a load takes its entries' offsets from a table made once (CBP's first word plus each entry's place in a page-wide PSMCT32 square) and decides the drawn copy once per page (a palette spans at most two), and the scan takes 16 bytes at a time (SSE2 minimum and maximum). Uploads repeated into unchanged blocks are skipped since earlier the same day (`block_written_`). The CPU fight with HD at 16x, 2,000 flips: the GS threads' work 26.8 to 22.4 s (about 2.2 ms a flip on the main GS thread). The naming log has the same 4,738,397 namings; lit palettes' names vary between runs with the GPU's timing as before (two runs of one build differ as much).

## Open: Frieza over the ocean (the user's picture, 2026-11-12)

Reported only; not investigated yet. The user's screenshot (kept locally, `work/frames/hd-textures/user-2026-11-12-frieza-ocean.png`): Frieza (first form) flying over an ocean stage, close up, with HD textures on (their usual settings: 16x, HD, widescreen, 60 fps, light depth of field; not stated for this picture).

- **What shows:** around Frieza's outline a second, light blue edge offset up and to the left of the body (a doubled outline); the lower edge of his right shoulder pad broken into short horizontal lines; the water's texture and his shadow on it in coarse blocks with stepped edges; a soft orange band across the top (the horizon).
- **The user's view:** a problem of texture streaming, probably in the HD textures' handling, not the renderer.
- **Not known:** whether it shows without HD textures, without 60 fps (an in-between picture) or with the light depth of field off; whether it lasts or appears as the textures first stream in; which stage and character variant; whether PCSX2 with the same pack shows the same.
- **First checks when taken up:** the same fight headless (`BT2_START_BATTLE` with Frieza's first form on the ocean stage) with and without `BT2_HD_TEXTURES`, `BT2_SIXTY_FPS` and the depth of field, pictures in `work/frames/hd-textures/`; the run's HD line (files not ready at their first draw, drawn palettes left original); then the user's look.

### The same look in fast movement (the user's picture, 2026-12-08)

Reported only; not investigated yet. The user: with Frieza and other characters, when they move fast, the texture
"gets weird". Their screenshot (given in the conversation, not kept as a file): Frieza (final form) dashing on Earth's
plains at night, close up, speed lines drawn by the game behind him; their usual settings (16x, HD, widescreen, 60
fps, HD outline, light depth of field).

- **What shows:** the body pale and washed out, a second grey-blue outline offset down and to the left of the body
  (as in the ocean picture above), and the dark edges doubled around the head, the arms and the tail.
- **Likely places to look, in order:** the game's own afterimage of a fast fighter (a translucent copy drawn another
  way; the 60 fps work fixed one such pairing on 2026-10-26 in the in-between pictures, so a check with `BT2_SIXTY_FPS`
  off comes first); the HD outline's native pass on the copy; the HD texture of the copy, drawn with the fighter's
  palette lit differently. That it follows fast movement and shows on several characters points away from the
  streaming of one texture.
- **First checks when taken up:** a CPU fight with fast dashes (`BT2_START_BATTLE`) at the user's settings, pictures
  of the dash with and without 60 fps, HD textures and the HD outline (`BT2_NATIVE_PASSES=-ink-edges`); with
  60 fps, the in-between picture against its two frames; then PCSX2 with the same pack at the same moment.
- **Not reproduced yet (2026-12-08).** The user: not only Frieza, but most visible with him. Their second picture
  also shows the whole background in coarse square blocks (trees, path), as if a quarter-size copy of the picture
  were drawn back unfiltered. Runs at their settings (16x, HD pack 2, widescreen, 60 fps, depth of field 25):
  Frieza (27, 28) against Goku on stages 0 to 19 (one picture each), a CPU fight on stage 13 (Earth at night)
  every 10 flips over 1,400 flips, and scripted dashes (X + forward, the user's; L2 + X + forward) at close range
  and from the start distance: no blocks, no pale copy. The game's own full-screen chain is the same in every one
  of 400 recorded flips (`BT2_GIF_DUMP`, the night CPU fight): depth to alpha, a 256 x 256 copy shrunk to 128 and
  64, blurred and drawn back added, then a 256 x 224 copy drawn back into alpha only; all filtered (TEX1 0x60).
  So the look needs a move or state these runs did not reach. Asked of the user: which move (a dash from far,
  Dragon Dash, a teleport, a rush) and whether it stays with 60 fps off or the light depth of field off.
- **Reproduced and traced to the widescreen patch (2026-12-08).** The user played a fight (recorded,
  `work/pad/frieza-play.txt`, replays exactly; Raditz against Frieza, first form, on Namek; fighter 30 on stage 13
  for the first part): Frieza's guard break (the light blue-white effect, named by the user; flip 6,620) and knocked-back afterimage (6,665). The pale copy
  itself is the game's own effect (also at plain 1x). Switching settings one at a time at flip 6,620: 1x, HD at
  1x, 4x, 16x, 16x without native passes, 16x without super-sampled textures, depth of field 25 and 60 fps all
  draw Frieza alike; only `BT2_GAME_PATCHES=widescreen` makes him whiter, with the glow wider than his body. Not
  a texture or HD matter: the HD plan is the wrong home, kept here because the report started here.
  - The guard break's glow is 27 additive quads (TEX 0x2C78 and 0x2C98, ALPHA 0201). With the patch they are 4/3 larger in
    both directions (49 x 57 to 66 x 77 pixels; the 3D scene only narrows to 3/4), so they cover more of the
    fighter.
  - Leaving out one patch word at a time: only 0x386DC8 (an aspect, 7/6 to 14/9) sets their size (without it
    60 x 70, the 4:3 size); but it is also the battle camera's aspect (without it the whole view zooms out), so it
    stays. The unpatched copies of 433 (0x385800, 0x386E2C) and 7/6 (0x386D84, 0x386E1C) do not change the glow
    (0x385800 moves the battle camera). PCSX2's patch has the same words, so PCSX2 with it should show the same.
  - The right size in 16:9 is 3/4 of the 4:3 width at the same height (45 x 70). That needs the code that sizes
    these quads from the camera's aspect, patched to scale x only (a code word for `game_patches.json`). Not found
    yet: the battle projection's record is at 0x386DD8 (aspect 16 bytes before it), and its pointer is taken at
    0x2C2F68, 0x2D0F34, 0x2D113C, 0x2D2434 and 0x2D2568.
- **The user: the guard break looks right; the fault is body parts without their texture (2026-12-08).** Their
  picture: Frieza's tail, legs and an arm plain pink, without the lines, in one frame and lined in the next. In the
  replay (flip 6,640): plain only with HD textures (1x HD, 16x HD, 16x HD 60 fps); at 1x and 16x without HD the
  lines are there. **Cause:** step 9's lit variants. The pack holds most fighter body textures twice or more,
  with their lines and plain (lines hidden by the palette, as the game draws them when it fades them); a palette
  the game lit anew has no file, and the closest colour chose among both kinds. When the game's lines sit between
  the two (lit differently, or fading in), the colours of both are about as far (the tail: 20.6 and 18.0), and the
  plain one won in many frames. Measured over the user's fight (3,668 variant choices, 64 textures of Frieza,
  Raditz and Goku): 412 choices drew a plain variant for a texture with clear lines (cell spread 8 or more, a
  variant with lines at hand), 18 textures, up to 49 times each; the choice switched between plain and lined 310
  times. **Fixed** for every fighter (`HdTexturePack::closest`, `TextureColours::detailDistance`): the amount of
  detail first (the variant's mean cell spread against the game's, a shortfall counting three times an excess),
  then the colour among the variants within 10 % (at least 2) of the best detail. On the same choices: 36 such
  draws, 183 switches; the rest follow the game's own fades. The replay at the user's settings draws the tail and
  legs lined at flips 6,635, 6,640 and 6,645. **The user confirmed the pictures (2026-12-08): "it looks good"** (pictures of
  the replay, not their own play yet). The widescreen glow above is a separate, smaller matter, left open.

### Burter's body without its lines (the user, 2026-12-09)

The same fault as Frieza's above, with Burter (fighter 24; Jeice is 25; Full Power Frieza 31). Measured with
`BT2_HD_VARIANT_LOG` (every lit variant choice with each candidate's detail and colour distance and its mean cell
spread) over a CPU fight, Burter against Jeice on the Wasteland at the user's settings: 43 choices drew a plain variant
for a texture the game draws with lines. Two of Burter's small textures (32 wide, `655664027c84b7a3` and
`2706f988b50b2207`) are lit dark by the game: their lines are faint (mean spread 8 to 14) and the pack's lined variants
bright (42 to 54). As a difference the lined variants were too detailed by 30 to 40 and the plain one (0.5) short by 3 x
10, so the plain one won. **Fixed:** the detail distance is now the logarithm of the ratio of the spreads, each plus 4
(block compression and smooth shading give a few levels), a shortfall counting twice; variants within 0.15 (or 10 %) of
the best detail count as equal. Replayed on the logs of three fights (Burter against Jeice, Frieza's first form against
fighter 30, Frieza's second form against Goku): plain for lined 43, 3 and 22 before, 1, 0 and 0 after; no plain
texture given a lined variant; fewer palettes left original. A live rerun of Burter's fight: 0 of 1,930 choices plain
for lined. Not yet seen by the user in play.

### Full Power Frieza's head dome red for a moment (the user, 2026-12-09)

The user: the purple domes on Frieza's head and shoulders turn red "from a distance", with Full Power Frieza. Seen in
a headless run at their settings (Goku against fighter 31 on stage 13, flip 1,850, just after a hit): the head dome
red in the HD picture. Three reruns of the same frame drew it purple, as the original does (the dome's colour measured
equal with and without HD, 106,85,130 against 108,83,128), so it depends on timing, not on the game.

- **Cause (from the code; the red frame itself not reproduced):** a palette the game draws (the fighters' relit
  palettes) is named from a GPU copy of its page made at a frame's end without waiting, one to three frames old
  (`GsTextureNames::takeDrawnPage`). The game relights slowly, so that is usually exact; a hit's flash (sprites of
  another colour blended over the palette, the BT3 decompilation's notes: dimming, distance fade, tint and hit flash all
  work on the palette) changes it within a frame. While the copy is older than the flash's start or end, the dome is
  named by the other palette and drawn with that palette's HD file or lit variant. How old the copy is depends on the
  GPU's load (more at 16x in a window than headless).
- **Tried and reverted:** recording the colours of the draws over each palette block per frame and refusing a copy
  taken under other colours. The game draws over one block 10 to 50 times a frame and loads the palette between those
  passes, so a CLUT load mid-frame compared part of a frame with a whole one: 3.3 million loads refused in a fight.
- **Next:** compare at the same pass (the n-th load of that block in the frame against the n-th of the copied frame),
  or compute the palette on the CPU from the uploads and the blended sprites (the draws are flat sprites over 16 or 256
  entries); first a diagnostic that logs, per load, whether the copy's frame drew the block the same way, to measure
  how often a fighter is named by a stale copy.

### Turles' face without its lines for a moment (the user, 2026-12-09)

The user, watching the demo fight (Piccolo against Turles) at their settings: around flip 1,200 Turles' face "became
smooth", like Burter's and Frieza's faults. Not the predicted pictures (2,246 of 2,246 equal to the main renderer's in
that run). The face's lines are a texture of their own drawn over the head with a palette (`35d9304c5d99cf49`, eyes
open; `a28015898dc0de91`, eyes closed): the pack holds each with its lines and blank (palette `a1957bacb2220029`, the
lines hidden). The game shows one and hides the other by swapping their palettes. `BT2_HD_VARIANT_LOG` over 55 s: the
blank variant chosen 2 to 3 times for each while the game's texture had no lines (spread 0.0 to 0.4) and the lined one
when it had (37). A swap shown with a copy taken before it draws the blank variant over a visible face: the same
cause as the red dome above (a palette named from a copy one to three frames old). **The fix is the one the dome
needs, for every drawn palette:** name it from what it holds at the CLUT load. Done: "Drawn palettes painted" below.

### Drawn palettes painted (2026-12-09)

The general fix for the red dome and Turles' face (the user: "make a general fix and not targeted only at Turles so
the bug won't return"). **Measured first** (`BT2_PALETTE_CHECK`: every 97th CLUT load compared with the renderer's GS
memory read back at that moment; demo fight, 45 s): of about 13,400 loads from drawn palettes, about 3,700 named a
palette the GPU did not hold at that moment (28 %), 1,840 of them from a stale copy; of 11,300 from uploads, 10.
Clipping the draws by the scissor (off-screen triangles had marked palette pages drawn) without more made it worse
(54 %): pages no longer marked were no longer copied back. `BT2_PALETTE_DRAW_LOG` showed what draws over the
fighters' palette pages: only 64 x 64 sprites copying a 32-bit texture the game uploaded (TEX1 0, point sampling) into
a 32-bit frame, Z test always and Z writes masked; the first pass replaces (ALPHA `0x8000000064`, Cs), the next blend
into it with FIX 0x13 to 0x7f and FBMSK `0xff000000`.

**The fix** (`gs/textures/palette_painter.*`, used by `GsTextureNames`): such a sprite over a palette page is drawn on
the CPU into the names' copy of GS memory with the GS's rules (coverage from the first pixel at or after the left and
top edges, the second vertex's colour, UV, the four texture functions and TCC, blending with PABE and COLCLAMP, FBA,
FBMSK, wrap modes) and counts as written, so the CLUT load reads the palette as it is at that moment, swaps within a
frame included. Painted palettes are still marked drawn (the lit variants are chosen as before). Painting needs the
texture's blocks and, when the draw reads the frame, the frame's blocks to be known (written by uploads or painted);
any other draw is noted by its frame area (and Z buffer's), so a block the renderer drew is never read as known. What
is not painted (other primitives, filtered or 16-bit-frame draws, unknown sources) keeps the copy's way, with the
reason counted. Every generalized case has a test (`texture_names_tests.cpp`: a 1:1 copy, a masked blend pass,
coverage, the scissor, refusals, a palette swapped within a frame).

**Result** (same check, demo fight 45 s, 1x and 16x alike): 11,753 sprites painted; loads from drawn palettes wrong
14 of 10,628, from uploads 0 of 11,490. The 14: the first relight of a fighter's palette page comes before the page's
first CLUT load (a page is watched from its first load), so that frame's loads take the copy's way. Not painted in that
fight: about 25,000 filtered sprites and 60,000 draws into 16-bit frames over pages that held a palette once (the
stage's effects), none of whose loads were wrong. **Waiting for the user:** Turles' face and Frieza's dome in play;
Frieza's fight was not run here.

### Fighters blurry from far away (the user, 2026-12-09)

The user: character models look bad from afar; asked whether the BT3 projects fix it. Not in the references: neither
the BT3 recompilation (`bt3r`) nor the BT3 decompilation (`t3d`) changes the models' detail with distance; the
decompilation's notes describe only a fade of the palette with distance (near 40, far 120) and the models' own draw
pass. In a far shot of Frieza's second form (Goku against fighter 28, flip 2,150) the HD and original pictures look
alike, which suggests the far model's textures are not replaced. `BT2_HD_SHOW_MISSING` cannot show it (its magenta
reaches the relit palettes and draws the fighters black). **Next:** `BT2_TEXTURE_NAMES` over far and near frames of one
fighter, to see whether the game draws other (smaller) textures or other models far away, and the GS's TEX1 (mip levels
and LOD) of those draws; then the fix follows from which it is (the pack's names, the LOD computed at the super-sampled
resolution, or a game patch).

**The same model and textures at every distance (2026-12-14).** The CPU fight's flips 900 and 1,700 (`BT2_GIF_DUMP`,
`gif_dump_draws.py --registers`), each with Goku near and his Super Saiyan opponent far (about 11 x 12 and 23 x 28
game pixels): every fighter draw grouped by texture and palette. The far fighter uses the same textures (the same
blocks, sizes and palettes) with the same number of primitives for each as when nearer (1,128, 1,655, 226, 406, 527
and so on, at both flips), and the near Goku likewise: the game has no far models and no far textures. Every fighter
texture has TEX1 0x60 (one level, bilinear): no mip levels, so no LOD choice either. A far fighter is only small;
the pack's textures are drawn, but a 256-texel texture over 20 game pixels has no room to show its detail. Nothing on
the texture side can sharpen him: what can is more pixels (the [image quality plan](IMAGE_QUALITY_PLAN.md)'s step 8,
more samples than 16x, the user's decision) or the game's camera. Closed as a texture matter.

## Solved: the HUD's bars and digits not in HD on Namek (the user, 2026-12-21)

On Planet Namek (stage 14) the fight HUD's bars, gauges and digits showed the original art, on every run; frame and portraits
were HD. Other stages were right.

- **Cause.** The names are taken from a copy of GS memory that follows the game's uploads and, since "Drawn palettes painted", its
  sprites over palette pages. On Namek the game clears an area that covers a palette page and the pages of the HUD's art, then
  uploads that art again. The clear was painted into the copy but noted by block only in the palette page, so the upload looked like a
  repeat of the last one into unchanged memory and was skipped: the copy stayed black and the names were of black textures.
- **Fix.** A painted sprite now counts as a write in every block it covers (`GsTextureNames::paint`).
- **Checked.** The same fight at the same flip before and after: bars, gauges and digits in the pack's art, in the in-between pictures too. A unit
  test (a clear over both pages, then the same upload) fails without the fix.

## Solved: hollow trees on the horizon (the user, 2026-12-22)

On Namek at night (stage 13) the farthest trees were outlines with the sky inside; without the pack they were solid. The game draws them where alpha is at
least 127 (opaque is 128), and the pack's files, all BC3, hold much of their solid area at 126. Alphas of 124 to 127 are now made 128 as a file
is read (`gs/textures/opaque_alpha.h`; an edge texel without an opaque alpha near is left). It costs nothing while drawing. Daytime Namek's trees were hollow too,
and foliage on other stages is fuller; elsewhere the pictures keep all but edges (0 to 1.4% of the pixels on nine stages). Test:
`texture_names_tests`, every pair of block ends.

## Solved: characters under water not in HD (the user, 2026-11-12)

**Solved (the user, 2026-12-08):** characters under water are drawn in HD; the notes below are kept as the record.

Reported only; not investigated yet. With HD textures on, a fighter under water (on the stages with water a fighter can dive into) is drawn with the original textures, not the pack's.

- **Likely the same as the low resolution under water (2026-11-12, to confirm with the user):** on Namek (stage 14) the game draws the whole picture under water back from a copy half as tall, which with super-sampling kept none of the frame's samples: HD fighters came back at 512 x 224 and looked like the original. The native pass `underwater` ([hybrid rendering plan](HYBRID_RENDERING_PLAN.md), step 3b) now draws it from the frame's samples. If the user still sees original textures under water, the checks below apply.
- **Lit variants (2026-11-12):** the limit for a lit variant rose from 48 to 64: in a two-player fight Kid Gohan's face detail is lit 50 to 52 from the pack's nearest variant (the same art a little lighter) and stayed original in a third of its draws, popping against the HD face (the user: fighters not always sharp).

- **Not known:** whether every fighter or some, all of the body or parts; whether it lasts while under water or the replacements come back after a moment; which stage; whether PCSX2 with the same pack shows them in HD there.
- **A possibility to check, not a finding:** the game may draw a fighter under water differently (other palettes for the water's tint, or the body drawn through a copy), so the names the pack is looked up by would differ from those above water.
- **First checks when taken up:** a fight on a water stage headless with `BT2_HD_TEXTURES` and `BT2_TEXTURE_NAMES`, a fighter under water: which names its draws get and whether the pack holds them (or a lit variant), and the run's HD line; pictures in `work/frames/hd-textures/`.
