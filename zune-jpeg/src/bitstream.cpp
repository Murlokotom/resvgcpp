// Port of zune-jpeg-0.5.15/src/bitstream.rs

#include "bitstream.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

#include "misc.hpp"

namespace zune_jpeg {

namespace {

inline void set_err(DecodeErrors* err, DecodeErrors e) {
    if (err) *err = std::move(e);
}

inline int32_t wrapping_add(int32_t a, int32_t b) {
    return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b));
}
inline int32_t wrapping_sub(int32_t a, int32_t b) {
    return static_cast<int32_t>(static_cast<uint32_t>(a) - static_cast<uint32_t>(b));
}
inline int16_t wrapping_add_i16(int16_t a, int16_t b) {
    return static_cast<int16_t>(static_cast<uint16_t>(a) + static_cast<uint16_t>(b));
}
inline int16_t wrapping_sub_i16(int16_t a, int16_t b) {
    return static_cast<int16_t>(static_cast<uint16_t>(a) - static_cast<uint16_t>(b));
}
inline int16_t wrapping_mul_i16(int32_t a, int16_t b) {
    return static_cast<int16_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b));
}

} // namespace

BitStream BitStream::new_progressive(uint8_t al, uint8_t spec_start, uint8_t spec_end) {
    BitStream b;
    b.successive_low_mask = static_cast<int16_t>(int16_t{1} << al);
    b.spec_start = spec_start;
    b.spec_end = spec_end;
    return b;
}

// Port of `decode_huff!`: resolve `symbol` from the lookahead table, then drop the
// bits it consumed.
bool BitStream::decode_huff(zune_core::ZCursor& reader, int32_t& symbol,
                            const HuffmanTable& table, DecodeErrors* err) {
    int32_t code_length = symbol >> HUFF_LOOKAHEAD;
    symbol &= (1 << HUFF_LOOKAHEAD) - 1;

    if (code_length > int32_t(HUFF_LOOKAHEAD)) {
        // The symbol is not resolvable in the first HUFF_LOOKAHEAD bits, so it must
        // lie between HUFF_LOOKAHEAD and 16 bits (JPEG caps codes at 16 bits).
        symbol = peek_bits(16);
        // `maxcode` is pre-shifted by 16 bits, so no shift is needed in the loop.
        while (code_length < 17) {
            if (symbol < table.maxcode[size_t(code_length)]) break;
            ++code_length;
        }
        if (code_length == 17) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "Bad Huffman Code 0x%X, corrupt JPEG",
                          static_cast<unsigned>(symbol));
            set_err(err, DecodeErrors::format(buf));
            return false;
        }
        symbol >>= (16 - code_length);
        const int32_t idx = (symbol + table.offset[size_t(code_length)]) & 0xFF;
        symbol = int32_t(table.values[size_t(idx)]);
    }

    if (code_length > int32_t(bits_left)) {
        char buf[80];
        std::snprintf(buf, sizeof(buf), "Code length %d  more than bits left %d", code_length,
                      int(bits_left));
        set_err(err, DecodeErrors::format(buf));
        return false;
    }
    drop_bits(static_cast<uint8_t>(code_length));
    (void)reader;
    return true;
}

