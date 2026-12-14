// In-between frames for 60 fps battles (docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md, way 4): the VIF1
// list of a frame with the transforms that move between two frames set in between. Two successive fight
// frames send mostly the same codes in the same order (7,000 to 8,000 unpacks a frame); a few pieces of
// geometry change size or come and go, so the unpacks of the two lists are aligned like lines in a diff
// (Myers' algorithm), each unpack known by its code (address, count, format). The fighters' meshes are paired first,
// piece by piece, by what they are (Vif1Piece), since the game may draw the two fighters in either order.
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
#include <unordered_set>
#include <memory>

struct Vif1Unpack {std::size_t start=0,words=0;unsigned format=0;std::uint32_t code=0;}; // format: the UNPACK code's bits 0 to 3 (VN, VL).

// The data of each UNPACK of a list, in order; nullopt when the list cannot be walked (a code this does
// not size, or data past the end).
std::optional<std::vector<Vif1Unpack>> vif1Unpacks(std::span<const std::uint32_t> words);
// A mesh piece (docs/plans/graphics/PER_PIECE_BLEND_PLAN.md): a 34-quadword V4-32 constant block unpacked to VU1
// address 0 (two bone matrices at quadwords 0 to 7, their positions in world space at 3 and 7, then pivots, light,
// projection and camera; 24 to 33 stale) and the mesh data unpacked after it (5-quadword headers and model-space
// vertices, with BASE, OFFSET, flushes and program starts between them), up to the next constant block or another
// code. A block without mesh data after it (the first of each fighter) is no piece.
// `first` and `count`: the piece's unpacks (the constant block first). `signature`: the VU1 program in force (the
// MPG uploads) and the mesh's codes with the first, middle and last quadword of each of its unpacks. The mesh data
// is the same every frame wherever the fighter stands, while the two fighters' meshes differ (also for the same
// character): in 15 dumped frame pairs of the CPU fight this sample paired the pieces exactly as a hash of all the
// data (2026-12-08), where the first quadword alone took 33 of 93 meshes for the other fighter's.
// `group`: the pieces sent one after another with nothing but mesh codes between them, numbered from 1 in the list:
// one fighter each (47 and 44 pieces in the CPU fight's lists).
struct Vif1Piece {std::size_t first=0,count=0;std::uint64_t signature=0;std::size_t group=0;};
// A list's unpacks, its DIRECT and DIRECTHL blocks (format 0: the GS packets the game builds itself) and its pieces,
// in one walk; nullopt as for vif1Unpacks.
struct Vif1Walk {std::vector<Vif1Unpack> unpacks,directs;std::vector<Vif1Piece> pieces;};
std::optional<Vif1Walk> walkVif1(std::span<const std::uint32_t> words);

// The most unpack insertions and deletions two fight frames' lists may differ by. A fight frame has 7,000 to 10,000
// unpacks; 1,024 left about 1% of a CPU fight's frames without an in-between picture (2026-12-08: 45 of about 3,700,
// most needing 2,048 to 4,096; at 4,096 7 were left, 12 of the others found to be camera cuts). The search keeps a
// trace of about edits squared 4-byte entries: up to 67 MB, for a moment, on a frame that does not pair.
inline constexpr std::size_t vif1_pair_max_edits=4096;
// Two fight frames' VIF1 transfers pair in order. A small transfer past the other frame's last one has nothing to pair
// with and needs none: the newer frame's is run as it is, the older frame's left out. In the CPU fight a frame now and
// then adds four (28, 4, 28 and 4 words: a GS image upload of 512 x 224 by PATH3 after the game's readback, and
// MSKPATH3) after its list; refused, they cost two in-between pictures each time (2026-12-14).
inline constexpr std::size_t vif1_spare_transfer_words=256;
inline bool vif1SpareTransfer(std::size_t words) {return words<=vif1_spare_transfer_words;}
// Two lists' unpacks and their pairs (index pairs into them, in the newer list's order), found once for cameraTurn
// and blendVif1; nullopt when the unpacks outside paired pieces differ by more than `max_edits` (not the same scene).
// Pieces pair by signature, in list order among equal signatures, unpack by unpack: the game may draw the two
// fighters in the other order from one frame to the next (5 of the 8 scene changes of a CPU fight, 2026-12-08), and
// an alignment by codes then paired 78 of 93 constant blocks with the other fighter's (a fighter torn between the
// two). The other unpacks (pieces without a partner, the stage, effects, cameras) are aligned by their codes and sizes
// (alignSequences). `older_directs` and `newer_directs`: the lists' DIRECT blocks.
struct Vif1Pairing {const std::vector<Vif1Unpack>* older=nullptr;const std::vector<Vif1Unpack>* newer=nullptr;std::vector<std::pair<std::size_t,std::size_t>> pairs;
                    const std::vector<Vif1Unpack>* older_directs=nullptr;const std::vector<Vif1Unpack>* newer_directs=nullptr;std::size_t pieces=0;
                    const std::vector<Vif1Piece>* newer_pieces=nullptr;std::size_t aligned=0,edits=0;}; // pieces: paired by signature; aligned, edits: the alignment's length (unpacks outside paired pieces) and insertions plus deletions
std::optional<Vif1Pairing> pairVif1(const Vif1Walk& older,const Vif1Walk& newer,std::size_t max_edits=vif1_pair_max_edits);

