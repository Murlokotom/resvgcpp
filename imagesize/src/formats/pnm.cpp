// Port of imagesize-0.15.0/src/formats/pnm.rs

#include "formats/pnm.hpp"

#include "util.hpp"

namespace imagesize::formats::pnm {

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

bool starts_with(std::string_view s, char c) { return !s.empty() && s[0] == c; }

/// Rust `str::parse::<usize>()` for the ASCII decimal subset used here.
std::optional<size_t> parse_usize(std::string_view s) {
    if (s.empty()) return std::nullopt;
    // Rust accepts a leading '+' but not '-', and no whitespace.
    if (s[0] == '+') s.remove_prefix(1);
    if (s.empty()) return std::nullopt;
    size_t v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return std::nullopt;
        size_t d = static_cast<size_t>(c - '0');
        if (v > (SIZE_MAX - d) / 10) return std::nullopt; // checked_mul/add
        v = v * 10 + d;
    }
    return v;
}

} // namespace

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(2)) return std::nullopt;

    // We try to loop until we find a line that does not start with a comment
    // or is empty. After that, we should expect width and height back to back
    // separated by an arbitrary amount of whitespace.
    for (;;) {
        auto line = util::read_until_whitespace(reader, 1024);
        if (!line) return std::nullopt;
        std::string_view trimmed_line = trim(*line);

        // If it's a comment, skip until newline
        if (starts_with(trimmed_line, '#')) {
            auto skipped = util::read_until_capped(reader, '\n', 1024);
            if (!skipped) return std::nullopt;
            continue;
        }

        // If it's just empty skip
        if (trimmed_line.empty()) continue;

        // The first thing we read that isn't empty or a comment should be the width
        const std::string& raw_width = *line;

        // Read in the next non-whitespace section as the height
        auto line2 = util::read_until_whitespace(reader, 1024);
        if (!line2) return std::nullopt;
        std::string_view raw_height = trim(*line2);

        auto width_parsed = parse_usize(raw_width);
        auto height_parsed = parse_usize(raw_height);

        if (width_parsed && height_parsed) {
            return ImageSize{*width_parsed, *height_parsed};
        }

        break;
    }

    return std::nullopt;
}

bool matches(std::span<const uint8_t> header) {
    if (header.size() < 2) return false;
    if (header[0] != 'P') return false;
    // We only support P1 to P6. Currently ignoring P7, PF, PFM.
    if (header[1] < '1' || header[1] > '6') return false;
    return true;
}

} // namespace imagesize::formats::pnm
