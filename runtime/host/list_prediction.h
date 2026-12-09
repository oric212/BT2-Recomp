// A fight frame's display list read a game frame before the game sends it (docs/plans/ee/RESPONSIVENESS_PLAN.md,
// step 7): the rule for when it can be, and where it lies.
//
// Measured 2026-11-11 (the CPU fight, a story fight, the gate's fight): a fight frame sends one VIF1 chain right after
// the flip before it, starting alternately at two addresses. At the end of the field of a kick the next frame's list is
// already complete in memory except its last tag, which the game turns into END just before it sends it; the address
// of that tag is then in the game's write pointer (`end_pointer`). Menus, which flip every field, build their list in
// the field before its kick and do not follow the pattern.
//
// The rule learns it from the kicks themselves: a kick follows the pattern when it came two fields after the one
// before, started where the kick before that one started (and not where the last one did) and ended at the tag the
// write pointer named at the end of the last kick's field. Only after `needed` such kicks in a row is a list predicted,
// and a prediction that does not match what the game then sends (checked by the caller) starts the count again.
#pragma once
#include <cstdint>
#include <optional>

class ListPrediction {
public:
    // BT2's display-list write pointer (a word in main RAM; the evidence above).
    static constexpr std::uint32_t end_pointer=0x387EAC;
    static constexpr unsigned needed=3;
    struct List {std::uint32_t start=0,end_tag=0;};

    // A VIF1 chain sent in `field`, from `start`, its last tag at `end_tag`.
    void kicked(std::uint64_t field,std::uint32_t start,std::uint32_t end_tag) {
        const bool follows=kicks_>=2 && pointer_known_ && field==last_field_+2 && start==before_start_ && start!=last_start_
                           && end_tag==pointer_;
        streak_=follows?streak_+1:0;
        before_start_=last_start_;last_start_=start;last_field_=field;
        if(kicks_<2)++kicks_;
        pointer_known_=false;
    }
    // The end of `field` with the write pointer's value now. In the field of the last kick this is where the next list
    // ends; when the pattern holds, the next list is returned.
    std::optional<List> fieldEnded(std::uint64_t field,std::uint32_t pointer) {
        if(!kicks_ || field!=last_field_)return std::nullopt;
        pointer_=pointer;pointer_known_=true;
        if(streak_<needed)return std::nullopt;
        return List{before_start_,pointer};
    }
    // Whether the last list was sent in `field`.
    bool kickIn(std::uint64_t field) const {return kicks_ && field==last_field_;}
    // A prediction differed from what was sent: none until the pattern has held `needed` times again.
    void broken() {streak_=0;++broken_count;}

    unsigned broken_count=0;

private:
    unsigned kicks_=0,streak_=0;
    std::uint64_t last_field_=0;
    std::uint32_t last_start_=0,before_start_=0,pointer_=0;
    bool pointer_known_=false;
};
