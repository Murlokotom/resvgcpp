// Port of zune-jpeg-0.5.15/src/bitstream.rs

#pragma once

#include <cstdint>
#include <optional>

#include "bytestream.hpp"
#include "errors.hpp"
#include "huffman.hpp"
#include "marker.hpp"

namespace zune_jpeg {

/// Port of `DCT_BLOCK` (from `mcu.rs`).
constexpr size_t DCT_BLOCK = 64;

/// Port of `huff_extend`: the equivalent of JPEG's `HUFF_EXTEND`.
inline int32_t huff_extend(int32_t x, int32_t s) {
    // Rust: `(x) + ((((x) - (1 << ((s) - 1))) >> 31) & (((-1) << (s)) + 1))`.
    const int32_t a = x - (1 << (s - 1));
    const int32_t b = ((-1) << s) + 1;
    return x + ((a >> 31) & b);
}

/// Port of `has_zero` (Stanford bit hacks).
constexpr bool has_zero(uint32_t v) {
    return !((((v & 0x7F7F'7F7F) + 0x7F7F'7F7F) | v) | 0x7F7F'7F7F) == 0;
}

/// Port of `has_byte`.
constexpr bool has_byte(uint32_t b, uint8_t val) {
    return has_zero(b ^ ((~uint32_t{0} / 255) * uint32_t(val)));
}

/// Port of `BitStream`: a bit-by-bit reader specialised for JPEG.
struct BitStream {
    /// A MSB-ordered buffer used by a few operations.
    uint64_t buffer = 0;
    /// A top-aligned MSB buffer used to accelerate `peek_bits`/`get_bits`.
    uint64_t aligned_buffer = 0;
    /// How many bits are left in the buffer.
    uint8_t bits_left = 0;
    /// Did we hit a marker (RST/EOI) while decoding?
    std::optional<Marker> marker;
    /// An `i16` whose bit for `successive_low` is set, all others 0.
    int16_t successive_low_mask = 1;
    uint8_t spec_start = 0;
    uint8_t spec_end = 0;
    int32_t eob_run = 0;
    size_t overread_by = 0;
    /// True once the end-of-image marker has been seen; nothing more is read.
    bool seen_eoi = false;

    /// Port of `BitStream::new`.
    static BitStream new_() { return BitStream{}; }

    /// Port of `BitStream::new_progressive`.
    static BitStream new_progressive(uint8_t al, uint8_t spec_start, uint8_t spec_end);

    /// Port of `BitStream::refill`.
    std::optional<bool> refill(zune_core::ZCursor& reader, DecodeErrors* err);

    /// Port of `BitStream::peek_bits::<LOOKAHEAD>`.
    int32_t peek_bits(uint8_t lookahead) const {
        return static_cast<int32_t>(aligned_buffer >> (64 - lookahead));
    }

    /// Port of `BitStream::drop_bits`.
    void drop_bits(uint8_t n) {
        // `bits_left` saturates, `aligned_buffer` shifts (Rust shifts a `u64`).
        bits_left = bits_left > n ? uint8_t(bits_left - n) : 0;
        aligned_buffer = n >= 64 ? 0 : (aligned_buffer << n);
    }

    /// Port of `BitStream::get_bits`.
    int32_t get_bits(uint8_t n_bits) {
        const uint64_t mask = (uint64_t{1} << n_bits) - 1;
        aligned_buffer = (aligned_buffer << n_bits) | (aligned_buffer >> (64 - n_bits));
        const int32_t bits = static_cast<int32_t>(aligned_buffer & mask);
        bits_left = static_cast<uint8_t>(bits_left - n_bits);
        return bits;
    }

    /// Port of `BitStream::get_bit`.
    uint8_t get_bit() {
        const uint8_t k = static_cast<uint8_t>(aligned_buffer >> 63);
        drop_bits(1);
        return k;
    }

    /// Port of `BitStream::update_progressive_params`.
    void update_progressive_params(uint8_t /*ah*/, uint8_t al, uint8_t spec_start,
                                   uint8_t spec_end) {
        successive_low_mask = static_cast<int16_t>(int16_t{1} << al);
        this->spec_start = spec_start;
        this->spec_end = spec_end;
    }

    /// Port of `BitStream::reset`.
    void reset() {
        bits_left = 0;
        marker = std::nullopt;
        buffer = 0;
        aligned_buffer = 0;
        eob_run = 0;
    }

    // --- decoding entry points --------------------------------------------

    /// Port of `BitStream::decode_dc`.
    std::optional<bool> decode_dc(zune_core::ZCursor& reader, const HuffmanTable& dc_table,
                                  int32_t* dc_prediction, DecodeErrors* err);

    /// Port of `BitStream::discard_dc`.
    std::optional<bool> discard_dc(zune_core::ZCursor& reader, const HuffmanTable& dc_table,
                                   DecodeErrors* err);

    /// Port of `BitStream::decode_mcu_block`.
    std::optional<uint16_t> decode_mcu_block(zune_core::ZCursor& reader,
                                             const HuffmanTable& dc_table,
                                             const HuffmanTable& ac_table,
                                             const int32_t (&qt_table)[DCT_BLOCK],
                                             int32_t (&block)[64], int32_t* dc_prediction,
                                             DecodeErrors* err);

    /// Port of `BitStream::discard_mcu_block`.
    std::optional<uint16_t> discard_mcu_block(zune_core::ZCursor& reader,
                                              const HuffmanTable& dc_table,
                                              const HuffmanTable& ac_table, DecodeErrors* err);

    /// Port of `BitStream::decode_prog_dc_first`.
    std::optional<bool> decode_prog_dc_first(zune_core::ZCursor& reader,
                                             const HuffmanTable& dc_table, int16_t* block,
                                             int32_t* dc_prediction, DecodeErrors* err);

    /// Port of `BitStream::decode_prog_dc_refine`.
    std::optional<bool> decode_prog_dc_refine(zune_core::ZCursor& reader, int16_t* block,
                                              DecodeErrors* err);

    /// Port of `BitStream::decode_mcu_ac_first`.
    std::optional<bool> decode_mcu_ac_first(zune_core::ZCursor& reader,
                                            const HuffmanTable& ac_table, int16_t (&block)[64],
                                            DecodeErrors* err);

    /// Port of `BitStream::decode_mcu_ac_refine`.
    std::optional<bool> decode_mcu_ac_refine(zune_core::ZCursor& reader,
                                             const HuffmanTable& table, int16_t (&block)[64],
                                             DecodeErrors* err);

private:
    /// Port of the `decode_huff!` macro. Returns `false` on error.
    bool decode_huff(zune_core::ZCursor& reader, int32_t& symbol, const HuffmanTable& table,
                     DecodeErrors* err);
};

} // namespace zune_jpeg