std::optional<bool> BitStream::refill(zune_core::ZCursor& reader, DecodeErrors* err) {
    // Port of the `refill!` macro: read one byte, and if it is 0xFF handle byte
    // stuffing / marker detection.
    auto refill_byte = [&](uint64_t* buffer, uint8_t* bits_left_out) -> std::optional<bool> {
        const uint8_t byte = reader.read_byte_no_error();
        overread_by += size_t(reader.eof());
        *buffer = (*buffer << 8) | uint64_t(byte);
        *bits_left_out = static_cast<uint8_t>(*bits_left_out + 8);

        if (byte == 0xff) {
            uint64_t next_byte = uint64_t(reader.read_byte_no_error());
            if (next_byte != 0x00) {
                while (next_byte == 0xFF) next_byte = uint64_t(reader.read_byte_no_error());
                if (next_byte != 0x00) {
                    // Undo the byte append and return.
                    *buffer >>= 8;
                    *bits_left_out = static_cast<uint8_t>(*bits_left_out - 8);

                    if (*bits_left_out != 0) {
                        aligned_buffer = *buffer << (64 - *bits_left_out);
                    }

                    const auto m = Marker::from_u8(static_cast<uint8_t>(next_byte));
                    marker = m;
                    if (m && m->kind == Marker::Kind::UNKNOWN) {
                        set_err(err, DecodeErrors::format("Unknown marker in bit stream"));
                        return std::nullopt;
                    }
                    if (next_byte == 0xD9) {
                        // Special handling for EOI: fill some bytes even if zero,
                        // which removes some panics downstream.
                        this->buffer = this->buffer << 8;
                        this->bits_left = static_cast<uint8_t>(this->bits_left + 8);
                        this->aligned_buffer = this->buffer << (64 - this->bits_left);
                    }
                    return false;
                }
            }
        }
        return true;
    };

    if (bits_left < 32) {
        if (marker.has_value() || seen_eoi) {
            // Found a marker or we are in EOI: over-read mode, fill with zeroes.
            buffer <<= 32;
            bits_left = static_cast<uint8_t>(bits_left + 32);
            aligned_buffer = buffer << (64 - bits_left);
            return true;
        }

        if (overread_by > 0) {
            if (bits_left == 0) {
                set_err(err, DecodeErrors::exhausted_data());
                return std::nullopt;
            }
            // We already hit EOF while refilling. Keep consuming the buffered bits
            // but do not synthesize additional zero bytes.
            return true;
        }

        // Common case: 4 bytes available and no 0xFF among them.
        const uint8_t* four = nullptr;
        if (reader.read_const_bytes(&four, 4)) {
            const uint32_t msb_buf = (uint32_t(four[0]) << 24) | (uint32_t(four[1]) << 16) |
                                     (uint32_t(four[2]) << 8) | uint32_t(four[3]);
            if (!has_byte(msb_buf, 255)) {
                bits_left = static_cast<uint8_t>(bits_left + 32);
                buffer <<= 32;
                buffer |= uint64_t(msb_buf);
                aligned_buffer = buffer << (64 - bits_left);
                return true;
            }
            reader.rewind(4);
        }

        // Four byte-at-a-time refills.
        for (int k = 0; k < 4; ++k) {
            const auto ok = refill_byte(&buffer, &bits_left);
            if (!ok) return std::nullopt;   // error
            if (!*ok) {
                // Marker was found: Rust's macro returns from `refill` here.
                return true;
            }
        }
        aligned_buffer = buffer << (64 - bits_left);
    }
    return true;
}

std::optional<bool> BitStream::decode_dc(zune_core::ZCursor& reader, const HuffmanTable& dc_table,
                                         int32_t* dc_prediction, DecodeErrors* err) {
    if (bits_left < 32) {
        const auto r = refill(reader, err);
        if (!r) return std::nullopt;
    }
    int32_t symbol = peek_bits(HUFF_LOOKAHEAD);
    symbol = dc_table.lookup[size_t(symbol)];

    if (!decode_huff(reader, symbol, dc_table, err)) return std::nullopt;

    if (symbol != 0) {
        const int32_t r = get_bits(static_cast<uint8_t>(symbol));
        symbol = huff_extend(r, symbol);
    }
    *dc_prediction = wrapping_add(*dc_prediction, symbol);
    return true;
}

std::optional<bool> BitStream::discard_dc(zune_core::ZCursor& reader,
                                          const HuffmanTable& dc_table, DecodeErrors* err) {
    if (bits_left < 32) {
        const auto r = refill(reader, err);
        if (!r) return std::nullopt;
    }
    int32_t symbol = peek_bits(HUFF_LOOKAHEAD);
    symbol = dc_table.lookup[size_t(symbol)];

    if (!decode_huff(reader, symbol, dc_table, err)) return std::nullopt;

    if (symbol != 0) (void)get_bits(static_cast<uint8_t>(symbol));
    return true;
}

