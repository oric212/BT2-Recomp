// In-between frames for 60 fps battles (docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md, way 4): the VIF1
// list of a frame with the transforms that move between two frames set in between. Two successive fight
// frames send mostly the same codes in the same order (7,000 to 8,000 unpacks a frame); a few pieces of
// geometry change size or come and go, so the unpacks of the two lists are aligned like lines in a diff
// (Myers' algorithm), each unpack known by its code (address, count, format).
// What is blended (read from the lists on 2026-10-25; as Tenkaichi3Decomp blends only the model and screen
// matrices and never what would jump):
// - Cameras: a camera block (12 quadwords whose last four, the viewport, are the same in both frames) has
//   its screen matrices (the first eight quadwords, projective) blended linearly, and every copy of them in
//   the newer list (each object carries the camera's matrices with its own data) becomes the blended one,
//   so the fighters and the stage share the in-between camera.
// - Bones: rigid transforms (three axes of sensible length at nearly right angles with w 0, then a position
//   with w 1) are blended where the older frame has one at the same place, the axes turning (their lengths
//   blended) and the position moving, unless an axis turned by more than 150 degrees or the position jumped
//   (fast moves turn bones far in a frame, and one left at the newer pose tears the skin beside blended ones).
//   Data that moved within its chunk (V4-32 data is streamed in fixed-size chunks, so it shifts when
//   something before it changes size) is not searched for: such a pairing could take another bone.
// Everything else is the newer frame's; at t = 1 the result is the newer list exactly. A camera whose view
// axes turn by more than 25 degrees between the two frames is a cut: the lists are not blended (no
// in-between picture across it).
#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

struct Vif1Unpack {std::size_t start=0,words=0;unsigned format=0;std::uint32_t code=0;}; // format: the UNPACK code's bits 0 to 3 (VN, VL).

// The data of each UNPACK of a list, in order; nullopt when the list cannot be walked (a code this does
// not size, or data past the end).
std::optional<std::vector<Vif1Unpack>> vif1Unpacks(std::span<const std::uint32_t> words);
// A list's unpacks and its DIRECT and DIRECTHL blocks (format 0: the GS packets the game builds itself), in one walk;
// nullopt as for vif1Unpacks.
struct Vif1Walk {std::vector<Vif1Unpack> unpacks,directs;};
std::optional<Vif1Walk> walkVif1(std::span<const std::uint32_t> words);

// The most unpack insertions and deletions two fight frames' lists may differ by. A fight frame has 7,000 to 10,000
// unpacks; 1,024 left about 1% of a CPU fight's frames without an in-between picture (2026-12-08: 45 of about 3,700,
// most needing 2,048 to 4,096; at 4,096 7 were left, 12 of the others found to be camera cuts). The search keeps a
// trace of about edits squared 4-byte entries: up to 67 MB, for a moment, on a frame that does not pair.
inline constexpr std::size_t vif1_pair_max_edits=4096;
// Two lists' unpacks (vif1Unpacks) and their aligned pairs (index pairs into them), found once for
// cameraTurn and blendVif1; nullopt when the two differ by more than `max_edits` unpacks (not the same scene).
// `older_directs` and `newer_directs`: the lists' DIRECT blocks when walked already (else found by blendVif1).
struct Vif1Pairing {const std::vector<Vif1Unpack>* older=nullptr;const std::vector<Vif1Unpack>* newer=nullptr;std::vector<std::pair<std::size_t,std::size_t>> pairs;
                    const std::vector<Vif1Unpack>* older_directs=nullptr;const std::vector<Vif1Unpack>* newer_directs=nullptr;};
std::optional<Vif1Pairing> pairVif1(const std::vector<Vif1Unpack>& older,const std::vector<Vif1Unpack>& newer,std::size_t max_edits=vif1_pair_max_edits);

// `newer` with its transforms blended at t (above). `blended` counts the words changed, `unmatched`
// the newer list's unpacks without a partner, `refused` the changed pairs with transforms none of which was
// blended.
std::vector<std::uint32_t> blendVif1(const Vif1Pairing& pairing,std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,float t,
                                     std::size_t* blended=nullptr,std::size_t* unmatched=nullptr,std::size_t* refused=nullptr);
// The refused pairs by kind: data with no rigid transform in the newer frame (effects, vertices, colours), and pairs
// whose transforms were all refused because the older frame has none at that place, an axis turned too far, or the
// position moved too far (the first of these met in the pair, in that order of checks: turned, then moved).
struct Vif1Refusals {std::size_t no_transform=0,older_not_rigid=0,turned=0,moved=0;};
// The same into `out`, whose storage is reused (a fight frame's list is about 2.4 MB: a new one each time is written
// to fresh pages).
void blendVif1(std::vector<std::uint32_t>& out,const Vif1Pairing& pairing,std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,float t,
               std::size_t* blended=nullptr,std::size_t* unmatched=nullptr,std::size_t* refused=nullptr,Vif1Refusals* kinds=nullptr);
// The same from the lists alone; nullopt when a list cannot be walked or the two do not pair.
std::optional<std::vector<std::uint32_t>> blendVif1(std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,float t,
                                                    std::size_t* blended=nullptr,std::size_t* unmatched=nullptr,std::size_t max_edits=vif1_pair_max_edits,
                                                    std::size_t* refused=nullptr);

// Whether a blend's two lists are the same scene drawn twice: `refused` (blendVif1's count of changed pairs
// without a transform it blended) at most 9% of the aligned pairs. In most fight frames it stays under 1%; it reaches
// 10.7% and more when a fighter is drawn another way between the frames (the afterimage of a teleport), and a blend
// would then pair parts of different drawings (stretched fighters): no in-between picture. Nearly all refused pairs
// carry no transform at all (stage and effect data whose order changes, auras); frames at 5 to 9.7% blended cleanly
// (2026-12-08: a kick exchange, a dash, an aura, a rush, checked by eye; a fighter torn at 17%), so 5% left about 1
// in 30 of the user's fight frames without an in-between picture for nothing.
inline bool sameScene(std::size_t refused,std::size_t pairs) {return refused*100<=pairs*9;}

// The smallest cosine between a camera view axis of `older` and the same axis of `newer` over their
// aligned camera blocks (1 when there is none, or when the lists do not pair): below cos 25 degrees the
// camera cut.
float cameraTurn(const Vif1Pairing& pairing,std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer);
float cameraTurn(std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,std::size_t max_edits=vif1_pair_max_edits);

// The aligned pairs of two sequences: index pairs (i, j) with a[i] == b[j], in order, of a shortest
// edit script (Myers); nullopt when it needs more than `max_edits` insertions and deletions.
std::optional<std::vector<std::pair<std::size_t,std::size_t>>> alignSequences(std::span<const std::uint64_t> a,std::span<const std::uint64_t> b,std::size_t max_edits);
