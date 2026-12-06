// Port of svgtypes/src/paint.rs

#include "paint.hpp"
#include "stream.hpp"
#include <string>

namespace svgtypes {

static inline std::string_view trim_sv(std::string_view s) {
    while (!s.empty() && (s.front()==' '||s.front()=='\t'||s.front()=='\n'||s.front()=='\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back()==' '||s.back()=='\t'||s.back()=='\n'||s.back()=='\r')) s.remove_suffix(1);
    return s;
}

Result<Paint> paint_from_str(std::string_view text) {
    text = trim_sv(text);
    if (text == "none") return Paint::none();
    if (text == "inherit") return Paint::inherit();
    if (text == "currentColor") return Paint::current_color();
    if (text == "context-fill") return Paint::context_fill();
    if (text == "context-stroke") return Paint::context_stroke();

    Stream s(text);
    if (s.starts_with("url(")) {
        auto link = s.parse_func_iri();
        if (link.is_err()) return Error::InvalidValue();

        s.skip_spaces();

        // get fallback
        if (!s.at_end()) {
            auto fallback = s.slice_tail();
            if (fallback == "none") {
                return Paint::func_iri(link.unwrap(), PaintFallback{PaintFallbackKind::None, {}});
            } else if (fallback == "currentColor") {
                return Paint::func_iri(link.unwrap(), PaintFallback{PaintFallbackKind::CurrentColor, {}});
            } else {
                auto color = color_from_str(fallback);
                if (color.is_err()) return color.unwrap_err();
                return Paint::func_iri(link.unwrap(), PaintFallback{PaintFallbackKind::Color, color.unwrap()});
            }
        } else {
            return Paint::func_iri(link.unwrap(), std::nullopt);
        }
    } else {
        auto c = color_from_str(text);
        if (c.is_ok()) return Paint::color_(c.unwrap());
        return Error::InvalidValue();
    }
}

} // namespace svgtypes
