// Port of svgtypes/src/font.rs

#pragma once

#include "error.hpp"
#include <string>
#include <string_view>
#include <vector>
#include <optional>

namespace svgtypes {

enum class FontFamilyKind { Serif, SansSerif, Cursive, Fantasy, Monospace, Named };

struct FontFamily {
    FontFamilyKind kind = FontFamilyKind::Named;
    std::string name; // for Named

    static FontFamily serif() { return {FontFamilyKind::Serif,{}}; }
    static FontFamily sans_serif() { return {FontFamilyKind::SansSerif,{}}; }
    static FontFamily cursive() { return {FontFamilyKind::Cursive,{}}; }
    static FontFamily fantasy() { return {FontFamilyKind::Fantasy,{}}; }
    static FontFamily monospace() { return {FontFamilyKind::Monospace,{}}; }
    static FontFamily named(std::string n) { return {FontFamilyKind::Named, std::move(n)}; }
    bool operator==(const FontFamily&) const = default;
    /// Port of the derived `Ord` on `FontFamily`, so it can be a `Font` field.
    bool operator<(const FontFamily& o) const {
        if (kind != o.kind) return kind < o.kind;
        return name < o.name;
    }
};

Result<std::vector<FontFamily>> parse_font_families(std::string_view text);

struct FontShorthand {
    std::optional<std::string_view> font_style;
    std::optional<std::string_view> font_variant;
    std::optional<std::string_view> font_weight;
    std::optional<std::string_view> font_stretch;
    std::string_view font_size;
    std::string_view font_family;

    static Result<FontShorthand> from_str(std::string_view text);
    bool operator==(const FontShorthand&) const = default;
};

} // namespace svgtypes
