// Deferred GS readbacks (docs/plans/graphics/GS_READBACK_PLAN.md, "Deferred readbacks"): the game's local->host
// transfers in GPU mode. The renderer copies its GS memory at the transfer's start without waiting for the graphics
// card; a DMA to memory notes where each part of the transfer goes, and the bytes are written there when settled: at the
// next field's start, before any DMA channel starts, at a FIFO read, and before anything observes guest memory (state
// hashes, snapshots). The game's reads of its own copy come after those points (its store-image routine only builds a
// packet that the next frame's list sends), so guest memory holds the same bytes as with a synchronous readback
// wherever it is looked at.
#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <span>
#include <vector>

class GsDownloadsLater {
public:
    // Writes the oldest deferred transfer's bytes into the span (all of them; the span is its size), waiting for them.
    using Take=std::function<void(std::span<std::uint8_t>)>;

    // A local->host transfer started, `bytes` its size rounded up to whole quadwords; an earlier one not read to its
    // end is abandoned (its bytes are still taken, in order, and dropped).
    void started(std::size_t bytes) {transfers_.push_back(Transfer{bytes});}
    // The current transfer's next `size` bytes go to guest memory at `address`: now when its bytes are here, else when
    // settled.
    void toMemory(std::span<std::uint8_t> ram,std::uint32_t address,std::size_t size);
    // The current transfer's next bytes into `out` now (a FIFO read): everything older settles first.
    void now(std::span<std::uint8_t> ram,std::span<std::uint8_t> out,const Take& take);
    // Takes every deferred transfer's bytes in order and writes the noted parts into guest memory.
    void settle(std::span<std::uint8_t> ram,const Take& take);
    // Parts of guest memory still waiting for their bytes.
    bool pending() const {for(const auto& t:transfers_)if(!t.parts.empty())return true;return false;}
    std::size_t transfers() const {return transfers_.size();}
    // Whether guest memory [address, address + size) holds a part still waiting for its bytes.
    bool overlaps(std::uint32_t address,std::size_t size) const {
        for(const auto& t:transfers_)for(const auto& p:t.parts)if(address<p.address+p.size && p.address<address+size)return true;
        return false;
    }
    std::uint64_t settled_parts=0; // Parts written when settled (a diagnostic count).

private:
    struct Part {std::uint32_t address;std::size_t offset,size;};
    struct Transfer {std::size_t total=0,at=0;bool taken=false;std::vector<std::uint8_t> bytes;std::vector<Part> parts;};
    Transfer& current();
    std::deque<Transfer> transfers_;
};
