// Port of imagesize-0.15.0/src/util.rs
//
// C++ deviations: Rust `io::Result<T>` becomes `std::optional<T>`; the
// `Endian` enum is unchanged.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "lib.hpp"

namespace imagesize::util {

/// Used for TIFF decoding.
enum class Endian { Little, Big };

std::optional<uint64_t> read_u64(Reader& reader, Endian endianness);
std::optional<int32_t> read_i32(Reader& reader, Endian endianness);
std::optional<uint32_t> read_u32(Reader& reader, Endian endianness);
std::optional<uint32_t> read_u24(Reader& reader, Endian endianness);
std::optional<uint16_t> read_u16(Reader& reader, Endian endianness);
std::optional<uint8_t> read_u8(Reader& reader);

std::optional<size_t> read_bits(uint128_t source, size_t num_bits, size_t offset,
                                size_t bits_size);

/// Assumes tags are in format of 4 char string followed by big endian size for
/// tag. (`read_tag` reads the size first, then the 4-byte tag.)
std::optional<std::pair<std::string, size_t>> read_tag(Reader& reader);

std::optional<std::vector<uint8_t>> read_until_capped(Reader& reader, uint8_t delimiter,
                                                      size_t max_size);

/// Skips all starting whitespace characters and then reads a string until the
/// next whitespace character.
std::optional<std::string> read_until_whitespace(Reader& reader, size_t max_size);

std::optional<std::string> read_line_capped(Reader& reader, size_t max_size);

std::optional<std::string> read_null_terminated_string(Reader& reader, size_t max_size);

} // namespace imagesize::util
