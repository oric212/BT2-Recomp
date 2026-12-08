// IPU input side: the toIPU DMA channel (4), the 8-quadword input FIFO and the bit pointer
// (docs/plans/video/IPU_PLAN.md). As on hardware, a running channel keeps the FIFO full: it fills on
// start and refills as commands consume bits, so MADR/QWC/TADR and CHCR STR advance with the stream.
// Bits are read MSB first from the bytes in memory order (MPEG bit order).
#pragma once
#include <array>
#include <cstdint>
#include <span>

class IpuInput {
public:
    struct Channel {std::uint32_t chcr=0,madr=0,qwc=0,tadr=0;};
    Channel channel; // toIPU registers as the game sees them.
    unsigned dma_starts=0,dma_qwords=0;

    // Starts the channel (CHCR write with STR); normal (MOD 0) or source chain (MOD 1) from memory.
    void start(std::uint32_t chcr,std::span<const std::uint8_t> ram);
    bool running() const {return channel.chcr&0x100u;}
    // Pushes a quadword written to IN_FIFO by the CPU.
    void push(const std::array<std::uint8_t,16>& qword);
    // BCLR: drops the FIFO and sets the bit pointer within the first quadword that follows.
    void clear(unsigned bit_pointer);
    // True when at least `bits` bits are available (pulling from the channel as needed).
    bool available(unsigned bits) {
        if(bufferedBits()<bits)return pullFor(bits);
        holdFor(bits);return true;
    }
    // 1..32 bits, MSB first; requires available(bits). The five bytes from the one that holds the pointer, MSB first,
    // then the bits cut out of them (at most 32 bits after an offset of at most 7: inside 40); bytes past the buffered
    // ones are shifted out.
    std::uint32_t peek(unsigned bits) const {
        const unsigned at=head_*16+bit_/8,offset=bit_%8;
        constexpr unsigned mask=ring_slots*16-1;
        const std::uint64_t window=(std::uint64_t(ring_[at&mask])<<32)|(std::uint64_t(ring_[(at+1)&mask])<<24)|(std::uint64_t(ring_[(at+2)&mask])<<16)
                                  |(std::uint64_t(ring_[(at+3)&mask])<<8)|std::uint64_t(ring_[(at+4)&mask]);
        return std::uint32_t((window>>(40-offset-bits))&((std::uint64_t(1)<<bits)-1));
    }
    // Requires available(bits). Quadwords passed leave the bit buffer, and the channel refills the FIFO.
    void skip(unsigned bits) {
        bit_+=bits;
        if(bit_>=128 || (fifoQwords()<8 && running()))skipQuadwords();
    }
    // IPU_BP fields: BP (bit 0-6), IFC (bit 8-11, FIFO quadwords), FP (bit 16-17, quadwords held by the
    // decoder's bit buffer, at most 2).
    std::uint32_t bpRegister() const;
    unsigned fifoQwords() const {return count_-held_;}
    // Up to `count` whole bytes into `out`, as many as the input has: the same bytes and the same state after as
    // reading them one by one with available(8), peek(8) and skip(8), but a quadword's bytes copied at once while the
    // pointer is on a byte boundary (the colour conversion reads 384 bytes a macroblock). Returns the bytes read.
    unsigned readBytes(std::uint8_t* out,unsigned count);
    // Takes `count` bytes at the bit pointer for table commands (SETIQ/SETVQ); false when not all are available.
    bool takeBytes(std::uint8_t* out,unsigned count);

private:
    // The bit buffer (front) and the FIFO as a ring of quadwords: at most 2 held and 8 in the FIFO. A ring instead of
    // a deque so a peek reads its five bytes by index (the bit reader was the films' largest cost, 2026-12-09).
    static constexpr unsigned ring_slots=16;
    std::array<std::uint8_t,ring_slots*16> ring_{};
    unsigned head_=0,count_=0;                       // Front slot and quadwords held in the ring.
    unsigned bit_=0;                                 // Bit pointer within the front quadword.
    unsigned held_=0;                                // Front quadwords in the decoder's bit buffer (0-2).
    std::span<const std::uint8_t> ram_;
    bool last_tag_=false;
    std::uint8_t* pushSlot();                        // The next slot at the back (count_ grows).
    bool pullFor(unsigned bits);                     // available's slow path: pulls until `bits` are buffered.
    // Reading moves the quadwords that hold the next `bits` bits from the FIFO into the bit buffer (at most 2).
    void holdFor(unsigned bits) {const unsigned needed=(bit_+bits+127)/128;if(needed>held_)held_=needed<2?needed:2;}
    void skipQuadwords();                            // skip's slow path.
    bool pull(); // Moves one quadword from the channel into the queue; false when none is available.
    void topUp() {while(fifoQwords()<8 && pull()){}} // Keeps the FIFO full while the channel runs.
    unsigned bufferedBits() const {return count_*128-bit_;}
};
