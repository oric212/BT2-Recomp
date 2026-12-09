// Every press reaches the game (the user, 2026-11-11: mashing Triangle in a fight, some presses did nothing; 2026-12-09:
// beam struggles and Dragon Rushes by buttons did not work well). The game's controller state is the host's at each
// field; in a fight the game reads it every other field and counts a press where a read finds a button down after a read
// that found it up. So a press must stay down for two fields and the button up for two fields before the next press, or
// a read misses it: a tap between two reads, or a quick release and press again while mashing, was lost.
// The host's controls are sampled between fields (HostInput's sampler), which counts each press (a button going down);
// here each press is given to the game as two fields down at least, after two fields up at least. One press more is kept
// while one is shown, so fast mashing counts as fast as the game can read it without the presses falling behind. A press
// held longer is passed as it is: its release is not delayed (Square acts on its release).
#pragma once
#include <array>
#include <cstdint>

class PressLatch {
public:
    // `now`: the buttons held at this field; `pressed`: the buttons that went down at any moment since the last field
    // (sampled between fields). Returns the buttons the game gets for this field.
    std::uint16_t field(std::uint16_t now,std::uint16_t pressed) {
        // A press the sampler did not see (no sampler, or one made at the field itself).
        pressed|=std::uint16_t(now&~last_);
        last_=std::uint16_t(now|pressed);
        std::uint16_t out=0;
        for(unsigned b=0;b<16;++b) {
            auto& button=buttons_[b];
            if(pressed>>b&1)button.waiting=true;
            if(button.left)--button.left;
            if(button.down) {
                // Released, or pressed again: up once it has been down two fields.
                if(!button.left && (!(now>>b&1) || button.waiting)) {button.down=false;button.left=fields;}
            } else if(!button.left && button.waiting) {button.down=true;button.waiting=false;button.left=fields;}
            if(button.down)out|=std::uint16_t(1u<<b);
        }
        return out;
    }

private:
    static constexpr std::uint8_t fields=2; // The fields between the game's reads in a fight.
    struct Button {bool down=false,waiting=false;std::uint8_t left=0;}; // left: fields still to stay as it is.
    std::uint16_t last_=0;
    std::array<Button,16> buttons_{};
};
