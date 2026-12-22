# Handoff

Updated 2026-12-22. The state for the next pass; rewritten, not appended to. Order of work: ["Next"](../project/IMPLEMENTATION_PLAN.md#next).
How to run things: [recipes](../guides/RECIPES.md). Done work: [December](2026-12.md).

## State

- **Branch:** `master`. Last release: v1.0, 2026-12-21 (the user chose the number). Keep the branch `linux`: its notes link to it.
- **Last gate:** 2026-12-22, with the one Low input lag setting: 31 of 31 comparisons, the scripted fight on its hash `aeff76be1011da3b`.
- **Priority** (the user): frame times, input lag and even pictures at 60 and 30 fps, by cause and not one stutter at a time; then players'
  glitches. Less input lag must not cost frame drops or slowdowns.

## Open work: one Low input lag setting, even pictures

Built and through the gate ([run-ahead plan](../plans/ee/RUN_AHEAD_PLAN.md)); sound and pictures identical with it on and off, at 30 and 60 fps:

- Run-ahead is part of "Low input lag" (`BT2_LOW_INPUT_LAG=1`); no second setting.
- 60 fps: the in-between picture, due first, is drawn before the frame's own (`GsRenderThread::hold`); a camera cut repeats the frame
  before; pictures are shown 7 ms (60 fps) or 6 ms (30 fps) after their usual ready time, and that time rises gently.
- HD textures drawn in earlier sessions are loaded at the start (`BT2_HD_USED`; the player's list is `hd-textures-used.txt`).

Numbers against every version: [versions compared](../reference/VERSION_COMPARISON.md).

- A window closed in a fight ends the game (it froze with Low input lag on, commit c04efd0); the texture list is saved at every normal exit.
- 4 GB of video memory: 2.6 GB at 1x, 3.0 at 4x with HD textures and 60 fps, on a card said to have 3.3 GB free (`BT2_GPU_MEMORY_LIMIT`).

**Next** (the user): HD textures found in what the game loads before a fight, instead of a list from earlier sessions; regular 60 fps gaps near 17 ms.

**Missing:** the seven fights on the final code; the player's program in play; Linux; a real 4 GB card.

## Waiting for the user

**To look at in play** (pictures in `work/frames/`):

- Low input lag in 60 and 30 fps fights: quicker, and as smooth as v1.0? They found the first version less smooth.
- Super attacks at 60 fps: flash, glow, debris, camera cuts, stutters. `user/last-run.log` counts the uneven gaps: read it first when they
  report any.
- Fighters' shadows (`shadow-sharp/`, `shadow-hud-text/`): dashes, edges, two crossing; the ki gauge, the text's border.
- The destroyed Namek at 60 fps (`namek-fountains/`), Kaio-ken (`kaioken/`), smoke (`smoke/`), text and the HUD at the edges (`text-edges/`).
- Goku's win lines against other opponents; the HUD in HD on Namek; HD Burter's lines, Frieza's dome, Turles' face.
- The health bar on hits, the radar as a fight starts, the fight intro at 60 fps, the settings tabs (`launcher-tabs/`).
- The hitches 1 to 3 s into each fight, since the readbacks are answered later.
- Beam struggles by buttons: "beatable, not too easy" ([plan](../plans/input/BEAM_STRUGGLE_PLAN.md)).

**Not tried by a player:** DualShock 4 and 8BitDo pads, two pads for 1P vs 2P, online with the release download, Linux on a real graphics card.

**Their decisions:** the story map, results and menus stretched in widescreen or not; sharper effects (`sharp2/`); rendering above 16x; menu
pauses ([plan](../plans/ee/RESPONSIVENESS_PLAN.md)); a matchmaking server; rollback.

## Not checked

- Dialogue text with HD textures and edge smoothing; split screen with the HUD at the edges; the effect chains' cost in the in-between
  renderer and at 2x and 8x.
- Seen in five windowed tool runs in a row, then in none of nine: a stop of 0.7 to 1.0 s in a fight's first seconds, the game's thread inside
  a Windows call of the window's message handler (`ViewerWindow::proc`). It sets the window's title every flip: possible, not proven.
