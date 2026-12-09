// EE DMA source chain mode (CHCR MOD=1): DMA tags are walked from TADR until REFE or END.
// Shared by the channels that reach chain mode (GIF channel 2, VIF1 channel 1).
#pragma once
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

struct DmaChainSegment {
    std::uint32_t tag=0;                  // Tag address.
    const std::uint8_t* tag_words=nullptr; // Upper 64 bits of the tag (sent when TTE is set).
    std::span<const std::uint8_t> data;   // The tag's data qwords (may be empty).
};

struct DmaChain {
    std::vector<DmaChainSegment> segments;
    std::uint32_t next_tadr=0; // TADR after the transfer ends.
};

// Walks the chain synchronously. CNT, NEXT, REF, REFS, REFE, END, CALL and RET (two return levels, as
// the channel's address stack) are supported; tag IRQs throw (not reached). The channel name prefixes every error.
// `end_at` (a list read before the game finishes it, gs/gpu/predicted_frames.h): the tag at that address is
// taken as END without data, its upper words as zero (two NOPs), whatever the memory holds there now.
DmaChain walkDmaSourceChain(std::span<const std::uint8_t> ram,std::uint32_t tadr,const char* channel,std::uint32_t end_at=~0u);

// The words a chain sends with tag transfer (TTE, as VIF1's display lists): each tag's upper 64 bits, then its data,
// appended to `words`; `tags`, when given, gets each tag's first word index and its address.
void chainWords(const DmaChain& chain,std::vector<std::uint32_t>& words,std::vector<std::pair<std::size_t,std::uint32_t>>* tags=nullptr);
