// Port of zune-jpeg-0.5.15/src/errors.rs

#pragma once

#include <string>

namespace zune_jpeg {

// Port of `DecodeErrors`. Rust keeps ~14 variants; the port models the ones the
// decoder actually returns, and keeps the same `Debug`/`Display` text so failure
// reports line up with the baseline.
struct DecodeErrors {
    enum class Kind {
        Format,
        HuffmanDecode,
        ZeroError,
        DqtError,
        SosError,
        SofError,
        IllegalMagicBytes,
        MCUError,
        Unsupported,
        ExhaustedData,
        LargeDimensions,
        TooSmallOutput,
        IoErrors,
    };

    Kind kind = Kind::Format;
    std::string reason;

    static DecodeErrors format(std::string r) { return {Kind::Format, std::move(r)}; }
    static DecodeErrors huffman_decode(std::string r) { return {Kind::HuffmanDecode, std::move(r)}; }
    static DecodeErrors zero_error() { return {Kind::ZeroError, {}}; }
    static DecodeErrors dqt_error(std::string r) { return {Kind::DqtError, std::move(r)}; }
    static DecodeErrors sos_error(std::string r) { return {Kind::SosError, std::move(r)}; }
    static DecodeErrors sof_error(std::string r) { return {Kind::SofError, std::move(r)}; }
    static DecodeErrors illegal_magic_bytes(uint16_t b) {
        return {Kind::IllegalMagicBytes, std::to_string(b)};
    }
    static DecodeErrors mcu_error(std::string r) { return {Kind::MCUError, std::move(r)}; }
    static DecodeErrors unsupported(std::string r) { return {Kind::Unsupported, std::move(r)}; }
    static DecodeErrors exhausted_data() { return {Kind::ExhaustedData, {}}; }
    static DecodeErrors large_dimensions(std::string r) {
        return {Kind::LargeDimensions, std::move(r)};
    }
    static DecodeErrors too_small_output(size_t expected, size_t found) {
        return {Kind::TooSmallOutput, std::to_string(expected) + "/" + std::to_string(found)};
    }
    static DecodeErrors io_errors(std::string r) { return {Kind::IoErrors, std::move(r)}; }
};

} // namespace zune_jpeg
