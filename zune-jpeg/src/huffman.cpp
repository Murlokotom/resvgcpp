// Port of zune-jpeg-0.5.15/src/huffman.rs

#include "huffman.hpp"

#include <cstring>

namespace zune_jpeg {

namespace {

inline void set_err(DecodeErrors* err, DecodeErrors e) {
    if (err) *err = std::move(e);
}

} // namespace

std::optional<HuffmanTable> HuffmanTable::new_table(const std::array<uint8_t, 17>& codes,
                                                    std::array<uint8_t, 256> values, bool is_dc,
                                                    bool is_progressive, DecodeErrors* err) {
    const int32_t too_long_code = (int32_t(HUFF_LOOKAHEAD) + 1) << HUFF_LOOKAHEAD;
    HuffmanTable p;
    p.maxcode.fill(0);
    p.offset.fill(0);
    p.lookup.fill(too_long_code);
    p.values = values;
    p.ac_lookup = std::nullopt;

    if (!p.make_derived_table(is_dc, is_progressive, codes, err)) return std::nullopt;
    return p;
}

std::optional<HuffmanTable> HuffmanTable::new_unfilled(const std::array<uint8_t, 17>& codes,
                                                       const uint8_t* values, size_t values_len,
                                                       bool is_dc, bool is_progressive,
                                                       DecodeErrors* err) {
    std::array<uint8_t, 256> buf{};
    const size_t n = values_len < buf.size() ? values_len : buf.size();
    if (n) std::memcpy(buf.data(), values, n);
    return new_table(codes, buf, is_dc, is_progressive, err);
}

std::optional<bool> HuffmanTable::make_derived_table(bool is_dc, bool /*is_progressive*/,
                                                     const std::array<uint8_t, 17>& bits,
                                                     DecodeErrors* err) {
    // Build a list of code sizes.
    std::array<uint8_t, 257> huff_size{};
    // Huffman code lengths.
    std::array<uint32_t, 257> huff_code{};

    size_t p = 0;
    for (size_t l = 1; l <= 16; ++l) {
        int32_t i = int32_t(bits[l]);
        // Table overrun is checked before, so no bound check is needed here.
        while (i != 0) {
            huff_size[p] = static_cast<uint8_t>(l);
            ++p;
            --i;
        }
    }
    huff_size[p] = 0;
    const size_t num_symbols = p;

    // Generate the codes themselves, validating that the counts represent a
    // legal Huffman code tree.
    uint32_t code = 0;
    int32_t si = int32_t(huff_size[0]);

    p = 0;
    while (huff_size[p] != 0) {
        while (int32_t(huff_size[p]) == si) {
            huff_code[p] = code;
            ++code;
            ++p;
        }
        // Maximum code of length `si`, pre-shifted by 16-k bits.
        maxcode[size_t(si)] =
            static_cast<int32_t>(static_cast<uint32_t>(code) << (16 - static_cast<uint32_t>(si)));
        // `code` is now 1 more than the last code used for length `si`, but it must
        // still fit in `si` bits: no code is allowed to be all ones.
        if (int32_t(code) >= (1 << si)) {
            set_err(err, DecodeErrors::huffman_decode("Bad Huffman Table"));
            return std::nullopt;
        }
        code <<= 1;
        ++si;
    }

    // Figure F.15: generate decoding tables for bit-sequential decoding.
    p = 0;
    for (size_t l = 0; l <= 16; ++l) {
        if (bits[l] == 0) {
            // -1 when there are no codes of this length.
            maxcode[l] = -1;
        } else {
            // offset[l] = (index of the 1st symbol of length l) - (minimum code of length l).
            offset[l] = int32_t(p) - int32_t(huff_code[p]);
            p += size_t(bits[l]);
        }
    }
    offset[17] = 0;
    // Makes sure decoding terminates.
    maxcode[17] = 0x000F'FFFF;

    // Compute the lookahead tables. All entries start at "too long" (set above);
    // then every code short enough fills in the sequences that start with it.
    p = 0;
    for (size_t l = 1; l <= HUFF_LOOKAHEAD; ++l) {
        const size_t count = size_t(bits[l]);
        for (size_t k = 0; k < count; ++k) {
            size_t look_bits = size_t(huff_code[p]) << (HUFF_LOOKAHEAD - l);
            const size_t n = size_t(1) << (HUFF_LOOKAHEAD - l);
            for (size_t j = 0; j < n; ++j) {
                lookup[look_bits] =
                    (int32_t(l) << HUFF_LOOKAHEAD) | int32_t(values[p]);
                ++look_bits;
            }
            ++p;
        }
    }

    // Build an AC table that does the equivalent of decode + receive_extend.
    if (!is_dc) {
        std::array<int16_t, 1u << HUFF_LOOKAHEAD> fast;
        fast.fill(255);

        for (size_t i = 0; i < num_symbols; ++i) {
            const uint8_t s = huff_size[i];
            if (s <= HUFF_LOOKAHEAD) {
                const size_t c = size_t(huff_code[i]) << (HUFF_LOOKAHEAD - s);
                const size_t m = size_t(1) << (HUFF_LOOKAHEAD - s);
                for (size_t j = 0; j < m; ++j) fast[c + j] = static_cast<int16_t>(i);
            }
        }

        std::array<int16_t, 1u << HUFF_LOOKAHEAD> fast_ac{};
        for (size_t i = 0; i < (size_t(1) << HUFF_LOOKAHEAD); ++i) {
            const int16_t fast_v = fast[i];
            if (fast_v < 255) {
                // Symbol value from the AC table.
                const uint8_t rs = values[size_t(fast_v)];
                // Shift by 4 to get the run length.
                const int16_t run = int16_t((rs >> 4) & 15);
                // Magnitude bits live in the lower 3 bits.
                const int16_t mag_bits = int16_t(rs & 15);
                // Length of the bits already read.
                const int16_t len = int16_t(huff_size[size_t(fast_v)]);

                if (mag_bits != 0 && (len + mag_bits) <= int16_t(HUFF_LOOKAHEAD)) {
                    // Magnitude code followed by the receive_extend code.
                    int16_t k = static_cast<int16_t>(
                        static_cast<uint16_t>(int16_t(int16_t(i) << len) &
                                              uint16_t((1 << HUFF_LOOKAHEAD) - 1)) >>
                        (int16_t(HUFF_LOOKAHEAD) - mag_bits));
                    const int16_t m = int16_t(1 << (mag_bits - 1));

                    if (k < m) {
                        // Rust: `k += (!0_i16 << mag_bits) + 1`.
                        k = static_cast<int16_t>(k + static_cast<int16_t>(
                                                         static_cast<int16_t>(-1 << mag_bits) + 1));
                    }

                    // If the result is small enough, it fits into `fast_ac`.
                    if (k >= -128 && k <= 127) {
                        fast_ac[i] = static_cast<int16_t>((k << 8) + (run << 4) + (len + mag_bits));
                    }
                }
            }
        }
        ac_lookup = fast_ac;
    }

    // Validate symbols. AC tables accept every byte; DC tables require 0..15.
    if (is_dc) {
        for (size_t i = 0; i < num_symbols; ++i) {
            if (values[i] > 15) {
                set_err(err, DecodeErrors::huffman_decode("Bad Huffman Table"));
                return std::nullopt;
            }
        }
    }

    return true;
}

} // namespace zune_jpeg
