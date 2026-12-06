#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <optional>

#include "parser/options.hpp"
#include "roxmltree/src/lib.hpp"

namespace usvg {

enum class ErrorKind {
    NotAnUtf8Str,
    SvgzFeatureNotEnabled,
    MalformedGZip,
    ElementsLimitReached,
    InvalidSize,
    ParsingFailed,
};

struct Error {
    ErrorKind kind = ErrorKind::ParsingFailed;
    roxmltree::Error roxml_error;
    std::string message;
};

// Port of parser/mod.rs decompress_svgz (`flate2::read::GzDecoder`).
// Result<Vec<u8>, Error> -> std::nullopt on malformed gzip data.
std::optional<std::vector<uint8_t>> decompress_svgz(const uint8_t* data, size_t len);

// Port of `std::str::from_utf8` validation (Rust std), used by `from_data` and
// by callers that hand the port a string of unknown encoding (the C API).
bool is_valid_utf8(const uint8_t* data, size_t len);

} // namespace usvg
