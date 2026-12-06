// Port of zune-jpeg-0.5.15/src/huffman.rs

#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "errors.hpp"

namespace zune_jpeg {

/// Determines how many bits of lookahead the bitstream decoder has.
constexpr uint8_t HUFF_LOOKAHEAD = 9;

/// Port of `HuffmanTable`: the tables needed to decode a Huffman-coded
/// JPEG bitstream.
struct HuffmanTable {
    /// Largest code of length `k`; element 0 is unused.
    std::array<int32_t, 18> maxcode{};
    /// Offset for codes of length `k`.
    std::array<int32_t, 18> offset{};
    /// Fast-decoding lookup: the top bits above `HUFF_LOOKAHEAD` hold the code
    /// length, the low 8 bits hold the symbol.
    std::array<int32_t, 1u << HUFF_LOOKAHEAD> lookup{};
    /// Decodes small AC coefficients and the equivalent of `receive_extend`.
    std::optional<std::array<int16_t, 1u << HUFF_LOOKAHEAD>> ac_lookup;
    /// Symbols in order of increasing code length.
    std::array<uint8_t, 256> values{};

    /// Port of `HuffmanTable::new`.
    static std::optional<HuffmanTable> new_table(const std::array<uint8_t, 17>& codes,
                                                 std::array<uint8_t, 256> values, bool is_dc,
                                                 bool is_progressive,
                                                 DecodeErrors* err = nullptr);

    /// Port of `HuffmanTable::new_unfilled`.
    static std::optional<HuffmanTable> new_unfilled(const std::array<uint8_t, 17>& codes,
                                                    const uint8_t* values, size_t values_len,
                                                    bool is_dc, bool is_progressive,
                                                    DecodeErrors* err = nullptr);

private:
    /// Port of `HuffmanTable::make_derived_table`.
    std::optional<bool> make_derived_table(bool is_dc, bool is_progressive,
                                           const std::array<uint8_t, 17>& bits, DecodeErrors* err);
};

} // namespace zune_jpeg