std::optional<uint16_t> BitStream::decode_mcu_block(zune_core::ZCursor& reader,
                                                    const HuffmanTable& dc_table,
                                                    const HuffmanTable& ac_table,
                                                    const int32_t (&qt_table)[DCT_BLOCK],
                                                    int32_t (&block)[64], int32_t* dc_prediction,
                                                    DecodeErrors* err) {
    if (!ac_table.ac_lookup) {
        set_err(err, DecodeErrors::format("Missing AC lookup table"));
        return std::nullopt;
    }
    const auto& ac_lookup = *ac_table.ac_lookup;

    if (bits_left < 1 && marker.has_value()) {
        set_err(err, DecodeErrors::format("No more bytes left in stream before marker"));
        return std::nullopt;
    }

    const auto dc = decode_dc(reader, dc_table, dc_prediction, err);
    if (!dc) return std::nullopt;
    block[0] = *dc_prediction * qt_table[0];

    size_t pos = 1;
    while (pos < 64) {
        const auto r = refill(reader, err);
        if (!r) return std::nullopt;

        int32_t symbol = peek_bits(HUFF_LOOKAHEAD);
        const int32_t fast_ac = ac_lookup[size_t(symbol)];
        symbol = ac_table.lookup[size_t(symbol)];

        if (fast_ac != 0) {
            // Fast AC path.
            pos += size_t((fast_ac >> 4) & 15); // run
            const size_t t_pos = UN_ZIGZAG[std::min(pos, size_t(63))] & 63;
            block[t_pos] = int32_t(fast_ac >> 8) * qt_table[t_pos]; // value
            drop_bits(static_cast<uint8_t>(fast_ac & 15));
            ++pos;
        } else {
            if (!decode_huff(reader, symbol, ac_table, err)) return std::nullopt;
            int32_t run = symbol >> 4;
            symbol &= 15;
            if (symbol != 0) {
                pos += size_t(run);
                const int32_t bits = get_bits(static_cast<uint8_t>(symbol));
                symbol = huff_extend(bits, symbol);
                const size_t t_pos = UN_ZIGZAG[pos & 63] & 63;
                block[t_pos] = symbol * qt_table[t_pos];
                ++pos;
            } else if (run != 15) {
                return static_cast<uint16_t>(pos);
            } else {
                pos += 16;
            }
        }
    }
    return uint16_t(64);
}

std::optional<uint16_t> BitStream::discard_mcu_block(zune_core::ZCursor& reader,
                                                     const HuffmanTable& dc_table,
                                                     const HuffmanTable& ac_table,
                                                     DecodeErrors* err) {
    if (!ac_table.ac_lookup) {
        set_err(err, DecodeErrors::format("Missing AC lookup table"));
        return std::nullopt;
    }
    const auto& ac_lookup = *ac_table.ac_lookup;

    const auto dc = discard_dc(reader, dc_table, err);
    if (!dc) return std::nullopt;

    size_t pos = 1;
    while (pos < 64) {
        const auto r = refill(reader, err);
        if (!r) return std::nullopt;

        int32_t symbol = peek_bits(HUFF_LOOKAHEAD);
        const int32_t fast_ac = ac_lookup[size_t(symbol)];
        symbol = ac_table.lookup[size_t(symbol)];

        if (fast_ac != 0) {
            pos += size_t((fast_ac >> 4) & 15);
            drop_bits(static_cast<uint8_t>(fast_ac & 15));
            ++pos;
        } else {
            if (!decode_huff(reader, symbol, ac_table, err)) return std::nullopt;
            const int32_t run = symbol >> 4;
            symbol &= 15;
            if (symbol != 0) {
                pos += size_t(run);
                (void)get_bits(static_cast<uint8_t>(symbol));
                ++pos;
            } else if (run != 15) {
                return static_cast<uint16_t>(pos);
            } else {
                pos += 16;
            }
        }
    }
    return uint16_t(64);
}

std::optional<bool> BitStream::decode_prog_dc_first(zune_core::ZCursor& reader,
                                                    const HuffmanTable& dc_table, int16_t* block,
                                                    int32_t* dc_prediction, DecodeErrors* err) {
    const auto r = decode_dc(reader, dc_table, dc_prediction, err);
    if (!r) return std::nullopt;
    *block = wrapping_mul_i16(*dc_prediction, successive_low_mask);
    return true;
}

std::optional<bool> BitStream::decode_prog_dc_refine(zune_core::ZCursor& reader, int16_t* block,
                                                     DecodeErrors* err) {
    if (bits_left < 1) {
        const auto r = refill(reader, err);
        if (!r) return std::nullopt;
        // A marker may prevent the refill, so check again.
        if (bits_left < 1) {
            set_err(err, DecodeErrors::format("Marker found where not expected in refine bit"));
            return std::nullopt;
        }
    }
    if (get_bit() == 1) *block = wrapping_add_i16(*block, successive_low_mask);
    return true;
}

