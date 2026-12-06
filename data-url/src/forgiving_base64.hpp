// Port of data-url/src/forgiving_base64.rs (data-url 0.3.2)

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace data_url::forgiving_base64 {

enum class InvalidBase64Detail {
    UnexpectedSymbol,
    AlphabetSymbolAfterPadding,
    LoneAlphabetSymbol,
    Padding,
};

struct InvalidBase64 {
    InvalidBase64Detail detail = InvalidBase64Detail::Padding;
    uint8_t symbol = 0; // only meaningful for UnexpectedSymbol

    // Port of `impl fmt::Display for InvalidBase64`.
    std::string to_string() const;
};

// Port of the streaming `Decoder`, specialised for the `Vec<u8>` sink used by
// decode_to_vec / DataUrl::decode_to_vec (a C++ deviation: Rust's `Decoder` is
// generic over a write callback; the only sink used by image href decoding is a
// vector). `feed`/`finish` return the InvalidBase64 variant; the WriteError
// variant cannot occur for a Vec sink.
class Decoder {
public:
    void feed(const uint8_t* input, size_t len, std::vector<uint8_t>& out);
    std::optional<InvalidBase64> finish(std::vector<uint8_t>& out);

    void feed(const std::vector<uint8_t>& input, std::vector<uint8_t>& out) {
        feed(input.data(), input.size(), out);
    }

private:
    bool has_error_ = false;
    InvalidBase64 pending_error_{};
    uint32_t bit_buffer = 0;
    uint8_t buffer_bit_length = 0;
    uint8_t padding_symbols = 0;
};

// Decodes the whole input, or fails with the first `InvalidBase64` error.
std::optional<std::vector<uint8_t>> decode_to_vec(const std::vector<uint8_t>& input);

} // namespace data_url::forgiving_base64
