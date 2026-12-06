// Port of svgtypes/src/paint.rs

#pragma once

#include "error.hpp"
#include "color.hpp"
#include <string_view>
#include <optional>
#include <variant>

namespace svgtypes {

enum class PaintFallbackKind { None, CurrentColor, Color };

struct PaintFallback {
    PaintFallbackKind kind = PaintFallbackKind::None;
    Color color{};
    bool operator==(const PaintFallback&) const = default;
};

enum class PaintKind { None, Inherit, CurrentColor, Color, FuncIRI, ContextFill, ContextStroke };

struct Paint {
    PaintKind kind = PaintKind::None;
    Color color{};
    std::string_view iri{};
    std::optional<PaintFallback> fallback{};

    static Paint none() { return {PaintKind::None,{},{},std::nullopt}; }
    static Paint inherit() { return {PaintKind::Inherit,{},{},std::nullopt}; }
    static Paint current_color() { return {PaintKind::CurrentColor,{},{},std::nullopt}; }
    static Paint color_(Color c) { return {PaintKind::Color,c,{},std::nullopt}; }
    static Paint func_iri(std::string_view iri, std::optional<PaintFallback> fb = std::nullopt) { return {PaintKind::FuncIRI,{},iri,fb}; }
    static Paint context_fill() { return {PaintKind::ContextFill,{},{},std::nullopt}; }
    static Paint context_stroke() { return {PaintKind::ContextStroke,{},{},std::nullopt}; }

    bool operator==(const Paint&) const = default;
};

Result<Paint> paint_from_str(std::string_view text);

} // namespace svgtypes
