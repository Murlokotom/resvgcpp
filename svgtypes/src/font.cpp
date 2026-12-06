// Port of svgtypes/src/font.rs

#include "font.hpp"
#include "stream.hpp"
#include <sstream>

namespace svgtypes {

Result<std::vector<FontFamily>> Stream::parse_font_families() {
    std::vector<FontFamily> families;

    while (!at_end()) {
        skip_spaces();

        auto cb = curr_byte();
        if (cb.is_err()) return cb.unwrap_err();
        uint8_t ch = cb.unwrap();

        FontFamily family = FontFamily::named("");
        if (ch == '\'' || ch == '"') {
            auto res = parse_quoted_string();
            if (res.is_err()) return res.unwrap_err();
            family = FontFamily::named(std::string(res.unwrap()));
        } else {
            std::vector<std::string> idents;
            while (!at_end()) {
                uint8_t c = curr_byte_unchecked();
                if (c != ',') {
                    auto ident = parse_ident();
                    if (ident.is_err()) return ident.unwrap_err();
                    idents.push_back(std::string(ident.unwrap()));
                    skip_spaces();
                } else {
                    break;
                }
            }

            // join with space
            std::string joined;
            for (size_t i = 0; i < idents.size(); ++i) {
                if (i) joined += ' ';
                joined += idents[i];
            }

            if (joined == "serif") family = FontFamily::serif();
            else if (joined == "sans-serif") family = FontFamily::sans_serif();
            else if (joined == "cursive") family = FontFamily::cursive();
            else if (joined == "fantasy") family = FontFamily::fantasy();
            else if (joined == "monospace") family = FontFamily::monospace();
            else family = FontFamily::named(joined);
        }

        families.push_back(std::move(family));

        auto cb2 = curr_byte();
        if (cb2.is_ok()) {
            if (cb2.unwrap() == ',') {
                advance(1);
            } else {
                break;
            }
        }
    }

    // filter out empty named
    std::vector<FontFamily> out;
    out.reserve(families.size());
    for (auto& f : families) {
        if (f.kind == FontFamilyKind::Named && f.name.empty()) continue;
        out.push_back(std::move(f));
    }
    return out;
}

Result<std::vector<FontFamily>> parse_font_families(std::string_view text) {
    Stream s(text);
    auto families = s.parse_font_families();
    if (families.is_err()) return families.unwrap_err();
    s.skip_spaces();
    if (!s.at_end()) return Error::UnexpectedData(s.calc_char_pos());
    return families.unwrap();
}

Result<FontShorthand> FontShorthand::from_str(std::string_view text) {
    Stream stream(text);
    stream.skip_spaces();

    size_t prev_pos = stream.pos();

    std::optional<std::string_view> font_style;
    std::optional<std::string_view> font_variant;
    std::optional<std::string_view> font_weight;
    std::optional<std::string_view> font_stretch;

    for (int i = 0; i < 4; ++i) {
        auto ident = stream.consume_ascii_ident();

        if (ident == "normal") {
            // ignore
        } else if (ident == "small-caps") {
            font_variant = ident;
        } else if (ident == "italic" || ident == "oblique") {
            font_style = ident;
        } else if (ident == "bold" || ident == "bolder" || ident == "lighter" ||
                   ident == "100" || ident == "200" || ident == "300" || ident == "400" ||
                   ident == "500" || ident == "600" || ident == "700" || ident == "800" || ident == "900") {
            font_weight = ident;
        } else if (ident == "ultra-condensed" || ident == "extra-condensed" || ident == "condensed" ||
                   ident == "semi-condensed" || ident == "semi-expanded" || ident == "expanded" ||
                   ident == "extra-expanded" || ident == "ultra-expanded") {
            font_stretch = ident;
        } else {
            // Not one of the 4 properties, so we backtrack and then start passing font size and family.
            stream = Stream(text);
            stream.advance(prev_pos);
            break;
        }

        stream.skip_spaces();
        prev_pos = stream.pos();
    }

    prev_pos = stream.pos();
    auto cb = stream.curr_byte();
    if (cb.is_err()) return cb.unwrap_err();
    if (ByteExt::is_digit(cb.unwrap())) {
        // A font size such as '15pt'.
        auto l = stream.parse_length();
        if (l.is_err()) return l.unwrap_err();
    } else {
        // A font size like 'xx-large'.
        auto size = stream.consume_ascii_ident();
        if (!(size == "xx-small" || size == "x-small" || size == "small" || size == "medium" ||
              size == "large" || size == "x-large" || size == "xx-large" || size == "larger" || size == "smaller")) {
            return Error::UnexpectedData(prev_pos);
        }
    }

    auto font_size = stream.slice_back(prev_pos);
    stream.skip_spaces();

    auto cb2 = stream.curr_byte();
    if (cb2.is_err()) return cb2.unwrap_err();
    if (cb2.unwrap() == '/') {
        // We should ignore line height since it has no effect in SVG.
        stream.advance(1);
        stream.skip_spaces();
        auto l = stream.parse_length();
        if (l.is_err()) return l.unwrap_err();
        stream.skip_spaces();
    }

    if (stream.at_end()) {
        return Error::UnexpectedEndOfStream();
    }

    auto font_family = stream.slice_tail();

    FontShorthand r;
    r.font_style = font_style;
    r.font_variant = font_variant;
    r.font_weight = font_weight;
    r.font_stretch = font_stretch;
    r.font_size = font_size;
    r.font_family = font_family;
    return r;
}

} // namespace svgtypes
