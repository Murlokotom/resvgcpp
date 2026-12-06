// Port of imagesize-0.15.0/src/formats/hdr.rs

#include "formats/hdr.hpp"

#include <vector>

#include "util.hpp"

namespace imagesize::formats::hdr {

namespace {

std::string_view trim(std::string_view s) {
    size_t b = 0;
    size_t e = s.size();
    auto is_ws = [](char c) {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0B' || c == '\x0C';
    };
    while (b < e && is_ws(s[b])) ++b;
    while (e > b && is_ws(s[e - 1])) --e;
    return s.substr(b, e - b);
}

std::vector<std::string_view> split_whitespace(std::string_view s) {
    std::vector<std::string_view> out;
    size_t i = 0;
    auto is_ws = [](char c) {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0B' || c == '\x0C';
    };
    while (i < s.size()) {
        while (i < s.size() && is_ws(s[i])) ++i;
        size_t start = i;
        while (i < s.size() && !is_ws(s[i])) ++i;
        if (i > start) out.push_back(s.substr(start, i - start));
    }
    return out;
}

std::optional<size_t> parse_usize(std::string_view s) {
    if (s.empty()) return std::nullopt;
    if (s[0] == '+') s.remove_prefix(1);
    if (s.empty()) return std::nullopt;
    size_t v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return std::nullopt;
        size_t d = static_cast<size_t>(c - '0');
        if (v > (SIZE_MAX - d) / 10) return std::nullopt;
        v = v * 10 + d;
    }
    return v;
}

} // namespace

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(0)) return std::nullopt;

    // Read the first line and check if it's a valid HDR format identifier.
    // Only read max of 11 characters which is max for longest valid header.
    auto format_identifier = util::read_line_capped(reader, 11);
    if (!format_identifier) return std::nullopt;

    if (!format_identifier->starts_with("#?RADIANCE") &&
        !format_identifier->starts_with("#?RGBE")) {
        return std::nullopt;
    }

    for (;;) {
        auto line = util::read_line_capped(reader, 256);
        if (!line) return std::nullopt;

        if (trim(*line).empty()) continue;

        // Extract width and height information
        if (line->starts_with("-Y") || line->starts_with("+Y") || line->starts_with("-X") ||
            line->starts_with("+X")) {
            auto dimensions = split_whitespace(*line);
            if (dimensions.size() != 4) return std::nullopt;

            auto height_parsed = parse_usize(dimensions[1]);
            auto width_parsed = parse_usize(dimensions[3]);

            if (width_parsed && height_parsed) {
                return ImageSize{*width_parsed, *height_parsed};
            }

            break;
        }
    }

    return std::nullopt;
}

bool matches(std::span<const uint8_t> header) {
    static constexpr std::string_view kRadiance = "#?RADIANCE\n";
    static constexpr std::string_view kRgbe = "#?RGBE\n";
    std::string_view h(reinterpret_cast<const char*>(header.data()), header.size());
    return h.starts_with(kRadiance) || h.starts_with(kRgbe);
}

} // namespace imagesize::formats::hdr
