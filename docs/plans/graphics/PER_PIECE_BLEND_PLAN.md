# In-between pictures decided piece by piece

Written 2026-12-08 at the user's request ("plan it"), after a tear seen in the [60 fps](HIGH_FRAME_RATE_PLAN.md) pictures.
**Steps 1 to 5 done 2026-12-08** ([results](#results-2026-12-08)); the stretched frame the user saw was found and fixed the
same day (a fighter held whole when a bone turns too far).

## Why

At 60 fps every fight frame should get an in-between picture. Today the decision is made for the whole picture:
if more than 9% of the changed pairs of the two frames' VIF1 lists carry no transform that could be blended
(`sameScene`, `vu/vif1_blend.h`), the frame gets none and its picture stays for two fields. One teleporting fighter
thus costs the whole screen a 30 fps moment. In the user's fight of 2026-12-08, 112 of 4,213 fight frames went
without an in-between picture that way (with 14 camera cuts and 8 lists that did not line up), and the user still
saw one tear with the limit at 9%.

The two faults pull against each other: a lower limit gives more hitches, a higher one more tears. The tear comes
from a single piece (a fighter's pieces paired with their afterimage, drawn another way, whose bones are then
blended between the two drawings), so the decision belongs to the piece.

## How the BT3 port does it (read for the approach only)

Tenkaichi3Decomp's port (`work/references/t3d/port/src/gs/gs_draw.c`, "in-between pictures") replays each frame's
draws with the vertex programs' matrices halfway, at the same one-field cost as here, and:

- **Pairs a piece by what it is:** a block is paired with the previous frame's block at the same place in the list
  when its signature matches: the vertex program and the first vertices of its mesh (model space, the same every
  frame), not its texture.
- **Judges a jump per piece, on the screen, with the camera taken out:** a piece whose pivot would land far from
  where the camera's move alone would have put it (most of the screen, more when the camera moves fast) is not
  blended: it is drawn as the newer frame has it. Its notes say a stricter limit took a fighter dashing close to the
  camera for a jump and made everything hitch; a short teleport is now blended as one picture halfway.
- **Drops the in-between picture only for a cut:** when the scenery in view says the camera itself jumped (most
  pieces that stand still went far, or the scenery moved by more than a third of the screen), or, with no scenery
  to ask, when nearly all fighter parts went far.
- Leaves what the game transforms itself (effects, HUD, 2D) as the newer frame has it, as here.

## What BT2's lists offer

- A fight frame's VIF1 list holds, per mesh, a constant block (a 34-quadword V4-32 unpack: two bone matrices,
  pivots, light basis, projection and camera; 24 quadwords written, the rest stale) followed by the mesh's data
  (model-space vertices, the same every frame) ([60 fps plan](HIGH_FRAME_RATE_PLAN.md), "The bones left at the newer
  pose").
- The two lists are lined up unpack by unpack by code (Myers, up to 4,096 edits); camera blocks are found and
  blended, rigid transforms are blended where the older frame has one at the same place, the game's own GS packets
  are blended by `vu/gs_packet_blend.cpp`.
- What makes a scene change: nearly all refused pairs carry no transform at all (stage and effect data whose order
  changes, auras), so the list-wide share measures the effects on screen more than the fighters.
- Repeatable cases in the CPU fight (`BT2_START_BATTLE=0,1,0`, no HD textures): flip 3,585 tears a fighter's arm when
  blended (a fighter appearing from its afterimage, 17% refused); flips 1,657, 2,017, 3,560 and 3,601 (5 to 9.7%)
  blend cleanly. `BT2_LIST_DUMP` with `BT2_LIST_DUMP_FLIPS` writes the lists of such frames; `BT2_SIXTY_FPS_SNAPSHOT` the pictures.

## Design

1. **Pieces.** Split each list into pieces: a constant block and the mesh data after it up to the next constant
   block. A piece's signature: the mesh data's hash (model space, so the same wherever the fighter stands) and the
   VU1 program it runs with. Whatever lies outside pieces (camera blocks, the game's GS packets, effects) is handled
   as today.
2. **Pairing.** Pair the newer frame's pieces with the older frame's by signature, in list order among equal
   signatures (as the BT3 port, by place among equals); a piece without a partner stays the newer frame's.
   An afterimage drawn with another program or other data has another signature and does not pair with the fighter.
3. **Jump per piece.** A paired piece is blended unless its pivot moved, with the camera's change taken out, by more
   than a limit measured on screen (start from the BT3 port's generous limits and measure); then its transforms stay
   the newer frame's. This replaces the bones' own 200-unit rule only where the measurements say so.
4. **Cut per picture.** Keep `cameraTurn`'s camera cut; add the BT3 port's rule that most still pieces in view going
   far is a cut; remove `sameScene`.
5. **Cost.** The lists are walked already; hashing each mesh's data once per frame (kept with the event as the
   walk is) and pairing by hash replaces part of Myers' work. Measure the in-between picture's time per step (the
   run's 60 fps line) before and after: it must stay within a field at the user's settings.

## Order of work

1. **Evidence:** from the CPU fight's dumps, list the pieces of flips 3,584 and 3,585 and find what makes the
   afterimage's pieces differ from the fighter's (program, data, size); confirm that signatures would keep them
   apart, and that flips 1,657 to 3,601 pair as today. Offline tool in `tools/graphics/` reading the dumps (numbers
   only in documents).
2. **Pieces and signatures** in `vu/vif1_blend.*` (or a focused new file), with unit tests: equal meshes pair in
   order, an afterimage-like piece (other program) does not, a moved piece keeps its place.
3. **Jump per piece and cut per picture**, with tests built from the measured limits.
4. **Checks:** the CPU fight's frames without an in-between picture by reason (49 today, 24 of them camera cuts)
   and its in-between pictures at the listed flips, by eye, against the main pictures; check mode (t = 1) still
   exact; the gate.
5. **The user's fight** with `BT2_UNPAIRED_LOG`, and `BT2_LIST_DUMP` with `BT2_LIST_DUMP_FLIPS` around a tear: fewer
   30 fps moments, and no tear. The user's look decides.

## Risks and open points

- A piece that blends between two different drawings is a tear; the signature must keep apart everything the game
  draws another way (afterimages, transformations, damage states). Step 1's evidence comes first.
- The constant block's layout is known for the fighters' meshes; the stage and other objects may use other blocks.
  Pieces whose layout is not known stay as today (paired by place, rigid transforms only).
- The user's one tear at 9% was not located; it may be another kind than the afterimage. The next fight of the user's
  should record the lists so it can be found.

## Results (2026-12-08)

**Step 1, evidence** (`tools/graphics/gpu/vif1_pieces.py` on the CPU fight's lists, `BT2_LIST_DUMP_FLIPS`):

- **The constant block:** bones at quadwords 0 to 3 and 4 to 7, their positions in world space (quadwords 3 and 7),
  then pivots, light, projection and camera; 24 to 33 stale. Each fighter's list opens with a block that has no mesh
  data after it (no bones; not a piece). One VU1 program draws every piece.
- **Flip 3,585 is no afterimage:** both frames hold the same 91 pieces (47 and 44 per fighter), all with their own
  partner by signature, but **the game drew the two fighters in the other order**. Aligned by codes (Myers, as the
  blend did), 78 of the 91 constant blocks took the other fighter's: two fighters standing close, so the bones passed
  the turn and move limits and were blended between two different fighters (the torn arm). The largest move of a bone
  by signature is 7.6 world units. Of the run's 8 scene changes, 5 were this swap (3,585, 3,589, 3,593, 3,754, 3,764);
  the other 3 (635, 3,600, 3,601) have one fighter on screen, every piece paired but one that changed mesh on the same
  bones (58 to 62 chunks: a hand or face), and refused 10 to 14% of pairs from data outside pieces (effects).
- **The blended flips (1,656, 1,657, 2,017, 3,560, 3,584)** pair 93 of 93 the same both ways; bones move at most about
  25 units a frame.
- **The signature:** the mesh's codes with the first, middle and last quadword of each unpack pair exactly as a hash of
  all the mesh data in the 15 dumped pairs; the first quadword alone took 33 of 93 meshes for the other fighter's (the
  two fighters' meshes share their first vertices).

**Steps 2 and 3, built:** `Vif1Piece` and `walkVif1` find the pieces and their signatures in the walk the blend already
made; `pairVif1` pairs pieces by signature (in list order among equal ones, unpack by unpack) and aligns the rest by
codes; `sameScene` (the 9% rule) and the "scene change" reason are gone. A piece without a partner (a changed mesh)
pairs by place among the rest, as before. No jump or cut rule was added: the positions are in world space, so the
bones' 200-unit limit already judges each fighter apart (3 bones refused for moving in the run), and no frame in the
run called for another cut rule. Tests: `vif1_blend_tests` (pieces drawn in the other order, a program apart, equal
pieces in order, a changed mesh), `test_vif1_pieces.py`.

**Step 4, checks** (CPU fight `BT2_START_BATTLE=0,1,0`, 3,800 flips, headless): fight frames without an in-between
picture **41 (49 before)**: 25 camera cuts, 9 different transfer counts, 6 lists too different, 1 not streamed; no
scene changes (8). Flip 3,652 is now a camera cut (a cinematic angle the old alignment had blended across). The
in-between pictures of the 5 swaps, the 3 one-fighter frames and 4f's flip 2,990 looked at against the main pictures
of flips F and F + 1 (pictures in `work/frames/per-piece/`): no tear; where the near fighter's look changes between the
frames (a dark see-through silhouette close to the camera, or solid), the in-between picture has the newer frame's, as
for every other change of look. Check mode (t = 1) equal to the main picture of F + 1 at 3,585 and 3,589. Pairing and
blending 1.76 to 1.81 ms per picture (1.55 before: the signatures' hashing in the walk).

**The user's fight (step 5, 2026-12-08, their settings, fullscreen):** "felt better to play with no significant drops"; one fighter stretched for a frame, once (not located). 40 of 3,892 fight frames without an in-between picture (1.0%; 3.3% in their fight before): 16 camera cuts, 13 lists too different, 9 transfer counts differ, 2 not streamed; 3,852 shown, 11 not ready in time; 188 lists blended with 11% or more of pairs refused (the old rule would have held them); 14 bones refused for moving; 9.7 ms per in-between picture (the longest 45.9).

**The stretch, found and fixed (2026-12-08, at the user's word: "this could have been a refused bone"):** the log
now lists each in-between picture with fighter bones left at the newer pose. In the CPU fight 56 of about 3,760 had a
bone turned past 150 degrees (none moved past 200 units): mostly 1 or 2 bones, at 9 pictures 8 to 38. At flip 1,295
Goku spins round within a frame: 19 bones turned too far and stayed at the newer pose while the rest were blended
halfway, a body of two poses (twisted torso, head and arm out of place), as the user saw. The pieces now form groups
(`Vif1Piece::group`: pieces sent one after another with only mesh codes between them; 47 and 44 in the CPU fight's
lists, one per fighter), and a group's bones are blended only all together: when one is refused, the whole fighter is
the newer frame's in that picture (the camera still blended). CPU fight: 52 fighters held so in 3,758 pictures; 1,295
clean (the fighter whole at his newer pose), 3,428 clean; blending time unchanged (1.78 ms). Tests: a fighter of two
pieces with one bone turned 160 degrees stays whole, the other fighter is blended; one turned 40 degrees is blended.
Pictures in `work/frames/per-piece/bones/` (`fix-1295.png`: main F, in-between, main F + 1).

**Confirmed in the user's next fight (2026-12-08): "the tearing seems to be fixed"; 26 of 4,356 fight frames without an in-between picture (0.6%: 13 camera cuts, 9 transfer counts differ, 2 lists too different, 2 not streamed); 4,300 shown, 4 not ready in time, 28 left out to keep a steady 30; a fighter held whole at the newer pose 56 times.**