// `newer` with its transforms blended at t (above). `blended` counts the words changed, `unmatched`
// the newer list's unpacks without a partner, `refused` the changed pairs with transforms none of which was
// blended.
std::vector<std::uint32_t> blendVif1(const Vif1Pairing& pairing,std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,float t,
                                     std::size_t* blended=nullptr,std::size_t* unmatched=nullptr,std::size_t* refused=nullptr);
// The refused pairs by kind: data with no rigid transform in the newer frame (effects, vertices, colours), and pairs
// whose transforms were all refused because the older frame has none at that place, an axis turned too far, or the
// position moved too far (the first of these met in the pair, in that order of checks: turned, then moved).
// `bones`: the pieces' own bones (quadwords 0 to 7 of a 34-quadword constant block; the rest of such a block is
// stale data VU1 never reads) in changed pairs, and of them those left at the newer pose: turned too far, moved too
// far, or without a rigid transform at their place in the older frame.
// `fighters_held`: groups of pieces (Vif1Piece::group) left at the newer pose whole because one of their bones turned or
// moved too far, and `bones_held` their bones that could have been blended.
struct Vif1Refusals {std::size_t no_transform=0,older_not_rigid=0,turned=0,moved=0,bones=0,bones_turned=0,bones_moved=0,bones_unpaired=0,fighters_held=0,bones_held=0;};
// A blended list without copying the whole of it: the newer list, with each block the blend changes (an unpack or a
// DIRECT block: its code word and data) copied once into a buffer of its own and changed there. VIF1 takes a list in
// pieces split at its codes (it keeps nothing between calls but its registers), so `each` hands it the unchanged
// stretches from the newer list itself and the changed blocks from the buffer. The whole list was copied before each
// blend (2.4 MB a fight frame, about 1.5% of the in-between thread, 2026-12-14); now only the changed blocks are.
class Vif1Overlay {
public:
    void reset(std::span<const std::uint32_t> newer);
    // The buffer, indexed as the list, with `block` copied into it (once): write that block's words through it.
    std::uint32_t* touch(const Vif1Unpack& block);
    std::span<const std::uint32_t> newer() const {return newer_;}
    // The list in order, as spans of the newer list and of the buffer.
    template<class Each> void each(Each each) const {
        std::size_t at=0;
        for(const auto& [from,to]:sorted()) {
            if(from>at)each(newer_.subspan(at,from-at));
            each(std::span<const std::uint32_t>(buffer_.get()+from,to-from));
            at=to;
        }
        if(at<newer_.size())each(newer_.subspan(at));
    }
    void flatten(std::vector<std::uint32_t>& out) const; // The whole list (for tests and the plain call).
    std::size_t copiedWords() const {std::size_t n=0;for(const auto& [from,to]:regions_)n+=to-from;return n;}
private:
    const std::vector<std::pair<std::size_t,std::size_t>>& sorted() const;
    std::span<const std::uint32_t> newer_;
    std::unique_ptr<std::uint32_t[]> buffer_;std::size_t capacity_=0;
    mutable std::vector<std::pair<std::size_t,std::size_t>> regions_; // [code word, end of data) of each block copied
    mutable bool sorted_=true;
    std::unordered_set<std::size_t> copied_; // their starts
};
void blendVif1(Vif1Overlay& out,const Vif1Pairing& pairing,std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,float t,
               std::size_t* blended=nullptr,std::size_t* unmatched=nullptr,std::size_t* refused=nullptr,Vif1Refusals* kinds=nullptr);
// The same into `out` as a whole list, whose storage is reused.
void blendVif1(std::vector<std::uint32_t>& out,const Vif1Pairing& pairing,std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,float t,
               std::size_t* blended=nullptr,std::size_t* unmatched=nullptr,std::size_t* refused=nullptr,Vif1Refusals* kinds=nullptr);
// The same from the lists alone; nullopt when a list cannot be walked or the two do not pair.
std::optional<std::vector<std::uint32_t>> blendVif1(std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,float t,
                                                    std::size_t* blended=nullptr,std::size_t* unmatched=nullptr,std::size_t max_edits=vif1_pair_max_edits,
                                                    std::size_t* refused=nullptr);

// The smallest cosine between a camera view axis of `older` and the same axis of `newer` over their
// aligned camera blocks (1 when there is none, or when the lists do not pair): below cos 25 degrees the
// camera cut.
constexpr float vif1_camera_cut=0.906f; // cos 25 degrees: a cameraTurn below it is a cut (no in-between picture).
float cameraTurn(const Vif1Pairing& pairing,std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer);
float cameraTurn(std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,std::size_t max_edits=vif1_pair_max_edits);
// The same for the first camera block of each list alone (the scene's camera, set before any object; 1 when either has
// none or their viewports differ): a cut found before pairing. Pairing a cut's lists took 6 to 14 ms, and 41 when they
// did not pair (the alignment searched to max_edits), against 0.6 ms for a usual frame; the in-between thread fell two
// fields behind at the cuts of super attacks (the user's fight, 2026-12-14).
float firstCameraTurn(const Vif1Walk& older,std::span<const std::uint32_t> older_words,const Vif1Walk& newer,std::span<const std::uint32_t> newer_words);

// The aligned pairs of two sequences: index pairs (i, j) with a[i] == b[j], in order, of a shortest
// edit script (Myers); nullopt when it needs more than `max_edits` insertions and deletions.
std::optional<std::vector<std::pair<std::size_t,std::size_t>>> alignSequences(std::span<const std::uint64_t> a,std::span<const std::uint64_t> b,std::size_t max_edits);