std::optional<bool> BitStream::decode_mcu_ac_first(zune_core::ZCursor& reader,
                                                   const HuffmanTable& ac_table,
                                                   int16_t (&block)[64], DecodeErrors* err) {
    if (!ac_table.ac_lookup) {
        set_err(err, DecodeErrors::format("Missing AC lookup table"));
        return std::nullopt;
    }
    const auto& fast_ac = *ac_table.ac_lookup;
    const int16_t bit = successive_low_mask;

    size_t k = size_t(spec_start);
    for (;;) {
        const auto r = refill(reader, err);
        if (!r) return std::nullopt;

        int32_t symbol = peek_bits(HUFF_LOOKAHEAD);
        const int32_t fac = fast_ac[size_t(symbol)];
        symbol = ac_table.lookup[size_t(symbol)];

        if (fac != 0) {
            // Fast AC path.
            k += size_t((fac >> 4) & 15); // run
            block[UN_ZIGZAG[std::min(k, size_t(63))] & 63] = wrapping_mul_i16(fac >> 8, bit);
            drop_bits(static_cast<uint8_t>(fac & 15));
            ++k;
        } else {
            if (!decode_huff(reader, symbol, ac_table, err)) return std::nullopt;
            int32_t run = symbol >> 4;
            symbol &= 15;

            if (symbol != 0) {
                k += size_t(run);
                const int32_t bits = get_bits(static_cast<uint8_t>(symbol));
                symbol = huff_extend(bits, symbol);
                block[UN_ZIGZAG[k & 63] & 63] = wrapping_mul_i16(symbol, bit);
                ++k;
            } else {
                if (run != 15) {
                    eob_run = 1 << run;
                    eob_run += get_bits(static_cast<uint8_t>(run));
                    eob_run -= 1;
                    break;
                }
                k += 16;
            }
        }

        if (k > size_t(spec_end)) break;
    }
    return true;
}

std::optional<bool> BitStream::decode_mcu_ac_refine(zune_core::ZCursor& reader,
                                                    const HuffmanTable& table,
                                                    int16_t (&block)[64], DecodeErrors* err) {
    const int16_t bit = successive_low_mask;
    size_t k = size_t(spec_start);

    if (eob_run == 0) {
        for (;;) {
            const auto r = refill(reader, err);
            if (!r) return std::nullopt;

            int32_t symbol = peek_bits(HUFF_LOOKAHEAD);
            symbol = table.lookup[size_t(symbol)];

            if (!decode_huff(reader, symbol, table, err)) return std::nullopt;

            int32_t run = symbol >> 4;
            symbol &= 15;

            if (symbol == 0) {
                if (run != 15) {
                    // The EOB run is 2^r + bits.
                    eob_run = 1 << run;
                    eob_run += get_bits(static_cast<uint8_t>(run));
                    break;
                }
            } else {
                // libjpeg-turbo does not error here either, so just warn.
                // (The port has no `log` module, so the warning is a comment.)
                if (symbol != 1) {
                    // log::warn!("Bad Huffman code, corrupt JPEG?");
                }
                // Read the sign bit.
                symbol = get_bit() == 1 ? int32_t(bit) : int32_t(-bit);
            }

            // Advance over already non-zero coefficients, appending correction bits.
            if (k <= size_t(spec_end)) {
                for (;;) {
                    int16_t* coefficient = &block[UN_ZIGZAG[k & 63] & 63];
                    if (*coefficient != 0) {
                        if (bits_left < 1) {
                            const auto rr = refill(reader, err);
                            if (!rr) return std::nullopt;
                            if (bits_left < 1 && marker.has_value()) {
                                set_err(err, DecodeErrors::format(
                                                 "Marker found where not expected in refine bit"));
                                return std::nullopt;
                            }
                        }
                        if (get_bit() == 1 && (*coefficient & bit) == 0) {
                            *coefficient = *coefficient > 0
                                               ? wrapping_add_i16(*coefficient, bit)
                                               : wrapping_sub_i16(*coefficient, bit);
                        }
                    } else {
                        --run;
                        if (run < 0) break;   // reached the target zero coefficient
                    }
                    if (k == size_t(spec_end)) break;
                    ++k;
                }
            }

            if (symbol != 0) {
                const size_t pos = UN_ZIGZAG[k & 63];
                block[pos & 63] = static_cast<int16_t>(symbol);
            }
            ++k;
            if (k > size_t(spec_end)) break;
        }
    }

    if (eob_run > 0) {
        // Only run when the block is not purely zeroes.
        bool nonzero = false;
        for (size_t i = 1; i < 64; ++i) {
            if (block[i] != 0) {
                nonzero = true;
                break;
            }
        }
        if (nonzero) {
            const auto r = refill(reader, err);
            if (!r) return std::nullopt;

            while (k <= size_t(spec_end)) {
                int16_t* coefficient = &block[UN_ZIGZAG[k & 63] & 63];
                if (*coefficient != 0 && get_bit() == 1) {
                    // Append the correction bit unless it was already applied.
                    if ((*coefficient & bit) == 0) {
                        *coefficient = *coefficient >= 0 ? wrapping_add_i16(*coefficient, bit)
                                                         : wrapping_sub_i16(*coefficient, bit);
                    }
                }
                if (bits_left < 1) {
                    const auto rr = refill(reader, err);
                    if (!rr) return std::nullopt;
                }
                ++k;
            }
        }
        --eob_run;
    }
    return true;
}

} // namespace zune_jpeg
